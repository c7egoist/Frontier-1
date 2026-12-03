/*============================================================================================================================================
                                               VEHICLETELEMETRYKERNEL.JS
============================================================================================================================================*/
// Shared vehicle simulation, unified controls, OTA firmware lifecycle & dynamic app catalog across all 3 Car OS environments

export const VehicleProfileCatalog = Object.freeze({
    coupe: {
        id: "coupe",
        vehicleTitle: "Apex GT Coupe",
        subtitle: "Dual-Motor AWD  |  Aero Chassis",
        osId: "aero",
        osName: "AERO // HYPEROS",
        osTagline: "Telemetry-First Cockpit OS",
        defaultPaintIndex: 0,
        defaultAccentIndex: 0,
        defaultRideHeightMm: -18,
        defaultDriveProfile: "Sport",
        baseRangeKm: 486,
        peakPowerKw: 540,
        peakTorqueNm: 820,
    },
    sedan: {
        id: "sedan",
        vehicleTitle: "Monolith Executive",
        subtitle: "800V Grand Tourer  |  Air Ride",
        osId: "monolith",
        osName: "MONOLITH // STUDIO",
        osTagline: "Architectural Minimalist OS",
        defaultPaintIndex: 3,
        defaultAccentIndex: 1,
        defaultRideHeightMm: 0,
        defaultDriveProfile: "Comfort",
        baseRangeKm: 642,
        peakPowerKw: 410,
        peakTorqueNm: 690,
    },
    tourer: {
        id: "tourer",
        vehicleTitle: "Terra Overland 4x4",
        subtitle: "Tri-Motor Torque Vector  |  Portal Lift",
        osId: "terra",
        osName: "TERRA // EXPEDITION",
        osTagline: "Tactical Terrain & X-Ray OS",
        defaultPaintIndex: 6,
        defaultAccentIndex: 3,
        defaultRideHeightMm: 34,
        defaultDriveProfile: "Offroad",
        baseRangeKm: 538,
        peakPowerKw: 615,
        peakTorqueNm: 1080,
    },
});

export const PaintFinishPresets = Object.freeze([
    { id: "obsidian",  label: "Obsidian Pearl",     category: "Metallic", rgb: [0.11, 0.12, 0.15], rough: 0.14, metal: 0.88 },
    { id: "titanium",  label: "Liquid Titanium",    category: "Metallic", rgb: [0.56, 0.60, 0.66], rough: 0.16, metal: 0.92 },
    { id: "glacier",   label: "Glacier Chalk",      category: "Gloss",    rgb: [0.85, 0.88, 0.92], rough: 0.12, metal: 0.28 },
    { id: "midnight",  label: "Midnight Sapphire",  category: "Metallic", rgb: [0.12, 0.25, 0.48], rough: 0.14, metal: 0.85 },
    { id: "ember",     label: "Ember Corsa",        category: "Tricoat",  rgb: [0.76, 0.17, 0.14], rough: 0.13, metal: 0.72 },
    { id: "copper",    label: "Satin Copper",       category: "Satin",    rgb: [0.68, 0.36, 0.20], rough: 0.34, metal: 0.82 },
    { id: "sage",      label: "Tactical Olive",     category: "Matte",    rgb: [0.22, 0.30, 0.26], rough: 0.38, metal: 0.45 },
    { id: "emerald",   label: "British Emerald",    category: "Metallic", rgb: [0.09, 0.30, 0.22], rough: 0.14, metal: 0.86 },
]);

export const AccentPaletteSwatches = Object.freeze([
    { label: "Ice Cyan",    rgb: [0.22, 0.82, 0.98], hex: "#38d1fa" },
    { label: "Silver Mist", rgb: [0.82, 0.86, 0.94], hex: "#d1dcf0" },
    { label: "Ember Gold",  rgb: [0.96, 0.62, 0.22], hex: "#f59e38" },
    { label: "Expedition",  rgb: [0.18, 0.86, 0.62], hex: "#2edba0" },
    { label: "Crimson",     rgb: [0.96, 0.28, 0.36], hex: "#f5475c" },
]);

