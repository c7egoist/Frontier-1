import { LightNames, LightIcons } from "./LightSpecification.js";
import { PresetGlyphs } from "./LightGlyphs.js";
import React, { useEffect, useRef, useState } from "react";

export const ReferenceLights = [
  ["reference-key-spot", "Key Spot", "spotlight"],
  ["reference-rim-point", "Rim Point", "pointlight"],
  ["reference-fill-point", "Fill Point", "pointlight"],
  ["reference-ece-low-beam", "ECE Low Beam", "ieslight"],
  ["reference-softbox", "Softbox", "arealight"],
  ["reference-studio-tube", "Studio Tube", "tubelight"],
  ["reference-led", "LED Emitter", "ledlight"],
  ["reference-led-strip", "LED Strip", "ledstrip"],
  ["reference-ies-downlight", "IES Downlight", "ieslight"],
].map(([Id, Name, ReferenceType]) => ({
  Id,
  Name,
  ReferenceType,
  ReferencePreset: Name,
  ReferenceOnly: true,
  Panel: "light",
  Icon: PresetGlyphs[Name] || LightIcons[ReferenceType],
  Parent: "lighting",
  Description: "Light authoring · HTML preview",
}));

export function EnsureReferenceLights(Rows) {
  const Present = new Set(Rows.map((Row) => Row.Id));
  if (!Present.has("lighting"))
    Rows = [
      ...Rows,
      {
        Id: "lighting",
        Name: "Lighting",
        Panel: "group",
        Icon: "folder-generic",
        Parent: null,
        Description: "Light collection",
      },
    ];
  return [...Rows, ...ReferenceLights.filter((Row) => !Present.has(Row.Id))];
}

export function PrepareLightRows(Rows, Revision = 0) {
  let Result = Rows;
  if (Revision < 1) {
    const NewIds = new Set([
      "reference-led",
      "reference-led-strip",
      "reference-ies-downlight",
    ]);
    const Present = new Set(Rows.map((Row) => Row.Id));
    Result = EnsureReferenceLights(Rows).filter(
      (Row) =>
        Present.has(Row.Id) || NewIds.has(Row.Id) || Row.Id === "lighting",
    );
  }
  return Result.map((Row) =>
    Row.Panel === "light"
      ? {
          ...Row,
          Icon:
            PresetGlyphs[Row.ReferencePreset] ||
            LightIcons[Row.ReferenceType || "arealight"] ||
            "editor-area-light",
          Description: Row.ReferenceOnly
            ? (LightNames[Row.ReferenceType] || "Light") + " · HTML authoring"
            : Row.Description,
        }
      : Row,
  );
}

function TypeOf(Row) {
  if (Row.Panel === "geometry") {
    const Primitive = Row.Icon?.replace("editor-", "");
    return ["sphere", "torus", "cylinder", "plane"].includes(Primitive)
      ? Primitive
      : "cube";
  }
  return (
    Row.ReferenceType ||
    {
      group: "folder",
      wind: "wind",
      moon: "moon",
      clouds: "clouds",
      "height-fog": "fog",
      sun: "sun",
      light: "arealight",
      geometry: "cube",
      atmosphere: "sky",
      sky: "sky",
      stars: "stars",
      camera: "camera",
      "aerial-fog": "fog",
      "local-fog": "fog",
      "local-cloud": "clouds",
      post: "post",
      flare: "sun",
      precipitation: "clouds",
      rainbow: "sky",
    }[Row.Panel] ||
    "cube"
  );
}
export function HasReferencePanel(Row) {
  if (Row.Panel === "group") return false;
  return (
    !!Row.ReferenceType ||
    ["wind", "clouds", "local-cloud", "height-fog", "sun", "light", "moon", "stars", "atmosphere"].includes(
      Row.Panel,
    )
  );
}

