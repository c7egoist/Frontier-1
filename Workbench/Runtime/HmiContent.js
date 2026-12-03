/*============================================================================================================================================
                                                         HMICONTENT.JS
============================================================================================================================================*/
// Local offline-first content for the vehicle HMI. No remote account or broadcast service is implied.

export const HmiApplications = [
    { id: "home",         name: "Home",             icon: "fa-house",             tone: "tone-dark"   },
    { id: "vehicle",      name: "Vehicle",          icon: "fa-car-side",          tone: "tone-orange" },
    { id: "configurator", name: "Car configurator", icon: "fa-palette",           tone: "tone-purple" },
    { id: "navigation",   name: "Navigation",       icon: "fa-location-arrow",    tone: "tone-blue"   },
    { id: "radio",        name: "Radio",            icon: "fa-radio",             tone: "tone-red"    },
    { id: "climate",      name: "Climate",          icon: "fa-fan",               tone: "tone-cyan"   },
    { id: "feed",         name: "Discover",         icon: "fa-newspaper",         tone: "tone-yellow" },
    { id: "games",        name: "Game Center",      icon: "fa-gamepad",           tone: "tone-green"  },
    { id: "store",        name: "App Store",        icon: "fa-bag-shopping",      tone: "tone-blue"   },
    { id: "chat",         name: "Chat",             icon: "fa-message",           tone: "tone-teal"   },
    { id: "profile",      name: "Driver profile",   icon: "fa-user",              tone: "tone-slate"  },
    { id: "settings",     name: "Settings",         icon: "fa-gear",              tone: "tone-slate"  },
    { id: "feed",         name: "Owner's guide",    icon: "fa-book-open",         tone: "tone-lime", key: "manual" },
];

export const RadioStations = [
    { frequency: "94.7", name: "Frontier FM", genre: "Electronic · Night drive", title: "After Hours", artist: "Aurora Skyline" },
    { frequency: "101.2", name: "City Pulse", genre: "Urban · Alternative", title: "Streetlight Poetry", artist: "The Weekend Run" },
    { frequency: "88.4", name: "Coast Radio", genre: "Chill · Downtempo", title: "Ocean Avenue", artist: "Sundays" },
    { frequency: "105.8", name: "Apex Audio", genre: "Garage · Club", title: "Redline Reverie", artist: "Vector Club" },
    { frequency: "91.3", name: "Road Journal", genre: "Culture · Spoken word", title: "The Future of Driving", artist: "Frontier Editorial" },
];

export const MagazineArticles = [
    {
        id: "calm-cockpit",
        title: "The calm cockpit: technology that knows when to disappear",
        tag: "Interface",
        minutes: 5,
        image: "Workbench/Assets/Magazine/CockpitDesign.jpg",
        summary: "A closer look at the visual language behind Frontier Drive OS, from glanceable telemetry to the restrained center stack.",
        body: [
            "The best automotive interface is not the one with the most information. It is the one that makes the right information feel inevitable. Frontier Drive OS separates immediate driving data from the slower rhythm of media, discovery, and communication.",
            "Color has a specific job. Amber identifies action and direction, cyan describes the cabin and vehicle systems, while green confirms a safe, connected state. Large touch targets sit where a driver naturally expects them, with destructive actions kept away from primary controls.",
            "The Control Integrator remains a real three-dimensional object throughout the experience. Paint, camera position, drive settings, and telemetry belong to the same vehicle model rather than a collection of disconnected product images.",
        ],
    },
    {
        id: "digital-twin",
        title: "Control Integrator: every system, one digital twin",
        tag: "Engineering",
        minutes: 8,
        image: "Workbench/Assets/Magazine/VehicleSystems.jpg",
        summary: "Body, powertrain, tires, and driver inputs come together in one live vehicle model built for more than a showroom.",
        body: [
            "A configurator normally ends when the drive begins. The Control Integrator starts with the opposite premise: the same vehicle should persist from design to driving. Its body geometry, wheels, cockpit, powertrain readings, and driver inputs share one continuous simulation.",
            "That connection changes the role of the center display. Vehicle pages can show live corner temperatures and pressures, drive profiles can alter the simulator, and the 3D view can move from an exterior orbit to the driver's seat without replacing the underlying asset.",
            "The result is not merely a prettier configuration tool. It is a coherent vehicle surface where design choices, instrumentation, and control remain intelligible as one system.",
        ],
    },
    {
        id: "continuous-ecosystem",
        title: "Your car, your apps, one continuous ecosystem",
        tag: "Software",
        minutes: 4,
        image: "Workbench/Assets/Magazine/MobileEcosystem.jpg",
        summary: "What automotive platforms can learn from mobile icon design without turning the windshield into a phone.",
        body: [
            "Familiarity reduces friction. Rounded application icons, a predictable dock, quick settings, and a searchable app drawer make a new vehicle interface understandable before it is explained.",
            "A car is not a phone, however. Applications must respect a stationary-versus-driving boundary, controls must remain legible at a glance, and passenger entertainment should never compete with essential vehicle information.",
            "Frontier's approach is to borrow the familiar mobile structure and then tune every surface for the cabin: landscape layouts, restrained motion, offline-first content, and direct access back to the vehicle.",
        ],
    },
];

