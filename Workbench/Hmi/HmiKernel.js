/*============================================================================================================================================
                                                 HMIKERNEL.JS
============================================================================================================================================*/
// 🧩 Shared HMI kernel: localStorage persistence (settings, profile, installed apps, vehicle configuration),
//    app registry, navigation delegates bound by the launcher, toast/confirmation delegates, unit formatting
//    and a lazy WebAudio tone helper. Apps import only this module, so there is no import cycle with the launcher.

import { VehicleTelemetry } from "./HmiVehicleTelemetry.js";

export {
    DriveMode, WheelStyle, PaintOption, TrimOption, HubOption, DefaultConfiguration, BasePriceZar, resolveConfiguration,
} from "./HmiVehicleTelemetry.js";

const StoragePrefix = "frontier-hmi:";

export const HmiStorage = Object.freeze({
    load(key, fallback)
    {
        try
        {
            const raw = localStorage.getItem(StoragePrefix + key);
            return raw === null ? structuredClone(fallback) : JSON.parse(raw);
        }
        catch
        {
            return structuredClone(fallback);
        }
    },
    save(key, payload)
    {
        try { localStorage.setItem(StoragePrefix + key, JSON.stringify(payload)); } catch { /* storage unavailable */ }
    },
});

export const DefaultSettings = Object.freeze({
    units:        { distance: "km", temperature: "C", pressure: "kPa" },
    connectivity: { wifi: true, wifiNetwork: "Frontier-Garage-5G", bluetooth: true, pairedDevices: ["Pixel 9 Pro", "Studio Buds Pro"] },
    display:      { brightness: 0.88, wallpaper: "starfield", accent: "orange", autoDimNight: true },
    sound:        { volume: 0.6, touchSounds: true },
    assistance:   { laneAssist: true, adaptiveCruise: true, collisionWarning: true, blindSpot: true, parkAssist: false },
    installedApps: ["nav"],
});

export const DefaultProfile = Object.freeze({
    signedIn: true,
    name: "Alex Meridian",
    email: "alex.meridian@frontier-drive.example",
    phone: "+27 82 555 0147",
    tier: "Gold",
    memberSince: "2024-03-18",
    plate: "FR 01 GP",
    vehicleName: "Frontier GT Control Vehicle",
    vin: "FRT-GT3-CTRL-2026-0017",
    homeAddress: "Benoni, Gauteng",
});

function mergeDeep(base, patch)
{
    const out = structuredClone(base);
    if (!patch || typeof patch !== "object") return out;
    for (const [key, value] of Object.entries(patch))
    {
        if (value && typeof value === "object" && !Array.isArray(value) && typeof out[key] === "object" && !Array.isArray(out[key]))
        {
            out[key] = mergeDeep(out[key], value);
        }
        else if (value !== undefined)
        {
            out[key] = value;
        }
    }
    return out;
}

export const settings = mergeDeep(DefaultSettings, HmiStorage.load("settings", {}));
export const profile  = { ...DefaultProfile, ...HmiStorage.load("profile", {}) };
export const telemetry = new VehicleTelemetry(HmiStorage);

class HmiKernel
{
    constructor()
    {
        this.apps      = new Map();
        this.launcher  = null;
        this.events    = new Map();
        this.audio     = null;
        this.bootTimestamp = Date.now();
        this.version   = "1.0.0";
        this.build     = "arena/7b6514cf-frontier-1";
    }

    bindLauncher(launcher) { this.launcher = launcher; }

    registerApp(definition)
    {
        this.apps.set(definition.id, definition);
    }

    appDefinition(id) { return this.apps.get(id) ?? null; }

    isInstalled(id)
    {
        const definition = this.apps.get(id);
        if (!definition) return false;
        return definition.removable ? settings.installedApps.includes(id) : true;
    }

    installedApps()
    {
        return [...this.apps.values()].filter((a) => this.isInstalled(a.id));
    }

    installApp(id)
    {
        if (!settings.installedApps.includes(id)) settings.installedApps.push(id);
        this.saveSettings();
        this.emit("apps");
    }