export const CoreApplicationList = Object.freeze([
    { id: "vehicle",    title: "Vehicle",     subtitle: "Configure & OTA", badge: "SYS", color: "#38bdf8" },
    { id: "navigation", title: "Navigation",  subtitle: "Route & Charging", badge: "NAV", color: "#34d399" },
    { id: "messaging",  title: "Messaging",   subtitle: "Cabin Comms",      badge: "MSG", color: "#3b82f6" },
    { id: "games",      title: "Game Centre", subtitle: "3D Arcade",        badge: "PLY", color: "#f97316" },
    { id: "market",     title: "Play Store",  subtitle: "App Catalog",      badge: "APP", color: "#a855f7" },
    { id: "feed",       title: "Feed",        subtitle: "Digital Magazine", badge: "MAG", color: "#ec4899" },
    { id: "display",    title: "Display",     subtitle: "OS & Particles",   badge: "HUD", color: "#eab308" },
]);

export const MarketInstallableCatalog = Object.freeze([
    {
        id: "tracktimer",
        title: "Apex Lap Timer",
        developer: "Frontier Motorsport",
        category: "Driving",
        rating: "4.9",
        sizeMb: "48 MB",
        color: "#ef4444",
        summary: "100 Hz GPS sector splits, G-force friction circle & thermal brake fade prediction.",
        installedByDefault: false,
    },
    {
        id: "chargegrid",
        title: "ChargeGrid Pro",
        developer: "VoltMesh Network",
        category: "Utilities",
        rating: "4.8",
        sizeMb: "34 MB",
        color: "#22c55e",
        summary: "Real-time 350 kW stall availability, preconditioning trigger & tariff optimizer.",
        installedByDefault: false,
    },
    {
        id: "sentryvault",
        title: "Sentry Vault",
        developer: "OpticShield Lab",
        category: "Utilities",
        rating: "4.7",
        sizeMb: "62 MB",
        color: "#06b6d4",
        summary: "360-degree proximity clip timeline with automatic ultrasonic trigger indexing.",
        installedByDefault: true,
    },
    {
        id: "trailatlas",
        title: "Trail Atlas 3D",
        developer: "TopoVector",
        category: "Driving",
        rating: "4.9",
        sizeMb: "118 MB",
        color: "#f59e0b",
        summary: "Offline LiDAR elevation contours, wade-depth logs & incline route planner.",
        installedByDefault: false,
    },
    {
        id: "zenithsky",
        title: "Weather Radar",
        developer: "Atmos Lab",
        category: "Utilities",
        rating: "4.6",
        sizeMb: "29 MB",
        color: "#60a5fa",
        summary: "Live barometric pressure, solar UV tracking & crosswind corridor alerts.",
        installedByDefault: true,
    },
    {
        id: "driftcoach",
        title: "Slip Angle Coach",
        developer: "Dynamics Guild",
        category: "Games",
        rating: "4.8",
        sizeMb: "54 MB",
        color: "#fb7185",
        summary: "Real-time torque split coaching and rear-axle yaw stability telemetry.",
        installedByDefault: false,
    },
]);

