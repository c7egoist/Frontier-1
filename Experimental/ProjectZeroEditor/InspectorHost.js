// Browser-only adapter around the pinned, unmodified reference inspector modules.
import {
  LightDefaults,
  LightPresetDefaults,
  LightNames,
} from "./LightSpecification.js";
import { CloudReference } from "./CloudSpecification.js";
import { HeightFogReference } from "./HeightFogSpecification.js";
import { CelestialReferenceValues } from "./CelestialReferenceBindings.js";
import { LightPanel } from "./LightPanel.js";
import { CUSTOM_PANELS } from "./InspectorDepot/panels/index.js";
import { windPanel as OriginalWindPanel } from "./InspectorDepot/panels/windOriginal.js";

for (const Type of [
  "pointlight",
  "spotlight",
  "ieslight",
  "arealight",
  "tubelight",
  "ledlight",
  "ledstrip",
])
  CUSTOM_PANELS[Type] = { ...CUSTOM_PANELS[Type], build: LightPanel };

import { buildSheet } from "./InspectorDepot/inspector.js";
import { makeNode, flat, TYPES } from "./InspectorDepot/world.js";
import { bus } from "./InspectorDepot/bus.js";
import { repaintSliders } from "./InspectorDepot/kit.js";

for (const Type of ["ledlight", "ledstrip"])
  TYPES[Type] = {
    label: LightNames[Type],
    icon: "sun",
    color: "#cab88c",
    groups: [],
  };

const Mount = document.getElementById("ReferenceMount");
const Nodes = new Map();
const Baseline = new Map();
const Presets = new Map(
  flat.map((Node) => [Node.name, structuredClone(Node.props)]),
);
let Sheet,
  Active,
  Kind,
  Slice = "all",
  LastHeight = 0,
  Applying = false,
  StructureKey = "",
  WorldOrder = false;
const Send = (Type, Data = {}) =>
  parent.postMessage({ ReferenceInspector: true, Type, ...Data }, "*");
