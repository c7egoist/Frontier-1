/*============================================================================================================================================*/
/*                                                      APPMARKETAPP.JS                                                                     */
/*============================================================================================================================================*/
// 🧩 App Store: discover / installed / updates tabs, app detail sheet, simulated download with progress that really
//    installs the removable apps (Nav, TPMS Log) into the launcher, remove/uninstall, ratings and update rollouts.

import { Hmi, HmiStorage } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";

const StorageKey = "market";

const MarketMeta = Object.freeze({
    vehicle:     { developer: "Frontier HMI", category: "Vehicle", rating: 4.9, ratingCount: "2.1k", size: "Built-in", version: "1.0.0", description: "Live 3D ControlVehicle with body-electric controls, TPMS corner cards, dual-zone climate bar, x-ray and surround radar tabs." },
    perception:  { developer: "Frontier HMI", category: "Vehicle", rating: 4.8, ratingCount: "1.4k", size: "Built-in", version: "1.0.0", description: "Three bracketed sensor panels — shaded camera, LiDAR point cloud and highlight zones — gated by the driver-assistance settings." },
    configurator:{ developer: "Frontier Design", category: "Vehicle", rating: 4.7, ratingCount: "980", size: "Built-in", version: "1.0.0", description: "Repaint the GT live: eight paints, five wheel finishes, brightwork, centre-lock colour and glass tint, with a ZAR build sheet." },
    radio:       { developer: "Frontier Audio", category: "Media", rating: 4.5, ratingCount: "760", size: "Built-in", version: "1.0.0", description: "FM / AM / DAB+ tuner with presets and a procedural demo audio engine (no broadcast stream is fetched)." },
    chat:        { developer: "Frontier Connect", category: "Communication", rating: 4.6, ratingCount: "1.2k", size: "Built-in", version: "1.0.0", description: "Messaging with group threads, voice and video calls, shared photos and light mode." },
    feed:        { developer: "Frontier Drive", category: "Magazine", rating: 4.8, ratingCount: "640", size: "Built-in", version: "1.0.0", description: "Frontier Drive magazine: technology explainers, routes, track diaries and ownership guides for the GT." },
    games:       { developer: "Frontier Play", category: "Games", rating: 4.4, ratingCount: "3.1k", size: "Built-in", version: "1.0.0", description: "Lane Dash and Reflex Brake with achievements and persistent best scores." },
    profile:     { developer: "Frontier Account", category: "Account", rating: 4.6, ratingCount: "520", size: "Built-in", version: "1.0.0", description: "Your Frontier account, garage, plate, driving statistics and achievements." },
    settings:    { developer: "Frontier HMI", category: "System", rating: 4.7, ratingCount: "1.8k", size: "Built-in", version: "1.0.0", description: "Display, sound, connectivity, units, driver assistance and about." },
    appmarket:   { developer: "Frontier HMI", category: "System", rating: 4.5, ratingCount: "2.4k", size: "Built-in", version: "1.0.0", description: "Discover, install and update apps for the vehicle HMI." },
    nav:         { developer: "Frontier Maps", category: "Navigation", rating: 4.6, ratingCount: "5.3k", size: "38 MB", version: "2.3.1", description: "Local route guidance with turn list, ETA and camera-follow map. Works offline; routes are simulated on the HMI's own road graph." },
    tyres:       { developer: "Frontier Telematics", category: "Vehicle", rating: 4.3, ratingCount: "410", size: "6 MB", version: "1.1.0", description: "TPMS Log records 60 seconds of pressure and temperature per corner and flags anything outside the safe band." },
});

const ComingSoon = Object.freeze([
    { id: "weather", name: "Highveld Weather", icon: "fa-cloud-sun", tint: "linear-gradient(145deg,#38bdf8,#1d4ed8)", note: "Storm alerts for the East Rand" },
    { id: "parkfind", name: "Park Finder", icon: "fa-square-parking", tint: "linear-gradient(145deg,#3dd68c,#15803d)", note: "Mall parking availability" },
    { id: "dashcam", name: "Dashcam Vault", icon: "fa-camera", tint: "linear-gradient(145deg,#f06a6a,#991b1b)", note: "Clip export from the front camera" },
]);

const DisplayOrder = ["nav", "tyres", "vehicle", "perception", "configurator", "radio", "chat", "feed", "games", "profile", "settings", "appmarket"];

function loadMarket()
{
    return { updates: { hmi: false, nav: false, tyres: false }, notified: [], ...HmiStorage.load(StorageKey, {}) };
}

function stars(rating)
{
    const full = Math.round(rating);
    return `${"★".repeat(full)}${"☆".repeat(5 - full)} ${rating.toFixed(1)}`;
}

