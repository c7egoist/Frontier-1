/*============================================================================================================================================
                                                 HMIVEHICLETELEMETRY.JS
============================================================================================================================================*/
// 🧩 Single live vehicle telemetry for every HMI app: wraps the Workbench VehicleDynamicsSimulator (speed,
//    rpm, gear, tyre corners, odometer, range), adds cabin climate, body electrics (lamps, indicators, lock),
//    drive mode, barometric altitude profile and the persisted vehicle configuration edited by the Configurator.

import { VehicleDynamicsSimulator } from "../Runtime/VehicleDynamicsSimulator.js";

export const DriveMode = Object.freeze({ Comfort: "Comfort", Sport: "Sport", Race: "Race" });

export const WheelStyle = Object.freeze([
    { id: "aero",    label: "Aero 10 · 20 in",     rim: "#858e9e", gloss: 0.78, price: 0 },
    { id: "graphite",label: "Graphite 5 · 20 in",  rim: "#3a3d44", gloss: 0.55, price: 8500 },
    { id: "silver",  label: "Brushed 7 · 21 in",   rim: "#c9ced8", gloss: 0.9,  price: 12000 },
    { id: "bronze",  label: "Bronze 6 · 21 in",    rim: "#9c6b3c", gloss: 0.7,  price: 15000 },
    { id: "black",   label: "Satin Black · 20 in", rim: "#15171b", gloss: 0.4,  price: 9500 },
]);

export const PaintOption = Object.freeze([
    { id: "emerald",  label: "Emerald Slate",   hex: "#1f4d42", gloss: 0.78, price: 0 },
    { id: "obsidian", label: "Obsidian Black",  hex: "#0b0c0f", gloss: 0.92, price: 0 },
    { id: "pearl",    label: "Alpine White",    hex: "#e8eaee", gloss: 0.85, price: 14000 },
    { id: "signal",  label: "Signal Orange",    hex: "#f0661c", gloss: 0.74, price: 22000 },
    { id: "cobalt",   label: "Cobalt Blue",     hex: "#1c4fbf", gloss: 0.82, price: 18000 },
    { id: "bordeaux", label: "Bordeaux Red",    hex: "#6e1420", gloss: 0.86, price: 18000 },
    { id: "glacier",  label: "Glacier Teal",    hex: "#2d8f93", gloss: 0.8,  price: 16000 },
    { id: "titanium", label: "Titanium Grey",   hex: "#5b6068", gloss: 0.6,  price: 12000 },
]);

export const TrimOption = Object.freeze([
    { id: "satin",   label: "Satin Alloy",  hex: "#38404d", price: 0 },
    { id: "chrome",  label: "Bright Chrome",hex: "#d6dae2", price: 9000 },
    { id: "blackout",label: "Blackout",     hex: "#0f1114", price: 6000 },
    { id: "copper",  label: "Copper",       hex: "#a3623a", price: 15000 },
]);

export const HubOption = Object.freeze([
    { id: "green",  label: "Signal Green", hex: "#3dd68c", price: 0 },
    { id: "orange", label: "Race Orange",  hex: "#ff7a1a", price: 0 },
    { id: "yellow", label: "Yellow",       hex: "#f5d33a", price: 0 },
    { id: "red",    label: "Red",          hex: "#e23b3b", price: 0 },
    { id: "blue",   label: "Blue",         hex: "#3b82f6", price: 0 },
]);

export const BasePriceZar = 1284900;

const BaseAltitudeMetres = 1613; // Benoni, Gauteng plateau
const StandardPressureKpa = 101.325;

export const DefaultConfiguration = Object.freeze({
    paintId: "emerald",
    wheelId: "aero",
    trimId: "satin",
    hubId: "green",
    glassTint01: 0.35,
    spoiler: false,
    interiorId: "charcoal",
});