const Escape = (Value) =>
  String(Value).replace(
    /[&<>"']/g,
    (Character) =>
      ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[
        Character
      ],
  );

function Measure() {
  if (!Sheet?.isConnected) return;
  const Height = Math.ceil(Mount.getBoundingClientRect().height);
  if (Height !== LastHeight) {
    LastHeight = Height;
    Send("height", { Height });
  }
}
// Reorder only the existing World reference cards; keep their original DOM,
// interactions, drawings and model-specific explanations intact.
function OrderWorldCards(Custom) {
  if (!WorldOrder || !Custom) return;
  const Rank = (Node) => Node.matches('.mp-duo') ? 0
    : Node.matches('.mp-hero, .wf-trace, .fg-vis, .mp-atlas, .mp-track2') ? 1
    : Node.matches('.mp-rail') ? 2 : 3;
  const Children = [...Custom.children];
  Children.sort((A, B) => Rank(A) - Rank(B));
  Children.forEach(Child => Custom.append(Child));
}
function Trim() {
  const Custom = Sheet.querySelector(".mpanel");
  // Filter only the imported additions; the host's existing card list is independent.
  const LightCards =
    Slice === "summary"
      ? [".lp-summary-column", ".lp-status-column"]
      : Slice === "details"
        ? [".lp-source-column", ".lp-control-column"]
        : [
            ".lp-summary-column",
            ".lp-status-column",
            ".lp-source-column",
            ".lp-control-column",
          ];
  const Allowed = {
    ledlight: LightCards,
    ledstrip: LightCards,
    sun: [".mp-hero", ".mp-rail", ".mp-duo"],
    wind: [".wf-trace", ".mp-rail", ".mp-duo"],
    moon: [".mp-rail", ".mp-duo", ".mp-metric", ".mp-atlas", ".mp-track2"],
    sky: [".sk-hero", ".mp-rail", ".mp-duo"],
    stars: [".st-hero", ".mp-rail", ".mp-duo"],
    clouds:
      Slice === "coverage"
        ? [".cl-cover"]
        : [".cl-hero", ".mp-rail", ".mp-duo"],
    fog:
      Slice === "requested"
        ? [".mp-rail", ".mp-duo", ".fg-vis"]
        : Slice === "summary"
        ? [".fg-hero", ".mp-rail", ".mp-duo"]
        : Slice === "details"
          ? [".fg-vis"]
          : Slice === "beam"
            ? [".fg-scatter"]
            : [".fg-hero", ".mp-rail", ".mp-duo", ".fg-vis", ".fg-scatter"],
    pointlight: LightCards,
    spotlight: LightCards,
    ieslight: LightCards,
    arealight: LightCards,
    tubelight: LightCards,
  }[Kind];
  if (Allowed) {
    [...Custom.children].forEach((Child) => {
      if (!Child.matches(Allowed.join(","))) Child.remove();
    });
    [...Sheet.children].forEach((Child) => {
      if (Child !== Custom && !Child.classList.contains("ident"))
        Child.remove();
    });
  }
  if (Kind === "clouds" && Active.HostPanel === "local-cloud") {
    const Hero = Custom.querySelector(".cl-hero");
    if (Hero) {
      const Label = document.createElement("span");
      Label.textContent = "LOCAL VOLUME · SCHEMATIC";
      Label.className = "cl-local-domain";
      Hero.append(Label);
    }
  }
  if (Kind === "fog" && Slice === "requested") Custom.classList.add("reference-original");
  Mount.dataset.referenceKind = Kind;
  Mount.dataset.worldOrder = WorldOrder ? "true" : "false";
  if (Kind === "moon") {
    const Track = Custom.querySelector(".mp-track2");
    if (Track) { Track.querySelectorAll("canvas, .tape").forEach((Element) => { Element.style.pointerEvents = "none"; }); Track.querySelectorAll("button:not(.mp-x), input").forEach((Element) => { Element.disabled = true; }); }
  }
  if (
    [
      "wind",
      "moon",
      "sky",
      "stars",
      "fog",
      "sun",
      "clouds",
      "pointlight",
      "spotlight",
      "arealight",
      "ieslight",
      "tubelight",
      "ledlight",
      "ledstrip",
    ].includes(Kind)
  )
    Sheet.querySelector(".ident")?.remove();
  if (Kind === "wind") {
    Custom.prepend(Custom.querySelector(".wf-trace"));
    Custom.querySelector(".wf-specs")?.remove();
  }
  if (Kind === "fog") {
    const Transport = Custom.querySelector(".fg-scatter"),
      Chamber = Transport?.querySelector(".fg-chamber");
    if (Transport && Chamber) Transport.replaceChildren(Chamber);
  }
  OrderWorldCards(Custom);
}
function Record(Node) {
  return {
    Id: Node.HostId,
    Name: Node.name,
    Visible: Node.vis,
    Open: Node.open,
    Locked: Node.locked,
    Dynamic: Node.dynamic,
    Notes: Node.notes,
    Properties: Node.props,
    Slot: Node.HostSlot,
  };
}
function Publish() {
  if (Applying) return;
  const Records = [...Nodes.values()]
    .map(Record)
    .filter((Value) => JSON.stringify(Value) !== Baseline.get(Value.Id));
  if (Records.length) Send("state", { Records });
}
// Use text/value DOM properties for names while retaining the source identity styling.
function Identity() {
  const Name = Sheet.querySelector(".name-edit");
  if (!Name) return;
  Name.textContent = Active.name;
  const Caption = Sheet.querySelector(".fd-hero .mp-cap b");
  if (Caption) Caption.textContent = Active.name + " collection";
  const Notes = Sheet.querySelector("textarea");
  if (Notes) Notes.placeholder = "Notes for " + Active.name + "…";
  Name.ondblclick = () => {
    if (Name.querySelector("input")) return;
    const Node = Active,
      Before = Node.name,
      Input = document.createElement("input");
    Input.value = Before;
    Name.replaceChildren(Input);
    Input.focus();
    Input.select();
    let Done = false;
    const Finish = (Accept) => {
      if (Done) return;
      Done = true;
      Node.name = Accept && Input.value.trim() ? Input.value.trim() : Before;
      Name.textContent = Node.name;
      bus.emit("treechange");
    };
    Input.onkeydown = (Event) => {
      Event.stopPropagation();
      if (Event.key === "Enter") Finish(true);
      if (Event.key === "Escape") Finish(false);
    };
    Input.onblur = () => Finish(true);
    Input.onclick = Input.ondblclick = (Event) => Event.stopPropagation();
  };
}
bus.on("propchange", Publish);
bus.on("treechange", Publish);
bus.on("settod", (Hour) => {
  if (Active?.type === "sun") {
    Active.props.elevation = 62 * Math.sin(((Hour - 6) / 12) * Math.PI);
    Active.props.azimuth = (((90 + (Hour - 6) * 15) % 360) + 360) % 360;
    bus.emit("propchange", { node: Active, src: "reference-clock" });
  }
});
Mount.addEventListener("input", (Event) => {
  if (Event.target.matches("textarea")) Publish();
});

function Synchronize(Data) {
  // The sandboxed frame has no storage of its own; the editor sends the saved IES curves with every update.
  if (Array.isArray(Data.IesLibrary)) globalThis.__IES_LIBRARY__ = Data.IesLibrary;
  Applying = true;
  Slice = Data.Slice || "all";
  for (const [Index, Row] of Data.Rows.entries()) {
    let Node = Nodes.get(Row.Id);
    if (!Node) {
      Node = makeNode(Escape(Row.Name), TYPES[Row.Type] ? Row.Type : "cube");
      Node.id = Index + 1;
      Node.HostId = Row.Id;
      if (LightDefaults[Row.Type])
        Object.assign(Node.props, structuredClone(LightDefaults[Row.Type]));
      if (LightPresetDefaults[Row.Preset])
        Object.assign(
          Node.props,
          structuredClone(LightPresetDefaults[Row.Preset]),
        );
      if (Presets.has(Row.Preset))
        Object.assign(Node.props, structuredClone(Presets.get(Row.Preset)));
      Node.HostDefaults = structuredClone(Node.props);
      Nodes.set(Row.Id, Node);
    }
    Node.HostPanel = Row.Panel;
    const Slot = Row.Panel === "moon" && Row.Id === Data.Selected ? (Data.Slot ?? 0) : 0;
    if (Row.Panel === "moon" && Node.HostSlot !== Slot) {
      for (const Key of Object.keys(Node.props)) delete Node.props[Key];
      Object.assign(Node.props, structuredClone(Node.HostDefaults));
    }
    Node.HostSlot = Slot;
    Node.name = Row.Name;
    Node.vis = !Data.Hidden[Row.Id];
    Node.open = !Data.Collapsed[Row.Id];
    const Stored = Data.Values[Row.Id]?.ReferenceInspector;
    if (Stored) {
      Object.assign(Node.props, Stored.Properties || {});
      Node.locked = !!Stored.Locked;
      Node.dynamic = !!Stored.Dynamic;
      Node.notes = Stored.Notes || "";
    }
    if (Row.Panel === "moon") Object.assign(Node.props, Data.Values[Row.Id]?.MoonReferenceProperties?.[Node.HostSlot] || {});
    Object.assign(Node.props, CelestialReferenceValues(Row.Panel, Data.Values[Row.Id] || {}, Node.HostSlot));
    if (Row.Type === "clouds")
      Object.assign(
        Node.props,
        CloudReference(Data.Values[Row.Id] || {}, Row.Panel),
      );
    if (Row.Panel === "height-fog")
      Object.assign(
        Node.props,
        HeightFogReference(Data.Values[Row.Id] || {}),
      );
    Node.kids = [];
  }
  const Present = new Set(Data.Rows.map((Row) => Row.Id));
  for (const Id of Nodes.keys()) if (!Present.has(Id)) Nodes.delete(Id);
  const Parents = new Map(Data.Rows.map((Row) => [Row.Id, Row.Parent]));
  for (const Row of Data.Rows) {
    const Seen = new Set([Row.Id]);
    let Ancestor = Row.Parent,
      Depth = 0,
      Cyclic = false;
    while (Nodes.has(Ancestor)) {
      if (Seen.has(Ancestor)) {
        Cyclic = true;
        break;
      }
      Seen.add(Ancestor);
      Depth++;
      Ancestor = Parents.get(Ancestor);
    }
    Nodes.get(Row.Id).depth = Cyclic ? 0 : Depth;
    const Parent = Nodes.get(Row.Parent);
    if (Parent && !Cyclic) Parent.kids.push(Nodes.get(Row.Id));
  }
  const Seen = new Set(); let Ancestor = Data.Selected;
  WorldOrder = false;
  while (Ancestor && !Seen.has(Ancestor)) {
    if (Ancestor === "world") { WorldOrder = true; break; }
    Seen.add(Ancestor); Ancestor = Parents.get(Ancestor);
  }
  const Next = Nodes.get(Data.Selected);
  if (!Next) {
    Applying = false;
    return;
  }
  const NextKey = JSON.stringify(
    [Data.Slot, Data.Slice, ...Data.Rows.map((Row) => [
      Row.Id,
      Row.Name,
      Row.Parent,
      !!Data.Hidden[Row.Id],
      !!Data.Collapsed[Row.Id],
      !!Data.Values[Row.Id]?.ReferenceInspector?.Locked,
    ])],
  );
  if (Active !== Next || StructureKey !== NextKey) {
    StructureKey = NextKey;
    Sheet?._dispose?.();
    Mount.replaceChildren();
    Active = Next;
    Kind = Next.type;
    const RawName = Active.name;
    Active.name = Escape(RawName);
    let WindCopy = null;
    try {
      if (Kind === "wind") {
        // Keep the existing adapted anemometer intact, and build a second sheet
        // from the unmodified source for the requested hero, rail and duo.
        const PreviousBuilder = CUSTOM_PANELS.wind;
        CUSTOM_PANELS.wind = { ...PreviousBuilder, build: OriginalWindPanel };
        try { WindCopy = buildSheet(Active, { onDirty: Publish }); }
        finally { CUSTOM_PANELS.wind = PreviousBuilder; }
        WindCopy.classList.add('reference-original');
        const Original = WindCopy.querySelector('.mpanel');
        [...Original.children].forEach(Child => { if (!Child.matches('.wf-hero, .mp-rail, .mp-duo')) Child.remove(); });
        [...WindCopy.children].forEach(Child => { if (Child !== Original) Child.remove(); });
        OrderWorldCards(Original);
      }
      Sheet = buildSheet(Active, { onDirty: Publish });
    } finally {
      Active.name = RawName;
    }
    Identity();
    Trim();
    if (WindCopy) {
      const Dispose = Sheet._dispose;
      Sheet._dispose = () => { WindCopy._dispose?.(); Dispose?.(); };
      Mount.append(WindCopy);
    }
    Mount.append(Sheet);
    bus.emit("propchange", { node: Active, src: "host" });
  } else bus.emit("propchange", { node: Active, src: "host" });
  if (Kind === "moon") {
    Mount.dataset.referenceSlot = String(Data.Slot ?? 0);
    const Follow = !!Data.Values[Data.Selected]?.[`moon${Data.Slot ?? 0}:Follow Sky`];
    Sheet.querySelectorAll('.mp-atlas .mp-map canvas').forEach((Element) => {
      Element.style.pointerEvents = Follow ? 'none' : '';
      Element.title = Follow ? 'Phase editing disabled while Follow Sky is enabled' : 'Drag to adjust phase';
    });
  }
  Baseline.clear();
  for (const Node of Nodes.values())
    Baseline.set(Node.HostId, JSON.stringify(Record(Node)));
  Applying = false;
  // Appended frames can start offscreen, where browsers throttle rAF/observers.
  // Measure the populated sheet synchronously so the full card list is scrollable.
  repaintSliders(Mount);
  Measure();
  requestAnimationFrame(() => {
    repaintSliders(Mount);
    Measure();
  });
}
let FocusedColorInput = null;
Mount.addEventListener("focusin", (Event) => {
  const ColorInput =
    Event.target?.type === "color"
      ? Event.target
      : Event.target?.closest?.("label,.lp-colour,.f-row")?.querySelector?.('input[type="color"]');
  if (ColorInput) {
    FocusedColorInput = ColorInput;
    const SlotName =
      ColorInput.getAttribute("aria-label") ||
      ColorInput.closest("label,.f-row")?.textContent?.trim()?.slice(0, 48) ||
      "Inspector colour";
    Send("colour-slot-focus", { Label: (Active?.name || "Item") + " · " + SlotName });
  }
});
Mount.addEventListener("dragover", (Event) => {
  if (!Array.from(Event.dataTransfer?.types || []).includes("application/x-frontier-colour"))
    return;
  const Target =
    Event.target?.type === "color"
      ? Event.target
      : Event.target?.closest?.("label,.lp-colour,.f-row")?.querySelector?.('input[type="color"]');
  if (!Target || Target.disabled) return;
  Event.preventDefault();
  Event.dataTransfer.dropEffect = "copy";
});
Mount.addEventListener("drop", (Event) => {
  const Raw = Event.dataTransfer?.getData("application/x-frontier-colour");
  if (!Raw) return;
  const Target =
    Event.target?.type === "color"
      ? Event.target
      : Event.target?.closest?.("label,.lp-colour,.f-row")?.querySelector?.('input[type="color"]');
  if (!Target || Target.disabled) return;
  Event.preventDefault();
  try {
    const Parsed = JSON.parse(Raw);
    const Hex = String(Parsed.Hex || "").toLowerCase();
    if (/^#[0-9a-f]{6}$/.test(Hex)) {
      Target.value = Hex;
      Target.dispatchEvent(new Event("input", { bubbles: true }));
      Target.dispatchEvent(new Event("change", { bubbles: true }));
      FocusedColorInput = Target;
      Send("colour-applied", {
        Colour: Parsed,
        TargetLabel:
          (Active?.name || "Item") +
          " · " +
          (Target.getAttribute("aria-label") || "Colour"),
      });
    }
  } catch {}
});
addEventListener("message", (Event) => {
  if (Event.source !== parent) return;
  if (Event.data?.ReferenceApplyColour) {
    const Target =
      (FocusedColorInput?.isConnected ? FocusedColorInput : null) ||
      Mount.querySelector('input[type="color"]:not(:disabled)');
    const Hex = String(Event.data.Hex || "").toLowerCase();
    if (Target && /^#[0-9a-f]{6}$/.test(Hex)) {
      Target.value = Hex;
      Target.dispatchEvent(new Event("input", { bubbles: true }));
      Target.dispatchEvent(new Event("change", { bubbles: true }));
    }
    return;
  }
  if (!Event.data?.ReferenceHost) return;
  Synchronize(Event.data);
});
const Observer = new ResizeObserver(Measure);
Observer.observe(Mount);
addEventListener("pagehide", () => {
  Observer.disconnect();
  Sheet?._dispose?.();
});
Send("ready");
