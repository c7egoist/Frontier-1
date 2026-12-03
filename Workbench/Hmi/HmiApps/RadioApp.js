/*============================================================================================================================================
                                                 RADIOAPP.JS
============================================================================================================================================*/
// 🧩 Radio app: FM / AM / DAB bands, draggable tuner scale with station markers, presets, seek + transport,
//    station list and volume. Audio is an honest Web Audio demo (static between stations, a per-station procedural
//    synth when tuned) — no broadcast stream is fetched.

import { Hmi, settings } from "../HmiKernel.js";
import { el, icon, segmentedControl } from "../HmiDom.js";

const Bands = Object.freeze({
    FM:  { minimum: 87.5, maximum: 108.0, step: 0.1, unit: "MHz", digits: 1, threshold: 0.14, scaleTicks: 9 },
    AM:  { minimum: 531, maximum: 1602, step: 9, unit: "kHz", digits: 0, threshold: 9, scaleTicks: 10 },
});

const Stations = Object.freeze([
    { band: "FM", frequency: 94.7, name: "Highveld Stereo", slogan: "Gauteng's biggest hits · breakfast with the Mob", genre: "Pop · CHR", root: 262, scale: "major", bpm: 118, timbre: "triangle" },
    { band: "FM", frequency: 94.2, name: "Jacaranda FM", slogan: "More music you love · 94.2", genre: "Soft rock", root: 220, scale: "major", bpm: 96, timbre: "sine" },
    { band: "FM", frequency: 96.4, name: "Metro FM", slogan: "Urban beat of Mzansi", genre: "Urban · R&B", root: 196, scale: "minor", bpm: 90, timbre: "sawtooth" },
    { band: "FM", frequency: 99.2, name: "YFM 99.2", slogan: "Young · fresh · bold", genre: "Hip-hop", root: 174, scale: "pentatonic", bpm: 140, timbre: "square" },
    { band: "FM", frequency: 101.9, name: "Classic FM 101.9", slogan: "Timeless classics · Gauteng", genre: "Classical", root: 294, scale: "major", bpm: 72, timbre: "sine" },
    { band: "AM", frequency: 702, name: "Talk 702", slogan: "Where Gauteng talks first", genre: "Talk", root: 165, scale: "pentatonic", bpm: 80, timbre: "triangle" },
    { band: "AM", frequency: 900, name: "Sport 900", slogan: "Live sport · scores · analysis", genre: "Sport", root: 233, scale: "major", bpm: 128, timbre: "square" },
    { band: "DAB", frequency: 0, name: "Highveld Stereo DAB+", slogan: "Same presenters, cleaner audio", genre: "Pop · CHR", root: 262, scale: "major", bpm: 118, timbre: "triangle" },
    { band: "DAB", frequency: 1, name: "Metro FM DAB+", slogan: "Urban beat of Mzansi", genre: "Urban", root: 196, scale: "minor", bpm: 90, timbre: "sawtooth" },
    { band: "DAB", frequency: 2, name: "YFM DAB+", slogan: "Young · fresh · bold", genre: "Hip-hop", root: 174, scale: "pentatonic", bpm: 140, timbre: "square" },
    { band: "DAB", frequency: 3, name: "Jacaranda DAB+", slogan: "More music you love", genre: "Soft rock", root: 220, scale: "major", bpm: 96, timbre: "sine" },
]);

const ScaleIntervals = Object.freeze({ major: [0, 2, 4, 5, 7, 9, 11], minor: [0, 2, 3, 5, 7, 8, 10], pentatonic: [0, 2, 4, 7, 9] });

class RadioAudio
{
    constructor()
    {
        this.ctx = null;
        this.noiseGain = null;
        this.synthGain = null;
        this.timer = 0;
        this.step = 0;
        this.station = null;
        this.muted = false;
        this.active = false;
    }