export const MagazineIssueArticles = Object.freeze([
    {
        id: "aero-sculpt",
        category: "Engineering",
        issueTag: "ISSUE 14  //  COVER STORY",
        title: "Sculpting Laminar Air: Inside the 0.19 Cd Active Underbody",
        dek: "How active ride-height mapping and micro-vortex strakes turn highway airflow into range.",
        author: "Elena Vance",
        readTime: "6 min read",
        accent: "#38d1fa",
        metrics: [
            { label: "Drag Coeff", caption: "0.192 Cd" },
            { label: "Downforce", caption: "185 kg @ 200" },
            { label: "Range Gain", caption: "+48 km" },
        ],
        paragraphs: [
            "Modern electric grand tourers face a quiet paradox: batteries are denser than ever, yet high-speed aerodynamic drag still governs real-world touring range above 110 km/h.",
            "By pairing continuous air-suspension height scheduling with active underfloor Venturi channels, the chassis drops 22 mm smoothly above 95 km/h—sealing the wheel-arch wake without sacrificing urban speed-bump clearance.",
            "Inside the cockpit OS, real-time slipstream telemetry visualizes pressure gradients directly over the wireframe shell, transforming invisible physics into calm driver confidence."
        ],
    },
    {
        id: "solid-state-800v",
        category: "Telemetry",
        issueTag: "POWERTRAIN BRIEF",
        title: "Silicon Carbide Inverters & Thermal Equilibrium at 350 kW",
        dek: "Holding peak charge curves through alpine ascents without cabin noise.",
        author: "Marcus Chen",
        readTime: "4 min read",
        accent: "#2edba0",
        metrics: [
            { label: "Architecture", caption: "860 V" },
            { label: "10-80% Charge", caption: "14.5 min" },
            { label: "Cell Delta", caption: "1.4 C" },
        ],
        paragraphs: [
            "Sustained high-rate charging demands predictive thermal routing miles before the vehicle reaches the pedestal. Navigation waypoints automatically prime coolant loops while maintaining whisper-quiet cabin acoustics.",
            "Our unified firmware stack updates inverter switching maps over the air, unlocking an extra 4% regeneration efficiency on cold-morning descents."
        ],
    },
    {
        id: "monolith-hmi",
        category: "Design",
        issueTag: "INTERFACE CRAFT",
        title: "Zero-Glare Obsidian: Designing Calm Automotive Typography",
        dek: "Why matte #131418 surfaces and 1px hairlines reduce night-drive eye fatigue by 38%.",
        author: "Sora Takahashi",
        readTime: "5 min read",
        accent: "#d1dcf0",
        metrics: [
            { label: "Contrast Ratio", caption: "11.4 : 1" },
            { label: "Glance Time", caption: "0.42 sec" },
            { label: "Frame Pace", caption: "120 Hz" },
        ],
        paragraphs: [
            "Bright chrome and oversized gradients compete with the windshield at night. Inspired by precision aerospace instruments and monochrome dark-mode mobile shells, matte obsidian layers anchor attention on motion and distance.",
            "Whether running the Aero telemetry rail, Monolith architectural bento cards, or Terra tactical clinometers, every core vehicle control stays anchored within a single thumb sweep."
        ],
    },
    {
        id: "terra-articulation",
        category: "Overland",
        issueTag: "FIELD DISPATCH",
        title: "Portal Clearance & Independent Quad-Corner Torque Vectoring",
        dek: "Crossing loose slate ledges at 22 degrees of roll with millimeter wheel control.",
        author: "Kieran Brooks",
        readTime: "7 min read",
        accent: "#f59e38",
        metrics: [
            { label: "Max Lift", caption: "+55 mm" },
            { label: "Wade Depth", caption: "900 mm" },
            { label: "Approach", caption: "34.5 deg" },
        ],
        paragraphs: [
            "Mechanical differential locks react after slip begins; tri-motor torque vectoring anticipates traction loss using steering angle, wheel-load sensors, and forward LiDAR elevation meshes.",
            "In Expedition OS, dual pitch and roll clinometers frame the live 3D chassis so drivers read crest angles effortlessly."
        ],
    },
]);

