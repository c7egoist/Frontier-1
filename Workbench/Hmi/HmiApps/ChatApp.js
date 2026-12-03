/*============================================================================================================================================
                                                 CHATAPP.JS
============================================================================================================================================*/
// 🧩 Chat app (reference: dark desktop messenger): conversation list, grey incoming / blue outgoing bubbles, typing
//    indicator + keyword auto-replies, info panel with timed Call / Video Chat overlay, conversation search, bubble
//    colour + emoji reactions, shared photo grid, light mode toggle, new-conversation FAB. Threads persist.

import { Hmi } from "../HmiKernel.js";
import { el, icon } from "../HmiDom.js";

const StorageKey = "frontier-hmi:chat";
const SeedVersion = 3;

const SharedPhotos = [
    "../../Exhibits/Images/AutoSpace/studio-lobby-3-Hero34-VulkanGi.png",
    "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Exterior_Drift_Smoke_HUD.png",
    "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Cockpit_Interior_PBR.png",
    "../../Exhibits/Images/AutoSpace/AutoSpace_L4_Portal_Hexagon_MultiWorld.png",
    "../../Exhibits/Images/Atmosphere/03-SunsetGoldenHourAndClouds.png",
    "../../Exhibits/Images/AutoSpace/AutoSpace_L4_HMI_Focus_PBR_DriftFeed.png",
    "../../Exhibits/Images/Atmosphere/01-DawnAndTwilightSky.png",
    "../../Exhibits/Images/AutoSpace/studio-lobby-2-Hero34-VulkanGi.png",
];

function minutesAgo(minutes)
{
    return Date.now() - minutes * 60000;
}

