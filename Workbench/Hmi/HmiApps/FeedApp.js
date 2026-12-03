/*============================================================================================================================================*/
/*                                                      FEEDAPP.JS                                                                          */
/*============================================================================================================================================*/
// 🧩 Feed / magazine app: hero feature + article grid, category chips, full article reader with like / bookmark /
//    share, all persisted. Imagery comes from the repository's own Exhibits renders.

import { Hmi } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";

const StorageKey = "frontier-hmi:feed";

const Articles = Object.freeze([
    {
        id: "perception", category: "Technology", kicker: "HMI · Perception",
        title: "Inside the GT's perception stack: from 2 924 body faces to a live sensor model",
        excerpt: "The HMI's three camera panels do more than look good. Here is how the shaded, LiDAR and zone views are built from one shared vehicle model.",
        image: "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Cockpit_HMI_HUD_Showcase.png",
        author: "Frontier Engineering", date: "28 Nov 2026", readingMinutes: 6,
        body: [
            "Every view in the Vehicle and Perception apps is driven by the same ControlVehicle body: 2 924 triangles tagged with material families — paint, glass, canopy, aero, brightwork, headlamps and tail lamps. The tag is the trick. Because each triangle knows what it is, one renderer can repaint the car for the Configurator, tint the glass, light the lamps and draw the x-ray without ever re-meshing anything.",
            "The LiDAR panel is the clearest example. The renderer simply switches from triangles to points: every face becomes a sample at its centroid, coloured blue and brightened by height, while a sweep line travels the length of the car the way a spinning sensor head would. The result is a point cloud that is faithful to the real body surface instead of a decorative scatter.",
            "Zone tracking takes the opposite approach. The shaded car stays in place, but the fragment shader adds a blue band across the hood height and both front corners — the regions the collision-warning tracker is allowed to highlight. Toggle the feature off in Settings and the zones disappear; the camera view does not change at all, which is exactly the point: the layer is a perception overlay, not a different picture.",
            "None of this is a render lie. If a sensor layer is muted, the panel says so. If the point count is 2 924, it says that too. An HMI that is honest about what it sees is an HMI you can trust on the R21 at 120 km/h.",
        ],
    },
    {
        id: "trackday", category: "Motorsport", kicker: "Track diary",
        title: "Track day at Zwartkops: tyre temperatures and the 254 kPa question",
        excerpt: "Our GT ran three sessions at Zwartkops. Here is what the corner TPMS cards told us about pressure, heat and the limits of a street tyre.",
        image: "../../Exhibits/Images/AutoSpace/studio-lobby-3-Hero34-VulkanGi.png",
        author: "Thabo Mokoena", date: "21 Nov 2026", readingMinutes: 5,
        body: [
            "Cold pressure was set at 254 kPa all round in the garage — the factory placard figure. By lap three the front-left card had climbed to 271 kPa and the tyre surface read 84 °C. That is a healthy street tyre at work: pressure rises with temperature, and the TPMS cards in the HMI track both numbers so you can see the relationship in real time.",
            "The rear axle told a different story. Rear pressures sat at 249 kPa while the surface temperature hit 93 °C — a sign the rears were sliding more than the fronts, heating the tread without heating the air cavity as much. A pressure bump of 10 kPa at the next pit stop settled the car under braking into the hairpin.",
            "What makes the HMI useful on a track day is the warning threshold. The corner cards turn amber outside 200–300 kPa, so a slow puncture or an over-heated set shows up before the lap timer does. Our fastest lap came on the session where all four corners stayed inside the band.",
            "The lesson is simple: the placard pressure is a starting point, not a religion. Read the corners, watch the temperatures, and adjust in small, recorded steps.",
        ],
    },
    {
        id: "goldenhour", category: "Travel", kicker: "Drive route",
        title: "Golden hour on the R511: a dusk loop out of Benoni",
        excerpt: "Forty minutes before sunset is the best time to drive the East Rand back roads. A route, a playlist and one very good sky.",
        image: "../../Exhibits/Images/Atmosphere/03-SunsetGoldenHourAndClouds.png",
        author: "Lerato Dlamini", date: "14 Nov 2026", readingMinutes: 4,
        body: [
            "Leave Benoni heading north on the R51 towards Benoni Lake, then cut west onto the R511 as the light goes long. The road rolls through small holdings and eucalyptus lines; the GT's adaptive cruise makes the 80 km/h sections effortless while the sun drops behind the smokestacks.",
            "The HMI's elevation chart is the quiet hero of this drive. The Highveld looks flat until you see the ridge lines stack up: a 60 m rise here, a dip there, and the barometric readout sliding from 84.2 to 83.6 kPa as you climb.",
            "Stop at the dam wall for ten minutes. The cabin's dual-zone climate matters more than you think at dusk — 25 °C for the driver, 26 °C for the passenger, pods angled up so the glass doesn't fog.",
            "Head home on the N12 with the lamps on. The tail lamps bloom red across the rear panel and the HUD lane carpet glows ahead. It is a loop you will drive again next week.",
        ],
    },
    {
        id: "paintlab", category: "Reviews", kicker: "Configurator",
        title: "Obsidian or Signal Orange? Our paint lab tests eight GT finishes",
        excerpt: "From Emerald Slate to Alpine White, we lived with every configurator option for a week and ranked them by gloss, grit and garage appeal.",
        image: "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Exterior_Drift_Smoke_HUD.png",
        author: "Alex Meridian", date: "7 Nov 2026", readingMinutes: 7,
        body: [
            "Emerald Slate is the factory default for a reason: deep, metallic and forgiving of dust. At 78 % gloss it shows the body's creases without broadcasting every fingerprint. It is the finish you forget to notice — until sunlight hits the rear haunch.",
            "Obsidian Black is the highest-gloss option at 92 %, and the most demanding. The HMI's studio lighting will show you every swirl; the real world shows you more. Alpine White, by contrast, is the easiest to live with and makes the centre-lock colour pop.",
            "Signal Orange is the one that gets photographed. Paired with Bronze 6 wheels and Race Orange centre-locks it is unapologetic. Bordeaux Red with Bright Chrome brightwork is the opposite — old-money grand tourer, and our editor's pick.",
            "Every option is priced in the Configurator and applies live to the 3D model, so you can compare gloss values side by side before the dealer writes the order. Our advice: choose the colour that makes you look back at the car in a parking lot.",
        ],
    },
    {
        id: "xray", category: "Technology", kicker: "HMI · X-Ray",
        title: "X-ray mode explained: reading your chassis in four orthographic views",
        excerpt: "Plan, underside, front and side — the Vehicle app's X-Ray tab draws every body edge in teal and every wheel edge in orange. Here is how to read it.",
        image: "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Portal_Hexagon_MultiWorld.png",
        author: "Frontier Engineering", date: "30 Oct 2026", readingMinutes: 5,
        body: [
            "The X-Ray tab uses an orthographic camera, which means there is no perspective: parallel lines stay parallel and the car's 6.2 m length reads true in every panel. That is the right projection for inspection, which is why engineering drawings use it.",
            "Edges are coloured by material family. Paint edges glow in bright teal; glass, canopy and aero edges are a dimmer teal so the silhouette leads the eye. Wheels are drawn in orange for one reason — they are the only parts that move relative to the body, and the colour says so at a glance.",
            "The plan view is the best place to check panel gaps and the aero package. The underside view shows the splitter and diffuser families that the camera never sees. The front elevation is where headlamp and tail-lamp geometry live.",
            "Tap any lamp in the Overview tab and it toggles for real: the emissive families are the same geometry you see as edges here. Nothing in the x-ray is a separate model — it is the car you drive, drawn differently.",
        ],
    },
    {
        id: "climate", category: "Ownership", kicker: "Cabin",
        title: "Cabin climate, pod by pod: the dual-zone logic in the GT",
        excerpt: "Two dials, six pod vents and a fan that actually listens. How the climate bar in the HMI maps to the hardware behind the dash.",
        image: "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Cockpit_Interior_PBR.png",
        author: "Frontier Engineering", date: "18 Oct 2026", readingMinutes: 4,
        body: [
            "The climate bar mirrors the physical console: a dial per zone, each with a half-degree temperature step and a shared fan level from 0 to 5. Change the driver side and the passenger side holds its own — unless you press Sync, which copies across.",
            "The two orange pods in the centre of the bar represent the vent doors. When the A/C compressor is on they glow; switch it off and they grey out, so the state of the hardware is visible at a glance rather than buried in a submenu.",
            "Seat heating is a three-level cycle for both front chairs, with a separate steering wheel heater for Highveld winter mornings. Rear defrost gets its own button because it draws real current and should be a deliberate act.",
            "Everything here is live telemetry. The fan level you set is the fan level the simulator runs, and the tiles on the home screen follow along. If an HMI control does not change a number somewhere, it should not exist.",
        ],
    },
    {
        id: "dawn", category: "Travel", kicker: "Drive route",
        title: "Dawn start: the highway, the HMI and a quiet 97.5 kPa",
        excerpt: "A 04:50 departure from Benoni to Johannesburg for a sunrise over the city — and what the vehicle screen reads at altitude.",
        image: "../../Exhibits/Images/Atmosphere/01-DawnAndTwilightSky.png",
        author: "Alex Meridian", date: "2 Oct 2026", readingMinutes: 3,
        body: [
            "The Highveld sits at roughly 1 600 m, which is why the barometric readout on the vehicle screen hovers near 84 kPa instead of the 101 kPa you would see at the coast. The number is not a glitch — it is the atmosphere telling you where you are.",
            "At dawn the road is empty and the lane carpet in the HUD is the only light for kilometres. The TPMS cards read cool and even; the elevation chart draws a lazy ridge as the N12 climbs towards the city.",
            "Sunrise over Johannesburg from the M1 ridge is the reward. Pull over at a lookout, leave the climate bar alone, and let the car idle while the sky does the work.",
        ],
    },
    {
        id: "service", category: "Ownership", kicker: "Ownership",
        title: "Service plan decoded: what a 15 000 km service really covers",
        excerpt: "Brake pads, cabin filter, HMI software and an alignment report. The dealer's checklist, explained in plain language.",
        image: "../../Exhibits/Images/AutoSpace/studio-lobby-2-Hero34-VulkanGi.png",
        author: "Service Desk · Frontier Benoni", date: "20 Sep 2026", readingMinutes: 5,
        body: [
            "Every 15 000 km the GT gets an oil and filter change, a brake inspection with pad measurements, tyre rotation and a cabin filter replacement. The service also includes the HMI software update — the same build that drives the Perception and Vehicle apps.",
            "Ask for the alignment report. The GT's front toe settings change how the steering feels at highway speed, and the printout is your record if the car ever pulls after a pothole on the R21.",
            "The lane-assist camera calibration is worth doing at the same time if the warning has appeared on the instrument cluster. It takes twenty minutes on the sensor aligner and restores the tracker's confidence.",
            "Book through the Service Desk chat thread: you get a slot confirmation, a courtesy car and a reminder to bring both key fobs. The whole visit fits in a morning.",
        ],
    },
]);

