/*============================================================================================================================================
                                                 CONFIGURATORAPP.JS
============================================================================================================================================*/
// 🧩 In-app car configurator: live repaint of the shared 3D ControlVehicle (paint, wheel finish, trim, centre-lock
//    colour, glass tint), view + render-mode chips, ZAR price summary, save / reset / share / quote request.

import { Hmi, telemetry, PaintOption, WheelStyle, TrimOption, HubOption, BasePriceZar, DefaultConfiguration } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";
import { createVehicleStage } from "../HmiVehicleStage.js";
import { ViewMode } from "../HmiVehicleViewport.js";

function zar(amount)
{
    return `R ${amount.toLocaleString("en-ZA")}`;
}

function optionRow(option, currentId, onPick)
{
    const row = el("div", { class: `cfg-option-row${option.id === currentId ? " on" : ""}` },
        el("span", { class: "veh-paint-dot", style: { background: option.hex ?? option.rim, width: "22px", height: "22px" } }),
        el("div", { style: { flex: "1" } }, el("div", { class: "cfg-option-label", text: option.label }), el("div", { class: "cfg-option-sub", text: option.sub ?? "" })),
        el("span", { class: "cfg-option-price", text: option.price ? `+ ${zar(option.price)}` : "Included" }),
    );
    row.addEventListener("click", () => onPick(option));
    return row;
}