const IesLibraryKey = "Frontier.IesProfiles.v1";
const ReadIesLibrary = () => {
  try {
    const Entries = JSON.parse(localStorage.getItem(IesLibraryKey));
    return Array.isArray(Entries) ? Entries : [];
  } catch {
    return [];
  }
};
export default function ReferencePanel({
  Subject,
  Rows,
  Values,
  Hidden,
  Collapsed,
  Apply,
  Slice = "all",
  Slot = 0,
}) {
  const Frame = useRef(null),
    Current = useRef(null),
    Ready = useRef(false);
  const [Height, Size] = useState(400);
  Current.current = { Subject, Rows, Values, Hidden, Collapsed, Apply, Slice, Slot };
  const Transmit = () => {
    const State = Current.current;
    Frame.current?.contentWindow?.postMessage(
      {
        ReferenceHost: true,
        Slice: State.Slice,
        Slot: State.Slot,
        IesLibrary: ReadIesLibrary(),
        Selected: State.Subject.Id,
        Rows: State.Rows.map((Row) => ({
          Id: Row.Id,
          Name: Row.Name,
          Parent: Row.Parent,
          Type: TypeOf(Row),
          Panel: Row.Panel,
          Preset: Row.ReferencePreset,
        })),
        Values: State.Values,
        Hidden: State.Hidden,
        Collapsed: State.Collapsed,
      },
      "*",
    );
  };
  useEffect(() => {
    const Receive = (Event) => {
      if (
        Event.source !== Frame.current?.contentWindow ||
        !Event.data?.ReferenceInspector
      )
        return;
      if (Event.data.Type === "ready") {
        Ready.current = true;
        Transmit();
      }
      if (Event.data.Type === "height" && Number.isFinite(Event.data.Height))
        Size(Math.max(1, Math.min(500000, Event.data.Height)));
      if (Event.data.Type === "state")
        Current.current.Apply(Event.data.Records);
      // Saved IES curves live in the editor's storage; every open inspector frame receives the new list.
      if (Event.data.Type === "ies-library" && Array.isArray(Event.data.Entries)) {
        try {
          localStorage.setItem(IesLibraryKey, JSON.stringify(Event.data.Entries.slice(0, 64)));
        } catch {}
        window.dispatchEvent(new window.Event("frontier-ies-library"));
      }
    };
    addEventListener("message", Receive);
    return () => removeEventListener("message", Receive);
  }, []);
  useEffect(() => {
    if (Ready.current) Transmit();
  }, [Rows, Values, Hidden, Collapsed, Slice, Slot]);
  useEffect(() => {
    const Resend = () => Ready.current && Transmit();
    addEventListener("frontier-ies-library", Resend);
    return () => removeEventListener("frontier-ies-library", Resend);
  }, []);
  if (!HasReferencePanel(Subject)) return null;
  return (
    <section
      className="reference-inspector-copy"
      data-reference-kind={TypeOf(Subject)}
      data-reference-slice={Slice}
    >
      {["moon", "stars", "atmosphere", "height-fog", "wind"].includes(Subject.Panel) && <p className="reference-copy-note">{Subject.Panel === "moon" ? "Reference study · selected moon slot. Track is illustrative and its clock is not connected; moonlight is a reference estimate." : Subject.Panel === "stars" ? "Reference study · star count, magnitude and drift are reference estimates, not the viewport catalogue." : Subject.Panel === "atmosphere" ? "Reference study · turbidity, visibility and the illustrated Sun use the source model, not the viewport sky solver." : Subject.Panel === "wind" ? "Reference study · gust and lull are source-model estimates." : "Reference study · source visibility uses exponential-squared fog; the scene uses a different extinction model."}</p>}
      <iframe
        ref={Frame}
        title={
          "Reference inspector · " +
          Subject.Name +
          (Slice === "all" ? "" : " · " + Slice)
        }
        sandbox="allow-scripts allow-downloads"
        srcDoc={window.NativeAssets.ReferenceInspector}
        onLoad={() => {
          Ready.current = true;
          Transmit();
        }}
        style={{
          display: "block",
          width: "100%",
          height: Height,
          border: 0,
          background: "#121212",
        }}
      />
    </section>
  );
}
