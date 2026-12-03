/*============================================================================================================================================*/
/*                                                      PROFILEAPP.JS                                                                       */
/*============================================================================================================================================*/
// 🧩 Profile / account app: identity, membership tier, garage card (plate, VIN), editable details, driving
// statistics derived from telemetry, achievements from the Game Centre, sign out / sign in.

import { Hmi, profile, telemetry, HmiStorage } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";

const GamesStorageKey = "games";

const AchievementLabels = Object.freeze({
    "first-run": ["First run", "Played Lane Dash"],
    "lane-master": ["Lane master", "1 000 pts in Lane Dash"],
    "coin-collector": ["Coin collector", "20 coins in one run"],
    "reflex-pro": ["Reflex pro", "Average reaction under 350 ms"],
    "night-shift": ["Night shift", "Five games played"],
});

function initialsOf(name)
{
    return name.split(" ").filter(Boolean).map((p) => p[0].toUpperCase()).slice(0, 2).join("") || "GU";
}

function mount(host)
{
    const layout = el("div", { class: "profile-layout" });
    const side = el("div", { class: "profile-side" });
    const main = el("div", { class: "profile-main hmi-scroll" });
    layout.append(side, main);
    host.appendChild(layout);

    function renderSide()
    {
        side.innerHTML = "";
        const signedIn = profile.signedIn;
        const head = el("div", { class: `profile-head${signedIn ? "" : " profile-guest"}` },
            el("div", { class: "profile-avatar", text: signedIn ? initialsOf(profile.name) : "GUEST" }),
            el("div", { class: "profile-name", text: signedIn ? profile.name : "Guest session" }),
            el("div", { class: "profile-email", text: signedIn ? profile.email : "Sign in to sync your garage, build sheet and scores" }),
            signedIn ? el("div", { class: "profile-tier" }, icon("fa-crown"), el("span", { text: `${profile.tier} member · since ${new Date(profile.memberSince).getFullYear()}` })) : null,
        );
        const vehicle = el("div", { class: "profile-vehicle" },
            el("div", { class: "hmi-section-title", text: "My garage" }),
            el("div", { style: { fontSize: "15px", fontWeight: "600" }, text: profile.vehicleName }),
            el("div", { style: { fontSize: "12px", color: "var(--text-dim)", marginTop: "2px" }, text: `${telemetry.resolvedConfiguration().paint.label} · ${telemetry.resolvedConfiguration().wheel.label} · ${telemetry.resolvedConfiguration().trim.label}` }),
            el("div", { class: "profile-plate", text: profile.plate }),
            el("div", { style: { fontSize: "11.5px", color: "var(--text-faint)", marginTop: "10px" }, text: `VIN ${profile.vin}` }),
            el("button", { class: "hmi-btn small", type: "button", style: { marginTop: "12px" }, on: { click: () => Hmi.openApp("configurator") } }, icon("fa-swatchbook"), el("span", { text: "Open build in Configurator" })),
        );
        const account = el("button", { class: `hmi-btn ${signedIn ? "ghost" : "primary"}`, type: "button", style: { width: "100%" }, on: { click: () => (signedIn ? signOut() : signIn()) } }, icon(signedIn ? "fa-right-from-bracket" : "fa-user"), el("span", { text: signedIn ? "Sign out" : "Sign in to Frontier Account" }));
        side.append(head, vehicle, account);
    }

    async function signOut()
    {
        if (!(await Hmi.confirm({ title: "Sign out?", body: "Apps keep working locally. Your build sheet, chat threads and scores stay on this device.", confirmLabel: "Sign out" }))) return;
        profile.signedIn = false;
        Hmi.saveProfile();
        Hmi.toast("Signed out · guest session", "fa-right-from-bracket");
        renderAll();
    }

    function signIn()
    {
        profile.signedIn = true;
        Hmi.saveProfile();
        Hmi.toast(`Welcome back, ${profile.name.split(" ")[0]}`, "fa-user", "good");
        renderAll();
    }

    function statTile(glyph, reading, label)
    {
        return el("div", { class: "profile-stat" }, el("div", { class: "profile-stat-reading", html: reading }, icon(glyph)), el("div", { class: "profile-stat-label", text: label }));
    }

    function renderMain()
    {
        main.innerHTML = "";
        const games = HmiStorage.load(GamesStorageKey, { laneDashBest: 0, laneDashPlays: 0, reflexBestAverage: null, reflexPlays: 0, unlocked: [] });
        const trips = 148 + games.laneDashPlays;
        const distanceKm = telemetry.odometerKm() + 2218.4;
        const avgSpeed = 74;
        const co2Kg = distanceKm * 0.121;

        main.appendChild(el("div", { class: "hmi-section-title", text: "Driving statistics" }));
        const stats = el("div", { class: "profile-stats" },
            statTile("fa-route", `${trips.toLocaleString()}`, "Trips recorded"),
            statTile("fa-road", settings_distance(distanceKm), "Total distance"),
            statTile("fa-gauge-high", `${avgSpeed}<small>km/h</small>`, "Average speed"),
            statTile("fa-leaf", `${Math.round(co2Kg).toLocaleString()}<small>kg</small>`, "CO₂ estimated"),
            statTile("fa-trophy", `${(games.laneDashBest ?? 0).toLocaleString()}`, "Lane Dash best"),
            statTile("fa-stopwatch", games.reflexBestAverage ? `${Math.round(games.reflexBestAverage)}<small>ms</small>` : "—", "Best reaction"),
        );
        main.appendChild(stats);

        main.appendChild(el("div", { class: "hmi-section-title", style: { marginTop: "14px" }, text: "Achievements" }));
        const achievements = el("div", { class: "profile-achievements" });
        for (const [id, [title, sub]] of Object.entries(AchievementLabels))
        {
            const unlocked = (games.unlocked ?? []).includes(id);
            achievements.appendChild(el("div", { class: `gc-achievement${unlocked ? " unlocked" : ""}` }, icon(unlocked ? "fa-medal" : "fa-lock"), el("div", {}, el("div", { class: "gc-achievement-title", text: title }), el("div", { class: "gc-achievement-sub", text: unlocked ? sub : "Locked" }))));
        }
        main.appendChild(achievements);

        main.appendChild(el("div", { class: "hmi-section-title", style: { marginTop: "14px" }, text: "Personal details" }));
        const form = el("div", { class: "profile-edit" });
        const fields = [["name", "Full name"], ["email", "Email"], ["phone", "Phone"], ["plate", "Licence plate"], ["homeAddress", "Home address"], ["vehicleName", "Vehicle name"]];
        const inputs = {};
        for (const [key, label] of fields)
        {
            const input = el("input", { class: "hmi-text-input", type: "text", value: profile[key] ?? "" });
            inputs[key] = input;
            form.appendChild(el("label", {}, el("span", { text: label }), input));
        }
        const save = el("button", { class: "hmi-btn primary", type: "button", on: { click: () =>
        {
            for (const [key, input] of Object.entries(inputs)) if (input.value.trim()) profile[key] = input.value.trim();
            Hmi.saveProfile();
            Hmi.toast("Profile updated", "fa-check", "good");
            renderSide();
        } } }, icon("fa-check"), el("span", { text: "Save changes" }));
        const reset = el("button", { class: "hmi-btn ghost", type: "button", on: { click: () => { renderMain(); } }, text: "Discard" });
        form.append(save, reset);
        main.appendChild(form);

        main.appendChild(el("div", { class: "hmi-section-title", style: { marginTop: "14px" }, text: "Memberships" }));
        const memberships = el("div", { class: "profile-stats" },
            el("div", { class: "profile-stat" }, el("div", { style: { display: "flex", alignItems: "center", gap: "10px" } }, icon("fa-shield-halved"), el("div", { class: "profile-stat-label", style: { marginTop: "0" }, text: "Frontier Service Plan · 15 000 km intervals" })), el("div", { class: "profile-stat-label", text: "Next: Thursday 07:30 · Benoni" })),
            el("div", { class: "profile-stat" }, el("div", { style: { display: "flex", alignItems: "center", gap: "10px" } }, icon("fa-users"), el("div", { class: "profile-stat-label", style: { marginTop: "0" }, text: "Frontier Owner's Club · Gauteng chapter" })), el("div", { class: "profile-stat-label", text: "Monthly meet · first Saturday" })),
        );
        main.appendChild(memberships);
    }

    function settings_distance(km)
    {
        return Hmi.format.distance(km, 0).replace(/ (km|mi)$/, "<small>$1</small>");
    }

    function renderAll()
    {
        renderSide();
        renderMain();
    }

    const unsubscribe = telemetry.subscribe((reason) => { if (reason === "configuration") renderSide(); });
    renderAll();

    return {
        unmount() { unsubscribe(); layout.remove(); },
    };
}

Hmi.registerApp({
    id: "profile",
    name: "Profile",
    icon: "fa-circle-user",
    tint: "linear-gradient(145deg, #38bdf8, #1d4ed8)",
    summary: "Account · garage · statistics",
    keywords: "profile account user garage plate vin membership stats",
    mount,
});