const Categories = ["All", "Technology", "Reviews", "Travel", "Motorsport", "Ownership"];

function loadPreferences()
{
    try { return JSON.parse(localStorage.getItem(StorageKey) ?? "null") ?? { liked: [], bookmarked: [] }; }
    catch { return { liked: [], bookmarked: [] }; }
}

function savePreferences(preferences)
{
    try { localStorage.setItem(StorageKey, JSON.stringify(preferences)); } catch { /* ignore */ }
}

function mount(host)
{
    const preferences = loadPreferences();
    let category = "All";
    let openArticleId = null;

    const layout = el("div", { class: "feed-layout" });
    const topbar = el("div", { class: "hmi-app-header" }, icon("fa-newspaper"), el("span", { class: "hmi-app-title", text: "Frontier Drive" }), el("span", { class: "hmi-app-subtitle", text: "Magazine · Feed" }));
    const bookmarkBtn = el("button", { class: "hmi-btn small ghost", type: "button" }, icon("fa-bookmark"), el("span", { text: `${preferences.bookmarked.length}` }));
    bookmarkBtn.addEventListener("click", () => { category = category === "Bookmarked" ? "All" : "Bookmarked"; renderChips(); renderGrid(); });
    topbar.appendChild(el("div", { class: "hmi-app-header-right" }, bookmarkBtn));
    const chips = el("div", { class: "feed-cats" });
    const scroll = el("div", { class: "feed-scroll hmi-scroll" });
    const reader = el("div", { class: "feed-article", style: { display: "none" } });
    layout.append(topbar, chips, scroll, reader);
    host.appendChild(layout);

    function visibleArticles()
    {
        if (category === "Bookmarked") return Articles.filter((a) => preferences.bookmarked.includes(a.id));
        return category === "All" ? Articles : Articles.filter((a) => a.category === category);
    }

    function renderChips()
    {
        chips.innerHTML = "";
        for (const name of [...Categories, "Bookmarked"])
        {
            const chip = el("button", { class: `hmi-chip${category === name ? " on" : ""}`, type: "button", text: name });
            chip.addEventListener("click", () => { category = name; renderChips(); renderGrid(); });
            chips.appendChild(chip);
        }
    }

    function tile(article)
    {
        const node = el("div", { class: "feed-tile" },
            el("div", { class: "feed-tile-image" }, el("img", { src: article.image, alt: article.title, loading: "lazy" })),
            el("div", { class: "feed-tile-body" },
                el("span", { class: "feed-kicker", text: article.category }),
                el("div", { class: "feed-tile-title", text: article.title }),
                el("div", { class: "feed-tile-excerpt", text: article.excerpt }),
                el("div", { class: "feed-tile-meta" }, el("span", { text: article.author }), el("span", { text: `· ${article.readingMinutes} min read` }),
                    preferences.liked.includes(article.id) ? icon("fa-heart", "") : null,
                    preferences.bookmarked.includes(article.id) ? icon("fa-bookmark", "") : null),
            ),
        );
        node.addEventListener("click", () => openArticle(article.id));
        return node;
    }

    function renderGrid()
    {
        scroll.innerHTML = "";
        const articles = visibleArticles();
        if (!articles.length)
        {
            scroll.appendChild(el("div", { class: "hmi-empty-note", text: category === "Bookmarked" ? "No bookmarked stories yet — tap the bookmark in any article." : "Nothing here yet." }));
            return;
        }
        const [hero, ...rest] = articles;
        const heroNode = el("div", { class: "feed-hero" },
            el("img", { src: hero.image, alt: hero.title }),
            el("div", { class: "feed-hero-shade" }),
            el("div", { class: "feed-hero-text" },
                el("span", { class: "feed-kicker", text: `${hero.kicker} · ${hero.category}` }),
                el("div", { class: "feed-hero-title", text: hero.title }),
                el("div", { class: "feed-hero-meta" }, el("span", { text: hero.author }), el("span", { text: hero.date }), el("span", { text: `${hero.readingMinutes} min read` }))),
        );
        heroNode.addEventListener("click", () => openArticle(hero.id));
        scroll.appendChild(heroNode);
        const grid = el("div", { class: "feed-grid" });
        for (const article of rest) grid.appendChild(tile(article));
        scroll.appendChild(grid);
    }

    function openArticle(id)
    {
        const article = Articles.find((a) => a.id === id);
        if (!article) return;
        openArticleId = id;
        reader.innerHTML = "";
        const liked = preferences.liked.includes(article.id);
        const bookmarked = preferences.bookmarked.includes(article.id);
        const likeBtn = el("button", { class: `hmi-btn small${liked ? " primary" : ""}`, type: "button" }, icon("fa-heart"), el("span", { text: liked ? "Liked" : "Like" }));
        const bookmarkButton = el("button", { class: `hmi-btn small${bookmarked ? " primary" : ""}`, type: "button" }, icon("fa-bookmark"), el("span", { text: bookmarked ? "Saved" : "Save" }));
        const shareBtn = el("button", { class: "hmi-btn small", type: "button" }, icon("fa-share-nodes"), el("span", { text: "Share" }));
        likeBtn.addEventListener("click", () =>
        {
            const index = preferences.liked.indexOf(article.id);
            if (index >= 0) preferences.liked.splice(index, 1); else preferences.liked.push(article.id);
            savePreferences(preferences);
            openArticle(article.id);
        });
        bookmarkButton.addEventListener("click", () =>
        {
            const index = preferences.bookmarked.indexOf(article.id);
            if (index >= 0) preferences.bookmarked.splice(index, 1); else preferences.bookmarked.push(article.id);
            savePreferences(preferences);
            bookmarkBtn.querySelector("span").textContent = String(preferences.bookmarked.length);
            openArticle(article.id);
            renderGrid();
        });
        shareBtn.addEventListener("click", async () =>
        {
            try { await navigator.clipboard.writeText(`${article.title} — Frontier Drive`); Hmi.toast("Link copied", "fa-share-nodes", "good"); }
            catch { Hmi.toast("Sharing is not available in this browser", "fa-share-nodes", "warn"); }
        });
        const backBtn = el("button", { class: "hmi-btn small ghost", type: "button" }, icon("fa-arrow-left"), el("span", { text: "All stories" }));
        backBtn.addEventListener("click", closeArticle);
        reader.append(
            el("div", { class: "feed-topbar" }, backBtn, el("div", { class: "hmi-app-header-right", style: { marginLeft: "auto" } }, likeBtn, bookmarkButton, shareBtn)),
            el("div", { class: "feed-article-hero" }, el("img", { src: article.image, alt: article.title }), el("div", { class: "feed-hero-shade" }),
                el("div", { class: "feed-article-headline" }, el("span", { class: "feed-kicker", text: `${article.kicker} · ${article.category}` }), el("div", { text: article.title }),
                    el("div", { class: "feed-hero-meta" }, el("span", { text: article.author }), el("span", { text: article.date }), el("span", { text: `${article.readingMinutes} min read` })))),
            el("div", { class: "feed-article-body hmi-scroll" }, ...article.body.map((p) => el("p", { text: p }))),
        );
        scroll.style.display = "none";
        chips.style.display = "none";
        reader.style.display = "flex";
    }

    function closeArticle()
    {
        openArticleId = null;
        reader.style.display = "none";
        scroll.style.display = "";
        chips.style.display = "";
        renderGrid();
    }

    renderChips();
    renderGrid();

    return {
        unmount() { layout.remove(); },
        onBack() { if (openArticleId) { closeArticle(); return true; } return false; },
    };
}

Hmi.registerApp({
    id: "feed",
    name: "Feed",
    icon: "fa-newspaper",
    tint: "linear-gradient(145deg, #f06a6a, #991b1b)",
    summary: "Frontier Drive magazine · stories",
    keywords: "feed magazine news stories articles reviews travel",
    mount,
});