function mount(host)
{
    const market = loadMarket();
    let tab = "discover";
    const installing = new Map();

    const layout = el("div", { class: "store-layout" });
    const header = el("div", { class: "hmi-app-header" }, icon("fa-store"), el("span", { class: "hmi-app-title", text: "App Store" }), el("span", { class: "hmi-app-subtitle", text: "Frontier vehicle apps" }));
    const tabs = el("div", { class: "store-tabs hmi-app-header-right", style: { marginLeft: "auto" } });
    const scroll = el("div", { class: "store-scroll hmi-scroll" });
    const detail = el("div", { class: "store-detail", style: { display: "none" } });
    layout.append(header, tabs, scroll, detail);
    host.appendChild(layout);

    function renderTabs()
    {
        tabs.innerHTML = "";
        for (const [id, label] of [["discover", "Discover"], ["installed", "Installed"], ["updates", `Updates${Object.values(market.updates).some(Boolean) ? " •" : ""}`]])
        {
            const button = el("button", { class: `hmi-chip${tab === id ? " on" : ""}`, type: "button", text: label });
            button.addEventListener("click", () => { tab = id; renderTabs(); renderList(); });
            tabs.appendChild(button);
        }
    }

    function actionButton(appId)
    {
        const definition = Hmi.appDefinition(appId);
        const installed = Hmi.isInstalled(appId);
        if (installing.has(appId))
        {
            const progress = el("div", { class: "store-progress" }, el("i"));
            progress.dataset.appId = appId;
            progress.querySelector("i").style.width = `${installing.get(appId)}%`;
            return progress;
        }
        if (installed)
        {
            const open = el("button", { class: "hmi-btn small primary", type: "button", on: { click: (e) => { e.stopPropagation(); Hmi.openApp(appId); } }, text: "Open" });
            if (definition?.removable)
            {
                const remove = el("button", { class: "hmi-btn small ghost", type: "button", on: { click: async (e) => { e.stopPropagation(); if (await Hmi.confirm({ title: `Remove ${definition.name}?`, body: "The app disappears from the home screen. Its saved data stays on this profile.", confirmLabel: "Remove", danger: true })) { Hmi.uninstallApp(appId); renderList(); } } }, text: "Remove" });
                return el("div", { style: { display: "flex", gap: "6px" } }, open, remove);
            }
            return open;
        }
        const get = el("button", { class: "hmi-btn small primary", type: "button", text: definition?.removable ? "Get" : "Open", on: { click: (e) => { e.stopPropagation(); if (definition?.removable) install(appId); else Hmi.openApp(appId); } } });
        return get;
    }

    function install(appId)
    {
        installing.set(appId, 0);
        renderList();
        const step = () =>
        {
            const next = Math.min(100, (installing.get(appId) ?? 0) + 6 + Math.random() * 12);
            installing.set(appId, next);
            const bar = scroll.querySelector(`.store-progress[data-app-id="${appId}"] i`);
            if (bar) bar.style.width = `${next}%`;
            if (next >= 100)
            {
                installing.delete(appId);
                Hmi.installApp(appId);
                const definition = Hmi.appDefinition(appId);
                Hmi.toast(`${definition?.name ?? appId} installed · added to the home screen`, "fa-circle-check", "good");
                renderTabs();
                renderList();
                return;
            }
            setTimeout(step, 140);
        };
        setTimeout(step, 140);
    }

    function row(appId)
    {
        const definition = Hmi.appDefinition(appId);
        const meta = MarketMeta[appId] ?? { developer: "Frontier", category: "App", rating: 4.0, ratingCount: "", size: "—", version: "—", description: "" };
        const node = el("div", { class: "store-row", style: { cursor: "pointer" } },
            el("div", { class: "hmi-squircle", style: { "--tint": definition?.tint ?? "#333" } }, icon(definition?.icon ?? "fa-circle-question")),
            el("div", { class: "store-row-main" },
                el("div", { class: "store-row-title", text: definition?.name ?? appId }),
                el("div", { class: "store-row-sub", text: `${meta.category} · ${meta.developer}` }),
                el("div", { class: "store-row-meta" }, el("span", {}, icon("fa-star"), stars(meta.rating)), el("span", { text: meta.ratingCount }), el("span", { text: meta.size }), meta.version !== "1.0.0" || definition?.removable ? el("span", { text: `v${meta.version}` }) : null)),
            actionButton(appId),
        );
        node.addEventListener("click", () => openDetail(appId));
        return node;
    }

    function openDetail(appId)
    {
        const definition = Hmi.appDefinition(appId);
        const meta = MarketMeta[appId] ?? {};
        detail.innerHTML = "";
        const sheet = el("div", { class: "store-detail-sheet" },
            el("div", { class: "store-detail-head" },
                el("div", { class: "hmi-squircle", style: { "--tint": definition?.tint ?? "#333" } }, icon(definition?.icon ?? "fa-circle-question")),
                el("div", {}, el("div", { class: "store-detail-title", text: definition?.name ?? appId }), el("div", { class: "store-detail-dev", text: `${meta.developer ?? ""} · ${meta.category ?? ""}` }),
                    el("div", { style: { marginTop: "8px" } }, actionButton(appId)))),
            el("div", { class: "store-detail-stats" },
                el("div", {}, el("b", { text: meta.rating?.toFixed(1) ?? "—" }), el("span", { text: `${meta.ratingCount ?? ""} ratings` })),
                el("div", {}, el("b", { text: meta.size ?? "—" }), el("span", { text: "Size" })),
                el("div", {}, el("b", { text: `v${meta.version ?? "—"}` }), el("span", { text: "Version" })),
                el("div", {}, el("b", { text: "4+" }), el("span", { text: "Age" }))),
            el("div", { class: "store-detail-desc", text: meta.description ?? definition?.summary ?? "" }),
            el("div", { class: "store-detail-actions" }, el("button", { class: "hmi-btn ghost", type: "button", text: "Close", on: { click: () => { detail.style.display = "none"; } } })),
        );
        detail.appendChild(sheet);
        detail.style.display = "flex";
    }
    detail.addEventListener("click", (e) => { if (e.target === detail) detail.style.display = "none"; });

    function updateBlock()
    {
        const block = el("div", { class: "settings-group store-updates" }, el("div", { class: "hmi-section-title", text: "Pending updates" }));
        const entries = [["hmi", "Frontier HMI", "1.0.1", "Smoother orbit damping, radio presets fix"], ["nav", "Nav", "2.3.2", "Faster rerouting"], ["tyres", "TPMS Log", "1.1.1", "Warn band 200–300 kPa"]];
        for (const [id, name, version, note] of entries)
        {
            if (id !== "hmi" && !Hmi.isInstalled(id)) continue;
            const row = el("div", { class: "hmi-row" },
                el("div", { class: "hmi-row-icon", style: { background: "linear-gradient(145deg,#3dd68c,#15803d)" } }, icon("fa-cloud-arrow-down")),
                el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: `${name} ${version}` }), el("div", { class: "hmi-row-sub", text: note })),
            );
            if (market.updates[id])
            {
                row.appendChild(el("span", { class: "hmi-chip on" }, icon("fa-check"), el("span", { text: "Up to date" })));
            }
            else
            {
                const button = el("button", { class: "hmi-btn small primary", type: "button", text: "Update" });
                button.addEventListener("click", () =>
                {
                    button.disabled = true;
                    button.textContent = "Updating…";
                    setTimeout(() => { market.updates[id] = true; HmiStorage.save(StorageKey, market); Hmi.toast(`${name} updated to ${version}`, "fa-circle-check", "good"); renderTabs(); renderList(); }, 1800);
                });
                row.appendChild(button);
            }
            block.appendChild(row);
        }
        return block;
    }

    function renderList()
    {
        scroll.innerHTML = "";
        if (tab === "discover")
        {
            const feature = el("div", { class: "store-feature" },
                el("div", { class: "hmi-squircle", style: { "--tint": Hmi.appDefinition("nav").tint } }, icon("fa-route")),
                el("div", {}, el("div", { class: "feed-kicker", text: "App of the week" }), el("div", { class: "store-feature-title", text: "Nav" }),
                    el("div", { class: "store-feature-sub", text: "Turn-by-turn guidance with a camera-follow map and live ETA. Install it and the icon appears on your home screen instantly." }),
                    el("div", { class: "store-feature-actions" }, actionButton("nav"), el("span", { class: "hmi-chip" }, icon("fa-star"), el("span", { text: stars(4.6) })))),
            );
            scroll.appendChild(feature);
            const list = el("div", { class: "store-list" });
            for (const id of DisplayOrder) list.appendChild(row(id));
            scroll.appendChild(list);
            const soon = el("div", { class: "settings-group", style: { marginTop: "16px" } }, el("div", { class: "hmi-section-title", text: "Coming soon" }));
            for (const item of ComingSoon)
            {
                soon.appendChild(el("div", { class: "hmi-row" },
                    el("div", { class: "hmi-row-icon", style: { background: item.tint } }, icon(item.icon)),
                    el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: item.name }), el("div", { class: "hmi-row-sub", text: item.note })),
                    market.notified.includes(item.id)
                        ? el("span", { class: "hmi-chip on" }, icon("fa-bell"), el("span", { text: "We'll notify you" }))
                        : el("button", { class: "hmi-btn small", type: "button", text: "Notify me", on: { click: () => { market.notified.push(item.id); HmiStorage.save(StorageKey, market); Hmi.toast(`We'll notify you when ${item.name} lands`, "fa-bell", "good"); renderList(); } } }),
                ));
            }
            scroll.appendChild(soon);
        }
        else if (tab === "installed")
        {
            const list = el("div", { class: "store-list" });
            for (const app of Hmi.installedApps()) list.appendChild(row(app.id));
            scroll.appendChild(list);
        }
        else
        {
            scroll.appendChild(updateBlock());
        }
    }

    const unsubscribe = Hmi.on("apps", () => { renderTabs(); renderList(); });
    renderTabs();
    renderList();

    return {
        unmount() { unsubscribe(); layout.remove(); },
        onBack() { if (detail.style.display !== "none") { detail.style.display = "none"; return true; } return false; },
    };
}

Hmi.registerApp({
    id: "appmarket",
    name: "App Store",
    icon: "fa-store",
    tint: "linear-gradient(145deg, #3dd68c, #15803d)",
    summary: "Discover · install · update apps",
    keywords: "app store market install download apps updates",
    mount,
});