export function resolveConfiguration(configuration)
{
    const paint = PaintOption.find((p) => p.id === configuration.paintId) ?? PaintOption[0];
    const wheel = WheelStyle.find((w) => w.id === configuration.wheelId) ?? WheelStyle[0];
    const trim  = TrimOption.find((t) => t.id === configuration.trimId) ?? TrimOption[0];
    const hub   = HubOption.find((h) => h.id === configuration.hubId) ?? HubOption[0];
    return {
        paint, wheel, trim, hub,
        glassTint01: configuration.glassTint01 ?? DefaultConfiguration.glassTint01,
        spoiler: !!configuration.spoiler,
        interiorId: configuration.interiorId ?? DefaultConfiguration.interiorId,
        optionsTotal: paint.price + wheel.price + trim.price + hub.price,
    };
}

export class VehicleTelemetry
{
    constructor(storage)
    {
        this.storage   = storage;
        this.simulator = new VehicleDynamicsSimulator();
        this.simulator.autoPilot = true;
        this.reading   = this.simulator.reading;
        this.observers = new Set();
        this.elapsed   = 0;
        this.notifyAccumulator = 0;
        this.idleRequest = 0;
        this.lastTimestamp = 0;

        this.driveMode = DriveMode.Comfort;
        this.cabin = {
            leftCelsius: 26.0,
            rightCelsius: 26.0,
            fanLevel: 3,
            fanMaximum: 5,
            podsActive: true,
            rearDefrost: false,
            steeringHeat: 1,
            heatMaximum: 3,
            seatHeat: { FL: 2, FR: 1, RL: 0, RR: 0 },
        };
        this.body = {
            headlights: false,
            leftIndicator: false,
            rightIndicator: false,
            hazard: false,
            locked: true,
            hornActive: false,
        };
        this.altitudeMetres = BaseAltitudeMetres;
        this.altitudeHistory = new Array(96).fill(BaseAltitudeMetres);
        this.baroKpa = this.computeBaroKpa(BaseAltitudeMetres);
        this.configuration = { ...DefaultConfiguration, ...(storage?.load("configuration", {}) ?? {}) };
        this.persistedOdometerKm = storage?.load("odometerKm", 0) ?? 0;
        this.tripKm = 0;
        this.lastSpeedKph = 0;
    }

    subscribe(observer)
    {
        this.observers.add(observer);
        return () => this.observers.delete(observer);
    }

    broadcast(reason)
    {
        for (const observer of this.observers) observer(reason, this);
    }

    computeBaroKpa(altitudeMetres)
    {
        return StandardPressureKpa * Math.pow(1 - 2.25577e-5 * altitudeMetres, 5.25588);
    }

    /** Drives the simulator; call once per animation tick from the launcher. */
    tick(dt)
    {
        this.simulator.advance(dt, {});
        this.elapsed += dt;
        const r = this.reading;
        this.tripKm += Math.max(0, r.speedKph) * dt / 3600;
        const terrain = Math.sin(this.simulator.posX * 0.021) * 34 + Math.sin(this.simulator.posX * 0.0071 + 1.3) * 58;
        this.altitudeMetres = BaseAltitudeMetres + terrain;
        this.baroKpa = this.computeBaroKpa(this.altitudeMetres);
        this.altitudeHistory.push(this.altitudeMetres);
        if (this.altitudeHistory.length > 96) this.altitudeHistory.shift();
        this.notifyAccumulator += dt;
        if (this.notifyAccumulator >= 0.1)
        {
            this.notifyAccumulator = 0;
            this.broadcast("tick");
        }
        this.lastSpeedKph = r.speedKph;
    }

    /** Background ticker so readouts keep flowing while the launcher is idle. */
    startIdleLoop()
    {
        if (this.idleRequest) return;
        this.lastTimestamp = performance.now();
        const loop = (nowMs) =>
        {
            const dt = Math.min(0.05, Math.max(0.001, (nowMs - this.lastTimestamp) / 1000));
            this.lastTimestamp = nowMs;
            this.tick(dt);
            this.idleRequest = requestAnimationFrame(loop);
        };
        this.idleRequest = requestAnimationFrame(loop);
    }

    stopIdleLoop()
    {
        if (this.idleRequest) cancelAnimationFrame(this.idleRequest);
        this.idleRequest = 0;
    }