function mount(host)
{
    const layout = el("div", { class: "cfg-layout" });
    const stageHost = el("div", { class: "cfg-stage" });
    const viewChips = el("div", { class: "cfg-view-chips" });
    const modeChips = el("div", { class: "cfg-mode-chips" });
    const caption = el("div", { class: "cfg-stage-caption" }, el("div", { class: "cfg-caption-name", text: "" }), el("div", { class: "cfg-caption-sub", text: "Frontier GT Control Vehicle · 6.2 m · 20 in" }));
    const stage = createVehicleStage(stageHost, { preset: "hero", autoOrbit: true });
    stageHost.append(viewChips, modeChips, caption);

    const side = el("div", { class: "cfg-side" });
    const scroll = el("div", { class: "hmi-scroll" });

    // View + mode chips
    for (const preset of ["hero", "front", "side", "top", "rear"])
    {
        const chip = el("button", { class: `hmi-chip${preset === "hero" ? " on" : ""}`, type: "button", text: preset.toUpperCase() });
        chip.addEventListener("click", () =>
        {
            viewChips.querySelectorAll(".hmi-chip").forEach((c) => c.classList.toggle("on", c === chip));
            stage.viewport?.setViewPreset(preset);
            stage.viewport?.setProjection(preset === "top");
            stage.viewport?.setAutoOrbit(false);
        });
        viewChips.appendChild(chip);
    }
    const orbitChip = el("button", { class: "hmi-chip on", type: "button" }, icon("fa-arrows-rotate"), el("span", { text: "ORBIT" }));
    orbitChip.addEventListener("click", () =>
    {
        const on = !orbitChip.classList.contains("on");
        orbitChip.classList.toggle("on", on);
        stage.viewport?.setAutoOrbit(on);
    });
    viewChips.appendChild(orbitChip);
    for (const [mode, label] of [[ViewMode.Shaded, "PAINT"], [ViewMode.Xray, "X-RAY"], [ViewMode.Lidar, "LIDAR"]])
    {
        const chip = el("button", { class: `hmi-chip${mode === ViewMode.Shaded ? " on" : ""}`, type: "button", text: label });
        chip.addEventListener("click", () =>
        {
            modeChips.querySelectorAll(".hmi-chip").forEach((c) => c.classList.toggle("on", c === chip));
            stage.viewport?.setMode(mode);
        });
        modeChips.appendChild(chip);
    }

    // Groups
    const paintGroup = el("div", { class: "cfg-group" }, el("div", { class: "hmi-section-title", text: "Paint" }));
    const paintSwatches = el("div", { class: "cfg-swatches" });
    const paintLabel = el("div", { class: "cfg-option-sub", style: { margin: "8px 2px 0", color: "var(--text-dim)", fontSize: "12px" } });
    paintGroup.append(paintSwatches, paintLabel);
    for (const paint of PaintOption)
    {
        const swatch = el("button", { class: `cfg-swatch${paint.id === telemetry.configuration.paintId ? " on" : ""}`, type: "button", title: `${paint.label} · ${paint.price ? `+ ${zar(paint.price)}` : "included"}`, style: { background: paint.hex } });
        swatch.addEventListener("click", () =>
        {
            telemetry.setConfiguration({ paintId: paint.id });
            paintSwatches.querySelectorAll(".cfg-swatch").forEach((s) => s.classList.toggle("on", s === swatch));
            refresh();
        });
        paintSwatches.appendChild(swatch);
    }

    const wheelGroup = el("div", { class: "cfg-group" }, el("div", { class: "hmi-section-title", text: "Wheels" }));
    const wheelRows = el("div", {});
    wheelGroup.appendChild(wheelRows);
    const trimGroup = el("div", { class: "cfg-group" }, el("div", { class: "hmi-section-title", text: "Brightwork" }));
    const trimRows = el("div", {});
    trimGroup.appendChild(trimRows);
    const hubGroup = el("div", { class: "cfg-group" }, el("div", { class: "hmi-section-title", text: "Centre-lock colour" }));
    const hubSwatches = el("div", { class: "cfg-swatches" });
    hubGroup.appendChild(hubSwatches);
    for (const hub of HubOption)
    {
        const swatch = el("button", { class: `cfg-swatch${hub.id === telemetry.configuration.hubId ? " on" : ""}`, type: "button", title: hub.label, style: { background: hub.hex } });
        swatch.addEventListener("click", () =>
        {
            telemetry.setConfiguration({ hubId: hub.id });
            hubSwatches.querySelectorAll(".cfg-swatch").forEach((s) => s.classList.toggle("on", s === swatch));
        });
        hubSwatches.appendChild(swatch);
    }

    const glassGroup = el("div", { class: "cfg-group" }, el("div", { class: "hmi-section-title", text: "Glass tint" }));
    const glassRow = el("div", { class: "settings-slider-row", style: { padding: "4px 6px" } }, icon("fa-droplet"));
    const glassSlider = el("input", { class: "hmi-slider", type: "range", min: "0", max: "90", step: "5", value: String(Math.round(telemetry.configuration.glassTint01 * 100)) });
    const glassReading = el("span", { class: "settings-slider-reading", text: `${Math.round(telemetry.configuration.glassTint01 * 100)} %` });
    glassSlider.addEventListener("input", () => telemetry.setConfiguration({ glassTint01: Number(glassSlider.value) / 100 }));
    glassRow.append(glassSlider, glassReading);
    glassGroup.appendChild(glassRow);

    const summary = el("div", { class: "cfg-summary" });
    const rows = { paint: el("div", { class: "cfg-price-row" }), wheels: el("div", { class: "cfg-price-row" }), trim: el("div", { class: "cfg-price-row" }), base: el("div", { class: "cfg-price-row" }), total: el("span", { class: "cfg-price-amount" }) };
    const saveBtn = el("button", { class: "hmi-btn primary", type: "button" }, icon("fa-check"), el("span", { text: "Save" }));
    const shareBtn = el("button", { class: "hmi-btn", type: "button" }, icon("fa-share-nodes"), el("span", { text: "Share" }));
    const resetBtn = el("button", { class: "hmi-btn ghost", type: "button" }, icon("fa-rotate-right"), el("span", { text: "Reset" }));
    const quoteBtn = el("button", { class: "hmi-btn", type: "button", style: { width: "100%", marginTop: "8px" } }, icon("fa-bag-shopping"), el("span", { text: "Request a quote" }));
    summary.append(
        rows.base, rows.paint, rows.wheels, rows.trim,
        el("div", { class: "cfg-price-total" }, el("span", { text: "Total", style: { color: "var(--text-dim)", fontSize: "12.5px" } }), el("span", {}, rows.total, el("small", { text: " incl. VAT" }))),
        el("div", { class: "cfg-actions" }, resetBtn, shareBtn, saveBtn),
        quoteBtn,
    );

    scroll.append(paintGroup, wheelGroup, trimGroup, hubGroup, glassGroup);
    side.append(el("div", { class: "hmi-app-header", style: { padding: "4px 6px 6px" } }, icon("fa-swatchbook"), el("span", { class: "hmi-app-title", text: "Configurator" }), el("span", { class: "hmi-app-subtitle", text: "Changes apply live" })), scroll, summary);
    layout.append(stageHost, side);
    host.appendChild(layout);

    function refresh()
    {
        const c = telemetry.resolvedConfiguration();
        paintLabel.textContent = `${c.paint.label} · gloss ${Math.round(c.paint.gloss * 100)} %${c.paint.price ? ` · + ${zar(c.paint.price)}` : ""}`;
        paintSwatches.querySelectorAll(".cfg-swatch").forEach((s) => s.classList.toggle("on", s.title.startsWith(c.paint.label)));
        wheelRows.innerHTML = "";
        for (const wheel of WheelStyle) wheelRows.appendChild(optionRow({ ...wheel, sub: `Rim finish · gloss ${Math.round(wheel.gloss * 100)} %` }, c.wheel.id, (o) => { telemetry.setConfiguration({ wheelId: o.id }); refresh(); }));
        trimRows.innerHTML = "";
        for (const trim of TrimOption) trimRows.appendChild(optionRow({ ...trim, sub: "Window line · mirror caps · diffuser" }, c.trim.id, (o) => { telemetry.setConfiguration({ trimId: o.id }); refresh(); }));
        hubSwatches.querySelectorAll(".cfg-swatch").forEach((s) => s.classList.toggle("on", s.title === c.hub.label));
        rows.base.innerHTML = `<span>GT Control Vehicle</span><span>${zar(BasePriceZar)}</span>`;
        rows.paint.innerHTML = `<span>Paint · ${c.paint.label}</span><span>${c.paint.price ? `+ ${zar(c.paint.price)}` : "Included"}</span>`;
        rows.wheels.innerHTML = `<span>Wheels · ${c.wheel.label}</span><span>${c.wheel.price ? `+ ${zar(c.wheel.price)}` : "Included"}</span>`;
        rows.trim.innerHTML = `<span>Brightwork · ${c.trim.label}</span><span>${c.trim.price ? `+ ${zar(c.trim.price)}` : "Included"}</span>`;
        rows.total.textContent = zar(BasePriceZar + c.optionsTotal);
        caption.querySelector(".cfg-caption-name").textContent = c.paint.label;
        glassReading.textContent = `${Math.round(telemetry.configuration.glassTint01 * 100)} %`;
        glassSlider.value = String(Math.round(telemetry.configuration.glassTint01 * 100));
    }

    saveBtn.addEventListener("click", () => Hmi.toast(`Configuration saved · ${telemetry.resolvedConfiguration().paint.label}`, "fa-check", "good"));
    resetBtn.addEventListener("click", async () =>
    {
        if (!(await Hmi.confirm({ title: "Reset configurator", body: "Return paint, wheels, brightwork and glass tint to the factory specification?", confirmLabel: "Reset" }))) return;
        telemetry.setConfiguration({ ...DefaultConfiguration });
        refresh();
        Hmi.toast("Factory configuration restored", "fa-rotate-right");
    });
    shareBtn.addEventListener("click", async () =>
    {
        const c = telemetry.resolvedConfiguration();
        const text = `Frontier GT · ${c.paint.label} · ${c.wheel.label} · ${c.trim.label} · ${zar(BasePriceZar + c.optionsTotal)}`;
        try
        {
            await navigator.clipboard.writeText(text);
            Hmi.toast("Build sheet copied to clipboard", "fa-share-nodes", "good");
        }
        catch
        {
            Hmi.toast(text, "fa-share-nodes");
        }
    });
    quoteBtn.addEventListener("click", async () =>
    {
        const c = telemetry.resolvedConfiguration();
        const ok = await Hmi.confirm({ title: "Request a quote", body: `Send this build (${c.paint.label}, ${c.wheel.label}) to your Frontier dealer in Benoni?`, confirmLabel: "Send" });
        if (ok) Hmi.toast("Quote request sent · dealer reply within 1 business day", "fa-envelope", "good");
    });

    const unsubscribe = telemetry.subscribe((reason) => { if (reason === "configuration") refresh(); });
    refresh();

    return {
        unmount()
        {
            unsubscribe();
            stage.dispose();
            layout.remove();
        },
    };
}

Hmi.registerApp({
    id: "configurator",
    name: "Configurator",
    icon: "fa-swatchbook",
    tint: "linear-gradient(145deg, #f5b942, #b45309)",
    summary: "Repaint the 3D vehicle · wheels · trim",
    keywords: "configurator paint colour wheels rims trim glass build price",
    mount,
});