export const NavigationDestinations = Object.freeze([
    {
        id: "alpine",
        title: "Alpine Pass E35",
        subtitle: "Scenic Mountain Corridor  |  Elevation 2,140 m",
        distanceKm: 28.4,
        etaMin: 24,
        chargeAtArrivalPct: 68,
        waypoints: [[0.14, 0.78], [0.28, 0.66], [0.42, 0.56], [0.56, 0.40], [0.72, 0.28], [0.86, 0.18]],
        turns: [
            { instruction: "Keep right onto Ridge Ascent Pkwy", dist: "420 m", icon: "right" },
            { instruction: "Hairpin left at Panorama Overlook", dist: "3.8 km", icon: "left" },
            { instruction: "Arrive at Alpine Pass Summit", dist: "28.4 km", icon: "pin" },
        ],
    },
    {
        id: "supercharger",
        title: "VoltHub 350kW Plaza",
        subtitle: "12 / 14 Stalls Open  |  Auto-Preconditioning Active",
        distanceKm: 11.2,
        etaMin: 11,
        chargeAtArrivalPct: 74,
        waypoints: [[0.16, 0.74], [0.32, 0.70], [0.48, 0.54], [0.64, 0.50], [0.80, 0.36]],
        turns: [
            { instruction: "Merge onto Coastal Express Lane", dist: "650 m", icon: "straight" },
            { instruction: "Exit 14B toward Harbor Energy Hub", dist: "4.2 km", icon: "right" },
            { instruction: "Bay 04 reserved ahead on left", dist: "11.2 km", icon: "pin" },
        ],
    },
    {
        id: "campus",
        title: "Frontier Design Lab",
        subtitle: "North Gate Valet  |  Covered Garage B2",
        distanceKm: 16.8,
        etaMin: 17,
        chargeAtArrivalPct: 71,
        waypoints: [[0.18, 0.80], [0.24, 0.58], [0.46, 0.48], [0.68, 0.38], [0.78, 0.22]],
        turns: [
            { instruction: "Turn left at Meridian Boulevard", dist: "290 m", icon: "left" },
            { instruction: "Continue straight through Tunnel 2", dist: "6.4 km", icon: "straight" },
            { instruction: "Enter Frontier Design Lab North", dist: "16.8 km", icon: "pin" },
        ],
    },
]);