    setDriveMode(mode)
    {
        this.driveMode = DriveMode[mode] ? mode : DriveMode.Comfort;
        this.broadcast("driveMode");
    }

    setClimate(patch)
    {
        const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
        if (patch.leftCelsius !== undefined)  this.cabin.leftCelsius  = clamp(Math.round(patch.leftCelsius * 2) / 2, 16, 30);
        if (patch.rightCelsius !== undefined) this.cabin.rightCelsius = clamp(Math.round(patch.rightCelsius * 2) / 2, 16, 30);
        if (patch.fanLevel !== undefined)     this.cabin.fanLevel     = clamp(Math.round(patch.fanLevel), 0, this.cabin.fanMaximum);
        if (patch.podsActive !== undefined)   this.cabin.podsActive   = !!patch.podsActive;
        if (patch.rearDefrost !== undefined)  this.cabin.rearDefrost  = !!patch.rearDefrost;
        if (patch.steeringHeat !== undefined) this.cabin.steeringHeat = clamp(Math.round(patch.steeringHeat), 0, this.cabin.heatMaximum);
        if (patch.seatHeat)
        {
            for (const [seat, level] of Object.entries(patch.seatHeat))
            {
                if (seat in this.cabin.seatHeat) this.cabin.seatHeat[seat] = clamp(Math.round(level), 0, this.cabin.heatMaximum);
            }
        }
        if (patch.sync !== undefined && patch.sync)
        {
            this.cabin.rightCelsius = this.cabin.leftCelsius;
        }
        this.broadcast("climate");
    }

    setBody(patch)
    {
        if (patch.headlights !== undefined) this.body.headlights = !!patch.headlights;
        if (patch.locked !== undefined)    this.body.locked = !!patch.locked;
        if (patch.hornActive !== undefined) this.body.hornActive = !!patch.hornActive;
        if (patch.leftIndicator !== undefined)
        {
            this.body.leftIndicator = !!patch.leftIndicator && !this.body.hazard;
            if (this.body.leftIndicator) this.body.rightIndicator = false;
        }
        if (patch.rightIndicator !== undefined)
        {
            this.body.rightIndicator = !!patch.rightIndicator && !this.body.hazard;
            if (this.body.rightIndicator) this.body.leftIndicator = false;
        }
        if (patch.hazard !== undefined)
        {
            this.body.hazard = !!patch.hazard;
            if (this.body.hazard) { this.body.leftIndicator = false; this.body.rightIndicator = false; }
        }
        this.broadcast("body");
    }

    toggleHorn()
    {
        this.body.hornActive = true;
        this.broadcast("body");
        setTimeout(() => { this.body.hornActive = false; this.broadcast("body"); }, 450);
    }

    setConfiguration(patch)
    {
        this.configuration = { ...this.configuration, ...patch };
        this.storage?.save("configuration", this.configuration);
        this.broadcast("configuration");
    }

    resolvedConfiguration()
    {
        return resolveConfiguration(this.configuration);
    }

    /** Uniform-friendly paint bundle for the vehicle viewport. */
    viewportPaint()
    {
        const c = this.resolvedConfiguration();
        return {
            body: c.paint.hex,
            gloss: c.paint.gloss,
            rim: c.wheel.rim,
            hub: c.hub.hex,
            trim: c.trim.hex,
            glassTint01: c.glassTint01,
        };
    }

    viewportLights()
    {
        return {
            head: this.body.headlights ? 1 : 0,
            tail: this.body.headlights ? 1 : 0,
            left: this.body.leftIndicator || this.body.hazard ? 1 : 0,
            right: this.body.rightIndicator || this.body.hazard ? 1 : 0,
            hazard: this.body.hazard ? 1 : 0,
        };
    }

    odometerKm()
    {
        return this.persistedOdometerKm + this.reading.odometerKm;
    }

    pressureKpa(cornerIndex)
    {
        return this.reading.corners[cornerIndex].pressureBar * 100;
    }

    tyreCelsius(cornerIndex)
    {
        return this.reading.corners[cornerIndex].tyreSurfaceCelsius;
    }
}