export const StoreCatalog = [
    { id: "apex",    name: "Apex Runner",     developer: "Frontier Play",     icon: "fa-gamepad",          tone: "tone-orange", rating: "4.9", size: "18 MB", target: "games",      description: "A three-lane reaction racer built for parked-car play, with local scores and touch controls." },
    { id: "route",   name: "Route+",          developer: "Northstar Maps",    icon: "fa-map-location-dot", tone: "tone-blue",   rating: "4.8", size: "42 MB", target: "navigation", description: "Saved destinations, scenic route preferences, and a clean offline-ready navigation workflow." },
    { id: "themes",  name: "Ambient Themes",  developer: "Frontier Studio",   icon: "fa-palette",          tone: "tone-purple", rating: "4.7", size: "9 MB",  target: "settings",   description: "Coordinated accent colors, display brightness controls, and a calmer nighttime cabin." },
    { id: "podcast", name: "Podcast Box",     developer: "Open Road Audio",   icon: "fa-headphones",       tone: "tone-red",    rating: "4.6", size: "24 MB", target: "radio",      description: "A spoken-word shelf inside Radio with a familiar queue, progress, and playback controls." },
    { id: "charge",  name: "Charge Scout",    developer: "Volt Ways",         icon: "fa-bolt",             tone: "tone-green",  rating: "4.8", size: "31 MB", target: "navigation", description: "Add charging stops to your saved places and keep range visible while planning a journey." },
    { id: "cinema",  name: "Cabin Cinema",    developer: "Frontier Media",    icon: "fa-video",            tone: "tone-pink",   rating: "4.5", size: "56 MB", target: "feed",       description: "Passenger-first editorial and video discovery with a dedicated parked entertainment entry point." },
];

export const ChatContacts = [
    { id: "madison", name: "Madison Jones", initials: "MJ", color: "#9a6273", status: "Online", preview: "The charging spot is free now.", time: "10:18" },
    { id: "miguel",  name: "Miguel Cohen",  initials: "MC", color: "#52758d", status: "Online", preview: "That coastal route was unreal.", time: "09:42" },
    { id: "alamos",  name: "Alamos Apartment", initials: "AA", color: "#716383", status: "3 participants", preview: "Dinner after your drive?", time: "08:56" },
    { id: "care",    name: "Frontier Care", initials: "FC", color: "#477665", status: "Vehicle support", preview: "Your software is up to date.", time: "Tue" },
];

export const InitialChatMessages = {
    madison: [
        { mine: false, text: "Morning! Are you still taking the long way down the coast?", time: "10:12" },
        { mine: true,  text: "Yes — leaving in about twenty minutes. The car is almost ready.", time: "10:15" },
        { mine: false, text: "Perfect. The charging spot by the studio is free now.", time: "10:18" },
    ],
    miguel: [
        { mine: false, text: "That coastal route was unreal. Send me the saved drive when you get a chance.", time: "09:42" },
        { mine: true,  text: "Will do. The sunset section after the ridge is the best part.", time: "09:44" },
    ],
    alamos: [
        { mine: false, text: "Dinner after your drive? We are thinking of the usual place at eight.", time: "08:56" },
        { mine: true,  text: "Count me in. I will share my ETA when I leave.", time: "09:02" },
    ],
    care: [
        { mine: false, text: "Frontier Drive OS 26.12 is installed. Your vehicle is up to date.", time: "Tue" },
        { mine: false, text: "Next scheduled inspection: 4,800 km or 18 weeks.", time: "Tue" },
    ],
};

export const InitialNotifications = [
    { icon: "fa-circle-check", title: "Vehicle ready", text: "All systems checked. Cabin is preconditioned to 21°C.", time: "2 min ago" },
    { icon: "fa-location-arrow", title: "Route downloaded", text: "Chapman's Peak scenic route is available offline.", time: "18 min ago" },
    { icon: "fa-message", title: "Madison Jones", text: "The charging spot by the studio is free now.", time: "24 min ago" },
];