export class VehicleTelemetryKernel
{
    constructor()
    {
        this.activeCarId = "coupe";
        this.activeAppId = "home";
        this.homePageIndex = 0; // 0 = Main Home + App Grid, 1 = Extended Apps & Quick Utilities
        this.openFolderId = null; // For Monolith grouped app folder modal
        this.launcherOpen = false;
        this.controlDrawerOpen = false;
        this.lockMode = "unlocked"; // "unlocked" | "locked" | "screensaver"
        this.elapsedSec = 0.0;

        // Shared vehicle controls (identical across all 3 cars & OSes)
        this.gear = "P";
        this.driveProfile = "Sport";
        this.speedKph = 0.0;
        this.targetCruiseKph = 0.0;
        this.rpm = 0.0;
        this.powerKw = 0.0;
        this.torqueNm = 0.0;
        this.batteryPct = 78.0;
        this.rangeKm = 486.0;

        this.headlampMode = 2; // 0=Off, 1=Low, 2=Matrix, 3=Laser
        this.amberDrl = true;
        this.welcomeCarpet = true;
        this.doorsLocked = false;
        this.frunkOpen = false;
        this.tailgateOpen = false;
        this.windowsOpen01 = 0.0;
        this.honkPulseSec = 0.0;
        this.summonActive = false;

        this.rideHeightMm = -18;
        this.suspensionHeaveM = -0.018;
        this.suspensionVel = 0.0;
        this.bounceDemo = false;

        this.paintIndex = 0;
        this.prevPaintIndex = 0;
        this.paintWaveActive = false;
        this.paintWaveRadius = 6.5;
        this.paintWaveOrigin = [0.25, 0.35, 0.88];

        this.xrayEnabled = false;
        this.xrayCutawayX = 0.45;
        this.xraySweepDir = 1.0;
        this.parktronicActive = true;
        this.overheadView = false;

        this.frontSteerDeg = 0.0;
        this.rearSteerDeg = 0.0;
        this.pitchDeg = 0.4;
        this.rollDeg = -0.3;
        this.headingDeg = 117.0;

        this.tyreBar = [2.5, 2.5, 2.5, 2.5];
        this.tyreTempC = [36, 37, 35, 36];
        this.tyreTreadMm = [6.8, 6.7, 6.4, 6.5];
        this.selectedTyreIndex = 0;

        this.driverTempC = 21.5;
        this.passengerTempC = 22.0;
        this.fanLevel = 3;
        this.driverSeatHeat = 1;
        this.passengerSeatHeat = 0;
        this.defrostActive = false;

        this.accentIndex = 0;
        this.brightness01 = 0.94;
        this.particleIntensity01 = 0.82;
        this.vehicleSubTab = "paint"; // "paint" | "lighting" | "suspension" | "doors" | "xray" | "ota"

        // Camera orbit offsets controlled by pointer drag
        this.orbitYawOffset = 0.0;
        this.orbitPitchOffset = 0.0;
        this.orbitZoomOffset = 0.0;

        // OTA Firmware Update lifecycle
        this.ota = {
            currentVersion: "4.8.2-RL",
            availableVersion: "4.9.0-HYPER",
            phase: "available", // "available" | "downloading" | "verifying" | "installing" | "upToDate"
            progress01: 0.0,
            lastCheckedText: "Checked 2 min ago",
            releaseHighlights: [
                "Matrix Headlamp adaptive beam curve refinement (+14% cornering throw)",
                "800V Silicon-Carbide inverter cold-soak regen (+4.2% efficiency)",
                "Air Suspension frequency-selective damper map v3.2",
                "Parktronic 12-sonar close-range arc filtering (< 35 cm)",
            ],
            modules: [
                { name: "Powertrain & Inverter ECU", version: "v4.8.2", nextVersion: "v4.9.0" },
                { name: "Air Suspension & Steer", version: "v3.1.9", nextVersion: "v3.2.4" },
                { name: "Matrix Lighting Stack", version: "v2.4.0", nextVersion: "v2.5.1" },
                { name: "ADAS & Ultrasonic Ring", version: "v6.0.4", nextVersion: "v6.1.0" },
            ],
        };

        // App-level interactive datasets
        this.installedAppIds = new Set(
            MarketInstallableCatalog.filter((a) => a.installedByDefault).map((a) => a.id)
        );
        this.marketDownloading = {}; // appId -> progress01
        this.marketCategory = "All";
        this.marketSearchQuery = "";
        this.selectedMarketAppId = "tracktimer";

        this.navRouteIndex = 0;
        this.navZoom = 1.0;
        this.navPanX = 0.0;
        this.navPanY = 0.0;
        this.navPerspective3D = true;
        this.navActiveGuidance = true;

        this.feedCategory = "All";
        this.selectedArticleId = MagazineIssueArticles[0].id;
        this.readerOpen = false;
        this.savedArticleIds = new Set(["monolith-hmi"]);

        this.activeThreadId = "alamos";
        this.chatThreads = [
            {
                id: "alamos",
                sender: "Elena Vance",
                role: "Design Lead",
                avatarColor: "#38bdf8",
                unread: 2,
                messages: [
                    { fromMe: false, time: "10:14", text: "Test loop telemetry looks spotless. Are you bringing the GT Coupe up to Alpine Pass?" },
                    { fromMe: true,  time: "10:16", text: "Heading out shortly — just staged the 4.9.0 OTA calibration." },
                    { fromMe: false, time: "10:21", text: "Perfect. North pad is unlocked whenever you arrive." },
                ],
            },
            {
                id: "service",
                sender: "Frontier Concierge",
                role: "Vehicle Telemetry",
                avatarColor: "#2edba0",
                unread: 0,
                messages: [
                    { fromMe: false, time: "09:05", text: "All four TPMS sensors calibrated at 2.5 bar. Battery pack preconditioning ready." },
                ],
            },
            {
                id: "marcus",
                sender: "Marcus Chen",
                role: "Powertrain Eng",
                avatarColor: "#f59e38",
                unread: 1,
                messages: [
                    { fromMe: false, time: "Yesterday", text: "Try Sport mode with -25 mm drop through the lower switchbacks — rear steer is set to 4.5 deg." },
                ],
            },
        ];

        this.selectedGameId = "runner";
        this.gameHighScores = { runner: 1420, drift: 880, park: 96 };
        this.telemetryHistory = [];
    }

    selectVehicleProfile(carId)
    {
        const profile = VehicleProfileCatalog[carId];
        if (!profile) return;
        this.activeCarId = carId;
        this.paintIndex = profile.defaultPaintIndex;
        this.prevPaintIndex = profile.defaultPaintIndex;
        this.accentIndex = profile.defaultAccentIndex;
        this.rideHeightMm = profile.defaultRideHeightMm;
        this.driveProfile = profile.defaultDriveProfile;
        this.rangeKm = profile.baseRangeKm;
        this.orbitYawOffset = 0.0;
        this.orbitPitchOffset = 0.0;
        this.orbitZoomOffset = 0.0;
    }

