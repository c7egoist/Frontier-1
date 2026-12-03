/*============================================================================================================================================*/
/*                                                      SETTINGSAPP.JS                                                                      */
/*============================================================================================================================================*/
// 🧩 Settings app: display (brightness, wallpaper, accent), sound, connectivity, vehicle units, driver assistance
//    and about. Every change is persisted through the kernel and applied live by the launcher and other apps.

import { Hmi, settings, telemetry } from "../HmiKernel.js";
import { el, icon, switchControl } from "../HmiDom.js";

const Sections = Object.freeze([
    { id: "display", label: "Display", icon: "fa-sun" },
    { id: "sound", label: "Sound", icon: "fa-volume-high" },
    { id: "connectivity", label: "Connectivity", icon: "fa-wifi" },
    { id: "vehicle", label: "Vehicle", icon: "fa-car-side" },
    { id: "assistance", label: "Driver assistance", icon: "fa-shield-halved" },
    { id: "about", label: "About", icon: "fa-circle-info" },
]);

function group(title, ...rows)
{
    return el("div", { class: "settings-group" }, el("div", { class: "hmi-section-title", text: title }), el("div", { class: "hmi-list" }, ...rows));
}

function row(glyph, tint, title, sub, control)
{
    return el("div", { class: "hmi-row" },
        glyph ? el("div", { class: "hmi-row-icon", style: { background: tint ?? "linear-gradient(145deg,#4b5563,#1f2937)" } }, icon(glyph)) : null,
        el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: title }), sub ? el("div", { class: "hmi-row-sub", text: sub }) : null),
        control ? el("div", { class: "hmi-row-right" }, control) : null);
}

function choice(options, current, onPick)
{
    const root = el("div", { class: "settings-choice" });
    for (const [id, label] of options)
    {
        const button = el("button", { class: id === current ? "on" : "", type: "button", text: label });
        button.addEventListener("click", () => { root.querySelectorAll("button").forEach((b) => b.classList.toggle("on", b === button)); onPick(id); });
        root.appendChild(button);
    }
    return root;
}

function sliderRow(glyph, title, reading, minimum, maximum, step, current, onChange)
{
    const slider = el("input", { class: "hmi-slider orange", type: "range", min: String(minimum), max: String(maximum), step: String(step), value: String(current) });
    const label = el("span", { class: "settings-slider-reading", text: reading(current) });
    slider.addEventListener("input", () => { label.textContent = reading(Number(slider.value)); onChange(Number(slider.value)); });
    return el("div", { class: "hmi-row" },
        glyph ? el("div", { class: "hmi-row-icon", style: { background: "linear-gradient(145deg,#f5b942,#b45309)" } }, icon(glyph)) : null,
        el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: title })),
        el("div", { class: "hmi-row-right settings-slider-row", style: { minWidth: "260px" } }, slider, label));
}

