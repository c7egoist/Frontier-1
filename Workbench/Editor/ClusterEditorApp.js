/*============================================================================================================================================
                                                CLUSTEREDITORAPP.JS
============================================================================================================================================*/
// 🧩 Project-Zero Editor UI Controller for Separate Flat/3D RPM Instrument Cluster Analysis & Fixing

import {
    ClusterPageCatalogue,
    ClusterLayerDefinitions,
    createDefaultLayerOverride,
} from "./ClusterLayerAnalyzer.js";
import { CockpitFontPresets } from "../Runtime/ProceduralTypefaceBuilder.js";
import { ClusterGpuRenderer } from "./ClusterGpuRenderer.js";

const STORAGE_KEY_NOTES     = "pz_cluster_editor_notes_v1";
const STORAGE_KEY_OVERRIDES = "pz_cluster_editor_overrides_v1";

function clamp(v, lo, hi)
{
    return Math.max(lo, Math.min(hi, v));
}

function escapeHtml(str)
{
    return String(str ?? "")
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/"/g, "&quot;");
}

function rgbaToHex(rgba)
{
    const to2 = (c) => Math.round(clamp(c, 0, 1) * 255).toString(16).padStart(2, "0");
    return `#${to2(rgba[0])}${to2(rgba[1])}${to2(rgba[2])}`;
}

function renderRowIconSvg(kind)
{
    switch (kind)
    {
        case "folder":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M3 7.5A2.5 2.5 0 0 1 5.5 5H10l2 2.2h6.5A2.5 2.5 0 0 1 21 9.7v7.8a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 17.5Z"/></svg>`;
        case "page":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="3.5" y="5" width="17" height="14" rx="2.5"/><path d="M8 15a4 4 0 0 1 8 0"/><path d="m12 13 2.5-2.5"/></svg>`;
        case "surface":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="2.5" y="6" width="19" height="12" rx="2.5"/><path d="M7 10h2M7 14h4"/></svg>`;
        case "needle":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M4.8 18a9 9 0 1 1 14.4 0"/><path d="m12 13 5-5"/><circle cx="12" cy="13" r="1.6"/></svg>`;
        case "ticks":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><circle cx="12" cy="12" r="8.5" stroke-dasharray="2.5 3.2"/><circle cx="12" cy="12" r="4"/></svg>`;
        case "speed":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M5 8h6v8H5zM14 8h5M14 12h4M14 16h5"/></svg>`;
        case "telltale":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m12 4 8.5 15h-17Z"/><path d="M12 10v4M12 16.8h.01"/></svg>`;
        case "telemetry":
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M4 18V10M9 18V6M14 18v-5M19 18V8"/></svg>`;
        default:
            return `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="m12 3 9 4.5-9 4.5-9-4.5Z"/><path d="m3 12 9 4.5 9-4.5M3 16.5 12 21l9-4.5"/></svg>`;
    }
}

function parseInitialUrlParams()
{
    const params = new URLSearchParams(window.location.search);
    const rawPage = (params.get("page") || params.get("cluster") || "").trim().toLowerCase();
    let pageMeta = ClusterPageCatalogue[0];

    if (rawPage)
    {
        const bySlug = ClusterPageCatalogue.find(p => p.slug === rawPage || p.code === rawPage);
        if (bySlug) pageMeta = bySlug;
        else
        {
            const idx = Number.parseInt(rawPage, 10);
            if (Number.isFinite(idx) && idx >= 0 && idx < ClusterPageCatalogue.length)
                pageMeta = ClusterPageCatalogue[idx];
        }
    }

    const rawView = (params.get("view") || params.get("dim") || "2d").trim().toUpperCase();
    const dimension = rawView === "3D" ? "3D" : "2D";
    const skipInitialBoot = params.get("noboot") === "1";

    return { pageMeta, dimension, skipInitialBoot };
}

function loadJsonStorage(key, fallback)
{
    try
    {
        const raw = window.localStorage.getItem(key);
        return raw ? JSON.parse(raw) : fallback;
    }
    catch
    {
        return fallback;
    }
}

function saveJsonStorage(key, value)
{
    try
    {
        window.localStorage.setItem(key, JSON.stringify(value));
    }
    catch
    {
        // Ignore storage quota warnings in private sandboxes
    }
}

