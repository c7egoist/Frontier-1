/*============================================================================================================================================
                                                 PERCEPTIONAPP.JS
============================================================================================================================================*/
// 🧩 Perception app: three bracketed sensor panels (reference) — shaded top-down camera, blue LiDAR point cloud
//    and blue highlight zones — driven by the shared 3D vehicle, with the driver-assistance toggles that gate
//    each perception layer.

import { Hmi, settings, telemetry } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";
import { createVehicleStage } from "../HmiVehicleStage.js";
import { ViewMode } from "../HmiVehicleViewport.js";

const AssistanceKeys = [
    { key: "laneAssist", label: "Lane assist", icon: "fa-road" },
    { key: "adaptiveCruise", label: "Adaptive cruise", icon: "fa-gauge-high" },
    { key: "collisionWarning", label: "Collision warning", icon: "fa-triangle-exclamation" },
    { key: "blindSpot", label: "Blind-spot", icon: "fa-eye" },
];

const ViewCycle = ["top", "hero", "front", "side"];

function formatZar(amount)
{
    return `R ${amount.toLocaleString("en-ZA")}`;
}

function mount(host)
{
    const layout = el("div", { class: "perc-layout" });
    const header = el("div", { class: "hmi-app-header" },
        icon("fa-satellite-dish"),
        el("span", { class: "hmi-app-title", text: "Perception" }),
        el("span", { class: "hmi-app-subtitle", text: "Sensor fusion · camera + LiDAR + zone tracker" }),
        el("div", { class: "hmi-app-header-right" }, el("span", { class: "hmi-chip on" }, icon("fa-circle-dot"), el("span", { text: "Live" }))),
    );
    const chips = el("div", { class: "hmi-app-header-right", style: { marginLeft: "auto" } });
    for (const feature of AssistanceKeys)
    {
        const chip = el("button", { class: `hmi-chip${settings.assistance[feature.key] ? " on" : ""}`, type: "button" }, icon(feature.icon), el("span", { text: feature.label }));
        chip.addEventListener("click", () =>
        {
            settings.assistance[feature.key] = !settings.assistance[feature.key];
            Hmi.saveSettings();
            chip.classList.toggle("on", settings.assistance[feature.key]);
            applyAssistance();
            Hmi.toast(`${feature.label} ${settings.assistance[feature.key] ? "enabled" : "disabled"}`, feature.icon);
        });
        chips.appendChild(chip);
    }
    header.replaceChild(chips, header.querySelector(".hmi-app-header-right"));

    const grid = el("div", { class: "perc-grid" });
    const caption = el("div", { class: "perc-caption" },
        el("span", { class: "perc-gm", text: "F" }),
        el("b", { text: "P0+M" }),
        el("span", { text: "PERCEPTION" }),
        el("b", { text: "3 VIEWS" }),
    );
    layout.append(header, grid, caption);
    host.appendChild(layout);

    const panels = [];
    let elapsed = 0;
    let recTimer = 0;

    function buildPanel(index, definition)
    {
        const panel = el("div", { class: "perc-panel" },
            el("div", { class: "perc-corner tl" }), el("div", { class: "perc-corner tr" }),
            el("div", { class: "perc-corner bl" }), el("div", { class: "perc-corner br" }),
        );
        const closeIcon = icon("fa-xmark");
        const cameraIcon = icon("fa-video");
        const icons = el("div", { class: "perc-icons" }, closeIcon, cameraIcon);
        const label = el("div", { class: "perc-label", text: definition.label });
        const footLeft = el("div", { class: "perc-foot-box" }, icon(definition.footIcon), el("span", { text: definition.foot }));
        const footRight = el("div", { class: "perc-foot-box rec" }, icon("fa-circle-dot"), el("span", { text: "REC 00:00" }));
        panel.append(icons, label, el("div", { class: "perc-foot" }, footLeft, footRight));
        grid.appendChild(panel);

        const record = { definition, panel, stage: null, viewIndex: 0, enabled: true, footLeft, footRight, label };
        const start = () =>
        {
            record.stage = createVehicleStage(panel, { mode: definition.mode, preset: "top", orthographic: true });
            record.stage.viewport?.setViewPreset("top", true);
            panels[index] = record;
        };
        start();
        panels[index] = record;

        closeIcon.addEventListener("click", () =>
        {
            record.enabled = !record.enabled;
            if (!record.enabled)
            {
                record.stage?.dispose();
                record.stage = null;
                panel.classList.add("off");
                record.label.textContent = `${definition.label} · OFF`;
            }
            else
            {
                start();
                panel.classList.remove("off");
                record.label.textContent = definition.label;
            }
        });
        cameraIcon.addEventListener("click", () =>
        {
            record.viewIndex = (record.viewIndex + 1) % ViewCycle.length;
            const preset = ViewCycle[record.viewIndex];
            record.stage?.viewport?.setViewPreset(preset);
            record.stage?.viewport?.setProjection(preset === "top");
            record.label.textContent = `${definition.label} · ${preset.toUpperCase()}`;
        });
        return record;
    }

    buildPanel(0, { label: "CAM 0 · TOP", mode: ViewMode.Shaded, footIcon: "fa-camera", foot: "RGB · 60 fps" });
    buildPanel(1, { label: "LIDAR · 64 CH", mode: ViewMode.Lidar, footIcon: "fa-wave-square", foot: "POINTS · 2 924" });
    buildPanel(2, { label: "ZONES · FRONT", mode: ViewMode.Highlight, footIcon: "fa-bullseye", foot: "TRACKER · 2 zones" });

    function applyAssistance()
    {
        const zonePanel = panels[2];
        if (zonePanel?.stage?.viewport)
        {
            zonePanel.stage.viewport.setMode(settings.assistance.collisionWarning ? ViewMode.Highlight : ViewMode.Shaded);
            zonePanel.footLeft.querySelector("span").textContent = settings.assistance.collisionWarning ? "TRACKER · 2 zones" : "TRACKER · muted";
        }
        const lidarPanel = panels[1];
        if (lidarPanel?.footLeft) lidarPanel.footLeft.querySelector("span").textContent = settings.assistance.adaptiveCruise ? "POINTS · 2 924" : "POINTS · idle";
        const camPanel = panels[0];
        if (camPanel?.footLeft) camPanel.footLeft.querySelector("span").textContent = settings.assistance.laneAssist ? "RGB · lane lines on" : "RGB · 60 fps";
    }

    const unsubscribeSettings = Hmi.on("settings", applyAssistance);
    const unsubscribeTick = telemetry.subscribe((reason) =>
    {
        if (reason !== "tick") return;
        elapsed += 0.1;
        for (const record of panels)
        {
            if (!record || !record.enabled) continue;
            const m = Math.floor(elapsed / 60), s = Math.floor(elapsed % 60);
            record.footRight.querySelector("span").textContent = `REC ${String(m).padStart(2, "0")}:${String(s).padStart(2, "0")}`;
        }
        recTimer += 1; void recTimer;
    });

    applyAssistance();

    return {
        unmount()
        {
            unsubscribeSettings();
            unsubscribeTick();
            for (const record of panels) record?.stage?.dispose();
            layout.remove();
            void formatZar;
        },
    };
}

Hmi.registerApp({
    id: "perception",
    name: "Perception",
    icon: "fa-satellite-dish",
    tint: "linear-gradient(145deg, #2f9bff, #0b3d91)",
    summary: "Camera · LiDAR · highlight zones",
    keywords: "lidar camera sensors adas zones radar perception",
    mount,
});