    uninstallApp(id)
    {
        settings.installedApps = settings.installedApps.filter((a) => a !== id);
        this.saveSettings();
        this.emit("apps");
    }

    openApp(id)        { return this.launcher ? this.launcher.openApp(id) : false; }
    closeApp(id)       { if (this.launcher) this.launcher.closeApp(id); }
    goHome()           { if (this.launcher) this.launcher.goHome(); }
    showRecents()      { if (this.launcher) this.launcher.showRecents(); }
    currentAppId()     { return this.launcher ? this.launcher.currentAppId() : null; }

    saveSettings()
    {
        HmiStorage.save("settings", settings);
        this.emit("settings");
    }

    saveProfile()
    {
        HmiStorage.save("profile", profile);
        this.emit("profile");
    }

    toast(text, icon = "fa-circle-info", tone = "neutral")
    {
        if (this.launcher) this.launcher.toast(text, icon, tone);
    }

    confirm(options)
    {
        if (this.launcher) return this.launcher.confirm(options);
        return Promise.resolve(window.confirm(options.title ?? "Confirm"));
    }

    on(event, observer)
    {
        if (!this.events.has(event)) this.events.set(event, new Set());
        this.events.get(event).add(observer);
        return () => this.events.get(event)?.delete(observer);
    }

    emit(event)
    {
        for (const observer of this.events.get(event) ?? []) observer();
    }

    /** Lazily creates the AudioContext on first user gesture; silent when muted. */
    audioContext()
    {
        if (!this.audio)
        {
            const Ctor = window.AudioContext ?? window.webkitAudioContext;
            if (!Ctor) return null;
            this.audio = new Ctor();
        }
        if (this.audio.state === "suspended") this.audio.resume();
        return this.audio;
    }

    tone(frequency, seconds = 0.08, gain = 0.05, type = "sine", glideTo = null)
    {
        const ctx = this.audioContext();
        if (!ctx) return;
        const master = settings.sound.volume;
        if (master <= 0) return;
        const osc = ctx.createOscillator();
        const amp = ctx.createGain();
        osc.type = type;
        osc.frequency.value = frequency;
        if (glideTo) osc.frequency.exponentialRampToValueAtTime(glideTo, ctx.currentTime + seconds);
        amp.gain.value = 0;
        amp.gain.linearRampToValueAtTime(gain * master, ctx.currentTime + 0.008);
        amp.gain.exponentialRampToValueAtTime(0.0001, ctx.currentTime + seconds);
        osc.connect(amp).connect(ctx.destination);
        osc.start();
        osc.stop(ctx.currentTime + seconds + 0.02);
    }

    click()
    {
        if (!settings.sound.touchSounds) return;
        this.tone(1800, 0.045, 0.035, "triangle");
    }

    format = {
        distance: (km, digits = 1) => settings.units.distance === "mi" ? `${(km * 0.621371).toFixed(digits)} mi` : `${km.toFixed(digits)} km`,
        speed:    (kph) => settings.units.distance === "mi" ? `${Math.round(kph * 0.621371)} mph` : `${Math.round(kph)} km/h`,
        temperature: (celsius, digits = 0) => settings.units.temperature === "F" ? `${(celsius * 9 / 5 + 32).toFixed(digits)} °F` : `${celsius.toFixed(digits)} °C`,
        pressure: (kpa, digits = 0) =>
        {
            if (settings.units.pressure === "psi") return `${(kpa * 0.145038).toFixed(digits)} psi`;
            if (settings.units.pressure === "bar") return `${(kpa / 100).toFixed(Math.max(2, digits))} bar`;
            return `${kpa.toFixed(digits)} kPa`;
        },
        pressureUnit: () => settings.units.pressure,
        clock: (date = new Date()) => `${String(date.getHours()).padStart(2, "0")}:${String(date.getMinutes()).padStart(2, "0")}`,
        date: (date = new Date()) => date.toLocaleDateString(undefined, { weekday: "short", day: "numeric", month: "long" }),
        duration: (seconds) =>
        {
            const m = Math.floor(seconds / 60), s = Math.floor(seconds % 60);
            return `${m}:${String(s).padStart(2, "0")}`;
        },
    };
}

export const Hmi = new HmiKernel();