async function bootClusterEditor()
{
    const { pageMeta: initialPage, dimension: initialDim, skipInitialBoot } = parseInitialUrlParams();

    const canvas = document.getElementById("ClusterViewportCanvas");
    const renderer = new ClusterGpuRenderer(canvas);
    await renderer.initialize();

    const savedNotes = loadJsonStorage(STORAGE_KEY_NOTES, {});
    const savedOverridesByTheme = loadJsonStorage(STORAGE_KEY_OVERRIDES, {});

    function ensureThemeOverrides(themeId)
    {
        if (!savedOverridesByTheme[themeId])
            savedOverridesByTheme[themeId] = {};
        for (const def of ClusterLayerDefinitions)
        {
            if (!savedOverridesByTheme[themeId][def.id])
                savedOverridesByTheme[themeId][def.id] = createDefaultLayerOverride();
        }
        return savedOverridesByTheme[themeId];
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                              EDITOR STATE
    //--------------------------------------------------------------------------------------------------------------------

    const editorState = {
        mode: "EDIT",               // "EDIT" | "SIM" | "PLAY"
        dimension: initialDim,      // "2D" | "3D"
        selectedNodeId: "cluster-root",
        pickedPrimitive: null,

        showSafeGuides: false,
        showLayerBounds: true,
        showCheckerboard: true,
        autoBootOnSwitch: true,

        outlinerSearch: "",
        outlinerFilter: "All",      // "All" | "Pages" | "Scales" | "Readouts" | "Telemetry" | "Backdrop"
        collapsedGroups: {
            "group-pages": false,
            "group-layers": false,
        },

        hiddenLayers: {},
        soloLayerId: null,
        layerOverrides: ensureThemeOverrides(initialPage.themeId),
        notesOpenForKey: null,

        authored: {
            engineRpm: initialPage.defaultRpm,
            redlineRpm: 7250,
            maximumRpm: 8500,
            speedKph: initialPage.defaultSpeedKph,
            activeGear: initialPage.defaultGear,
            turboBoostBar: 0.0,
            fuelLevel01: 0.74,
            coolantCelsius: 90,
            oilCelsius: 94,
            throttle01: 0.0,
            brake01: 0.0,
            lateralG: 0.0,
            longitudinalG: 0.0,
            leftSignalActive: false,
            rightSignalActive: false,
            absIntervening: false,
            config: {
                clusterTheme: initialPage.themeId,
                driveProfile: initialPage.defaultProfile,
                stabilityControlEnabled: true,
                hudPitchOffsetDeg: 0.0,
                hudBrightness: 1.0,
                activeHmiPage: 0,
            },
        },
    };

    renderer.snapEncoderSprings( renderer.composeManualReading(1 / 60, editorState.authored) );

    //--------------------------------------------------------------------------------------------------------------------
    //                                          DOM ELEMENT REFERENCES
    //--------------------------------------------------------------------------------------------------------------------

    const workspaceEl          = document.getElementById("EditorWorkspace");
    const sceneStageEl         = document.getElementById("SceneStage");
    const overlaySvgEl         = document.getElementById("ViewportOverlaySvg");
    const outlinerTreeEl       = document.getElementById("OutlinerTreeContainer");
    const outlinerSummaryEl    = document.getElementById("OutlinerSummaryLabel");
    const statVisibleEl        = document.getElementById("StatVisibleCount");
    const statHiddenLabelEl    = document.getElementById("StatHiddenLabel");
    const statHiddenCountEl    = document.getElementById("StatHiddenCount");
    const searchInputEl        = document.getElementById("OutlinerSearchInput");
    const filterBtnEl          = document.getElementById("OutlinerFilterBtn");
    const filterLabelEl        = document.getElementById("OutlinerFilterLabel");
    const filterChipsEl        = document.getElementById("ActiveFilterChips");

    const viewportTitleEl      = document.getElementById("ViewportClusterTitle");
    const viewportSubtitleEl   = document.getElementById("ViewportClusterSubtitle");
    const pageSelectEl         = document.getElementById("ViewportPageSelect");
    const openSeparateLinkEl   = document.getElementById("OpenSeparatePageLink");
    const mode2DBtn            = document.getElementById("Mode2DBtn");
    const mode3DBtn            = document.getElementById("Mode3DBtn");
    const controls2DEl         = document.getElementById("Controls2DGroup");
    const controls3DEl         = document.getElementById("Controls3DGroup");
    const zoomReadoutBtn       = document.getElementById("ZoomReadoutBtn");
    const zoom1to1Btn          = document.getElementById("Zoom1to1Btn");
    const camera3DSelectEl     = document.getElementById("Camera3DSelect");
    const toggleWheel3DBtn     = document.getElementById("ToggleWheel3DBtn");
    const toggleGuidesBtn      = document.getElementById("ToggleGuidesBtn");
    const toggleBoundsBtn      = document.getElementById("ToggleBoundsBtn");
    const resetViewBtn         = document.getElementById("ResetViewBtn");

    const viewportStatusModeEl = document.getElementById("ViewportStatusMode");
    const viewportStatusPageEl = document.getElementById("ViewportStatusPage");
    const viewportStatusPrimsEl= document.getElementById("ViewportStatusPrims");
    const viewportCursorEl     = document.getElementById("ViewportCursorReadout");

    const footerFpsEl          = document.getElementById("FooterFpsText");
    const footerEncodeEl       = document.getElementById("FooterEncodeUsText");
    const footerDrawCountEl    = document.getElementById("FooterDrawCountText");

    const inspectorContainerEl = document.getElementById("InspectorContainer");
    const inspectorFootLeftEl  = document.getElementById("InspectorFooterLeft");
    const inspectorFootRightEl = document.getElementById("InspectorFooterRight");
    const bottomNotchLabelEl   = document.getElementById("BottomNotchLabel");
    const pagesGridEl          = document.getElementById("ClusterPagesGrid");
    const popupRootEl          = document.getElementById("PopupRoot");
    const viewportFontSelectEl = document.getElementById("ViewportFontSelect");
    const loadCustomFontBtn    = document.getElementById("LoadCustomFontBtn");
    const customFontInputEl    = document.getElementById("CustomFontFileInput");
    const triggerBootBtn       = document.getElementById("TriggerBootBtn");
    const triggerBootLabelEl   = document.getElementById("TriggerBootLabel");

    const customFontRegistry   = [];
    let applyFontToEditorShell = false;

    // Populate Page Select Dropdown
    pageSelectEl.innerHTML = ClusterPageCatalogue
        .map(p => `<option value="${p.themeId}">${p.code} · ${escapeHtml(p.shortName)}</option>`)
        .join("");

    function renderFontOptionsHtml()
    {
        const activeId = renderer.typeface.activeFontId;
        const presetOpts = CockpitFontPresets.map(f =>
            `<option value="${escapeHtml(f.id)}" ${f.id === activeId ? "selected" : ""}>${escapeHtml(f.label)}</option>`
        ).join("");
        const customOpts = customFontRegistry.map(f =>
            `<option value="${escapeHtml(f.id)}" ${f.id === activeId ? "selected" : ""}>File · ${escapeHtml(f.label)}</option>`
        ).join("");
        return customOpts ? `${presetOpts}<optgroup label="Loaded Font Files">${customOpts}</optgroup>` : presetOpts;
    }

    function syncEditorShellFont()
    {
        if (!applyFontToEditorShell || !renderer.typeface.customActive)
        {
            document.body.style.fontFamily = "";
            return;
        }
        const preset = CockpitFontPresets.find(p => p.id === renderer.typeface.activeFontId);
        const custom = customFontRegistry.find(c => c.id === renderer.typeface.activeFontId);
        const family = custom ? `"${custom.family}"` : (preset ? preset.cssFamily : "");
        document.body.style.fontFamily = family ? `${family}, "DM Sans", sans-serif` : "";
    }

    function syncFontDropdowns()
    {
        if (viewportFontSelectEl)
            viewportFontSelectEl.innerHTML = renderFontOptionsHtml();
        const inspSel = document.getElementById("InspFontPresetSelect");
        if (inspSel)
            inspSel.innerHTML = renderFontOptionsHtml();
        syncEditorShellFont();
        inspectorFootRightEl.textContent = `Slang WebGL2 · ${renderer.hiDpiScale}× HiDPI · ${renderer.typeface.activeFontLabel}`;
    }

    async function activateFontById(fontId)
    {
        const customEntry = customFontRegistry.find(c => c.id === fontId);
        if (customEntry)
        {
            renderer.typeface.bakeFromCanvasFont(`"${customEntry.family}"`, "400", customEntry.label, customEntry.id);
        }
        else
        {
            await renderer.typeface.activatePreset(fontId);
        }
        renderer.syncTypefaceTexture();
        renderer.cluEncoder.encodeSurface(
            renderer.cluBuffer,
            renderer.typeface,
            renderer.composeManualReading(1 / 60, editorState.authored),
            editorState.authored.config
        );
        renderer.cluBuffer.analyzeAndFilter(
            editorState.authored.config.clusterTheme,
            editorState.hiddenLayers,
            editorState.soloLayerId,
            editorState.layerOverrides
        );
        syncFontDropdowns();
        renderInspector();
        showToast(`Active GPU Typeface: ${renderer.typeface.activeFontLabel}`);
    }

    async function handleFontFileSelected(file)
    {
        if (!file) return;
        try
        {
            const loaded = await renderer.typeface.loadCustomFontFile(file);
            customFontRegistry.push({
                id: renderer.typeface.activeFontId,
                family: loaded.familyName,
                label: loaded.displayLabel,
            });
            renderer.syncTypefaceTexture();
            renderer.cluEncoder.encodeSurface(
                renderer.cluBuffer,
                renderer.typeface,
                renderer.composeManualReading(1 / 60, editorState.authored),
                editorState.authored.config
            );
            renderer.cluBuffer.analyzeAndFilter(
                editorState.authored.config.clusterTheme,
                editorState.hiddenLayers,
                editorState.soloLayerId,
                editorState.layerOverrides
            );
            syncFontDropdowns();
            renderInspector();
            showToast(`Loaded font file: ${loaded.displayLabel}`);
        }
        catch (err)
        {
            console.error("[ClusterEditor] Custom font load error:", err);
            showToast("Unable to parse font file — use .ttf, .otf, .woff, or .woff2");
        }
    }

    syncFontDropdowns();
    viewportFontSelectEl?.addEventListener("change", e => activateFontById(e.target.value));
    loadCustomFontBtn?.addEventListener("click", () => customFontInputEl?.click());
    customFontInputEl?.addEventListener("change", e => {
        const f = e.target.files && e.target.files[0];
        if (f) handleFontFileSelected(f);
        e.target.value = "";
    });

    //--------------------------------------------------------------------------------------------------------------------
    //                                          TOAST & POPUP HELPERS
    //--------------------------------------------------------------------------------------------------------------------

    let toastTimer = null;
    function showToast(msg)
    {
        let t = document.querySelector(".toast");
        if (!t)
        {
            t = document.createElement("div");
            t.className = "toast";
            document.body.appendChild(t);
        }
        t.textContent = msg;
        clearTimeout(toastTimer);
        toastTimer = setTimeout(() => t.remove(), 2200);
    }

    function closePopupMenu()
    {
        popupRootEl.hidden = true;
        popupRootEl.innerHTML = "";
    }

    function openPopupMenu(anchorEl, htmlContent, bindHandlers)
    {
        const rect = anchorEl.getBoundingClientRect();
        const left = clamp(rect.left, 10, window.innerWidth - 235);
        const top  = clamp(rect.bottom + 6, 36, window.innerHeight - 260);
        popupRootEl.innerHTML = `
            <div class="popup-scrim" id="PopupScrim"></div>
            <div class="popup-menu" style="left:${left}px;top:${top}px">${htmlContent}</div>
        `;
        popupRootEl.hidden = false;
        document.getElementById("PopupScrim").addEventListener("click", closePopupMenu);
        bindHandlers(popupRootEl.querySelector(".popup-menu"));
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                     SEPARATE PAGE NAVIGATION & URL SYNC
    //--------------------------------------------------------------------------------------------------------------------

    function getActivePageMeta()
    {
        return ClusterPageCatalogue[editorState.authored.config.clusterTheme] || ClusterPageCatalogue[0];
    }

    function syncUrlAndHeader()
    {
        const page = getActivePageMeta();
        const url = new URL(window.location.href);
        url.searchParams.set("page", page.slug);
        if (editorState.dimension === "3D")
            url.searchParams.set("view", "3d");
        else
            url.searchParams.delete("view");
        window.history.replaceState({ themeId: page.themeId }, "", url);

        const totalStr = String(ClusterPageCatalogue.length).padStart(2, "0");
        document.title = `${page.code} ${page.title} — Project-Zero Cluster Editor`;
        viewportTitleEl.textContent = page.title;
        viewportSubtitleEl.textContent = `RPM Cluster · Page ${page.code} of ${totalStr} · 1280 × 480 px`;
        pageSelectEl.value = String(page.themeId);
        openSeparateLinkEl.href = `?page=${encodeURIComponent(page.slug)}`;
        bottomNotchLabelEl.textContent = `Cluster Pages · ${page.code} / ${totalStr}`;
        viewportStatusPageEl.textContent = `PAGE ${page.code} / ${page.shortName.toUpperCase()}`;
    }

    function syncBootToolbarButton()
    {
        if (!triggerBootBtn || !triggerBootLabelEl) return;
        const booting = renderer.cluEncoder.isBootActive();
        triggerBootBtn.classList.toggle("booting", booting);
        if (booting)
        {
            const pct   = Math.round(renderer.cluEncoder.getBootProgress01() * 100);
            const phase = renderer.cluEncoder.getActiveBootPhase();
            triggerBootLabelEl.textContent = (phase === 1) ? `OS Boot ${pct}%` : `Cluster ${pct}%`;
        }
        else
        {
            triggerBootLabelEl.textContent = "OS Startup";
        }
    }

    function triggerClusterBoot(announceToast = false)
    {
        renderer.cluEncoder.beginBootSequence();
        syncBootToolbarButton();
        if (announceToast)
        {
            const page = getActivePageMeta();
            showToast(`Running OS Init & ECU Diagnostics · ${page.shortName}`);
        }
    }

    triggerBootBtn?.addEventListener("click", () => triggerClusterBoot(true));

    function selectClusterPage(themeId, applyPageDefaults = true, playBoot = editorState.autoBootOnSwitch)
    {
        const page = ClusterPageCatalogue[clamp(themeId, 0, ClusterPageCatalogue.length - 1)];
        editorState.authored.config.clusterTheme = page.themeId;
        editorState.layerOverrides = ensureThemeOverrides(page.themeId);
        editorState.pickedPrimitive = null;

        if (applyPageDefaults && editorState.mode === "EDIT")
        {
            editorState.authored.engineRpm = page.defaultRpm;
            editorState.authored.speedKph = page.defaultSpeedKph;
            editorState.authored.activeGear = page.defaultGear;
            editorState.authored.config.driveProfile = page.defaultProfile;
        }

        renderer.cluEncoder.skipBootSequence();
        renderer.snapEncoderSprings(renderer.composeManualReading(1 / 60, editorState.authored));
        // Perform immediate synchronous analysis pass so Outliner & Inspector show fresh steady-state layer counts immediately
        renderer.cluEncoder.encodeSurface(
            renderer.cluBuffer,
            renderer.typeface,
            renderer.composeManualReading(1 / 60, editorState.authored),
            editorState.authored.config
        );
        renderer.cluBuffer.analyzeAndFilter(
            page.themeId,
            editorState.hiddenLayers,
            editorState.soloLayerId,
            editorState.layerOverrides
        );

        syncUrlAndHeader();
        renderOutliner();
        renderInspector();
        renderPagesDrawerCards();

        if (playBoot)
            triggerClusterBoot(false);
    }

    function setViewportDimension(dim)
    {
        editorState.dimension = dim === "3D" ? "3D" : "2D";
        mode2DBtn.classList.toggle("active", editorState.dimension === "2D");
        mode3DBtn.classList.toggle("active", editorState.dimension === "3D");
        controls2DEl.style.display = editorState.dimension === "2D" ? "flex" : "none";
        controls3DEl.style.display = editorState.dimension === "3D" ? "flex" : "none";
        sceneStageEl.classList.toggle("mode-3d", editorState.dimension === "3D");
        sceneStageEl.classList.toggle("checker-bg", editorState.dimension === "2D" && editorState.showCheckerboard);
        overlaySvgEl.style.display = editorState.dimension === "2D" ? "block" : "none";
        viewportStatusModeEl.textContent = editorState.dimension === "3D" ? "3D COCKPIT" : "2D FLAT";
        if (editorState.dimension === "3D")
            viewportCursorEl.textContent = `DRAG TO ORBIT · WHEEL ZOOM`;
        syncUrlAndHeader();
    }

    function setTelemetryMode(mode)
    {
        editorState.mode = mode;
        document.querySelectorAll(".viewport-modes button").forEach(btn => {
            btn.classList.toggle("active", btn.dataset.mode === mode);
        });
        if (mode === "EDIT")
            renderer.snapEncoderSprings(renderer.composeManualReading(1 / 60, editorState.authored));
        renderInspector();
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                              OUTLINER RENDERING
    //--------------------------------------------------------------------------------------------------------------------

    function isLayerEffectivelyVisible(layerId)
    {
        if (editorState.soloLayerId)
            return editorState.soloLayerId === layerId;
        return !editorState.hiddenLayers[layerId];
    }

    function renderOutliner()
    {
        const activePage = getActivePageMeta();
        const search = editorState.outlinerSearch.trim().toLowerCase();
        const filter = editorState.outlinerFilter;

        let visibleLayerCount = 0;
        let hiddenLayerCount  = 0;
        for (const def of ClusterLayerDefinitions)
        {
            if (isLayerEffectivelyVisible(def.id)) visibleLayerCount++;
            else hiddenLayerCount++;
        }

        outlinerSummaryEl.textContent = `${activePage.shortName} · ${ClusterLayerDefinitions.length} layers`;
        statVisibleEl.textContent = String(visibleLayerCount);
        statHiddenLabelEl.textContent = editorState.soloLayerId ? "Soloed" : "Hidden";
        statHiddenCountEl.textContent = String(hiddenLayerCount);

        filterLabelEl.textContent = filter === "All" ? "Filter" : filter;
        const chips = [];
        if (filter !== "All")
            chips.push(`<button type="button" data-clear-filter="1">${escapeHtml(filter)} ✕</button>`);
        if (editorState.soloLayerId)
        {
            const soloDef = ClusterLayerDefinitions.find(d => d.id === editorState.soloLayerId);
            chips.push(`<button type="button" data-clear-solo="1">Solo: ${escapeHtml(soloDef ? soloDef.shortLabel : "")} ✕</button>`);
        }
        filterChipsEl.hidden = chips.length === 0;
        filterChipsEl.innerHTML = chips.join("");
        filterChipsEl.querySelector("[data-clear-filter]")?.addEventListener("click", () => {
            editorState.outlinerFilter = "All";
            renderOutliner();
        });
        filterChipsEl.querySelector("[data-clear-solo]")?.addEventListener("click", () => {
            editorState.soloLayerId = null;
            renderOutliner();
            renderInspector();
        });

        const rowsHtml = [];

        // Group 1: Active RPM Cluster Surface & Semantic Sub-Layers
        if (filter !== "Pages")
        {
            const layersCollapsed = !!editorState.collapsedGroups["group-layers"] && !search;
            rowsHtml.push(`
                <div class="outliner-row group-row ${editorState.selectedNodeId === "cluster-root" ? "selected" : ""}" style="--depth:0" data-select-node="cluster-root">
                    <button type="button" class="row-disclosure" data-toggle-group="group-layers" style="transform:rotate(${layersCollapsed ? 0 : 90}deg)">›</button>
                    <span class="row-icon">${renderRowIconSvg("surface")}</span>
                    <div class="row-identity">
                        <span class="row-name">${escapeHtml(activePage.title)}</span>
                        <small id="OutlinerRootMeta">1280 × 480 px · ${renderer.cluBuffer.count} GPU primitives</small>
                    </div>
                    <span class="row-status" title="Active cluster surface">✓</span>
                </div>
            `);

            if (!layersCollapsed)
            {
                for (const def of ClusterLayerDefinitions)
                {
                    if (filter !== "All" && def.filterGroup !== filter)
                        continue;
                    if (search && !def.name.toLowerCase().includes(search) && !def.shortLabel.toLowerCase().includes(search))
                        continue;

                    const summary  = renderer.cluBuffer.layerSummaries.get(def.id);
                    const count    = summary ? summary.count : 0;
                    const spanStr  = summary && count > 0 ? `${Math.round(summary.width)}×${Math.round(summary.height)} px` : "empty";
                    const vis      = isLayerEffectivelyVisible(def.id);
                    const ov       = editorState.layerOverrides[def.id];
                    const hasPatch = ov && (ov.offsetX !== 0 || ov.offsetY !== 0 || ov.scalePct !== 100 || ov.opacityPct !== 100 || ov.haloDeltaPx !== 0 || ov.tintEnabled);

                    rowsHtml.push(`
                        <div class="outliner-row ${editorState.selectedNodeId === def.id ? "selected" : ""} ${vis ? "" : "hidden-row"}"
                             style="--depth:1"
                             data-select-node="${def.id}"
                             title="Click to inspect · Double-click to Solo">
                            <span class="row-disclosure empty">›</span>
                            <span class="row-icon">${renderRowIconSvg(def.icon)}</span>
                            <div class="row-identity">
                                <span class="row-name">${escapeHtml(def.name)}${hasPatch ? " *" : ""}</span>
                                <small data-layer-meta="${def.id}">${count} prims · ${spanStr}</small>
                            </div>
                            <span class="row-status">${vis ? "✓" : "–"}</span>
                            <button type="button" class="row-action-btn" data-toggle-layer="${def.id}" title="${vis ? "Hide layer" : "Show layer"}">
                                ${vis
                                    ? `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M2.5 12S6 5.5 12 5.5 21.5 12 21.5 12 18 18.5 12 18.5 2.5 12 2.5 12Z"/><circle cx="12" cy="12" r="3"/></svg>`
                                    : `<svg width="13" height="13" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M3 3l18 18M10.6 10.6a2 2 0 0 0 2.8 2.8"/><path d="M9.9 5.1A9.8 9.8 0 0 1 12 4.9c6 0 9.5 7.1 9.5 7.1a16.8 16.8 0 0 1-3.3 4.4M6.2 6.2C3.9 8 2.5 12 2.5 12s3.5 6.5 9.5 6.5a9.7 9.7 0 0 0 4.3-1"/></svg>`}
                            </button>
                        </div>
                    `);
                }
            }
        }

        // Group 2: Separate RPM Cluster Pages (01 .. 04)
        if (filter === "All" || filter === "Pages")
        {
            const pagesCollapsed = !!editorState.collapsedGroups["group-pages"] && !search && filter !== "Pages";
            rowsHtml.push(`
                <div class="outliner-row group-row" style="--depth:0" data-toggle-group-row="group-pages">
                    <button type="button" class="row-disclosure" data-toggle-group="group-pages" style="transform:rotate(${pagesCollapsed ? 0 : 90}deg)">›</button>
                    <span class="row-icon">${renderRowIconSvg("folder")}</span>
                    <div class="row-identity">
                        <span class="row-name">RPM Cluster Pages</span>
                        <small>${ClusterPageCatalogue.length} separate flat display pages</small>
                    </div>
                </div>
            `);

            if (!pagesCollapsed)
            {
                for (const p of ClusterPageCatalogue)
                {
                    if (search && !p.title.toLowerCase().includes(search) && !p.slug.includes(search) && !p.code.includes(search))
                        continue;
                    const isCurrent = p.themeId === activePage.themeId;
                    rowsHtml.push(`
                        <div class="outliner-row page-row ${isCurrent ? "active-page-row" : ""}" style="--depth:1" data-switch-page="${p.themeId}">
                            <span class="row-disclosure empty">›</span>
                            <span class="row-icon">${renderRowIconSvg("page")}</span>
                            <div class="row-identity">
                                <span class="row-name">${p.code} · ${escapeHtml(p.shortName)}</span>
                                <small>?page=${escapeHtml(p.slug)}</small>
                            </div>
                            ${isCurrent ? `<span class="row-status" title="Loaded page">✓</span>` : ""}
                            <a class="row-action-btn" href="?page=${encodeURIComponent(p.slug)}" target="_blank" rel="noopener" title="Open ${escapeHtml(p.title)} in a separate tab" data-stop-click="1">↗</a>
                        </div>
                    `);
                }
            }
        }

        outlinerTreeEl.innerHTML = rowsHtml.join("");

        // Bind Outliner events cleanly
        outlinerTreeEl.querySelectorAll("[data-stop-click]").forEach(el => {
            el.addEventListener("click", e => e.stopPropagation());
        });

        outlinerTreeEl.querySelectorAll("[data-toggle-group]").forEach(btn => {
            btn.addEventListener("click", e => {
                e.stopPropagation();
                const g = btn.dataset.toggleGroup;
                editorState.collapsedGroups[g] = !editorState.collapsedGroups[g];
                renderOutliner();
            });
        });

        outlinerTreeEl.querySelectorAll("[data-toggle-group-row]").forEach(row => {
            row.addEventListener("click", () => {
                const g = row.dataset.toggleGroupRow;
                editorState.collapsedGroups[g] = !editorState.collapsedGroups[g];
                renderOutliner();
            });
        });

        outlinerTreeEl.querySelectorAll("[data-select-node]").forEach(row => {
            row.addEventListener("click", () => {
                const nodeId = row.dataset.selectNode;
                editorState.selectedNodeId = nodeId;
                if (nodeId === "cluster-root") editorState.pickedPrimitive = null;
                else if (editorState.pickedPrimitive && editorState.pickedPrimitive.layerId !== nodeId)
                    editorState.pickedPrimitive = null;
                renderOutliner();
                renderInspector();
            });
            row.addEventListener("dblclick", () => {
                const nodeId = row.dataset.selectNode;
                if (nodeId && nodeId.startsWith("layer-"))
                {
                    editorState.soloLayerId = editorState.soloLayerId === nodeId ? null : nodeId;
                    renderOutliner();
                    renderInspector();
                }
            });
        });

        outlinerTreeEl.querySelectorAll("[data-toggle-layer]").forEach(btn => {
            btn.addEventListener("click", e => {
                e.stopPropagation();
                const id = btn.dataset.toggleLayer;
                if (editorState.soloLayerId)
                    editorState.soloLayerId = null;
                editorState.hiddenLayers[id] = !editorState.hiddenLayers[id];
                renderOutliner();
                renderInspector();
            });
        });

        outlinerTreeEl.querySelectorAll("[data-switch-page]").forEach(row => {
            row.addEventListener("click", () => {
                const themeId = Number.parseInt(row.dataset.switchPage, 10);
                editorState.selectedNodeId = "cluster-root";
                selectClusterPage(themeId, true);
            });
        });
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                              INSPECTOR RENDERING
    //--------------------------------------------------------------------------------------------------------------------

    function sliderRowHtml(id, label, value, min, max, step, unit, decimals = 0)
    {
        const pct = clamp(((value - min) / Math.max(1e-6, max - min)) * 100.0, 0.0, 100.0);
        const formatted = Number(value).toFixed(decimals);
        return `
            <label class="field">
                <span><span>${escapeHtml(label)}</span></span>
                <div class="slider-pill">
                    <input type="range" data-slider-id="${id}" min="${min}" max="${max}" step="${step}" value="${value}" style="--fill:${pct.toFixed(1)}%" />
                    <span class="split-value">
                        <input type="number" data-number-id="${id}" min="${min}" max="${max}" step="${step}" value="${formatted}" />
                        <small>${escapeHtml(unit)}</small>
                    </span>
                </div>
            </label>
        `;
    }

    function bindPairedSliders(container, handlers)
    {
        container.querySelectorAll("[data-slider-id]").forEach(rangeEl => {
            const id = rangeEl.dataset.sliderId;
            const numEl = container.querySelector(`[data-number-id="${id}"]`);
            const handler = handlers[id];
            if (!handler) return;

            const min = Number(rangeEl.min);
            const max = Number(rangeEl.max);
            const stepStr = rangeEl.step || "1";
            const decimals = stepStr.includes(".") ? stepStr.split(".")[1].length : 0;

            const applyVal = (rawVal) => {
                const v = clamp(Number(rawVal) || 0, min, max);
                const pct = clamp(((v - min) / Math.max(1e-6, max - min)) * 100.0, 0.0, 100.0);
                rangeEl.value = String(v);
                rangeEl.style.setProperty("--fill", `${pct.toFixed(1)}%`);
                if (numEl && document.activeElement !== numEl)
                    numEl.value = v.toFixed(decimals);
                handler(v);
            };

            rangeEl.addEventListener("input", () => applyVal(rangeEl.value));
            if (numEl)
            {
                numEl.addEventListener("change", () => {
                    applyVal(numEl.value);
                    numEl.value = clamp(Number(numEl.value) || 0, min, max).toFixed(decimals);
                });
            }
        });
    }

    function buildHeadingWithNotesHtml(breadcrumbLeaf, title, eyebrow, noteKey)
    {
        const existingNote = savedNotes[noteKey] || "";
        const notesOpen = editorState.notesOpenForKey === noteKey || existingNote.length > 0;
        return `
            <header class="inspector-heading">
                <div class="inspector-top-meta">
                    <div class="breadcrumbs">Inspector &nbsp;/&nbsp; RPM Cluster &nbsp;/&nbsp; ${escapeHtml(breadcrumbLeaf)}</div>
                    ${notesOpen ? "" : `<button type="button" class="entity-notes-add" data-open-note="${escapeHtml(noteKey)}">+ Add notes</button>`}
                </div>
                <h1>${escapeHtml(title)}</h1>
                <div class="eyebrow">${escapeHtml(eyebrow)}</div>
                ${notesOpen ? `
                    <div class="entity-notes">
                        <div class="entity-notes-head">
                            <strong>Fix & Analysis Notes</strong>
                            <button type="button" data-clear-note="${escapeHtml(noteKey)}">Clear</button>
                        </div>
                        <textarea data-note-textarea="${escapeHtml(noteKey)}" placeholder="Record alignment, typography, tick spacing, or shader notes for this cluster item...">${escapeHtml(existingNote)}</textarea>
                    </div>
                ` : ""}
            </header>
        `;
    }

    function bindNotesEvents(container)
    {
        container.querySelector("[data-open-note]")?.addEventListener("click", e => {
            editorState.notesOpenForKey = e.currentTarget.dataset.openNote;
            renderInspector();
        });
        container.querySelector("[data-clear-note]")?.addEventListener("click", e => {
            const key = e.currentTarget.dataset.clearNote;
            delete savedNotes[key];
            editorState.notesOpenForKey = null;
            saveJsonStorage(STORAGE_KEY_NOTES, savedNotes);
            renderInspector();
        });
        container.querySelector("[data-note-textarea]")?.addEventListener("input", e => {
            const key = e.currentTarget.dataset.noteTextarea;
            savedNotes[key] = e.currentTarget.value;
            saveJsonStorage(STORAGE_KEY_NOTES, savedNotes);
        });
    }

    function renderInspector()
    {
        const page = getActivePageMeta();
        const s    = editorState.authored;
        inspectorFootLeftEl.textContent  = `${page.code} · ${page.title}`;
        inspectorFootRightEl.textContent = `Slang WebGL2 · ${renderer.hiDpiScale}× FBO · ${renderer.typeface.activeFontLabel}`;

        // CASE A: Cluster Surface Root Selected
        if (editorState.selectedNodeId === "cluster-root")
        {
            const noteKey = `page:${page.slug}`;
            const gearLabel = s.activeGear < 0 ? "R" : (s.activeGear === 0 ? "N" : String(s.activeGear));
            const atlasDim = `${renderer.typeface.activeWidthPx}×${renderer.typeface.activeHeightPx}`;

            inspectorContainerEl.innerHTML = `
                ${buildHeadingWithNotesHtml(
                    page.shortName,
                    page.title,
                    `PAGE ${page.code} · 1280 × 480 PX · ${renderer.cluBuffer.count} PRIMITIVES`,
                    noteKey
                )}

                <section class="property-card">
                    <h3><span>Bespoke OS Startup &amp; Cluster Load</span><small>4.0S BOOT</small></h3>
                    <div class="card-actions">
                        <button type="button" id="InspReplayBootBtn">Replay Black-Screen OS Startup (I)</button>
                        <button type="button" id="InspToggleAutoBootBtn">${editorState.autoBootOnSwitch ? "Auto-Startup on Switch: ON" : "Auto-Startup on Switch: OFF"}</button>
                    </div>
                </section>

                <section class="property-card">
                    <h3><span>Typography &amp; Custom Font</span><small>${escapeHtml(atlasDim)} SDF</small></h3>
                    <label class="field">
                        <span><span>Active GPU Typeface</span><b>${escapeHtml(renderer.typeface.activeFontLabel)}</b></span>
                        <select id="InspFontPresetSelect">
                            ${renderFontOptionsHtml()}
                        </select>
                    </label>
                    <div class="card-actions">
                        <button type="button" id="InspLoadCustomFontBtn">Load Font File (.ttf / .otf / .woff2)…</button>
                        <button type="button" id="InspToggleEditorFontBtn">${applyFontToEditorShell ? "Editor UI Font: Custom" : "Editor UI Font: DM Sans"}</button>
                    </div>
                </section>

                <section class="property-card">
                    <h3><span>Tachometer & Speed</span><small>${editorState.mode} MODE</small></h3>
                    <div class="metric-row">
                        <div class="metric" id="InspHeroRpm">${Math.round(s.engineRpm).toLocaleString()}<small>rpm</small></div>
                        <div class="metric-sub" id="InspHeroSpeedGear">${Math.round(s.speedKph)} km/h<br/>Gear ${gearLabel}</div>
                    </div>

                    <div class="preset-strip" role="group" aria-label="Quick RPM test points">
                        <button type="button" data-rpm-preset="850" data-spd-preset="0" data-gear-preset="0">Idle</button>
                        <button type="button" data-rpm-preset="3200" data-spd-preset="96" data-gear-preset="3">3.2k</button>
                        <button type="button" data-rpm-preset="5600" data-spd-preset="168" data-gear-preset="5">5.6k</button>
                        <button type="button" data-rpm-preset="7350" data-spd-preset="228" data-gear-preset="6">Redline</button>
                        <button type="button" data-rpm-preset="8350" data-spd-preset="278" data-gear-preset="7">8.4k</button>
                    </div>

                    ${sliderRowHtml("engineRpm", "Engine Speed", Math.round(s.engineRpm), 0, 10000, 25, "rpm", 0)}
                    ${sliderRowHtml("speedKph", "Ground Speed", Math.round(s.speedKph), 0, 340, 1, "km/h", 0)}
                    ${sliderRowHtml("activeGear", "Transmission Gear", s.activeGear, -1, 8, 1, "gear", 0)}
                    ${sliderRowHtml("redlineRpm", "Redline Threshold", s.redlineRpm, 5500, 9500, 50, "rpm", 0)}
                    ${sliderRowHtml("maximumRpm", "Dial Max Scale", s.maximumRpm, 7000, 10500, 100, "rpm", 0)}
                    ${sliderRowHtml("turboBoostBar", "Manifold Boost", s.turboBoostBar, -0.5, 1.8, 0.05, "bar", 2)}
                </section>

                <section class="property-card">
                    <h3><span>Drive Profile & Telltales</span><small>ISO 2575</small></h3>
                    <label class="field">
                        <span><span>Active Drive Profile</span></span>
                        <select id="InspDriveProfileSelect">
                            <option value="0" ${s.config.driveProfile === 0 ? "selected" : ""}>Comfort</option>
                            <option value="1" ${s.config.driveProfile === 1 ? "selected" : ""}>Sport</option>
                            <option value="2" ${s.config.driveProfile === 2 ? "selected" : ""}>Track</option>
                            <option value="3" ${s.config.driveProfile === 3 ? "selected" : ""}>Drift</option>
                        </select>
                    </label>

                    <div class="tiles">
                        <button type="button" class="quick-tile ${s.leftSignalActive ? "" : "off"}" data-lamp-toggle="left">
                            <span class="quick-icon-seat">◀</span>
                            <span class="quick-label">Left Turn</span>
                            <strong class="quick-status">${s.leftSignalActive ? "ON" : "OFF"}</strong>
                        </button>
                        <button type="button" class="quick-tile ${s.rightSignalActive ? "" : "off"}" data-lamp-toggle="right">
                            <span class="quick-icon-seat">▶</span>
                            <span class="quick-label">Right Turn</span>
                            <strong class="quick-status">${s.rightSignalActive ? "ON" : "OFF"}</strong>
                        </button>
                        <button type="button" class="quick-tile ${!s.config.stabilityControlEnabled ? "amber" : "off"}" data-lamp-toggle="esc">
                            <span class="quick-icon-seat">ESC</span>
                            <span class="quick-label">ESC Warning</span>
                            <strong class="quick-status">${!s.config.stabilityControlEnabled ? "LAMP ON" : "NORMAL"}</strong>
                        </button>
                        <button type="button" class="quick-tile ${s.absIntervening ? "amber" : "off"}" data-lamp-toggle="abs">
                            <span class="quick-icon-seat">ABS</span>
                            <span class="quick-label">ABS Active</span>
                            <strong class="quick-status">${s.absIntervening ? "LAMP ON" : "NORMAL"}</strong>
                        </button>
                    </div>
                </section>

                <section class="property-card">
                    <h3><span>Thermal, Fuel & G-Load</span><small>AUXILIARY</small></h3>
                    ${sliderRowHtml("fuelPct", "Fuel Reserve", Math.round(s.fuelLevel01 * 100), 0, 100, 1, "%", 0)}
                    ${sliderRowHtml("coolantCelsius", "Coolant Temp", Math.round(s.coolantCelsius), 40, 125, 1, "°C", 0)}
                    ${sliderRowHtml("oilCelsius", "Oil Temp", Math.round(s.oilCelsius), 50, 140, 1, "°C", 0)}
                    ${sliderRowHtml("throttlePct", "Throttle Pedal", Math.round(s.throttle01 * 100), 0, 100, 1, "%", 0)}
                    ${sliderRowHtml("brakePct", "Brake Pressure", Math.round(s.brake01 * 100), 0, 100, 1, "%", 0)}
                    ${sliderRowHtml("lateralG", "Lateral G-Load", s.lateralG, -1.5, 1.5, 0.05, "G", 2)}
                    ${sliderRowHtml("longitudinalG", "Longitudinal G", s.longitudinalG, -1.5, 1.5, 0.05, "G", 2)}
                </section>
            `;

            bindNotesEvents(inspectorContainerEl);

            inspectorContainerEl.querySelectorAll("[data-rpm-preset]").forEach(btn => {
                btn.addEventListener("click", () => {
                    if (editorState.mode !== "EDIT") setTelemetryMode("EDIT");
                    renderer.cluEncoder.skipBootSequence();
                    syncBootToolbarButton();
                    s.engineRpm = Number(btn.dataset.rpmPreset);
                    s.speedKph  = Number(btn.dataset.spdPreset);
                    s.activeGear= Number(btn.dataset.gearPreset);
                    s.turboBoostBar = s.engineRpm > 4000 ? 1.15 : (s.engineRpm > 2000 ? 0.35 : -0.18);
                    renderer.snapEncoderSprings(renderer.composeManualReading(1 / 60, s));
                    renderInspector();
                });
            });

            document.getElementById("InspReplayBootBtn")?.addEventListener("click", () => {
                triggerClusterBoot(true);
            });
            document.getElementById("InspToggleAutoBootBtn")?.addEventListener("click", () => {
                editorState.autoBootOnSwitch = !editorState.autoBootOnSwitch;
                renderInspector();
                showToast(`Auto-Init on Page Switch: ${editorState.autoBootOnSwitch ? "Enabled" : "Disabled"}`);
            });

            document.getElementById("InspDriveProfileSelect")?.addEventListener("change", e => {
                s.config.driveProfile = Number.parseInt(e.target.value, 10);
            });

            document.getElementById("InspFontPresetSelect")?.addEventListener("change", e => {
                activateFontById(e.target.value);
            });
            document.getElementById("InspLoadCustomFontBtn")?.addEventListener("click", () => {
                customFontInputEl?.click();
            });
            document.getElementById("InspToggleEditorFontBtn")?.addEventListener("click", () => {
                applyFontToEditorShell = !applyFontToEditorShell;
                syncEditorShellFont();
                renderInspector();
            });

            inspectorContainerEl.querySelectorAll("[data-lamp-toggle]").forEach(btn => {
                btn.addEventListener("click", () => {
                    const which = btn.dataset.lampToggle;
                    if (which === "left") s.leftSignalActive = !s.leftSignalActive;
                    else if (which === "right") s.rightSignalActive = !s.rightSignalActive;
                    else if (which === "esc") s.config.stabilityControlEnabled = !s.config.stabilityControlEnabled;
                    else if (which === "abs") s.absIntervening = !s.absIntervening;
                    renderInspector();
                });
            });

            const updateHeroReadout = () => {
                renderer.cluEncoder.skipBootSequence();
                syncBootToolbarButton();
                const rpmEl = document.getElementById("InspHeroRpm");
                const sgEl  = document.getElementById("InspHeroSpeedGear");
                const gLbl  = s.activeGear < 0 ? "R" : (s.activeGear === 0 ? "N" : String(s.activeGear));
                if (rpmEl) rpmEl.innerHTML = `${Math.round(s.engineRpm).toLocaleString()}<small>rpm</small>`;
                if (sgEl)  sgEl.innerHTML  = `${Math.round(s.speedKph)} km/h<br/>Gear ${gLbl}`;
                if (editorState.mode === "EDIT")
                    renderer.snapEncoderSprings(renderer.composeManualReading(1 / 60, s));
            };

            bindPairedSliders(inspectorContainerEl, {
                engineRpm: (v) => { if (editorState.mode !== "EDIT") setTelemetryMode("EDIT"); s.engineRpm = v; updateHeroReadout(); },
                speedKph: (v) => { if (editorState.mode !== "EDIT") setTelemetryMode("EDIT"); s.speedKph = v; updateHeroReadout(); },
                activeGear: (v) => { if (editorState.mode !== "EDIT") setTelemetryMode("EDIT"); s.activeGear = Math.round(v); updateHeroReadout(); },
                redlineRpm: (v) => { s.redlineRpm = v; },
                maximumRpm: (v) => { s.maximumRpm = v; },
                turboBoostBar: (v) => { if (editorState.mode !== "EDIT") setTelemetryMode("EDIT"); s.turboBoostBar = v; updateHeroReadout(); },
                fuelPct: (v) => { s.fuelLevel01 = v / 100.0; },
                coolantCelsius: (v) => { s.coolantCelsius = v; },
                oilCelsius: (v) => { s.oilCelsius = v; },
                throttlePct: (v) => { s.throttle01 = v / 100.0; },
                brakePct: (v) => { s.brake01 = v / 100.0; },
                lateralG: (v) => { s.lateralG = v; updateHeroReadout(); },
                longitudinalG: (v) => { s.longitudinalG = v; updateHeroReadout(); },
            });
            return;
        }

        // CASE B: Specific Semantic Cluster Layer Selected
        const layerDef = ClusterLayerDefinitions.find(d => d.id === editorState.selectedNodeId) || ClusterLayerDefinitions[0];
        const summary  = renderer.cluBuffer.layerSummaries.get(layerDef.id) || {
            count: 0, minX: 0, minY: 0, maxX: 0, maxY: 0, width: 0, height: 0, centerX: 640, centerY: 240,
        };
        const ov       = editorState.layerOverrides[layerDef.id] || createDefaultLayerOverride();
        const vis      = isLayerEffectivelyVisible(layerDef.id);
        const isSolo   = editorState.soloLayerId === layerDef.id;
        const noteKey  = `page:${page.slug}:${layerDef.id}`;
        const picked   = editorState.pickedPrimitive && editorState.pickedPrimitive.layerId === layerDef.id
            ? editorState.pickedPrimitive
            : null;

        const leftMargin   = Math.round(summary.minX);
        const topMargin    = Math.round(summary.minY);
        const rightMargin  = Math.round(1280 - summary.maxX);
        const bottomMargin = Math.round(480 - summary.maxY);

        inspectorContainerEl.innerHTML = `
            ${buildHeadingWithNotesHtml(
                layerDef.shortLabel,
                layerDef.name,
                `${page.shortName.toUpperCase()} · ${summary.count} GPU PRIMITIVES`,
                noteKey
            )}

            <section class="property-card">
                <h3><span>Spatial Bounds & Isolation</span><small>1280 × 480 PX</small></h3>
                <div class="collection-facts">
                    <div><b id="InspLayerCount">${summary.count}</b><span>Primitives</span></div>
                    <div><b id="InspLayerSpan">${Math.round(summary.width)}×${Math.round(summary.height)}</b><span>Span (px)</span></div>
                    <div><b id="InspLayerCenter">${Math.round(summary.centerX)}, ${Math.round(summary.centerY)}</b><span>Center (X, Y)</span></div>
                </div>
                <div class="readout"><span>X Range (L / R Margin)</span><span>${Math.round(summary.minX)}..${Math.round(summary.maxX)} px &nbsp;(${leftMargin} / ${rightMargin})</span></div>
                <div class="readout"><span>Y Range (T / B Margin)</span><span>${Math.round(summary.minY)}..${Math.round(summary.maxY)} px &nbsp;(${topMargin} / ${bottomMargin})</span></div>

                <div class="tiles">
                    <button type="button" class="quick-tile ${vis ? "" : "off"}" id="InspLayerVisTile">
                        <span class="quick-icon-seat">👁</span>
                        <span class="quick-label">Layer Visible</span>
                        <strong class="quick-status">${vis ? "VISIBLE" : "HIDDEN"}</strong>
                    </button>
                    <button type="button" class="quick-tile ${isSolo ? "amber" : "off"}" id="InspLayerSoloTile">
                        <span class="quick-icon-seat">◎</span>
                        <span class="quick-label">Solo Isolate</span>
                        <strong class="quick-status">${isSolo ? "SOLO ON" : "OFF"}</strong>
                    </button>
                </div>
            </section>

            <section class="property-card">
                <h3><span>Live Alignment & Style Fix</span><small>NON-DESTRUCTIVE</small></h3>
                ${sliderRowHtml("offsetX", "Offset X", ov.offsetX, -240, 240, 1, "px", 0)}
                ${sliderRowHtml("offsetY", "Offset Y", ov.offsetY, -160, 160, 1, "px", 0)}
                ${sliderRowHtml("scalePct", "Layer Scale", ov.scalePct, 50, 150, 1, "%", 0)}
                ${sliderRowHtml("opacityPct", "Layer Opacity", ov.opacityPct, 0, 100, 1, "%", 0)}
                ${sliderRowHtml("haloDeltaPx", "Glow / Halo Delta", ov.haloDeltaPx, -8, 16, 0.5, "px", 1)}

                <div class="switch-row">
                    <span>Diagnostic Color Tint</span>
                    <div class="colour-inline">
                        <input type="color" id="InspTintColorInput" value="${escapeHtml(ov.tintHex)}" />
                        <button type="button" class="toggle ${ov.tintEnabled ? "on" : ""}" id="InspTintToggle" aria-label="Toggle tint"><i></i></button>
                    </div>
                </div>

                <div class="card-actions">
                    <button type="button" id="InspResetLayerBtn">Reset Layer</button>
                    <button type="button" id="InspCopyPatchBtn">Copy Offset Spec</button>
                </div>
            </section>

            ${picked ? `
                <section class="property-card">
                    <h3><span>Picked GPU Primitive</span><small>#${picked.rawIndex}</small></h3>
                    <div class="readout"><span>SDF Category</span><span>${escapeHtml(picked.categoryName)}</span></div>
                    <div class="readout"><span>Center (cx, cy)</span><span>${picked.cx.toFixed(1)}, ${picked.cy.toFixed(1)} px</span></div>
                    <div class="readout"><span>Bounds (w × h)</span><span>${(picked.hx * 2).toFixed(1)} × ${(picked.hy * 2).toFixed(1)} px</span></div>
                    <div class="readout"><span>Primary Color</span><span>${rgbaToHex(picked.primaryRgba)} · α ${picked.primaryRgba[3].toFixed(2)}</span></div>
                    <div class="readout"><span>Shape Params 0</span><span>[${picked.shapeParams0.map(n => n.toFixed(2)).join(", ")}]</span></div>
                    <div class="card-actions">
                        <button type="button" id="InspClearPickBtn">Clear Primitive Pick</button>
                    </div>
                </section>
            ` : ""}

            <section class="property-card">
                <h3><span>Quick Telemetry Scrub</span><small>LIVE TEST</small></h3>
                ${sliderRowHtml("quickRpm", "Engine RPM", Math.round(s.engineRpm), 0, 10000, 25, "rpm", 0)}
                ${sliderRowHtml("quickSpeed", "Ground Speed", Math.round(s.speedKph), 0, 340, 1, "km/h", 0)}
            </section>
        `;

        bindNotesEvents(inspectorContainerEl);

        document.getElementById("InspLayerVisTile")?.addEventListener("click", () => {
            if (editorState.soloLayerId) editorState.soloLayerId = null;
            editorState.hiddenLayers[layerDef.id] = !editorState.hiddenLayers[layerDef.id];
            renderOutliner();
            renderInspector();
        });

        document.getElementById("InspLayerSoloTile")?.addEventListener("click", () => {
            editorState.soloLayerId = isSolo ? null : layerDef.id;
            renderOutliner();
            renderInspector();
        });

        document.getElementById("InspTintToggle")?.addEventListener("click", () => {
            ov.tintEnabled = !ov.tintEnabled;
            saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme);
            renderOutliner();
            renderInspector();
        });

        document.getElementById("InspTintColorInput")?.addEventListener("input", e => {
            ov.tintHex = e.target.value;
            ov.tintEnabled = true;
            saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme);
            renderOutliner();
        });

        document.getElementById("InspResetLayerBtn")?.addEventListener("click", () => {
            Object.assign(ov, createDefaultLayerOverride());
            saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme);
            renderOutliner();
            renderInspector();
            showToast(`Reset ${layerDef.shortLabel} overrides`);
        });

        document.getElementById("InspCopyPatchBtn")?.addEventListener("click", () => {
            const spec = `${page.slug} :: ${layerDef.id} -> dx=${ov.offsetX}px, dy=${ov.offsetY}px, scale=${ov.scalePct}%, opacity=${ov.opacityPct}%, haloDelta=${ov.haloDeltaPx}px`;
            navigator.clipboard?.writeText(spec).catch(() => {});
            showToast(`Copied: dx=${ov.offsetX}px, dy=${ov.offsetY}px, scale=${ov.scalePct}%`);
        });

        document.getElementById("InspClearPickBtn")?.addEventListener("click", () => {
            editorState.pickedPrimitive = null;
            renderInspector();
        });

        bindPairedSliders(inspectorContainerEl, {
            offsetX: (v) => { ov.offsetX = v; saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme); renderOutliner(); },
            offsetY: (v) => { ov.offsetY = v; saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme); renderOutliner(); },
            scalePct: (v) => { ov.scalePct = v; saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme); renderOutliner(); },
            opacityPct: (v) => { ov.opacityPct = v; saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme); renderOutliner(); },
            haloDeltaPx: (v) => { ov.haloDeltaPx = v; saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme); renderOutliner(); },
            quickRpm: (v) => {
                if (editorState.mode !== "EDIT") setTelemetryMode("EDIT");
                s.engineRpm = v;
                renderer.snapEncoderSprings(renderer.composeManualReading(1 / 60, s));
            },
            quickSpeed: (v) => {
                if (editorState.mode !== "EDIT") setTelemetryMode("EDIT");
                s.speedKph = v;
                renderer.snapEncoderSprings(renderer.composeManualReading(1 / 60, s));
            },
        });
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                         2D SVG SAFE GUIDES & BOUNDS OVERLAY
    //--------------------------------------------------------------------------------------------------------------------

    function update2DOverlaySvg()
    {
        if (editorState.dimension !== "2D")
        {
            overlaySvgEl.innerHTML = "";
            return;
        }

        const dr = renderer.lastDisplayRectCss;
        const parts = [];

        // Subtle outer border around the 1280x480 logical display
        parts.push(`
            <rect x="${dr.x.toFixed(1)}" y="${dr.y.toFixed(1)}" width="${dr.width.toFixed(1)}" height="${dr.height.toFixed(1)}"
                  fill="none" stroke="#ffffff24" stroke-width="1" />
        `);

        if (editorState.showSafeGuides)
        {
            const safePadX = 24.0 * dr.scalePx;
            const safePadY = 20.0 * dr.scalePx;
            const cx = dr.x + dr.width * 0.5;
            const cy = dr.y + dr.height * 0.5;
            parts.push(`
                <rect x="${(dr.x + safePadX).toFixed(1)}" y="${(dr.y + safePadY).toFixed(1)}"
                      width="${Math.max(0, dr.width - safePadX * 2).toFixed(1)}" height="${Math.max(0, dr.height - safePadY * 2).toFixed(1)}"
                      fill="none" stroke="#4cc2ff55" stroke-width="1" stroke-dasharray="5 4" />
                <line x1="${cx.toFixed(1)}" y1="${dr.y.toFixed(1)}" x2="${cx.toFixed(1)}" y2="${(dr.y + dr.height).toFixed(1)}" stroke="#ffffff1e" stroke-width="1" stroke-dasharray="3 4"/>
                <line x1="${dr.x.toFixed(1)}" y1="${cy.toFixed(1)}" x2="${(dr.x + dr.width).toFixed(1)}" y2="${cy.toFixed(1)}" stroke="#ffffff1e" stroke-width="1" stroke-dasharray="3 4"/>
                <text x="${(dr.x + 8).toFixed(1)}" y="${(dr.y - 7).toFixed(1)}" fill="#8b909a" font-size="10">0, 0 px</text>
                <text x="${(dr.x + dr.width - 68).toFixed(1)}" y="${(dr.y - 7).toFixed(1)}" fill="#8b909a" font-size="10">1280 × 480 px</text>
            `);
        }

        if (!renderer.cluEncoder.isBootActive() && editorState.showLayerBounds && editorState.selectedNodeId.startsWith("layer-"))
        {
            const layerDef = ClusterLayerDefinitions.find(d => d.id === editorState.selectedNodeId);
            const sum      = renderer.cluBuffer.layerSummaries.get(editorState.selectedNodeId);
            const ov       = editorState.layerOverrides[editorState.selectedNodeId] || createDefaultLayerOverride();

            if (sum && sum.count > 0)
            {
                const sc   = (ov.scalePct ?? 100) / 100.0;
                const minX = sum.centerX + (sum.minX - sum.centerX) * sc + (ov.offsetX || 0);
                const maxX = sum.centerX + (sum.maxX - sum.centerX) * sc + (ov.offsetX || 0);
                const minY = sum.centerY + (sum.minY - sum.centerY) * sc + (ov.offsetY || 0);
                const maxY = sum.centerY + (sum.maxY - sum.centerY) * sc + (ov.offsetY || 0);

                const bx = dr.x + minX * dr.scalePx;
                const by = dr.y + minY * dr.scalePx;
                const bw = Math.max(2, (maxX - minX) * dr.scalePx);
                const bh = Math.max(2, (maxY - minY) * dr.scalePx);
                const labelText = `${layerDef ? layerDef.shortLabel : ""} · ${Math.round(maxX - minX)}×${Math.round(maxY - minY)} px`;
                const labelW    = Math.max(96, labelText.length * 6.2 + 14);
                const labelY    = by > 24 ? by - 20 : by + 4;

                parts.push(`
                    <rect x="${bx.toFixed(1)}" y="${by.toFixed(1)}" width="${bw.toFixed(1)}" height="${bh.toFixed(1)}"
                          fill="#ffb45408" stroke="#ffb454" stroke-width="1.25" stroke-dasharray="5 3" rx="3" />
                    <rect x="${bx.toFixed(1)}" y="${labelY.toFixed(1)}" width="${labelW.toFixed(1)}" height="17" rx="4" fill="#1b160ee8" stroke="#ffb45488" stroke-width="0.8" />
                    <text x="${(bx + 7).toFixed(1)}" y="${(labelY + 11.5).toFixed(1)}" fill="#ffca80" font-size="9.5">${escapeHtml(labelText)}</text>
                `);
            }
        }

        if (editorState.showLayerBounds && editorState.pickedPrimitive)
        {
            const p  = editorState.pickedPrimitive;
            const px = dr.x + (p.cx - p.hx) * dr.scalePx;
            const py = dr.y + (p.cy - p.hy) * dr.scalePx;
            const pw = Math.max(3, p.hx * 2 * dr.scalePx);
            const ph = Math.max(3, p.hy * 2 * dr.scalePx);
            parts.push(`
                <rect x="${px.toFixed(1)}" y="${py.toFixed(1)}" width="${pw.toFixed(1)}" height="${ph.toFixed(1)}"
                      fill="none" stroke="#38bdf8" stroke-width="1.4" rx="2" />
            `);
        }

        overlaySvgEl.innerHTML = parts.join("");
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                    BOTTOM DRAWER: 7 SEPARATE CLUSTER PAGES
    //--------------------------------------------------------------------------------------------------------------------

    function renderPagesDrawerCards()
    {
        const activeTheme = editorState.authored.config.clusterTheme;
        pagesGridEl.innerHTML = ClusterPageCatalogue.map(p => `
            <article class="page-card ${p.themeId === activeTheme ? "active" : ""}" data-card-theme="${p.themeId}">
                <div class="page-card-top">
                    <span class="page-card-index">PAGE ${p.code}</span>
                    <small>1280 × 480 px</small>
                </div>
                <h3>${escapeHtml(p.title)}</h3>
                <p>${escapeHtml(p.description)}</p>
                <div class="page-card-actions">
                    <span>?page=${escapeHtml(p.slug)}</span>
                    <a href="?page=${encodeURIComponent(p.slug)}" target="_blank" rel="noopener" data-stop-card="1">Separate Tab ↗</a>
                </div>
            </article>
        `).join("");

        pagesGridEl.querySelectorAll("[data-stop-card]").forEach(a => {
            a.addEventListener("click", e => e.stopPropagation());
        });
        pagesGridEl.querySelectorAll("[data-card-theme]").forEach(card => {
            card.addEventListener("click", () => {
                const id = Number.parseInt(card.dataset.cardTheme, 10);
                document.getElementById("ClusterPagesDrawer").hidden = true;
                editorState.selectedNodeId = "cluster-root";
                selectClusterPage(id, true);
            });
        });
    }

    //--------------------------------------------------------------------------------------------------------------------
    //                                   TOOLBAR, VIEWPORT & KEYBOARD INTERACTIONS
    //--------------------------------------------------------------------------------------------------------------------

    document.querySelectorAll(".viewport-modes button").forEach(btn => {
        btn.addEventListener("click", () => setTelemetryMode(btn.dataset.mode));
    });

    mode2DBtn.addEventListener("click", () => setViewportDimension("2D"));
    mode3DBtn.addEventListener("click", () => setViewportDimension("3D"));

    pageSelectEl.addEventListener("change", () => {
        editorState.selectedNodeId = "cluster-root";
        selectClusterPage(Number.parseInt(pageSelectEl.value, 10), true);
    });

    document.getElementById("PrevPageBtn").addEventListener("click", () => {
        const prev = (editorState.authored.config.clusterTheme + ClusterPageCatalogue.length - 1) % ClusterPageCatalogue.length;
        selectClusterPage(prev, true);
    });
    document.getElementById("NextPageBtn").addEventListener("click", () => {
        const next = (editorState.authored.config.clusterTheme + 1) % ClusterPageCatalogue.length;
        selectClusterPage(next, true);
    });

    function resetViewportTransform()
    {
        if (editorState.dimension === "2D")
        {
            renderer.zoom2D = 1.0;
            renderer.pan2DX = 0.0;
            renderer.pan2DY = 0.0;
            zoomReadoutBtn.textContent = "Fit · 100%";
        }
        else
        {
            renderer.lookYaw3D = 0.0;
            renderer.lookPitch3D = 0.0;
            renderer.fovZoom3D = 1.0;
        }
    }

    zoomReadoutBtn.addEventListener("click", resetViewportTransform);
    resetViewBtn.addEventListener("click", resetViewportTransform);

    zoom1to1Btn.addEventListener("click", () => {
        const fit = renderer.lastDisplayRectCss.fitScale || 1.0;
        renderer.zoom2D = clamp(1.0 / fit, 0.25, 4.0);
        renderer.pan2DX = 0.0;
        renderer.pan2DY = 0.0;
        zoomReadoutBtn.textContent = `1:1 · ${Math.round(renderer.zoom2D * 100)}%`;
    });

    camera3DSelectEl.addEventListener("change", () => {
        renderer.cameraPreset3D = camera3DSelectEl.value;
        renderer.lookYaw3D = 0.0;
        renderer.lookPitch3D = 0.0;
        renderer.fovZoom3D = 1.0;
    });

    toggleWheel3DBtn.addEventListener("click", () => {
        renderer.showSteeringWheel3D = !renderer.showSteeringWheel3D;
        toggleWheel3DBtn.setAttribute("aria-pressed", String(renderer.showSteeringWheel3D));
        if (renderer.showSteeringWheel3D && renderer.cameraPreset3D === "binnacle")
        {
            renderer.cameraPreset3D = "column";
            camera3DSelectEl.value = "column";
        }
    });

    function syncGuideAndBoundButtons()
    {
        toggleGuidesBtn.setAttribute("aria-pressed", String(editorState.showSafeGuides));
        toggleBoundsBtn.setAttribute("aria-pressed", String(editorState.showLayerBounds));
        document.getElementById("CcGuidesBtn").classList.toggle("active", editorState.showSafeGuides);
        document.getElementById("CcBoundsBtn").classList.toggle("active", editorState.showLayerBounds);
        document.getElementById("CcCheckerBtn").classList.toggle("active", editorState.showCheckerboard);
        sceneStageEl.classList.toggle("checker-bg", editorState.dimension === "2D" && editorState.showCheckerboard);
    }

    toggleGuidesBtn.addEventListener("click", () => {
        editorState.showSafeGuides = !editorState.showSafeGuides;
        syncGuideAndBoundButtons();
    });
    toggleBoundsBtn.addEventListener("click", () => {
        editorState.showLayerBounds = !editorState.showLayerBounds;
        syncGuideAndBoundButtons();
    });

    // Outliner KPI Stat buttons, Search, Filter & Menu
    document.getElementById("ShowAllLayersBtn").addEventListener("click", () => {
        editorState.hiddenLayers = {};
        editorState.soloLayerId = null;
        renderOutliner();
        renderInspector();
    });

    document.getElementById("SoloToggleBtn").addEventListener("click", () => {
        if (editorState.soloLayerId)
            editorState.soloLayerId = null;
        else if (editorState.selectedNodeId.startsWith("layer-"))
            editorState.soloLayerId = editorState.selectedNodeId;
        else
            editorState.soloLayerId = "layer-rpm-sweep";
        renderOutliner();
        renderInspector();
    });

    searchInputEl.addEventListener("input", () => {
        editorState.outlinerSearch = searchInputEl.value;
        renderOutliner();
    });

    filterBtnEl.addEventListener("click", () => {
        const categories = ["All", "Scales", "Readouts", "Telemetry", "Backdrop", "Pages"];
        openPopupMenu(
            filterBtnEl,
            `<label>Filter Hierarchy</label>` +
            categories.map(c => `<button type="button" data-filter-choice="${c}">${c}${editorState.outlinerFilter === c ? "<small>✓</small>" : ""}</button>`).join(""),
            menu => {
                menu.querySelectorAll("[data-filter-choice]").forEach(b => {
                    b.addEventListener("click", () => {
                        editorState.outlinerFilter = b.dataset.filterChoice;
                        closePopupMenu();
                        renderOutliner();
                    });
                });
            }
        );
    });

    document.getElementById("OutlinerMenuButton").addEventListener("click", e => {
        const page = getActivePageMeta();
        openPopupMenu(
            e.currentTarget,
            `
                <label>Cluster Actions</label>
                <button type="button" data-menu-act="show-all">Show All Layers</button>
                <button type="button" data-menu-act="reset-page">Reset Current Cluster Overrides</button>
                <button type="button" data-menu-act="export-json">Export Cluster Diagnostic JSON</button>
                <hr/>
                <a href="?page=${encodeURIComponent(page.slug)}" target="_blank" rel="noopener">Open Page in Separate Tab <small>↗</small></a>
                <a href="./index.html">Open Full 3D Cockpit <small>→</small></a>
            `,
            menu => {
                menu.querySelector("[data-menu-act='show-all']")?.addEventListener("click", () => {
                    editorState.hiddenLayers = {};
                    editorState.soloLayerId = null;
                    closePopupMenu();
                    renderOutliner();
                    renderInspector();
                });
                menu.querySelector("[data-menu-act='reset-page']")?.addEventListener("click", () => {
                    for (const def of ClusterLayerDefinitions)
                        editorState.layerOverrides[def.id] = createDefaultLayerOverride();
                    saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme);
                    closePopupMenu();
                    renderOutliner();
                    renderInspector();
                    showToast("Reset current cluster overrides");
                });
                menu.querySelector("[data-menu-act='export-json']")?.addEventListener("click", () => {
                    closePopupMenu();
                    exportClusterDiagnosticsJson();
                });
            }
        );
    });

    // Top & Bottom Notches
    document.getElementById("TopNotchButton").addEventListener("click", () => {
        document.getElementById("ControlCenterDrawer").hidden = false;
    });
    document.getElementById("BottomPagesNotchBtn").addEventListener("click", () => {
        renderPagesDrawerCards();
        document.getElementById("ClusterPagesDrawer").hidden = false;
    });
    document.querySelectorAll("[data-close-drawer]").forEach(btn => {
        btn.addEventListener("click", () => {
            document.getElementById(btn.dataset.closeDrawer).hidden = true;
        });
    });
    document.querySelectorAll(".drawer-scrim").forEach(scrim => {
        scrim.addEventListener("click", e => {
            if (e.target === scrim) scrim.hidden = true;
        });
    });

    // Control Center Controls
    document.getElementById("CcHiDpiBtn").addEventListener("click", e => {
        const nextScale = renderer.hiDpiScale === 2 ? 1 : 2;
        renderer.setHiDpiScale(nextScale);
        e.currentTarget.classList.toggle("active", nextScale === 2);
        renderInspector();
    });
    document.getElementById("CcCheckerBtn").addEventListener("click", () => {
        editorState.showCheckerboard = !editorState.showCheckerboard;
        syncGuideAndBoundButtons();
    });
    document.getElementById("CcGuidesBtn").addEventListener("click", () => {
        editorState.showSafeGuides = !editorState.showSafeGuides;
        syncGuideAndBoundButtons();
    });
    document.getElementById("CcBoundsBtn").addEventListener("click", () => {
        editorState.showLayerBounds = !editorState.showLayerBounds;
        syncGuideAndBoundButtons();
    });
    document.getElementById("CcRenderScaleRange").addEventListener("input", e => {
        const v = Number(e.target.value);
        renderer.renderScalePct = v;
        e.target.style.setProperty("--fill", `${v - 50}%`);
        document.getElementById("CcRenderScaleText").textContent = `${v}%`;
    });

    function exportClusterDiagnosticsJson()
    {
        const page = getActivePageMeta();
        const layersOut = {};
        for (const def of ClusterLayerDefinitions)
        {
            const sum = renderer.cluBuffer.layerSummaries.get(def.id);
            layersOut[def.id] = {
                name: def.name,
                boundsPx: sum ? { minX: sum.minX, minY: sum.minY, maxX: sum.maxX, maxY: sum.maxY, width: sum.width, height: sum.height } : null,
                primitiveCount: sum ? sum.count : 0,
                override: editorState.layerOverrides[def.id],
            };
        }
        const payload = {
            exportedAt: new Date().toISOString(),
            clusterPage: page,
            surfaceSizePx: [1280, 480],
            totalPrimitives: renderer.cluBuffer.count,
            authoredTelemetry: editorState.authored,
            layers: layersOut,
            notes: savedNotes,
        };
        const blob = new Blob([JSON.stringify(payload, null, 2)], { type: "application/json" });
        const a = document.createElement("a");
        a.href = URL.createObjectURL(blob);
        a.download = `cluster-${page.slug}-diagnostics.json`;
        a.click();
        URL.revokeObjectURL(a.href);
        showToast(`Exported cluster-${page.slug}-diagnostics.json`);
    }

    document.getElementById("CcReplayBootBtn")?.addEventListener("click", () => {
        document.getElementById("ControlCenterDrawer").hidden = true;
        triggerClusterBoot(true);
    });
    document.getElementById("CcExportJsonBtn").addEventListener("click", exportClusterDiagnosticsJson);
    document.getElementById("CcResetAllOverridesBtn").addEventListener("click", () => {
        for (const p of ClusterPageCatalogue)
        {
            savedOverridesByTheme[p.themeId] = {};
            for (const def of ClusterLayerDefinitions)
                savedOverridesByTheme[p.themeId][def.id] = createDefaultLayerOverride();
        }
        editorState.layerOverrides = ensureThemeOverrides(editorState.authored.config.clusterTheme);
        saveJsonStorage(STORAGE_KEY_OVERRIDES, savedOverridesByTheme);
        renderOutliner();
        renderInspector();
        showToast("Reset all cluster layer overrides");
    });

    //--------------------------------------------------------------------------------------------------------------------
    //                                    CANVAS POINTER: 2D PAN/ZOOM/PICK & 3D ORBIT
    //--------------------------------------------------------------------------------------------------------------------

    let pointerState = null;
    let spaceHeld    = false;

    canvas.addEventListener("pointerdown", e => {
        canvas.setPointerCapture(e.pointerId);
        pointerState = {
            id: e.pointerId,
            startX: e.clientX,
            startY: e.clientY,
            lastX: e.clientX,
            lastY: e.clientY,
            movedPx: 0,
            button: e.button,
        };
        sceneStageEl.classList.add("dragging");
    });

    canvas.addEventListener("pointermove", e => {
        if (editorState.dimension === "2D")
        {
            const pt = renderer.clientToSurfacePx(e.clientX, e.clientY);
            if (pt.inside)
                viewportCursorEl.textContent = `CURSOR ${Math.round(pt.x)}, ${Math.round(pt.y)} PX`;
            else
                viewportCursorEl.textContent = `CURSOR OUTSIDE SURFACE`;
        }

        if (!pointerState || pointerState.id !== e.pointerId) return;
        const dx = e.clientX - pointerState.lastX;
        const dy = e.clientY - pointerState.lastY;
        pointerState.lastX = e.clientX;
        pointerState.lastY = e.clientY;
        pointerState.movedPx += Math.hypot(dx, dy);

        if (editorState.dimension === "3D")
        {
            renderer.lookYaw3D   = clamp(renderer.lookYaw3D - dx * 0.0042, -0.85, 0.85);
            renderer.lookPitch3D = clamp(renderer.lookPitch3D - dy * 0.0042, -0.65, 0.65);
        }
        else if (pointerState.movedPx > 3.5 || pointerState.button === 1 || spaceHeld)
        {
            renderer.pan2DX += dx;
            renderer.pan2DY += dy;
        }
    });

    canvas.addEventListener("pointerup", e => {
        if (!pointerState || pointerState.id !== e.pointerId) return;
        const wasClick = pointerState.movedPx <= 4.0 && pointerState.button === 0 && !spaceHeld;
        pointerState = null;
        sceneStageEl.classList.remove("dragging");

        if (wasClick && editorState.dimension === "2D")
        {
            const pt = renderer.clientToSurfacePx(e.clientX, e.clientY);
            if (pt.inside)
            {
                const hit = renderer.cluBuffer.hitTestSurfacePoint(pt.x, pt.y);
                if (hit)
                {
                    editorState.selectedNodeId  = hit.layerId;
                    editorState.pickedPrimitive = hit;
                    renderOutliner();
                    renderInspector();
                }
            }
            else
            {
                editorState.selectedNodeId  = "cluster-root";
                editorState.pickedPrimitive = null;
                renderOutliner();
                renderInspector();
            }
        }
    });

    canvas.addEventListener("wheel", e => {
        e.preventDefault();
        const factor = e.deltaY < 0 ? 1.12 : 1.0 / 1.12;
        if (editorState.dimension === "2D")
        {
            renderer.zoom2D = clamp(renderer.zoom2D * factor, 0.25, 4.5);
            zoomReadoutBtn.textContent = `Zoom · ${Math.round(renderer.zoom2D * 100)}%`;
        }
        else
        {
            renderer.fovZoom3D = clamp(renderer.fovZoom3D / factor, 0.45, 1.65);
        }
    }, { passive: false });

    //--------------------------------------------------------------------------------------------------------------------
    //                                      DRAGGABLE LEFT & RIGHT DOCK DIVIDERS
    //--------------------------------------------------------------------------------------------------------------------

    function bindDockResizer(dividerId, propName, isRightDock)
    {
        const divEl = document.getElementById(dividerId);
        divEl.addEventListener("pointerdown", e => {
            e.preventDefault();
            divEl.setPointerCapture(e.pointerId);
            document.body.classList.add("resizing");

            const onMove = ev => {
                const rawW = isRightDock ? (window.innerWidth - ev.clientX) : ev.clientX;
                const clamped = clamp(rawW, isRightDock ? 300 : 250, 520);
                workspaceEl.style.setProperty(propName, `${Math.round(clamped)}px`);
            };
            const onUp = () => {
                document.body.classList.remove("resizing");
                divEl.removeEventListener("pointermove", onMove);
                divEl.removeEventListener("pointerup", onUp);
            };
            divEl.addEventListener("pointermove", onMove);
            divEl.addEventListener("pointerup", onUp);
        });
    }

    bindDockResizer("LeftDockDivider", "--left", false);
    bindDockResizer("RightDockDivider", "--right", true);

    //--------------------------------------------------------------------------------------------------------------------
    //                                      KEYBOARD SHORTCUTS & PLAY DRIVING
    //--------------------------------------------------------------------------------------------------------------------

    window.addEventListener("keydown", e => {
        const inField = e.target.matches("input, textarea, select");
        if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "f")
        {
            e.preventDefault();
            searchInputEl.focus();
            searchInputEl.select();
            return;
        }
        if (e.key === "Escape")
        {
            closePopupMenu();
            document.getElementById("ControlCenterDrawer").hidden = true;
            document.getElementById("ClusterPagesDrawer").hidden  = true;
            return;
        }
        if (inField) return;

        if (e.code === "Space") spaceHeld = true;

        if (editorState.mode === "PLAY")
        {
            if (e.code === "KeyW" || e.code === "ArrowUp")    renderer.simulator.manualThrottle = true;
            if (e.code === "KeyS" || e.code === "ArrowDown")  renderer.simulator.manualBrake    = true;
            if (e.code === "KeyA" || e.code === "ArrowLeft")  renderer.simulator.manualLeft     = true;
            if (e.code === "KeyD" || e.code === "ArrowRight") renderer.simulator.manualRight    = true;
        }

        if (e.key.toLowerCase() === "v")
            setViewportDimension(editorState.dimension === "2D" ? "3D" : "2D");
        else if (e.key.toLowerCase() === "f")
            resetViewportTransform();
        else if (e.key.toLowerCase() === "g")
        {
            editorState.showSafeGuides = !editorState.showSafeGuides;
            syncGuideAndBoundButtons();
        }
        else if (e.key.toLowerCase() === "b")
        {
            editorState.showLayerBounds = !editorState.showLayerBounds;
            syncGuideAndBoundButtons();
        }
        else if (e.key.toLowerCase() === "i")
        {
            triggerClusterBoot(true);
        }
        else if (e.key >= "1" && e.key <= "4")
        {
            selectClusterPage(Number(e.key) - 1, true);
        }
    });

    window.addEventListener("keyup", e => {
        if (e.code === "Space") spaceHeld = false;
        if (e.code === "KeyW" || e.code === "ArrowUp")    renderer.simulator.manualThrottle = false;
        if (e.code === "KeyS" || e.code === "ArrowDown")  renderer.simulator.manualBrake    = false;
        if (e.code === "KeyA" || e.code === "ArrowLeft")  renderer.simulator.manualLeft     = false;
        if (e.code === "KeyD" || e.code === "ArrowRight") renderer.simulator.manualRight    = false;
    });

    window.addEventListener("popstate", () => {
        const { pageMeta, dimension } = parseInitialUrlParams();
        setViewportDimension(dimension);
        selectClusterPage(pageMeta.themeId, true);
    });

    //--------------------------------------------------------------------------------------------------------------------
    //                                         INITIALIZE & MAIN RENDER LOOP
    //--------------------------------------------------------------------------------------------------------------------

    setViewportDimension(initialDim);
    selectClusterPage(initialPage.themeId, false, !skipInitialBoot);

    let prevNow       = performance.now();
    let fpsSmoothed   = 60.0;
    let uiTickAccum   = 0.0;
    let wasBootActive = renderer.cluEncoder.isBootActive();
    let prevBootPhase = renderer.cluEncoder.getActiveBootPhase();

    function animationLoop(nowMs)
    {
        const dt = Math.min(0.05, Math.max(0.001, (nowMs - prevNow) * 0.001));
        prevNow = nowMs;
        fpsSmoothed = fpsSmoothed * 0.92 + (1.0 / dt) * 0.08;

        const { reading } = renderer.renderFrame(dt, editorState);
        update2DOverlaySvg();
        syncBootToolbarButton();

        const nowBootActive = renderer.cluEncoder.isBootActive();
        const nowBootPhase  = renderer.cluEncoder.getActiveBootPhase();
        if ((wasBootActive && !nowBootActive) || (prevBootPhase === 1 && nowBootPhase !== 1))
        {
            renderOutliner();
            renderInspector();
        }
        wasBootActive = nowBootActive;
        prevBootPhase = nowBootPhase;

        uiTickAccum += dt;
        if (uiTickAccum >= 0.12)
        {
            uiTickAccum = 0.0;
            footerFpsEl.textContent       = `${Math.round(fpsSmoothed)} fps`;
            footerEncodeEl.textContent    = `${Math.round(renderer.cpuEncodeUs)} µs`;
            footerDrawCountEl.textContent = `${renderer.cluBuffer.filteredCount} inst`;
            viewportStatusPrimsEl.textContent = `${renderer.cluBuffer.filteredCount} / ${renderer.cluBuffer.count} PRIMITIVES`;

            const rootMetaEl = document.getElementById("OutlinerRootMeta");
            if (rootMetaEl)
                rootMetaEl.textContent = `1280 × 480 px · ${renderer.cluBuffer.count} GPU primitives`;

            if (editorState.mode !== "EDIT" && editorState.selectedNodeId === "cluster-root")
            {
                const rpmEl = document.getElementById("InspHeroRpm");
                const sgEl  = document.getElementById("InspHeroSpeedGear");
                const gLbl  = reading.activeGear < 0 ? "R" : (reading.activeGear === 0 ? "N" : String(reading.activeGear));
                if (rpmEl) rpmEl.innerHTML = `${Math.round(reading.engineRpm).toLocaleString()}<small>rpm</small>`;
                if (sgEl)  sgEl.innerHTML  = `${Math.round(reading.speedKph)} km/h<br/>Gear ${gLbl}`;
            }
        }

        requestAnimationFrame(animationLoop);
    }

    requestAnimationFrame(animationLoop);
}

bootClusterEditor().catch(err => {
    console.error("[Project-Zero Cluster Editor] Boot error:", err);
});