    getActiveProfile()
    {
        return VehicleProfileCatalog[this.activeCarId] ?? VehicleProfileCatalog.coupe;
    }

    getActiveAccent()
    {
        return AccentPaletteSwatches[this.accentIndex % AccentPaletteSwatches.length];
    }

    getActivePaint()
    {
        return PaintFinishPresets[this.paintIndex % PaintFinishPresets.length];
    }

    setGear(nextGear)
    {
        this.gear = nextGear;
        if (nextGear === "P")
        {
            this.targetCruiseKph = 0.0;
        }
        else if (nextGear === "N")
        {
            this.targetCruiseKph = 0.0;
        }
        else if (nextGear === "R")
        {
            this.targetCruiseKph = 14.0;
        }
        else if (nextGear === "D")
        {
            this.targetCruiseKph = this.driveProfile === "Sport" || this.driveProfile === "Track" ? 92.0 : 68.0;
        }
    }

    setDriveProfile(profileName)
    {
        this.driveProfile = profileName;
        if (profileName === "Eco") this.rideHeightMm = -8;
        else if (profileName === "Comfort") this.rideHeightMm = 0;
        else if (profileName === "Sport") this.rideHeightMm = -22;
        else if (profileName === "Track") this.rideHeightMm = -38;
        else if (profileName === "Offroad") this.rideHeightMm = 42;

        if (this.gear === "D")
        {
            this.targetCruiseKph = profileName === "Track" ? 136.0 : (profileName === "Sport" ? 96.0 : 68.0);
        }
    }

    applyPaintPreset(index, origin3D = null)
    {
        const nextIdx = ((index % PaintFinishPresets.length) + PaintFinishPresets.length) % PaintFinishPresets.length;
        this.prevPaintIndex = this.paintIndex;
        this.paintIndex = nextIdx;
        this.paintWaveOrigin = origin3D ?? [0.35, 0.38, 0.90];
        this.paintWaveRadius = 0.06;
        this.paintWaveActive = true;
    }

    triggerOtaUpdate()
    {
        if (this.ota.phase === "available")
        {
            this.ota.phase = "downloading";
            this.ota.progress01 = 0.0;
        }
        else if (this.ota.phase === "upToDate")
        {
            this.ota.lastCheckedText = "Verified just now";
        }
    }

    installMarketApp(appId)
    {
        if (this.installedAppIds.has(appId) || this.marketDownloading[appId] !== undefined) return;
        this.marketDownloading[appId] = 0.02;
    }

    uninstallMarketApp(appId)
    {
        this.installedAppIds.delete(appId);
        delete this.marketDownloading[appId];
    }

    sendChatMessage(threadId, text)
    {
        const trimmed = (text ?? "").trim();
        if (!trimmed) return;
        const thread = this.chatThreads.find((t) => t.id === threadId);
        if (!thread) return;
        const now = new Date();
        const hh = String(now.getHours()).padStart(2, "0");
        const mm = String(now.getMinutes()).padStart(2, "0");
        thread.messages.push({ fromMe: true, time: `${hh}:${mm}`, text: trimmed });
        thread.unread = 0;
    }

    step(dtSec)
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.elapsedSec += dt;

        // Speed & powertrain simulation
        const profile = this.getActiveProfile();
        const speedBlend = 1.0 - Math.exp(-dt * 2.4);
        const desiredSpeed = this.summonActive ? 8.0 : this.targetCruiseKph;
        this.speedKph += (desiredSpeed - this.speedKph) * speedBlend;
        if (Math.abs(this.speedKph) < 0.05 && desiredSpeed === 0) this.speedKph = 0.0;

        const targetRpm = this.gear === "P" ? 0.0 : (this.gear === "N" ? 760.0 : Math.min(7600, 950 + this.speedKph * 46.0));
        this.rpm += (targetRpm - this.rpm) * (1.0 - Math.exp(-dt * 5.0));