    ensure()
    {
        if (this.ctx) return this.ctx;
        const ctx = Hmi.audioContext();
        if (!ctx) return null;
        this.ctx = ctx;
        this.master = ctx.createGain();
        this.master.connect(ctx.destination);
        const buffer = ctx.createBuffer(1, ctx.sampleRate * 2, ctx.sampleRate);
        const data = buffer.getChannelData(0);
        for (let i = 0; i < data.length; i++) data[i] = Math.random() * 2 - 1;
        const noise = ctx.createBufferSource();
        noise.buffer = buffer;
        noise.loop = true;
        const bandpass = ctx.createBiquadFilter();
        bandpass.type = "bandpass";
        bandpass.frequency.value = 1400;
        bandpass.Q.value = 0.6;
        this.noiseGain = ctx.createGain();
        this.noiseGain.gain.value = 0;
        noise.connect(bandpass).connect(this.noiseGain).connect(this.master);
        noise.start();
        this.synthGain = ctx.createGain();
        this.synthGain.gain.value = 0;
        const lowpass = ctx.createBiquadFilter();
        lowpass.type = "lowpass";
        lowpass.frequency.value = 2400;
        this.synthGain.connect(lowpass).connect(this.master);
        return ctx;
    }

    start()
    {
        const ctx = this.ensure();
        if (!ctx || this.active) return;
        this.active = true;
        this.timer = setInterval(() => this.scheduleNote(), 120);
    }

    stop()
    {
        if (this.timer) clearInterval(this.timer);
        this.timer = 0;
        this.active = false;
        if (this.ctx) { this.noiseGain.gain.value = 0; this.synthGain.gain.value = 0; }
    }

    setTune(station, detune01, muted)
    {
        this.ensure();
        if (!this.ctx) return;
        this.muted = muted;
        const onStation = station ? Math.max(0, 1 - detune01) : 0;
        const volume = settings.sound.volume;
        const t = this.ctx.currentTime;
        this.noiseGain.gain.setTargetAtTime(muted ? 0 : (0.05 + 0.2 * (1 - onStation)) * volume, t, 0.05);
        this.synthGain.gain.setTargetAtTime(muted ? 0 : onStation * 0.5 * volume, t, 0.08);
        this.station = station && onStation > 0.05 ? station : null;
    }

    scheduleNote()
    {
        if (!this.ctx || !this.station || this.muted) return;
        const station = this.station;
        const beatSeconds = 60 / station.bpm / 2;
        const step = this.step++;
        if (step % 2 === 0 || Math.random() < 0.35)
        {
            const intervals = ScaleIntervals[station.scale];
            const degree = intervals[Math.floor(Math.random() * intervals.length)] + (Math.random() < 0.25 ? 12 : 0);
            const frequency = station.root * Math.pow(2, degree / 12);
            this.playNote(frequency, beatSeconds * 0.9, 0.09, station.timbre);
        }
        if (step % 4 === 0) this.playNote(station.root / 2, beatSeconds * 1.8, 0.12, "sine");
        if (station.genre.includes("Talk") && Math.random() < 0.08) this.playNote(station.root * 1.5, 0.08, 0.05, "square");
    }

    playNote(frequency, seconds, gain, timbre)
    {
        const ctx = this.ctx;
        const osc = ctx.createOscillator();
        const amp = ctx.createGain();
        osc.type = timbre;
        osc.frequency.value = frequency;
        amp.gain.value = 0;
        amp.gain.linearRampToValueAtTime(gain, ctx.currentTime + 0.015);
        amp.gain.exponentialRampToValueAtTime(0.0001, ctx.currentTime + seconds);
        osc.connect(amp).connect(this.synthGain);
        osc.start();
        osc.stop(ctx.currentTime + seconds + 0.05);
    }
}

let persistedState = HmiStorage_load();

function HmiStorage_load()
{
    try { return JSON.parse(localStorage.getItem("frontier-hmi:radio") ?? "null") ?? { band: "FM", frequency: 94.7, presets: [94.7, 96.4, 99.2, 94.2, 702, 0] }; }
    catch { return { band: "FM", frequency: 94.7, presets: [94.7, 96.4, 99.2, 94.2, 702, 0] }; }
}

function persistRadio()
{
    try { localStorage.setItem("frontier-hmi:radio", JSON.stringify(persistedState)); } catch { /* ignore */ }
}

