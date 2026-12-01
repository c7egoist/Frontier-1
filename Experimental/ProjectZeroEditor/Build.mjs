import { RecolourInstrument } from "./InstrumentSpecification.js";
import { LightIcons } from "./LightSpecification.js";
import fs from "node:fs";
import { createHash } from "node:crypto";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { createRequire } from "node:module";
const Folder = path.dirname(fileURLToPath(import.meta.url)),
  Frontier = path.resolve(Folder, "../..");
const Require = createRequire(path.resolve(Folder, "package.json"));
const { build } = Require("esbuild");

let Assets;
let Fonts;
// Icons removed from EngineContent/Icons (Follow-up 42 folded the four render-path components into Render Engine).
const RetiredIcons = ["render-matcap", "render-shadow-maps", "render-sdf", "render-ray-tracing"];

// Rebuild the embedded assets only when every source is present; otherwise reuse the ones inside the current index.html.
const SourceAssets = [
  "EngineContent/Icons",
  "EngineContent/Fonts/SunReference",
  "EngineContent/CelestialTextures",
  "Engine/DisplayPresentation/VectorCodec.cpp",
  "Exhibits/DistanceFieldGI/ShaderBall.mesh",
];
if (SourceAssets.every((Entry) => fs.existsSync(path.join(Frontier, Entry)))) {
  const { createCanvas, loadImage } = Require("@napi-rs/canvas");
  Assets = {
    Icons: {},
    Glyphs: {},
    Moons: [],
    Fonts: Object.fromEntries(
      ["Light", "Regular"].map((Weight) => [
        Weight,
        "data:font/ttf;base64," +
          fs
            .readFileSync(
              path.join(
                Frontier,
                "EngineContent/Fonts/SunReference",
                "DMSans-" + Weight + ".ttf",
              ),
            )
            .toString("base64"),
      ]),
    ),
    ShaderBall: fs
      .readFileSync(
        path.join(Frontier, "Exhibits/DistanceFieldGI/ShaderBall.mesh"),
      )
      .toString("base64"),
    Notices: {
      Fonts: fs.readFileSync(
        path.join(Frontier, "EngineContent/Fonts/SunReference/OFL.txt"),
        "utf8",
      ),
      Icons: fs.readFileSync(
        path.join(Frontier, "EngineContent/Icons/Slate-NOTICE.md"),
        "utf8",
      ),
    },
  };
  for (const File of fs
    .readdirSync(path.join(Frontier, "EngineContent/Icons"))
    .filter((Name) => Name.endsWith(".svg"))) {
    Assets.Icons[File.slice(0, -4)] =
      "data:image/svg+xml;base64," +
      fs
        .readFileSync(path.join(Frontier, "EngineContent/Icons", File))
        .toString("base64");
  }
  const Vectors = fs.readFileSync(
    path.join(Frontier, "Engine/DisplayPresentation/VectorCodec.cpp"),
    "utf8",
  );
  for (const Match of Vectors.matchAll(
    /VectorGlyphRecord\s*\{\s*"([^"]+)"\s*,\s*"([^"]+)"/g,
  ))
    Assets.Glyphs[Match[1]] = Match[2];
  for (const Name of [
    "luna",
    "ember",
    "glacier",
    "sulfur",
    "shroud",
    "shard",
  ]) {
    const Image = await loadImage(
      path.join(Frontier, "EngineContent/CelestialTextures", Name + "_2k.jpg"),
    );
    const Canvas = createCanvas(512, 256);
    Canvas.getContext("2d").drawImage(Image, 0, 0, 512, 256);
    Assets.Moons.push(Canvas.toDataURL("image/jpeg", 0.9));
  }
  Fonts = ["Light", "Regular"]
    .map(
      (Weight, Index) =>
        `@font-face{font-family:'DM Sans';font-style:normal;font-weight:${Index ? 400 : 300};font-display:swap;src:url(data:font/ttf;base64,${fs.readFileSync(path.join(Frontier, "EngineContent/Fonts/SunReference", "DMSans-" + Weight + ".ttf")).toString("base64")}) format('truetype')}`,
    )
    .join("\n");
} else {
  const ExistingHtml = fs.readFileSync(path.join(Folder, "index.html"), "utf8");
  const StyleStart = ExistingHtml.indexOf("<style>") + "<style>".length;
  const SecondNewline = ExistingHtml.indexOf(
    "\n",
    ExistingHtml.indexOf("\n", StyleStart) + 1,
  );
  Fonts = ExistingHtml.slice(StyleStart, SecondNewline);
  const Marker = "<script>window.NativeAssets=";
  const JsonStart = ExistingHtml.indexOf(Marker) + Marker.length;
  const JsonEnd = ExistingHtml.indexOf(";</script><script>", JsonStart);
  const Embedded = JSON.parse(ExistingHtml.slice(JsonStart, JsonEnd));
  Assets = {
    Icons: Embedded.Icons,
    Glyphs: Embedded.Glyphs,
    Moons: Embedded.Moons,
    Fonts: Embedded.Fonts,
    ShaderBall: Embedded.ShaderBall,
    Notices: Embedded.Notices,
  };
  // Icons added or redrawn in the repository since the embedded copy was made ship from the repository, even without the other
  // sources; icons the repository retired leave the embedded copy.
  const IconFolder = path.join(Frontier, "EngineContent/Icons");
  if (fs.existsSync(IconFolder))
    for (const File of fs.readdirSync(IconFolder).filter((Name) => Name.endsWith(".svg")))
      Assets.Icons[File.slice(0, -4)] = "data:image/svg+xml;base64," + fs.readFileSync(path.join(IconFolder, File)).toString("base64");
  for (const Name of RetiredIcons) delete Assets.Icons[Name];
}
// Project Zero overrides are applied in both source-asset and embedded-asset builds.
const EditorIconFolder = path.join(Folder, "Images/EditorIcons");
if (fs.existsSync(EditorIconFolder))
  for (const File of fs.readdirSync(EditorIconFolder).filter((Name) => Name.endsWith(".svg")))
    Assets.Icons[File.slice(0, -4)] = "data:image/svg+xml;base64," + fs.readFileSync(path.join(EditorIconFolder, File)).toString("base64");
// The ControlVehicle's facets (Experimental/Shared/Models: body, tyre, rim), the Controlled Vehicle's model (ControlVehicleModel.js).
Assets.Facets = Object.fromEntries(
  ["Body", "Tyre", "Rim"].map((Part) => [Part, fs.readFileSync(path.join(Frontier, "Experimental/Shared/Models/ControlVehicle" + Part + ".facet")).toString("base64")]),
);
// Editor asset icons (EditorAssets.js models captured by CaptureEditorAssetIcons.mjs) ship from Images/EditorAssets.
const AssetIconFolder = path.join(Folder, "Images/EditorAssets");
if (fs.existsSync(AssetIconFolder))
  for (const File of fs.readdirSync(AssetIconFolder).filter((Name) => Name.endsWith(".png")))
    Assets.Icons[File.slice(0, -4)] = "data:image/png;base64," + fs.readFileSync(path.join(AssetIconFolder, File)).toString("base64");
// Vehicle component icons (Follow-up 62): one per native component class and socket type, drawn for the Component Viewer.
const ComponentIconFolder = path.join(Folder, "Images/VehicleComponentIcons");
if (fs.existsSync(ComponentIconFolder))
  for (const File of fs.readdirSync(ComponentIconFolder).filter((Name) => Name.endsWith(".svg")))
    Assets.Icons[File.slice(0, -4)] = "data:image/svg+xml;base64," + fs.readFileSync(path.join(ComponentIconFolder, File)).toString("base64");

// Preserve the reference's document-wide CSS and control behaviour without restyling the current editor.
const ReferenceOutput = await build({
  plugins: [
    {
      name: "instrument-presentation",
      setup(Build) {
        Build.onLoad(
          { filter: /InspectorDepot[\\/]panels[\\/](wind|fog)\.js$/ },
          (Args) => ({
            contents: RecolourInstrument(
              path.basename(Args.path),
              fs.readFileSync(Args.path, "utf8"),
            ),
            loader: "js",
          }),
        );
      },
    },
  ],
  entryPoints: [path.join(Folder, "InspectorHost.js")],
  nodePaths: [path.join(Folder, "node_modules")],
  define: {
    "process.env.NODE_ENV": '"production"',
    __LIGHT_ICONS__: JSON.stringify(
      Object.fromEntries(
        Object.values(LightIcons).map((Name) => [Name, Assets.Icons[Name]]),
      ),
    ),
  },
  bundle: true,
  write: false,
  minify: true,
  format: "iife",
  target: ["chrome110", "firefox115", "safari16"],
});
const ReferenceStyle = fs.readFileSync(
  path.join(Folder, "InspectorDepot/styles.css"),
  "utf8",
);
const ReferenceScript = ReferenceOutput.outputFiles[0].text.replaceAll(
  "</script",
  "<\\/script",
);
const ReferenceHash = createHash("sha256")
  .update(ReferenceScript)
  .digest("base64");
const MainControlStyle = fs.readFileSync(
  path.join(Folder, "Editor.css"),
  "utf8",
);
const LightControlSelectors = new Set([
  'input[type="range"]',
  'input[type="range"]::-webkit-slider-thumb',
  'input[type="range"]::-moz-range-thumb',
  'input[type="range"]:disabled',
  ".field",
  ".field > span",
  ".field > select",
  ".slider-pill",
  ".split-value",
  ".split-value input",
  ".split-value small",
  ".slider-pill > input",
]);
const LightControls = [...MainControlStyle.matchAll(/([^{}]+)\{([^{}]*)\}/g)]
  .filter((Match) => LightControlSelectors.has(Match[1].trim()))
  .map((Match) => `.lighting-panel ${Match[1].trim()} {${Match[2]}}`)
  .join("\n");
Assets.ReferenceInspector = `<!doctype html><html><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'sha256-${ReferenceHash}'; style-src 'unsafe-inline'; font-src https://cdn.fontshare.com; img-src data:; base-uri 'none'">
<style>${fs.readFileSync(path.join(Folder, "InspectorDepot/Fontshare.css"), "utf8")}
${ReferenceStyle}
${LightControls}
${fs.readFileSync(path.join(Folder, "MaterialPanel.css"), "utf8").split(".material-panel {")[0]}
${fs.readFileSync(path.join(Folder, "LightPanel.css"), "utf8")}
/* Restore the source's pill and stat styling for the newly copied cards only. */
#ReferenceMount .reference-original .mp-rail{grid-template-columns:repeat(3,minmax(0,1fr)) minmax(0,1.25fr);gap:5px}
#ReferenceMount .reference-original .mp-pill{padding:7px 9px 8px;min-height:0;gap:1px;background:var(--panel);border:1px solid var(--stroke);border-radius:var(--r-pill)}
#ReferenceMount .reference-original .mp-pill .v{font-size:14px;letter-spacing:-.3px;line-height:normal;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;overflow-wrap:normal}
#ReferenceMount .reference-original .mp-pill .k{font-size:9px;letter-spacing:1.1px}
#ReferenceMount .reference-original .mp-stat{border-radius:var(--r-inset)}
#ReferenceMount:is([data-reference-kind="wind"],[data-reference-kind="moon"],[data-reference-kind="sky"],[data-reference-kind="stars"],[data-reference-kind="sun"],[data-reference-kind="fog"],[data-reference-kind="clouds"],[data-reference-kind$="light"],[data-reference-kind="ledstrip"]){padding:0;}
@media(max-width:320px){#ReferenceMount[data-reference-kind="wind"] .wf-readings{grid-template-columns:repeat(2,minmax(0,1fr));}}
html,body{height:auto;overflow:hidden;background:var(--panel)}
#ReferenceMount{display:block;overflow:hidden;flex:none}
/* Wind has an original and an adapted reference sheet. Keep both intact while
   grouping their status cards, visuals and metric rails in the World overview. */
#ReferenceMount[data-reference-kind="wind"][data-world-order="true"]{display:flex;flex-direction:column;gap:10px}
#ReferenceMount[data-reference-kind="wind"][data-world-order="true"] > .sheet,
#ReferenceMount[data-reference-kind="wind"][data-world-order="true"] > .sheet > .mpanel{display:contents}
#ReferenceMount[data-reference-kind="wind"][data-world-order="true"] .mp-duo{order:0}
#ReferenceMount[data-reference-kind="wind"][data-world-order="true"] :is(.wf-hero,.wf-trace){order:1}
#ReferenceMount[data-reference-kind="wind"][data-world-order="true"] .mp-rail{order:2}
</style></head><body><div id="ReferenceMount" class="props"></div><script>${ReferenceScript}</script></body></html>`;
const FractureBridgePlugin = {
  name: "fracture-bridge-fallback",
  setup(Build) {
    Build.onResolve(
      { filter: /\.\.\/FractureEditor\/Fracture(Specification|Projection)\.js$/ },
      (Args) => {
        const Candidate = path.resolve(Args.resolveDir, Args.path);
        if (fs.existsSync(Candidate)) return { path: Candidate };
        return {
          path: Args.path,
          namespace: "fracture-fallback",
        };
      },
    );
    Build.onLoad({ filter: /.*/, namespace: "fracture-fallback" }, (Args) => {
      if (Args.path.endsWith("FractureSpecification.js")) {
        return {
          loader: "js",
          contents: `
export const Prefix = "Frontier.Fracture.v2:";
const Defaults = { Enabled: false, Mode: "dynamic", PieceSdf: false, SdfResolution: 64, Material: "concrete", Energy: 2500, Seed: 42, Ceiling: 48, MinimumSize: 0.045, X: 0, Y: 0, Z: 0 };
const Materials = { concrete: "Concrete", rock: "Stone", wood: "Wood", glass: "Glass", tempered: "Tempered glass", plastic: "ABS plastic" };
const Bounds = { Energy: [0, 50000], Seed: [1, 999999], Ceiling: [2, 160], MinimumSize: [0.002, 0.3], X: [-1000, 1000], Y: [-1000, 1000], Z: [-1000, 1000] };
export function Normalize(Input = {}) {
  if (!Input || typeof Input !== "object") Input = {};
  const Next = {
    ...Defaults,
    EditedAt: Number.isFinite(Input.EditedAt) ? Input.EditedAt : 0,
    Enabled: Input.Enabled === true,
    PieceSdf: Input.PieceSdf === true,
    SdfResolution: [32, 64, 128].includes(Number(Input.SdfResolution)) ? Number(Input.SdfResolution) : 64,
    Mode: Input.Mode === "baked" ? "baked" : "dynamic",
    Material: Object.hasOwn(Materials, Input.Material) ? Input.Material : Defaults.Material,
  };
  for (const [Key, [Min, Max]] of Object.entries(Bounds)) {
    const Val = Number(Input[Key] ?? Defaults[Key]);
    Next[Key] = Number.isFinite(Val) ? Math.min(Max, Math.max(Min, Val)) : Defaults[Key];
    if (["Ceiling", "Seed"].includes(Key)) Next[Key] = Math.round(Next[Key]);
  }
  if (Input.Baked && typeof Input.Baked.Signature === "string") Next.Baked = Input.Baked;
  return Next;
}
export function Describe(Row, Values = {}) {
  return {
    Id: Row.Id,
    Name: Row.Name,
    Primitive: Row.Icon?.replace(/^editor-/, ""),
    Scale: [0, 1, 2].map((Idx) => {
      const Val = Number(Values.Scale?.[Idx] ?? 1);
      return Number.isFinite(Val) ? Math.min(1000, Math.max(0.001, Val)) : 1;
    }),
  };
}
export function Signature(Owner, Settings) {
  const { Enabled, Mode, Baked, EditedAt, PieceSdf, SdfResolution, ...Recipe } = Normalize(Settings);
  return JSON.stringify({ Revision: 2, Primitive: Owner.Primitive, Scale: Owner.Scale, Recipe });
}
export function ReadRecord(Id) {
  try { return JSON.parse(localStorage.getItem(Prefix + Id)); } catch { return null; }
}
export function Publish(Owner, Settings) {
  const Record = { Owner, Settings: Normalize(Settings) };
  const Json = JSON.stringify(Record);
  const Key = Prefix + Owner.Id;
  if (localStorage.getItem(Key) !== Json) localStorage.setItem(Key, Json);
  return Record;
}
export function OpenFracture(Row, Values) {
  Publish(Describe(Row, Values), Values.Fracture);
  window.open("../FractureEditor/index.html?object=" + encodeURIComponent(Row.Id), "_blank", "noopener");
}
`,
        };
      }
      return {
        loader: "js",
        contents: `
const FormatPoints = (Pts) => Pts.map((Pt) => Pt.map((N) => N.toFixed(2)).join(",")).join(" ");
function ClipHalfPlane(Poly, Normal, Offset) {
  const Out = [];
  Poly.forEach((Cur, Idx) => {
    const Next = Poly[(Idx + 1) % Poly.length];
    const D1 = Cur[0] * Normal[0] + Cur[1] * Normal[1] - Offset;
    const D2 = Next[0] * Normal[0] + Next[1] * Normal[1] - Offset;
    if (D1 <= 0) Out.push(Cur);
    if ((D1 < 0) !== (D2 < 0)) {
      const T = D1 / (D1 - D2);
      Out.push(Cur.map((V, Axis) => V + (Next[Axis] - V) * T));
    }
  });
  return Out;
}
function VoronoiCells(Seeds, Boundary) {
  return Seeds.map((Seed, Idx) => {
    let Cell = Boundary;
    Seeds.forEach((Other, OtherIdx) => {
      if (OtherIdx === Idx) return;
      const Normal = Other.map((V, Axis) => V - Seed[Axis]);
      const Offset = (Other[0] ** 2 + Other[1] ** 2 - Seed[0] ** 2 - Seed[1] ** 2) / 2;
      Cell = ClipHalfPlane(Cell, Normal, Offset);
    });
    return Cell;
  });
}
function ShadeTone(Level, Tinted = false) {
  const N = Math.round(Math.max(35, Math.min(210, Level)));
  return Tinted ? \`rgb(\${N - 12},\${N + 3},\${N - 4})\` : \`rgb(\${N},\${N + 2},\${N + 1})\`;
}
function RenderCell(Cell, Idx, Project) {
  if (Cell.length < 3) return "";
  const Center = Cell.reduce((Acc, Pt) => Acc.map((V, Axis) => V + Pt[Axis] / Cell.length), [0, 0]);
  const Ring = Cell.map((Pt) => Project(Pt, Center));
  const Mid = Project(Center, Center);
  const Base = 133 - Center[0] * 0.36 - Center[1] * 0.35;
  let Svg = "";
  Ring.forEach((Cur, Edge) => {
    const Next = Ring[(Edge + 1) % Ring.length];
    if (Next[0] < Cur[0]) Svg += \`<polygon points="\${FormatPoints([Cur, Next, [Next[0] + 1, Next[1] + 7], [Cur[0] + 1, Cur[1] + 7]])}" fill="\${ShadeTone(Base * 0.42)}"/>\`;
  });
  Ring.forEach((Cur, Edge) => {
    const Next = Ring[(Edge + 1) % Ring.length];
    Svg += \`<polygon points="\${FormatPoints([Cur, Next, Mid])}" fill="\${ShadeTone(Base + Math.sin(Edge * 2.3 + Idx) * 15, Idx % 7 === 0)}"/>\`;
  });
  return Svg + \`<polygon points="\${FormatPoints(Ring)}" fill="none" stroke="#d4dfd4" stroke-opacity=".19" stroke-width=".6" stroke-linejoin="round"/>\`;
}
export function FractureGlyph() {
  const Seeds = [[-9, -6], [19, -22], [-32, -29], [41, 5], [-34, 8], [8, 28], [-19, 37], [39, 39], [2, -46]];
  const Boundary = Array.from({ length: 36 }, (_, Idx) => {
    const Angle = (Idx * Math.PI) / 18;
    return [Math.cos(Angle) * 58, Math.sin(Angle) * 58];
  });
  return \`<svg viewBox="0 0 280 134" role="img" aria-label="Shaded fractured solid illustration"><ellipse cx="140" cy="113" rx="71" ry="9" fill="#000" opacity=".19"/><g>\${VoronoiCells(Seeds, Boundary).sort((A, B) => A[0][1] - B[0][1]).map((Cell, Idx) => RenderCell(Cell, Idx, (Pt, Ctr) => [140 + Pt[0] * 1.05 + Ctr[0] * 0.18, 61 + Pt[1] * 0.77 + Ctr[1] * 0.16 - Math.sqrt(Math.max(0, 58 ** 2 - Ctr[0] ** 2 - Ctr[1] ** 2)) * 0.12])).join("")}</g></svg>\`;
}
`,
      };
    });
  },
};

// Follow-up 71: the ShaderEditor's Pattern and Stamp workspaces render from the Texture Studio's own models (../TextureStudio/src), so
// the two apps share one implementation. Its React, Three.js and libraries resolve to this editor's copies (one React, one Three.js);
// its fonts arrive as data URLs; and its style sheets are scoped under .alloy-scope, so they style only those workspaces. Rules the
// Texture Studio already scopes itself (.studio-themed, which its floating menus also carry) keep their own selectors.
const Prefixer = Require("postcss")([
  Require("postcss-prefix-selector")({
    prefix: ".alloy-scope",
    transform: (Prefix, Selector, Prefixed) => {
      if (/^(:root|html|body)\b/.test(Selector)) return Selector.replace(/^(:root|html|body)/, Prefix);
      if (/\.studio-themed|\.layer-addition-menu/.test(Selector)) return Selector;
      return Prefixed;
    },
  }),
]);
const Shared = (Name) => path.join(Folder, "node_modules", Name);
const TextureStudioBridge = {
  name: "texture-studio-bridge",
  setup(Build) {
    // One Three.js: the editor's vendored r187. The Texture Studio's addon imports come from the matching npm release's examples.
    Build.onResolve({ filter: /^three(\/addons\/.*)?$/ }, (Args) => ({
      path: Args.path === "three" ? path.resolve(Folder, "../Shared/Studio/Vendor/three.esm.min.js") : Shared("three/examples/jsm/" + Args.path.slice("three/addons/".length)),
    }));
    // Follow-up 74: the Texture Studio's controls module comes through SurfaceControls.jsx, whose Slider is the editor's own.
    const Controls = path.resolve(Folder, "../TextureStudio/src/MaterialControls.jsx"), Drawn = path.join(Folder, "SurfaceControls.jsx");
    Build.onResolve({ filter: /MaterialControls(\.jsx)?$/ }, (Args) => {
      if (Args.importer === Drawn) return undefined;
      const Wanted = path.resolve(Args.resolveDir, Args.path.endsWith(".jsx") ? Args.path : Args.path + ".jsx");
      return Wanted === Controls ? { path: Drawn } : undefined;
    });
    // Vite's ?raw imports are used by the studio's material export helpers.
    Build.onResolve({ filter: /\?raw$/ }, (Args) => ({ path: path.resolve(Args.resolveDir, Args.path.slice(0, -4)), namespace: "studio-raw" }));
    Build.onLoad({ filter: /.*/, namespace: "studio-raw" }, (Args) => ({ loader: "js", contents: "export default " + JSON.stringify(fs.readFileSync(Args.path, "utf8").replace(/[\t ]+$/gm, "")) }));
    Build.onResolve({ filter: /\?url$/ }, (Args) => ({
      path: Require.resolve(Args.path.replace(/\?url$/, "")),
      namespace: "font-url",
    }));
    Build.onLoad({ filter: /.*/, namespace: "font-url" }, (Args) => ({
      loader: "js",
      contents: `export default ${JSON.stringify("data:font/woff;base64," + fs.readFileSync(Args.path).toString("base64"))};`,
    }));
    Build.onLoad({ filter: /TextureStudio[\\/]src[\\/].*\.css$/ }, async (Args) => ({
      loader: "css",
      contents: (await Prefixer.process(fs.readFileSync(Args.path, "utf8"), { from: Args.path })).css,
      resolveDir: path.dirname(Args.path),
    }));
  },
};

// Embed Jolt's binary as base64 instead of its compatibility JS binary string.
// This keeps the standalone file portable and avoids raw binary escapes/newlines
// in the generated HTML while still requiring no separate WASM request.
const JoltStandalonePlugin = { name: "jolt-standalone", setup(Build) {
  Build.onResolve({ filter: /^jolt-physics$/ }, () => ({path: "jolt-embedded", namespace: "jolt-embedded"}));
  Build.onLoad({ filter: /.*/, namespace: "jolt-embedded" }, () => ({
    loader: "js", resolveDir: Folder, contents: `import Jolt from "jolt-physics/wasm";
      import bytes from "jolt-physics/jolt-physics.wasm.wasm";
      export default async function init(){const raw=atob(bytes), data=new Uint8Array(raw.length);for(let i=0;i<raw.length;i++)data[i]=raw.charCodeAt(i);const module=await WebAssembly.compile(data);return Jolt({instantiateWasm(imports,ready){const instance=new WebAssembly.Instance(module,imports);ready(instance,module);return instance.exports;}});}`
  }));
}};
const Output = await build({
  plugins: [FractureBridgePlugin, TextureStudioBridge, JoltStandalonePlugin],
  // Jolt’s embedded WASM bundle references this only in its Node.js branch.
  external: ["node:module"],
  alias: {
    react: Shared("react"),
    "react-dom": Shared("react-dom"),
    "lucide-react": Shared("lucide-react"),
    paper: Shared("paper"),
    "opentype.js": Shared("opentype.js"),
    fflate: Shared("fflate"),
    "three-mesh-bvh": Shared("three-mesh-bvh"),
  },
  loader: { ".jpg": "dataurl", ".woff": "dataurl", ".woff2": "dataurl", ".gz": "base64", ".wasm": "base64" },
  entryPoints: [path.join(Folder, "Editor.jsx")],
  bundle: true,
  write: false,
  minify: true,
  format: "iife",
  outfile: "Editor.js",
  nodePaths: [path.join(Folder, "node_modules")],
  define: { "process.env.NODE_ENV": '"production"' },
  target: ["chrome110", "firefox115", "safari16"],
});
const Script = Output.outputFiles.find((File) =>
    File.path.endsWith(".js"),
  ).text,
  Style = Output.outputFiles.find((File) => File.path.endsWith(".css")).text;
fs.writeFileSync(
  path.join(Folder, "index.html"),
  `<!doctype html>\n<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="description" content="Project Zero native editor UI translated to HTML. Native icons and fonts; browser-local controls, no engine connection."><title>Frontier Editor</title><style>${Fonts}\n${Style}</style></head><body><div id="Editor"></div><script>window.NativeAssets=${JSON.stringify(Assets).replaceAll("<", "\\u003c")};</script><script>${Script.replaceAll("</script", "<\\/script")}</script></body></html>\n`,
);
console.log(
  `Built standalone index.html (${(fs.statSync(path.join(Folder, "index.html")).size / 1024 / 1024).toFixed(2)} MiB), ${Object.keys(Assets.Icons).length} shipped icons, ${Object.keys(Assets.Glyphs).length} native vector glyphs, six moon textures, and the repository shader-ball mesh.`,
);