        const loadFrac = Math.min(1.0, this.speedKph / 145.0);
        this.powerKw = this.gear === "P" ? 1.4 : profile.peakPowerKw * (0.06 + 0.72 * loadFrac * loadFrac);
        this.torqueNm = this.gear === "P" ? 0.0 : profile.peakTorqueNm * (0.14 + 0.65 * Math.sin(loadFrac * Math.PI * 0.75));
        this.rangeKm = Math.max(120, Math.round((profile.baseRangeKm * (this.batteryPct / 78.0)) - (this.driverTempC - 21) * 1.4));

        // Dynamic pitch/roll when driving or in offroad mode
        if (this.gear === "D" || this.gear === "R")
        {
            this.pitchDeg = 0.4 + Math.sin(this.elapsedSec * 1.3) * 0.9;
            this.rollDeg = Math.cos(this.elapsedSec * 0.9) * (this.activeCarId === "tourer" ? 4.2 : 1.6);
            this.headingDeg = (this.headingDeg + dt * 2.5) % 360.0;
        }
        else
        {
            const basePitch = this.activeCarId === "tourer" ? -2.8 : 0.3;
            const baseRoll = this.activeCarId === "tourer" ? -2.2 : -0.2;
            this.pitchDeg += (basePitch - this.pitchDeg) * Math.min(1, dt * 4);
            this.rollDeg += (baseRoll - this.rollDeg) * Math.min(1, dt * 4);
        }

        // Air suspension spring physics
        const targetHeave = this.bounceDemo
            ? (this.rideHeightMm * 0.001) + Math.sin(this.elapsedSec * 5.8) * 0.048
            : (this.rideHeightMm * 0.001);
        const accel = (targetHeave - this.suspensionHeaveM) * 44.0 - this.suspensionVel * 8.2;
        this.suspensionVel += accel * dt;
        this.suspensionHeaveM += this.suspensionVel * dt;

        // Paint splash wave propagation
        if (this.paintWaveActive)
        {
            this.paintWaveRadius += dt * 4.8;
            if (this.paintWaveRadius > 6.2)
            {
                this.paintWaveActive = false;
                this.prevPaintIndex = this.paintIndex;
            }
        }

        // X-Ray scanline gentle sweep
        if (this.xrayEnabled)
        {
            this.xrayCutawayX += this.xraySweepDir * dt * 0.65;
            if (this.xrayCutawayX > 2.2) { this.xrayCutawayX = 2.2; this.xraySweepDir = -1.0; }
            if (this.xrayCutawayX < -2.2) { this.xrayCutawayX = -2.2; this.xraySweepDir = 1.0; }
        }

        if (this.honkPulseSec > 0.0)
        {
            this.honkPulseSec = Math.max(0.0, this.honkPulseSec - dt);
        }

        // OTA update progression
        if (this.ota.phase === "downloading")
        {
            this.ota.progress01 += dt * 0.32;
            if (this.ota.progress01 >= 1.0) { this.ota.phase = "verifying"; this.ota.progress01 = 0.0; }
        }
        else if (this.ota.phase === "verifying")
        {
            this.ota.progress01 += dt * 0.55;
            if (this.ota.progress01 >= 1.0) { this.ota.phase = "installing"; this.ota.progress01 = 0.0; }
        }
        else if (this.ota.phase === "installing")
        {
            this.ota.progress01 += dt * 0.28;
            if (this.ota.progress01 >= 1.0)
            {
                this.ota.phase = "upToDate";
                this.ota.progress01 = 1.0;
                this.ota.currentVersion = this.ota.availableVersion;
                this.ota.lastCheckedText = "Updated just now";
                for (const m of this.ota.modules) m.version = m.nextVersion;
            }
        }

        // Play Store downloads
        for (const appId of Object.keys(this.marketDownloading))
        {
            this.marketDownloading[appId] += dt * 0.52;
            if (this.marketDownloading[appId] >= 1.0)
            {
                delete this.marketDownloading[appId];
                this.installedAppIds.add(appId);
            }
        }
    }
}
