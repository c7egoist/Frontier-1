/*============================================================================================================================================*/
/*                                                      GAMECENTREAPP.JS                                                                    */
/*============================================================================================================================================*/
// 🧩 Game Centre: featured + library, achievements, persistent best scores, and the in-app game frame (top HUD,
//    canvas stage, start / pause / game-over overlay, on-screen steering buttons) hosting Lane Dash and Reflex Brake.

import { Hmi, HmiStorage } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";
import { LaneDashGame } from "./LaneDashGame.js";
import { ReflexBrakeGame } from "./ReflexBrakeGame.js";

const StorageKey = "games";

const Achievements = Object.freeze([
    { id: "first-run", title: "First run", sub: "Play Lane Dash once", icon: "fa-flag-checkered" },
    { id: "lane-master", title: "Lane master", sub: "Score 1 000 in Lane Dash", icon: "fa-trophy" },
    { id: "coin-collector", title: "Coin collector", sub: "20 coins in a single run", icon: "fa-coins" },
    { id: "reflex-pro", title: "Reflex pro", sub: "Average brake reaction under 350 ms", icon: "fa-stopwatch" },
    { id: "night-shift", title: "Night shift", sub: "Play five games in total", icon: "fa-moon" },
]);

function loadStats()
{
    return { laneDashBest: 0, laneDashPlays: 0, bestCoins: 0, reflexBestAverage: null, reflexPlays: 0, totalPlays: 0, unlocked: [], ...HmiStorage.load(StorageKey, {}) };
}

const Games = Object.freeze([
    { id: "lane-dash", name: "Lane Dash", sub: "Top-down lane avoidance · ramps to 900 px/s", icon: "fa-car-side", tint: "linear-gradient(145deg,#2f9bff,#0b3d91)", best: (s) => (s.laneDashBest ? `${s.laneDashBest.toLocaleString()} pts` : "—"), control: "← → or A D · touch drag · Space pauses" },
    { id: "reflex-brake", name: "Reflex Brake", sub: "Five-round brake-reaction test", icon: "fa-stopwatch", tint: "linear-gradient(145deg,#f06a6a,#991b1b)", best: (s) => (s.reflexBestAverage ? `${Math.round(s.reflexBestAverage)} ms avg` : "—"), control: "Space or tap when the pedestrian appears" },
]);