function mount(host)
{
    const audio = new RadioAudio();
    const layout = el("div", { class: "radio-layout" });
    const main = el("div", { class: "radio-main" });
    const side = el("div", { class: "radio-side" });

    const state = {
        band: persistedState.band ?? "FM",
        frequency: persistedState.frequency ?? 94.7,
        muted: false,
        station: null,
        detune01: 1,
    };

    // Now playing
    const cover = el("div", { class: "radio-cover" }, icon("fa-radio"));
    const stationName = el("div", { class: "radio-station", text: "— — —" });
    const rds = el("div", { class: "radio-rds", text: "Tune to a station" });
    const genreChip = el("span", { class: "hmi-chip" }, icon("fa-music"), el("span", { text: "—" }));
    const qualityChip = el("span", { class: "hmi-chip" }, icon("fa-waveform"), el("span", { text: "—" }));
    const signal = el("div", { class: "radio-signal" }, ...Array.from({ length: 5 }, () => el("i")));
    const now = el("div", { class: "radio-now" }, cover, el("div", { style: { flex: "1", minWidth: "0" } }, stationName, rds, el("div", { class: "radio-meta" }, genreChip, qualityChip)), signal);

    // Tuner
    const bandButtons = segmentedControl([{ label: "FM" }, { label: "AM" }, { label: "DAB" }], ["FM", "AM", "DAB"].indexOf(state.band), (index) => switchBand(["FM", "AM", "DAB"][index]));
    const freqReadout = el("div", { class: "radio-freq" });
    const readout = el("div", { class: "radio-tuner-readout" }, freqReadout, bandButtons);
    const tunerCanvas = el("canvas");
    const tuner = el("div", { class: "radio-tuner" }, readout, tunerCanvas);

    // Presets
    const presets = el("div", { class: "radio-presets" });
    const presetButtons = [];
    for (let i = 0; i < 6; i++)
    {
        const button = el("button", { class: "radio-preset", type: "button" });
        const store = el("button", { class: "hmi-btn ghost small icon-only", type: "button", title: "Store current station here", style: { position: "absolute", right: "4px", bottom: "4px", width: "22px", height: "22px", opacity: "0.0" } }, icon("fa-plus"));
        button.append(el("span", { class: "radio-preset-index", text: String(i + 1) }), el("div", { class: "radio-preset-freq" }), el("div", { class: "radio-preset-name" }));
        button.appendChild(store);
        button.addEventListener("mouseenter", () => { store.style.opacity = "0.9"; });
        button.addEventListener("mouseleave", () => { store.style.opacity = "0"; });
        store.addEventListener("click", (e) => { e.stopPropagation(); persistedState.presets[i] = state.band === "DAB" ? state.station?.name ?? null : state.frequency; persistedState.presetBands = persistedState.presetBands ?? {}; persistedState.presetBands[i] = state.band; persistRadio(); renderPresets(); Hmi.toast(`Preset ${i + 1} stored`, "fa-check", "good"); });
        button.addEventListener("click", () => { const f = persistedState.presets[i]; if (f === null || f === undefined) return; if (persistedState.presetBands?.[i] === "DAB") { switchBand("DAB"); tuneToDab(String(f)); } else { switchBand(persistedState.presetBands?.[i] ?? "FM"); tuneTo(Number(f)); } });
        presets.appendChild(button);
        presetButtons.push(button);
    }

    // Transport
    const seekBack = el("button", { class: "hmi-btn icon-only", type: "button", title: "Seek down" }, icon("fa-backward"));
    const playPause = el("button", { class: "hmi-btn primary icon-only", type: "button", title: "Mute / unmute", style: { width: "52px", height: "52px" } }, icon("fa-volume-high"));
    const seekFwd = el("button", { class: "hmi-btn icon-only", type: "button", title: "Seek up" }, icon("fa-forward"));
    const scanChip = el("span", { class: "hmi-chip" }, icon("fa-satellite"), el("span", { text: "Demo tuner · procedural audio" }));
    const transport = el("div", { class: "radio-transport" }, seekBack, playPause, seekFwd, scanChip);
    seekBack.addEventListener("click", () => seek(-1));
    seekFwd.addEventListener("click", () => seek(1));
    playPause.addEventListener("click", () =>
    {
        state.muted = !state.muted;
        playPause.querySelector("i").className = `fa-solid ${state.muted ? "fa-volume-xmark" : "fa-volume-high"}`;
        applyTune(true);
    });

    // Side: volume, station list
    const volumeSlider = el("input", { class: "hmi-slider orange", type: "range", min: "0", max: "100", value: String(Math.round(settings.sound.volume * 100)) });
    const volumeReading = el("span", { class: "settings-slider-reading", text: `${Math.round(settings.sound.volume * 100)}` });
    volumeSlider.addEventListener("input", () => { settings.sound.volume = Number(volumeSlider.value) / 100; volumeReading.textContent = volumeSlider.value; Hmi.saveSettings(); applyTune(true); });
    const volume = el("div", { class: "radio-volume" }, icon("fa-volume-low"), volumeSlider, icon("fa-volume-high"), volumeReading);
    const stationList = el("div", { class: "radio-stations hmi-panel", style: { padding: "10px" } }, el("div", { class: "hmi-section-title", text: "Stations · Gauteng (demo list)" }));
    const stationListScroll = el("div", { class: "hmi-scroll", style: { height: "calc(100% - 26px)" } });
    stationList.appendChild(stationListScroll);
    side.append(volume, stationList);

    main.append(now, tuner, presets, transport);
    layout.append(main, side);
    host.appendChild(layout);

    const bandDefinition = () => Bands[state.band];

    function nearestStation()
    {
        if (state.band === "DAB") return state.station;
        const def = bandDefinition();
        let best = null, bestDistance = Infinity;
        for (const station of Stations)
        {
            if (station.band !== state.band) continue;
            const distance = Math.abs(station.frequency - state.frequency);
            if (distance < bestDistance) { bestDistance = distance; best = station; }
        }
        const detune01 = best ? Math.min(1, bestDistance / def.threshold) : 1;
        return { station: best, detune01 };
    }

    function applyTune(force)
    {
        if (state.band === "DAB")
        {
            state.detune01 = state.station ? 0 : 1;
        }
        else
        {
            const result = nearestStation();
            state.detune01 = result.detune01;
            state.station = result.detune01 < 1 ? result.station : null;
        }
        const onStation = state.station && state.detune01 < 0.98;
        stationName.textContent = onStation ? state.station.name : (state.band === "DAB" ? "Select a DAB+ station" : "— — —");
        rds.textContent = onStation ? `${state.station.slogan} · ${state.station.genre}` : "Only static here · drag the scale or seek";
        genreChip.querySelector("span").textContent = onStation ? state.station.genre : "No signal";
        qualityChip.querySelector("span").textContent = onStation ? (state.band === "DAB" ? "DAB+ · 128 kbps" : state.band === "FM" ? "FM stereo · RDS" : "AM mono") : "—";
        const bars = onStation ? Math.max(1, Math.round((1 - state.detune01) * 5)) : 0;
        signal.querySelectorAll("i").forEach((bar, index) =>
        {
            bar.style.height = `${6 + index * 4}px`;
            bar.classList.toggle("lit", index < bars);
        });
        const def = Bands[state.band];
        freqReadout.innerHTML = state.band === "DAB" ? `DAB+<small>ensemble</small>` : `${state.frequency.toFixed(def.digits)}<small>${def.unit}</small>`;
        audio.setTune(state.station, state.detune01, state.muted);
        persistedState.band = state.band;
        persistedState.frequency = state.frequency;
        persistRadio();
        drawScale();
        renderStationList();
        if (force) Hmi.click();
    }

    function switchBand(band)
    {
        if (state.band === band) return;
        state.band = band;
        if (band === "AM" && state.frequency < 500) state.frequency = 702;
        if (band === "FM" && state.frequency > 200) state.frequency = 94.7;
        if (band === "DAB")
        {
            const first = Stations.find((s) => s.band === "DAB");
            state.station = first;
            state.frequency = 0;
        }
        applyTune();
    }

    function tuneTo(frequency)
    {
        const def = bandDefinition();
        state.frequency = Math.min(def.maximum, Math.max(def.minimum, Math.round(frequency / def.step) * def.step));
        state.frequency = Number(state.frequency.toFixed(def.digits));
        applyTune();
    }

    function tuneToDab(name)
    {
        state.station = Stations.find((s) => s.band === "DAB" && s.name === name) ?? null;
        applyTune();
    }

    function seek(direction)
    {
        if (state.band === "DAB")
        {
            const list = Stations.filter((s) => s.band === "DAB");
            const index = list.findIndex((s) => s.name === state.station?.name);
            state.station = list[(index + direction + list.length) % list.length];
            applyTune();
            return;
        }
        const def = bandDefinition();
        const candidates = Stations.filter((s) => s.band === state.band).map((s) => s.frequency).sort((a, b) => a - b);
        const next = direction > 0 ? candidates.find((f) => f > state.frequency + def.step / 2) : [...candidates].reverse().find((f) => f < state.frequency - def.step / 2);
        tuneTo(next ?? (direction > 0 ? candidates[0] : candidates[candidates.length - 1]));
        Hmi.toast(state.station ? `Tuned to ${state.station.name}` : "Seeking…", "fa-radio");
    }

    function renderPresets()
    {
        presetButtons.forEach((button, index) =>
        {
            const f = persistedState.presets[index];
            const band = persistedState.presetBands?.[index] ?? (typeof f === "number" && f > 20 ? "FM" : "AM");
            const station = typeof f === "number" ? Stations.find((s) => s.band === band && Math.abs(s.frequency - f) < 0.05) : Stations.find((s) => s.band === "DAB" && s.name === f);
            button.querySelector(".radio-preset-freq").textContent = f === null || f === undefined ? "—" : (band === "DAB" ? "DAB+" : `${Number(f).toFixed(band === "FM" ? 1 : 0)}`);
            button.querySelector(".radio-preset-name").textContent = station ? station.name : (f === null || f === undefined ? "Empty" : "Custom");
            const active = station && state.station && station.name === state.station.name && state.detune01 < 0.98;
            button.classList.toggle("on", !!active);
        });
    }

    function renderStationList()
    {
        stationListScroll.innerHTML = "";
        for (const station of Stations.filter((s) => s.band === state.band))
        {
            const row = el("div", { class: `hmi-row${state.station?.name === station.name && state.detune01 < 0.98 ? " on" : ""}`, style: state.station?.name === station.name && state.detune01 < 0.98 ? { background: "var(--accent-soft)" } : {} },
                el("div", { class: "hmi-row-icon", style: { background: station.genre.includes("Talk") ? "linear-gradient(145deg,#38bdf8,#1d4ed8)" : station.genre.includes("Classical") ? "linear-gradient(145deg,#a78bfa,#6d28d9)" : "linear-gradient(145deg,#ff7a1a,#c2410c)" } }, icon(station.genre.includes("Sport") ? "fa-trophy" : station.genre.includes("Talk") ? "fa-comments" : "fa-music")),
                el("div", { class: "hmi-row-main" }, el("div", { class: "hmi-row-title", text: station.name }), el("div", { class: "hmi-row-sub", text: `${station.genre} · ${station.slogan}` })),
                el("div", { class: "hmi-row-right" }, el("span", { text: station.band === "DAB" ? "DAB+" : `${station.frequency} ${station.band === "FM" ? "MHz" : "kHz"}`, style: { fontFamily: "var(--numeric)" } })),
            );
            row.style.cursor = "pointer";
            row.addEventListener("click", () => { if (station.band === "DAB") tuneToDab(station.name); else tuneTo(station.frequency); });
            stationListScroll.appendChild(row);
        }
    }

    function drawScale()
    {
        const def = Bands[state.band];
        const width = tunerCanvas.clientWidth || 800, height = 150;
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        if (tunerCanvas.width !== Math.floor(width * ratio)) { tunerCanvas.width = Math.floor(width * ratio); tunerCanvas.height = Math.floor(height * ratio); }
        const ctx = tunerCanvas.getContext("2d");
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.clearRect(0, 0, width, height);
        if (!def) { drawDabScale(ctx, width, height); return; }
        const padX = 36;
        const span = def.maximum - def.minimum;
        const xOf = (f) => padX + ((f - def.minimum) / span) * (width - padX * 2);
        ctx.strokeStyle = "rgba(255,255,255,0.18)";
        ctx.lineWidth = 1;
        ctx.beginPath(); ctx.moveTo(padX, 86); ctx.lineTo(width - padX, 86); ctx.stroke();
        const majorEvery = def.scaleTicks;
        for (let i = 0; i <= 100; i++)
        {
            const f = def.minimum + (span * i) / 100;
            const x = xOf(f);
            const major = i % majorEvery === 0;
            ctx.strokeStyle = major ? "rgba(255,255,255,0.5)" : "rgba(255,255,255,0.18)";
            ctx.beginPath(); ctx.moveTo(x, 86); ctx.lineTo(x, major ? 70 : 78); ctx.stroke();
            if (major)
            {
                ctx.fillStyle = "rgba(255,255,255,0.5)";
                ctx.font = "11px system-ui, sans-serif";
                ctx.textAlign = "center";
                ctx.fillText(f.toFixed(def.digits), x, 60);
            }
        }
        for (const station of Stations.filter((s) => s.band === state.band))
        {
            const x = xOf(station.frequency);
            ctx.fillStyle = "rgba(255,122,26,0.9)";
            ctx.beginPath(); ctx.arc(x, 86, 3, 0, Math.PI * 2); ctx.fill();
        }
        const nx = xOf(state.frequency);
        ctx.strokeStyle = "#ffffff";
        ctx.lineWidth = 2;
        ctx.beginPath(); ctx.moveTo(nx, 40); ctx.lineTo(nx, 120); ctx.stroke();
        ctx.fillStyle = "#ffffff";
        ctx.beginPath(); ctx.moveTo(nx - 6, 40); ctx.lineTo(nx + 6, 40); ctx.lineTo(nx, 50); ctx.closePath(); ctx.fill();
        ctx.fillStyle = "rgba(255,255,255,0.6)";
        ctx.font = "11px system-ui, sans-serif";
        ctx.textAlign = "left";
        ctx.fillText(state.detune01 < 0.98 && state.station ? state.station.name : "static", Math.min(width - 140, nx + 10), 118);
        ctx.fillStyle = "rgba(255,255,255,0.35)";
        ctx.textAlign = "right";
        ctx.fillText("Drag to tune", width - padX, 138);
    }

    function drawDabScale(ctx, width, height)
    {
        ctx.fillStyle = "rgba(255,255,255,0.35)";
        ctx.font = "12px system-ui, sans-serif";
        ctx.textAlign = "center";
        ctx.fillText("DAB+ ensemble · pick a station from the list below", width / 2, height / 2);
    }

    let dragging = false;
    const frequencyFromPointer = (e) =>
    {
        const def = Bands[state.band];
        const rect = tunerCanvas.getBoundingClientRect();
        const padX = 36;
        const t = Math.min(1, Math.max(0, (e.clientX - rect.left - padX) / (rect.width - padX * 2)));
        return def.minimum + t * (def.maximum - def.minimum);
    };
    tunerCanvas.addEventListener("pointerdown", (e) => { if (state.band === "DAB") return; dragging = true; tunerCanvas.setPointerCapture(e.pointerId); tuneTo(frequencyFromPointer(e)); });
    tunerCanvas.addEventListener("pointermove", (e) => { if (dragging) tuneTo(frequencyFromPointer(e)); });
    tunerCanvas.addEventListener("pointerup", () => { dragging = false; });
    tunerCanvas.addEventListener("pointercancel", () => { dragging = false; });

    const unsubSettings = Hmi.on("settings", () => { volumeSlider.value = String(Math.round(settings.sound.volume * 100)); volumeReading.textContent = String(Math.round(settings.sound.volume * 100)); });
    const firstGesture = () => { audio.start(); applyTune(); document.removeEventListener("pointerdown", firstGesture, true); };
    document.addEventListener("pointerdown", firstGesture, true);

    renderPresets();
    applyTune();

    return {
        unmount()
        {
            document.removeEventListener("pointerdown", firstGesture, true);
            unsubSettings();
            audio.stop();
            layout.remove();
        },
    };
}

Hmi.registerApp({
    id: "radio",
    name: "Radio",
    icon: "fa-radio",
    tint: "linear-gradient(145deg, #ff7a1a, #9a3412)",
    dock: true,
    summary: "FM · AM · DAB+ tuner",
    keywords: "radio fm am dab music audio tuner stations",
    mount,
});