function seedConversations()
{
    return [
        {
            id: "service", name: "Service Desk · Frontier Benoni", initials: "SD", tint: "linear-gradient(145deg,#3dd68c,#15803d)", online: true, unread: 2,
            messages: [
                { from: "them", text: "Hi Alex, your GT's 15 000 km service is booked for Thursday 07:30 with Thabo.", ts: minutesAgo(190) },
                { from: "me", text: "Thanks! Can I keep the loan car until Friday afternoon?", ts: minutesAgo(185) },
                { from: "them", text: "Yes — the courtesy i10 is yours until 17:00 Friday. We'll also flash the HMI to 1.0.0 while it's in.", ts: minutesAgo(60) },
                { from: "them", text: "Reminder: please bring both key fobs for the lock re-sync.", ts: minutesAgo(12) },
            ],
            replies: ["We'll confirm the slot by SMS.", "The parts are already on the shelf.", "Thabo says the alignment report will be ready at pickup.", "No problem, see you Thursday 07:30."],
        },
        {
            id: "roadtrip", name: "Road Trip Crew", initials: "RT", tint: "linear-gradient(145deg,#ff7a1a,#c2410c)", group: true, online: true, unread: 0,
            members: ["Thabo M.", "Lerato D.", "Sipho N."],
            messages: [
                { from: "them", sender: "Thabo M.", text: "Durban run on Saturday? Leave Benoni 05:00, breakfast in Harrismith.", ts: minutesAgo(1500) },
                { from: "me", text: "I'm in. Range says 318 km so we'll need one fuel stop around Villiers.", ts: minutesAgo(1480) },
                { from: "them", sender: "Lerato D.", text: "Playlist is sorted. Lerato's Road Trip Vol. 4 🔥", ts: minutesAgo(1470) },
                { from: "them", sender: "Sipho N.", text: "Who's driving the GT? I call shotgun.", ts: minutesAgo(95) },
            ],
            replies: ["Shotgun!", "Bring the dashcam.", "Let's leave at 05:00 sharp.", "I'll bring coffee flasks.", "Check the tyre pressures before we go — all four at 254 kPa."],
        },
        {
            id: "thabo", name: "Thabo Mokoena", initials: "TM", tint: "linear-gradient(145deg,#38bdf8,#1d4ed8)", online: true, unread: 1,
            messages: [
                { from: "them", text: "Did the lane-assist warning come on again on the R21?", ts: minutesAgo(40) },
                { from: "me", text: "Once near the airport exit — I think the camera needs a clean.", ts: minutesAgo(38) },
                { from: "them", text: "Bring it Thursday, I'll run the calibration.", ts: minutesAgo(30) },
            ],
            replies: ["I'll check the sensor aligner on Thursday.", "Try the Perception app — the LiDAR panel shows the returns.", "No charge, it's under the service plan.", "Send me a photo of the warning."],
        },
        {
            id: "family", name: "Family", initials: "FA", tint: "linear-gradient(145deg,#a78bfa,#6d28d9)", group: true, online: false, unread: 0,
            members: ["Mom", "Rania", "Uncle Joe"],
            messages: [
                { from: "them", sender: "Mom", text: "Are you still coming for Sunday lunch?", ts: minutesAgo(2900) },
                { from: "me", text: "Yes, leaving around 11. I'll bring the good coffee.", ts: minutesAgo(2880) },
            ],
            replies: ["See you Sunday!", "Don't speed on the N12.", "Rania wants a turn in the passenger seat.", "Save me a slice."],
        },
        {
            id: "trackday", name: "Track Day SA · Zwartkops", initials: "TD", tint: "linear-gradient(145deg,#f06a6a,#991b1b)", group: true, online: true, unread: 0,
            members: ["Marshal K.", "Priya S."],
            messages: [
                { from: "them", sender: "Marshal K.", text: "Open pit lane next Wednesday. Noise limit 95 dB at 15 m.", ts: minutesAgo(4300) },
                { from: "them", sender: "Priya S.", text: "Brake pads must have ≥ 4 mm. Tyres: no slicks in the novice group.", ts: minutesAgo(4290) },
            ],
            replies: ["Helmet and neck restraint mandatory.", "Your garage is P4.", "Timing transponder rental at the office.", "See you at 07:00 for scrutineering."],
        },
        {
            id: "lerato", name: "Lerato Dlamini", initials: "LD", tint: "linear-gradient(145deg,#f5b942,#b45309)", online: true, unread: 0,
            messages: [
                { from: "them", text: "That configurator build in Signal Orange is actually gorgeous. Send it to me?", ts: minutesAgo(700) },
                { from: "me", text: "Sharing the build sheet now 👌", ts: minutesAgo(690) },
            ],
            replies: ["Obsessed.", "Race Orange centre-locks next?", "Let's do a photoshoot at the lobby.", "Okay but bronze wheels though."],
        },
        {
            id: "insurance", name: "Insurer · Policy 4417", initials: "IN", tint: "linear-gradient(145deg,#9aa0ab,#4b5563)", online: false, unread: 0,
            messages: [
                { from: "them", text: "Your monthly premium of R 1 842 debits on the 28th. Policy documents are in the app.", ts: minutesAgo(10000) },
            ],
            replies: ["Reference your policy number 4417.", "A consultant will call you back within 24 hours.", "You can update your garage address in Profile.", "No claim is open on this policy."],
        },
        {
            id: "owners", name: "Frontier Owner's Club", initials: "FO", tint: "linear-gradient(145deg,#2dd4bf,#0f766e)", group: true, online: true, unread: 0,
            members: ["Club Admin", "12 members"],
            messages: [
                { from: "them", sender: "Club Admin", text: "Monthly meet: first Saturday, Frontier Benoni lobby, 09:00. Bring your build sheets.", ts: minutesAgo(20000) },
            ],
            replies: ["Welcome to the club!", "Tag your photos #FrontierGT.", "The lobby lighting rig is set up for photos.", "RSVP in the thread."],
        },
    ];
}

function loadConversations()
{
    try
    {
        const stored = JSON.parse(localStorage.getItem(StorageKey) ?? "null");
        if (stored && stored.version === SeedVersion) return stored.conversations;
    }
    catch { /* reseed */ }
    return seedConversations();
}

function saveConversations(conversations)
{
    try { localStorage.setItem(StorageKey, JSON.stringify({ version: SeedVersion, conversations })); } catch { /* ignore */ }
}

function formatTime(ts)
{
    const d = new Date(ts);
    return `${String(d.getHours()).padStart(2, "0")}:${String(d.getMinutes()).padStart(2, "0")}`;
}