function mount(host)
{
    let stats = loadStats();
    const hub = el("div", { class: "gc-layout" });
    const header = el("div", { class: "hmi-app-header" }, icon("fa-gamepad"), el("span", { class: "hmi-app-title", text: "Game Centre" }), el("span", { class: "hmi-app-subtitle", text: "Play in the car · scores saved to this profile" }));
    const scroll = el("div", { class: "gc-scroll hmi-scroll" });
    hub.append(header, scroll);
    host.appendChild(hub);

    function unlock(id)
    {
        if (stats.unlocked.includes(id)) return;
        stats.unlocked.push(id);
        const definition = Achievements.find((a) => a.id === id);
        Hmi.toast(`Achievement unlocked · ${definition.title}`, definition.icon, "good");
    }

    function save()
    {
        HmiStorage.save(StorageKey, stats);
    }

    function renderHub()
    {
        scroll.innerHTML = "";
        const featured = el("div", { class: "gc-featured" },
            el("div", { class: "gc-feature", on: { click: () => openGame("lane-dash") } },
                el("div", { class: "gc-feature-text" }, el("div", { class: "feed-kicker", text: "Featured" }), el("div", { class: "gc-feature-title", text: "Lane Dash" }), el("div", { class: "gc-feature-sub", text: Games[0].sub })),
                el("button", { class: "hmi-btn primary gc-feature-play", type: "button" }, icon("fa-play"), el("span", { text: "Play" }))),
            el("div", { class: "gc-feature", style: { background: "linear-gradient(135deg,#1f1f24,#0c0c0f)" } },
                el("div", { class: "gc-feature-text" }, el("div", { class: "feed-kicker", text: "Achievements" }),
                    el("div", { class: "gc-achievements" }, ...Achievements.map((a) => el("div", { class: `gc-achievement${stats.unlocked.includes(a.id) ? " unlocked" : ""}` }, icon(a.icon), el("div", {}, el("div", { class: "gc-achievement-title", text: a.title }), el("div", { class: "gc-achievement-sub", text: a.sub }))))),
                ),
            ),
        );
        const list = el("div", { class: "gc-list" });
        for (const game of Games)
        {
            list.appendChild(el("div", { class: "gc-tile", on: { click: () => openGame(game.id) } },
                el("div", { class: "hmi-squircle", style: { "--tint": game.tint } }, icon(game.icon)),
                el("div", { style: { flex: "1", minWidth: "0" } }, el("div", { class: "gc-tile-title", text: game.name }), el("div", { class: "gc-tile-sub", text: game.control })),
                el("div", { class: "gc-tile-score" }, el("b", { text: game.best(stats) }), el("span", { text: "Best" })),
            ));
        }
        scroll.append(featured, list);
    }

    let active = null;

    function openGame(id)
    {
        if (active) return;
        const game = Games.find((g) => g.id === id);
        hub.style.display = "none";
        const frame = el("div", { class: "game-frame" });
        const hudScore = el("div", {}, el("b", { text: "0" }), el("span", { text: "Score" }));
        const hudBest = el("div", {}, el("b", { text: id === "lane-dash" ? String(stats.laneDashBest || "—") : (stats.reflexBestAverage ? `${Math.round(stats.reflexBestAverage)} ms` : "—") }), el("span", { text: "Best" }));
        const hudExtra = el("div", {}, el("b", { text: "0" }), el("span", { text: id === "lane-dash" ? "Coins" : "Round" }));
        const pauseBtn = el("button", { class: "hmi-btn small", type: "button" }, icon("fa-pause"), el("span", { text: "Pause" }));
        const exitBtn = el("button", { class: "hmi-btn small ghost", type: "button" }, icon("fa-arrow-left"), el("span", { text: "Games" }));
        const top = el("div", { class: "game-top" }, exitBtn, icon(game.icon), el("span", { class: "game-title", text: game.name }), pauseBtn, el("div", { class: "game-hud" }, hudScore, hudExtra, hudBest));
        const stage = el("div", { class: "game-stage" });
        const canvas = el("canvas", { style: id === "lane-dash" ? { aspectRatio: "480 / 720", height: "100%" } : { aspectRatio: "720 / 360", width: "100%" } });
        const overlay = el("div", { class: "game-overlay" });
        const leftBtn = el("button", { class: "hmi-btn", type: "button" }, icon("fa-caret-left"));
        const rightBtn = el("button", { class: "hmi-btn", type: "button" }, icon("fa-caret-right"));
        const touch = el("div", { class: "game-touch" }, leftBtn, rightBtn);
        stage.append(canvas, overlay);
        frame.append(top, stage, touch);
        host.appendChild(frame);

        function showOverlay(title, sub, statsHtml, buttonLabel, onButton)
        {
            overlay.innerHTML = "";
            overlay.append(el("div", { class: "game-overlay-title", text: title }), el("div", { class: "game-overlay-sub", text: sub }));
            if (statsHtml) overlay.appendChild(el("div", { class: "game-overlay-stats", html: statsHtml }));
            overlay.appendChild(el("button", { class: "hmi-btn primary", type: "button", style: { height: "46px", padding: "0 28px" }, on: { click: onButton } }, icon("fa-play"), el("span", { text: buttonLabel })));
            overlay.style.display = "flex";
        }

        const exit = () =>
        {
            active?.dispose?.();
            active = null;
            frame.remove();
            hub.style.display = "";
            renderHub();
        };
        exitBtn.addEventListener("click", exit);

        if (id === "lane-dash")
        {
            const dash = new LaneDashGame(canvas, {
                onHud: (g) => { hudScore.querySelector("b").textContent = g.score().toLocaleString(); hudExtra.querySelector("b").textContent = String(g.coinCount); },
                onCoin: () => Hmi.tone(1320, 0.06, 0.03, "triangle"),
                onPauseToggle: () => pauseBtn.click(),
                onCrash: (g) =>
                {
                    const score = g.score();
                    stats.laneDashPlays++; stats.totalPlays++;
                    stats.bestCoins = Math.max(stats.bestCoins, g.coinCount);
                    const record = score > stats.laneDashBest;
                    if (record) stats.laneDashBest = score;
                    unlock("first-run");
                    if (score >= 1000) unlock("lane-master");
                    if (g.coinCount >= 20) unlock("coin-collector");
                    if (stats.totalPlays >= 5) unlock("night-shift");
                    save();
                    Hmi.tone(160, 0.3, 0.08, "sawtooth", 60);
                    hudBest.querySelector("b").textContent = String(stats.laneDashBest);
                    showOverlay(record ? "New best!" : "Crashed", `${Math.floor(g.distance)} m · ${g.coinCount} coins · ${g.nearMisses} near misses`,
                        `<div><b>${score.toLocaleString()}</b><span>Score</span></div><div><b>${stats.laneDashBest.toLocaleString()}</b><span>Best</span></div>`, "Drive again", () => { overlay.style.display = "none"; dash.start(); });
                },
            });
            active = dash;
            let paused = false;
            pauseBtn.addEventListener("click", () =>
            {
                paused = !paused;
                dash.paused = paused;
                pauseBtn.querySelector("i").className = `fa-solid ${paused ? "fa-play" : "fa-pause"}`;
                pauseBtn.querySelector("span").textContent = paused ? "Resume" : "Pause";
                if (paused) showOverlay("Paused", "Take a breath — the lanes will wait.", "", "Resume", () => { overlay.style.display = "none"; paused = false; dash.paused = false; pauseBtn.querySelector("i").className = "fa-solid fa-pause"; pauseBtn.querySelector("span").textContent = "Pause"; });
                else overlay.style.display = "none";
            });
            leftBtn.addEventListener("click", () => dash.steer(-1));
            rightBtn.addEventListener("click", () => dash.steer(1));
            showOverlay("Lane Dash", "Dodge traffic, collect coins, thread near misses for bonus points. Speed keeps climbing.", "", "Start engine", () => { overlay.style.display = "none"; dash.start(); });
        }
        else
        {
            const reflex = new ReflexBrakeGame(canvas, {
                onBrake: () => Hmi.tone(660, 0.08, 0.05, "square"),
                onFinish: (results) =>
                {
                    const valid = results.filter((r) => r !== null);
                    const average = valid.length ? valid.reduce((a, b) => a + b, 0) / valid.length : null;
                    stats.reflexPlays++; stats.totalPlays++;
                    if (average !== null && (stats.reflexBestAverage === null || average < stats.reflexBestAverage)) stats.reflexBestAverage = average;
                    if (average !== null && average < 350) unlock("reflex-pro");
                    if (stats.totalPlays >= 5) unlock("night-shift");
                    save();
                    hudBest.querySelector("b").textContent = stats.reflexBestAverage ? `${Math.round(stats.reflexBestAverage)} ms` : "—";
                    showOverlay("Results", results.includes(null) ? "A false start was recorded — reaction tests punish eagerness." : "Five clean rounds.",
                        `<div><b>${average === null ? "—" : `${Math.round(average)} ms`}</b><span>Average</span></div><div><b>${valid.length ? `${Math.round(Math.min(...valid))} ms` : "—"}</b><span>Fastest</span></div><div><b>${stats.reflexBestAverage ? `${Math.round(stats.reflexBestAverage)} ms` : "—"}</b><span>Best avg</span></div>`,
                        "Test again", () => { overlay.style.display = "none"; reflex.start(); });
                },
            });
            active = reflex;
            const hudInterval = setInterval(() => { hudExtra.querySelector("b").textContent = `${reflex.results.length}/5`; hudScore.querySelector("b").textContent = reflex.results.filter((r) => r !== null).length ? `${Math.round(reflex.results.filter((r) => r !== null).reduce((a, b) => a + b, 0) / reflex.results.filter((r) => r !== null).length)} ms` : "—"; }, 200);
            const originalDispose = reflex.dispose.bind(reflex);
            reflex.dispose = () => { clearInterval(hudInterval); originalDispose(); };
            pauseBtn.style.display = "none";
            touch.style.display = "none";
            showOverlay("Reflex Brake", "A pedestrian steps out at a random moment. Press Space, Enter or tap the road the instant it happens.", "", "Start test", () => { overlay.style.display = "none"; reflex.start(); });
        }
    }

    renderHub();

    return {
        unmount() { active?.dispose?.(); hub.remove(); },
        onBack() { if (active) { active.dispose?.(); active = null; host.querySelector(".game-frame")?.remove(); hub.style.display = ""; renderHub(); return true; } return false; },
    };
}

Hmi.registerApp({
    id: "games",
    name: "Game Centre",
    icon: "fa-gamepad",
    tint: "linear-gradient(145deg, #a78bfa, #5b21b6)",
    summary: "Lane Dash · Reflex Brake · achievements",
    keywords: "games game centre play lane dash reflex",
    mount,
});