function mount(host)
{
    let section = "display";
    const layout = el("div", { class: "settings-layout" });
    const nav = el("div", { class: "settings-nav" });
    const page = el("div", { class: "settings-page" });
    layout.append(nav, page);
    host.appendChild(layout);

    function renderNav()
    {
        nav.innerHTML = "";
        for (const s of Sections)
        {
            const button = el("button", { class: section === s.id ? "on" : "", type: "button" }, icon(s.icon), el("span", { text: s.label }));
            button.addEventListener("click", () => { section = s.id; renderNav(); renderPage(); });
            nav.appendChild(button);
        }
    }

    function renderPage()
    {
        page.innerHTML = "";
        const scroll = el("div", { class: "hmi-scroll" });
        page.appendChild(scroll);
        if (section === "display")
        {
            const wallpaperSwatches = el("div", { class: "settings-swatches" });
            for (const id of ["starfield", "carbon"])
            {
                const swatch = el("button", { class: `settings-swatch ${id}${settings.display.wallpaper === id ? " on" : ""}`, type: "button", title: id });
                swatch.addEventListener("click", () => { settings.display.wallpaper = id; Hmi.saveSettings(); renderPage(); });
                wallpaperSwatches.appendChild(swatch);
            }
            const accentSwatches = el("div", { class: "settings-swatches" });
            for (const [id, colour] of [["orange", "#ff7a1a"], ["blue", "#2f9bff"], ["green", "#3dd68c"]])
            {
                const swatch = el("button", { class: `hmi-btn small icon-only${settings.display.accent === id ? " primary" : ""}`, type: "button", title: id, style: { background: settings.display.accent === id ? undefined : colour } });
                swatch.addEventListener("click", () => { settings.display.accent = id; Hmi.saveSettings(); renderPage(); });
                accentSwatches.appendChild(swatch);
            }
            scroll.append(
                group("Display",
                    sliderRow("fa-sun", "Brightness", (v) => `${v} %`, 20, 100, 1, Math.round(settings.display.brightness * 100), (v) => { settings.display.brightness = v / 100; Hmi.saveSettings(); }),
                    row("fa-image", null, "Wallpaper", "Starfield or carbon weave behind the launcher", wallpaperSwatches),
                    row("fa-swatchbook", null, "Accent colour", "Buttons, chips and highlights", accentSwatches),
                    row("fa-moon", null, "Auto-dim at night", "Lowers brightness after 19:00", switchControl(settings.display.autoDimNight, (on) => { settings.display.autoDimNight = on; Hmi.saveSettings(); })),
                ),
            );
        }
        else if (section === "sound")
        {
            const test = el("button", { class: "hmi-btn small", type: "button", text: "Test", on: { click: () => Hmi.tone(660, 0.18, 0.08, "triangle") } });
            scroll.append(group("Sound",
                sliderRow("fa-volume-high", "Volume", (v) => `${v}`, 0, 100, 1, Math.round(settings.sound.volume * 100), (v) => { settings.sound.volume = v / 100; Hmi.saveSettings(); }),
                row("fa-hand-pointer", null, "Touch sounds", "Click feedback on buttons and tiles", switchControl(settings.sound.touchSounds, (on) => { settings.sound.touchSounds = on; Hmi.saveSettings(); })),
                row("fa-music", null, "Radio volume test", "Plays a short tone at the current volume", test),
            ));
        }
        else if (section === "connectivity")
        {
            const paired = el("div", { class: "settings-paired" }, ...settings.connectivity.pairedDevices.map((d) => el("span", { class: "hmi-chip on" }, icon("fa-bluetooth-b"), el("span", { text: d }))));
            const addDevice = el("button", { class: "hmi-btn small", type: "button", text: "Pair new device", on: { click: () =>
            {
                const name = `${["Pixel", "Galaxy", "iPhone", "Studio Buds"][Math.floor(Math.random() * 4)]} ${Math.floor(Math.random() * 900 + 100)}`;
                settings.connectivity.pairedDevices.push(name);
                Hmi.saveSettings();
                Hmi.toast(`Paired with ${name}`, "fa-bluetooth-b", "good");
                renderPage();
            } } });
            scroll.append(group("Connectivity",
                row("fa-wifi", null, "Wi-Fi", settings.connectivity.wifi ? `Connected · ${settings.connectivity.wifiNetwork}` : "Off", switchControl(settings.connectivity.wifi, (on) => { settings.connectivity.wifi = on; Hmi.saveSettings(); renderPage(); })),
                row("fa-bluetooth-b", null, "Bluetooth", settings.connectivity.bluetooth ? `${settings.connectivity.pairedDevices.length} devices paired` : "Off", switchControl(settings.connectivity.bluetooth, (on) => { settings.connectivity.bluetooth = on; Hmi.saveSettings(); renderPage(); })),
                row("fa-signal", null, "Cellular", "Frontier Connect · 5G · signal strong", null),
                row("fa-headphones", null, "Paired devices", "Tap the chip list to forget a device", el("div", { class: "settings-paired", style: { display: "flex", flexDirection: "column", gap: "6px", alignItems: "flex-end" } }, paired, addDevice)),
            ));
            paired.querySelectorAll(".hmi-chip").forEach((chip, index) => chip.addEventListener("click", () => { settings.connectivity.pairedDevices.splice(index, 1); Hmi.saveSettings(); Hmi.toast("Device forgotten", "fa-bluetooth-b"); renderPage(); }));
        }
        else if (section === "vehicle")
        {
            const driveChoice = choice([["Comfort", "Comfort"], ["Sport", "Sport"], ["Race", "Race"]], telemetry.driveMode, (id) => { telemetry.setDriveMode(id); });
            scroll.append(group("Units",
                row("fa-road", null, "Distance", "Odometer, range and speed", choice([["km", "km / km/h"], ["mi", "mi / mph"]], settings.units.distance, (id) => { settings.units.distance = id; Hmi.saveSettings(); })),
                row("fa-temperature-half", null, "Temperature", "Cabin, coolant and tyre readings", choice([["C", "°C"], ["F", "°F"]], settings.units.temperature, (id) => { settings.units.temperature = id; Hmi.saveSettings(); })),
                row("fa-gauge", null, "Tyre pressure", "TPMS cards and barometer", choice([["kPa", "kPa"], ["psi", "psi"], ["bar", "bar"]], settings.units.pressure, (id) => { settings.units.pressure = id; Hmi.saveSettings(); })),
            ), group("Driving",
                row("fa-gauge-high", null, "Drive mode", "Throttle mapping and instrument accent", driveChoice),
                row("fa-lock", null, "Lock state", telemetry.body.locked ? "Vehicle locked" : "Vehicle unlocked", el("button", { class: "hmi-btn small", type: "button", text: telemetry.body.locked ? "Unlock" : "Lock", on: { click: () => { telemetry.setBody({ locked: !telemetry.body.locked }); renderPage(); } } })),
                row("fa-lightbulb", null, "Lamps", telemetry.body.headlights ? "Headlamps on" : "Lamps off", el("button", { class: "hmi-btn small", type: "button", text: "Toggle", on: { click: () => { telemetry.setBody({ headlights: !telemetry.body.headlights }); renderPage(); } } })),
            ));
        }
        else if (section === "assistance")
        {
            const labels = { laneAssist: ["Lane assist", "Lane-keeping camera overlay in Perception"], adaptiveCruise: ["Adaptive cruise", "Maintains the 75 m lead gap"], collisionWarning: ["Collision warning", "Blue highlight zones on the hood and front corners"], blindSpot: ["Blind-spot monitoring", "Side radar arcs in Surround"], parkAssist: ["Park assist", "Twelve ultrasonic sensors · 1.5 m range"] };
            scroll.append(group("Driver assistance", ...Object.entries(labels).map(([key, [title, sub]]) =>
                row("fa-shield-halved", null, title, sub, switchControl(settings.assistance[key], (on) => { settings.assistance[key] = on; Hmi.saveSettings(); Hmi.toast(`${title} ${on ? "enabled" : "disabled"}`, "fa-shield-halved"); })))));
        }
        else
        {
            const webgl2 = (() => { try { return !!document.createElement("canvas").getContext("webgl2"); } catch { return false; } })();
            scroll.appendChild(group("About this HMI",
                el("div", { class: "settings-about" },
                    el("span", { text: "Frontier Vehicle HMI" }), el("span", { text: `Version ${Hmi.version} · build ${Hmi.build}` }),
                    el("span", { text: "Vehicle" }), el("span", { text: "ControlVehicle · 2 924 body faces · 4 wheel assemblies · WebGL2 viewport" }),
                    el("span", { text: "WebGL2" }), el("span", { text: webgl2 ? "Available" : "Unavailable — 3D views disabled" }),
                    el("span", { text: "Geometry source" }), el("span", { text: "Content/Geometry/Vehicles/ControlVehicle{Body,Rim,Tyre}.face (FCT1)" }),
                    el("span", { text: "Telemetry" }), el("span", { text: "Workbench VehicleDynamicsSimulator · auto lap" }),
                    el("span", { text: "Icons" }), el("span", { text: "Font Awesome 6 Free · SIL OFL 1.1 (Workbench/Fonts)" }),
                    el("span", { text: "Storage" }), el("span", { text: "localStorage · frontier-hmi:* keys on this device" }),
                )));
            scroll.appendChild(group("Reset", row("fa-rotate-right", null, "Reset HMI preferences", "Clears settings, chat threads, scores and the saved build sheet", el("button", { class: "hmi-btn small danger", type: "button", text: "Reset", on: { click: async () =>
            {
                if (!(await Hmi.confirm({ title: "Reset the HMI?", body: "All local HMI data on this device is erased. The page reloads with factory defaults.", confirmLabel: "Reset", danger: true }))) return;
                for (const key of Object.keys(localStorage)) if (key.startsWith("frontier-hmi:")) localStorage.removeItem(key);
                location.reload();
            } } }))));
        }
    }

    renderNav();
    renderPage();
    const unsubscribe = Hmi.on("settings", () => { if (section === "connectivity") renderPage(); });

    return {
        unmount() { unsubscribe(); layout.remove(); },
    };
}

Hmi.registerApp({
    id: "settings",
    name: "Settings",
    icon: "fa-gear",
    tint: "linear-gradient(145deg, #6b7280, #374151)",
    dock: true,
    summary: "Display · sound · units · assistance",
    keywords: "settings preferences display brightness wallpaper sound bluetooth wifi units assistance about",
    mount,
});