function avatar(conversation, big = false)
{
    const node = el("div", { class: `chat-avatar${conversation.group ? " group" : ""}${big ? " big" : ""}`, style: { "--tint": conversation.tint } });
    if (conversation.group) node.dataset.initials = conversation.initials;
    else node.textContent = conversation.initials;
    if (conversation.online) node.appendChild(el("span", { class: "chat-online" }));
    return node;
}

function mount(host)
{
    const conversations = loadConversations();
    let activeId = conversations[0].id;
    let bubbleColour = "blue";
    let lightMode = false;
    let searchQuery = "";
    let callState = null;
    let callTimer = 0;

    const layout = el("div", { class: "chat-layout" });
    const list = el("div", { class: "chat-list" });
    const listHead = el("div", { class: "chat-list-head" }, el("div", { class: "chat-brand" }, icon("fa-comment-dots")), el("div", { class: "chat-search" }, icon("fa-magnifying-glass"), el("span", { text: "Search conversations" })));
    const listItems = el("div", { class: "chat-list-items hmi-scroll" });
    const lightToggle = el("button", { class: "chat-light-toggle", type: "button" }, icon("fa-circle-half-stroke"), el("span", { text: "Light Mode" }));
    lightToggle.addEventListener("click", () => { lightMode = !lightMode; layout.classList.toggle("light", lightMode); lightToggle.querySelector("span").textContent = lightMode ? "Dark Mode" : "Light Mode"; });
    const fab = el("button", { class: "chat-fab", type: "button", title: "New conversation" }, icon("fa-plus"));
    const listFoot = el("div", { class: "chat-list-foot" }, lightToggle, fab);
    list.append(listHead, listItems, listFoot);

    const thread = el("div", { class: "chat-thread" });
    const threadHead = el("div", { class: "chat-thread-head" });
    const messages = el("div", { class: "chat-messages hmi-scroll" });
    const compose = el("div", { class: "chat-compose" });
    const attachIcon = icon("fa-paperclip", "chat-compose-icon");
    const imageIcon = icon("fa-image", "chat-compose-icon");
    const emojiIcon = icon("fa-face-smile", "chat-compose-icon");
    const input = el("input", { type: "text", placeholder: "Type something here…", autocomplete: "off" });
    const send = el("button", { class: "chat-send", type: "button", title: "Send" }, icon("fa-paper-plane"));
    compose.append(attachIcon, imageIcon, emojiIcon, input, send);
    thread.append(threadHead, messages, compose);

    const info = el("div", { class: "chat-info" });
    const infoHead = el("div", { class: "chat-info-head" });
    const infoBody = el("div", { class: "chat-info-body hmi-scroll" });
    info.append(infoHead, infoBody);

    const callOverlay = el("div", { class: "chat-call-overlay", style: { display: "none" } });
    layout.append(list, thread, info, callOverlay);
    host.appendChild(layout);

    const active = () => conversations.find((c) => c.id === activeId) ?? conversations[0];

    function renderList()
    {
        listItems.innerHTML = "";
        for (const conversation of conversations)
        {
            const last = conversation.messages[conversation.messages.length - 1];
            const previewText = last ? `${last.from === "me" ? "You: " : ""}${last.text}` : "";
            const row = el("div", { class: `chat-conv${conversation.id === activeId ? " on" : ""}` },
                avatar(conversation),
                el("div", { class: "chat-conv-main" },
                    el("div", { class: "chat-conv-top" }, el("span", { class: "chat-conv-name", text: conversation.name }), el("span", { class: "chat-conv-time", text: last ? formatTime(last.ts) : "" })),
                    el("div", { class: "chat-conv-preview", text: previewText.slice(0, 60) })),
                conversation.unread ? el("span", { class: "chat-unread", text: String(conversation.unread) }) : el("span"),
            );
            row.addEventListener("click", () => { activeId = conversation.id; conversation.unread = 0; saveConversations(conversations); renderList(); renderThread(); renderInfo(); });
            listItems.appendChild(row);
        }
    }

    function renderThread()
    {
        const conversation = active();
        threadHead.innerHTML = "";
        threadHead.append(
            avatar(conversation),
            el("div", {}, el("div", { class: "chat-thread-title", text: conversation.name }), el("div", { class: "chat-thread-sub", text: conversation.group ? `${conversation.members.length + 1} members · ${conversation.online ? "active now" : "quiet"}` : (conversation.online ? "Active now" : "Offline") })),
            el("div", { class: "chat-thread-members" }, ...(conversation.group ? conversation.members.slice(0, 3).map((m) => el("div", { class: "chat-avatar", style: { "--tint": conversation.tint }, text: m.split(" ").map((p) => p[0]).join("").slice(0, 2) })) : [])),
        );
        messages.innerHTML = "";
        let lastDay = "";
        for (const message of conversation.messages)
        {
            const day = new Date(message.ts).toDateString();
            if (day !== lastDay) { messages.appendChild(el("div", { class: "chat-day", text: new Date(message.ts).toLocaleDateString(undefined, { weekday: "long", day: "numeric", month: "short" }) })); lastDay = day; }
            if (searchQuery && !message.text.toLowerCase().includes(searchQuery)) continue;
            const row = el("div", { class: `chat-msg-row ${message.from === "me" ? "out" : "in"}` });
            if (message.from !== "me") row.appendChild(el("div", { class: "chat-avatar", style: { "--tint": conversation.tint }, text: message.sender ? message.sender.split(" ").map((p) => p[0]).join("") : conversation.initials }));
            const bubble = el("div", { class: "chat-bubble", style: message.from === "me" ? bubbleStyle() : {} });
            if (message.sender && conversation.group) bubble.appendChild(el("div", { style: { fontSize: "11px", opacity: "0.7", marginBottom: "3px" }, text: message.sender }));
            if (message.photo) bubble.appendChild(el("img", { src: message.photo, style: { width: "220px", height: "140px", objectFit: "cover", borderRadius: "12px", display: "block", margin: "-4px -6px 6px" } }));
            bubble.appendChild(el("span", { text: message.text, style: message.photo ? { display: "none" } : {} }));
            if (message.reaction) bubble.appendChild(el("span", { style: { marginLeft: "8px", fontSize: "13px" }, text: message.reaction }));
            row.appendChild(bubble);
            row.appendChild(el("span", { class: "chat-msg-time", text: formatTime(message.ts) }));
            messages.appendChild(row);
        }
        messages.scrollTop = messages.scrollHeight;
    }

    function bubbleStyle()
    {
        const colours = { blue: "#1d9bf0", green: "#15a97b", purple: "#7c5cff" };
        return { "--bubble": colours[bubbleColour], background: colours[bubbleColour] };
    }

    function renderInfo()
    {
        const conversation = active();
        infoHead.innerHTML = "";
        infoHead.append(
            avatar(conversation, true),
            el("div", { class: "chat-info-name", text: conversation.name }),
            el("div", { class: "chat-info-status", text: conversation.online ? "Active now" : "Last seen recently" }),
            el("div", { class: "chat-info-actions" },
                el("button", { class: "hmi-btn small", type: "button", on: { click: () => startCall(false) } }, icon("fa-phone"), el("span", { text: "Call Group" })),
                el("button", { class: "hmi-btn small", type: "button", on: { click: () => startCall(true) } }, icon("fa-video"), el("span", { text: "Video Chat" })),
            ),
        );
        infoBody.innerHTML = "";
        const searchRow = el("div", { class: "chat-info-row" }, el("div", { class: "chat-info-row-label" }, icon("fa-magnifying-glass"), el("span", { text: "Search in Conversation" })));
        const searchInput = el("input", { class: "chat-info-search", type: "text", placeholder: "Filter messages", value: searchQuery });
        searchInput.addEventListener("input", () => { searchQuery = searchInput.value.trim().toLowerCase(); renderThread(); });
        searchRow.appendChild(searchInput);
        const colourRow = el("div", { class: "chat-info-row" }, el("div", { class: "chat-info-row-label" }, icon("fa-circle-half-stroke"), el("span", { text: "Change Colour" })));
        const colourDot = el("span", { class: "settings-accent-dot", style: { ...bubbleStyle(), width: "16px", height: "16px" }, on: {} });
        colourDot.style.cursor = "pointer";
        colourDot.addEventListener("click", () => { bubbleColour = { blue: "green", green: "purple", purple: "blue" }[bubbleColour]; renderThread(); renderInfo(); });
        colourRow.appendChild(colourDot);
        const emojiRow = el("div", { class: "chat-info-row" }, el("div", { class: "chat-info-row-label" }, icon("fa-face-smile"), el("span", { text: "Change Emoji" })));
        const emojiPick = el("span", { style: { cursor: "pointer", fontSize: "16px" }, text: "👍" });
        emojiPick.addEventListener("click", () =>
        {
            const options = ["👍", "❤️", "😂", "🔥", "🚗"];
            const next = options[(options.indexOf(emojiPick.textContent) + 1) % options.length];
            emojiPick.textContent = next;
            const last = active().messages[active().messages.length - 1];
            if (last) { last.reaction = next; saveConversations(conversations); renderThread(); }
        });
        emojiRow.appendChild(emojiPick);
        const shared = el("div", { class: "chat-info-row", style: { display: "block" } }, el("div", { class: "chat-info-row-label" }, icon("fa-image"), el("span", { text: "Shared photos" })));
        const grid = el("div", { class: "chat-shared-grid" });
        for (const photo of SharedPhotos) grid.appendChild(el("div", { class: "chat-shared-photo", style: { backgroundImage: `url(${photo})` } }));
        shared.appendChild(grid);
        shared.appendChild(el("div", { class: "chat-shared-more", text: "View More", on: { click: () => Hmi.toast("Opening gallery · Garage album", "fa-image") } }));
        infoBody.append(searchRow, colourRow, emojiRow, shared);
    }

    function pushMessage(conversation, message)
    {
        conversation.messages.push(message);
        saveConversations(conversations);
        renderThread();
        renderList();
    }

    function reply(conversation)
    {
        const typingRow = el("div", { class: "chat-msg-row in" }, el("div", { class: "chat-avatar", style: { "--tint": conversation.tint }, text: conversation.initials }), el("div", { class: "chat-bubble chat-typing" }, el("i"), el("i"), el("i")));
        messages.appendChild(typingRow);
        messages.scrollTop = messages.scrollHeight;
        setTimeout(() =>
        {
            typingRow.remove();
            const options = conversation.replies ?? ["Got it.", "Sounds good.", "On my way."];
            const text = options[Math.floor(Math.random() * options.length)];
            const message = { from: "them", sender: conversation.group ? conversation.members[Math.floor(Math.random() * conversation.members.length)] : undefined, text, ts: Date.now() };
            conversation.messages.push(message);
            if (conversation.id !== activeId) conversation.unread = (conversation.unread ?? 0) + 1;
            saveConversations(conversations);
            renderThread();
            renderList();
            Hmi.tone(880, 0.09, 0.03, "sine");
        }, 900 + Math.random() * 1100);
    }

    function sendText(text)
    {
        const trimmed = text.trim();
        if (!trimmed) return;
        const conversation = active();
        pushMessage(conversation, { from: "me", text: trimmed, ts: Date.now() });
        input.value = "";
        setTimeout(() => reply(conversation), 350);
    }

    send.addEventListener("click", () => sendText(input.value));
    input.addEventListener("keydown", (e) => { if (e.key === "Enter") sendText(input.value); });
    attachIcon.addEventListener("click", () => Hmi.toast("Attachments come from the Garage album on this profile", "fa-paperclip"));
    imageIcon.addEventListener("click", () => pushMessage(active(), { from: "me", text: "Photo", photo: SharedPhotos[Math.floor(Math.random() * SharedPhotos.length)], ts: Date.now() }));
    emojiIcon.addEventListener("click", () => { input.value += ["🚗", "👍", "🔥", "🛣️", "⚡"][Math.floor(Math.random() * 5)]; input.focus(); });
    fab.addEventListener("click", () =>
    {
        const extra = [
            { id: "nadia", name: "Nadia Pillay", initials: "NP", tint: "linear-gradient(145deg,#f472b6,#be185d)", online: true, messages: [{ from: "them", text: "Hey! Heard you got the GT back from service.", ts: Date.now() }], replies: ["Let's drive out to Hartbeespoort.", "Send pics!", "I'm free on Saturday."] },
            { id: "sipho", name: "Sipho Ndlovu", initials: "SN", tint: "linear-gradient(145deg,#34d399,#065f46)", online: false, messages: [{ from: "them", text: "That LiDAR view in the HMI is wild.", ts: Date.now() }], replies: ["Show me the x-ray tab next time.", "Race Orange next?", "Track day Wednesday?"] },
            { id: "valet", name: "Valet · Mall Parking", initials: "VP", tint: "linear-gradient(145deg,#cbd5e1,#475569)", online: true, messages: [{ from: "them", text: "Your ticket is linked to plate FR 01 GP. Level P3, bay 118.", ts: Date.now() }], replies: ["Your car will be at the exit in 4 minutes.", "Ticket balance is settled.", "Have a good day."] },
        ];
        const next = extra.find((e) => !conversations.some((c) => c.id === e.id));
        if (!next) { Hmi.toast("Every contact is already in your list", "fa-comments"); return; }
        next.unread = 1;
        conversations.unshift(next);
        activeId = next.id;
        saveConversations(conversations);
        renderList(); renderThread(); renderInfo();
    });

    function startCall(video)
    {
        const conversation = active();
        callState = { video, muted: false, cameraOff: false, elapsed: 0 };
        callOverlay.innerHTML = "";
        callOverlay.style.display = "flex";
        const name = el("div", { class: "chat-call-name", text: conversation.name });
        const timer = el("div", { class: "chat-call-timer", text: "00:00" });
        const videoPane = el("div", { class: `chat-call-video${video ? "" : " off"}` });
        const muteBtn = el("button", { class: "chat-call-btn", type: "button", title: "Mute microphone" }, icon("fa-microphone"));
        const camBtn = el("button", { class: `chat-call-btn${video ? "" : " off"}`, type: "button", title: "Camera" }, icon("fa-video"));
        const speakerBtn = el("button", { class: "chat-call-btn", type: "button", title: "Speaker" }, icon("fa-volume-high"));
        const endBtn = el("button", { class: "chat-call-btn end", type: "button", title: "End call" }, icon("fa-phone-slash"));
        muteBtn.addEventListener("click", () => { callState.muted = !callState.muted; muteBtn.classList.toggle("off", callState.muted); muteBtn.querySelector("i").className = `fa-solid ${callState.muted ? "fa-microphone-slash" : "fa-microphone"}`; });
        camBtn.addEventListener("click", () => { callState.cameraOff = !callState.cameraOff; camBtn.classList.toggle("off", callState.cameraOff); videoPane.classList.toggle("off", callState.cameraOff); if (callState.video) Hmi.tone(600, 0.06, 0.03); });
        speakerBtn.addEventListener("click", () => speakerBtn.classList.toggle("off"));
        endBtn.addEventListener("click", () => { callState = null; clearInterval(callTimer); callOverlay.style.display = "none"; Hmi.toast(`${video ? "Video" : "Voice"} call ended · ${timer.textContent}`, "fa-phone-slash"); });
        callOverlay.append(avatar(conversation).cloneNode(true), name, timer, videoPane, el("div", { class: "chat-call-actions" }, muteBtn, camBtn, speakerBtn, endBtn));
        callOverlay.querySelector(".chat-avatar").classList.add("big");
        Hmi.tone(440, 0.12, 0.04, "sine");
        const started = Date.now();
        callTimer = setInterval(() => { if (!callState) return; callState.elapsed = Math.floor((Date.now() - started) / 1000); timer.textContent = `${String(Math.floor(callState.elapsed / 60)).padStart(2, "0")}:${String(callState.elapsed % 60).padStart(2, "0")}`; }, 500);
    }

    renderList();
    renderThread();
    renderInfo();

    return {
        unmount()
        {
            if (callTimer) clearInterval(callTimer);
            saveConversations(conversations);
            layout.remove();
        },
        onBack()
        {
            if (callState) { callState = null; clearInterval(callTimer); callOverlay.style.display = "none"; return true; }
            return false;
        },
    };
}

Hmi.registerApp({
    id: "chat",
    name: "Chat",
    icon: "fa-comment-dots",
    tint: "linear-gradient(145deg, #1d9bf0, #0b5fb0)",
    dock: true,
    summary: "Messages · calls · owner's club",
    keywords: "chat messages sms call video contacts messenger",
    mount,
});
