import { WorldWorkspaceGeometry } from "./WorldWorkspaceGeometry.js";
import { DriveCamera } from "./TrainingArena/DriveCamera.js";
import { animateVehicleWheels } from "./TrainingArena/VehicleWheels.js";
import { createTrainingPhysics } from "./TrainingArena/DrivePhysics.js";
import { LobbyOf, LobbyMeshes, LobbyLights, LobbyPrepareLod } from "./LobbyData.js";
import { ScenePaintHit } from "./ScenePaintHit.js";
//============================================================================================================================================
//                                                              VIEWPORT3D.JSX
//============================================================================================================================================
// 🧩 The 3D viewport: the scene's basic shapes, lit by the Sun and under the Atmosphere's sky, drawn with the Component Viewer's
// three.js renderer (Shared/Studio/Render.js, `Stage`, with its orbit camera). Not the native renderer and not SDF.
//   • Shapes: every geometry object (cube, sphere, cylinder, torus, cone) with its size settings, Transform, base colour, roughness and
//     metallic. The Showcase collection stands on a line 1.8 m apart so its five shapes don't overlap at the origin; Position moves an
//     object from its place on that line. Objects rest on the ground.
//   • Sun: direction from the Sun's date, time and place (or its manual direction); colour is its selected RGB or temperature tint times the sunlight left
//     after the air (SkyShader.js `Transmittance`), so it reddens and fades at sunset; it casts shadows.
//   • Stars: the Stars object's catalogue (BakedMaps.js) as a point field that comes out after sunset and turns about the celestial
//     pole (StarField).
//   • Atmosphere: the sky-view map (BakedMaps.js, SkyShader.js in equirectangular form) baked whenever the sky changes and drawn as the
//     background (at infinity, so zooming can't clip it); the hemisphere light and the horizon haze take their colours from that map.
//   • Cameras: every scene camera (not the editor camera, which is the view itself) as its editor asset (EditorAssets.js) on a tripod
//     (or, with Tripod off, the body alone at head height, for cameras that move)
//     around the Showcase, aimed at it, with a frustum out to its subject distance from its focal length and sensor.
//   • Vehicles: the Vehicles folder's models (VehicleAssets.js) in their paint, parked in a row behind the Showcase, nose out at an
//     angle; lit by the sun and casting shadows like the shapes. They are not part of the opening framing (the Showcase is).
//   • Lights: the Lighting folder's lights (not the Environment Light, which is the sky) as fixtures on stands, booms or truss masts,
//     each lighting the scene with its own colour, strength and cone where its inspector puts and aims it (LightProps.js).
//   • Lens Flare: the Lens Flare object put together from its baked atlas (LensFlare.js) on a 2D layer over the view, where the sun is on
//     screen and not hidden behind a shape.
// Click an object to select it (Ctrl or Shift adds it). Drag to orbit, right-drag or Shift-drag to pan, wheel to zoom; F frames the
// selection. Frames are drawn only when something changed, so an idle viewport costs nothing.

import React, { useEffect, useRef, useState } from "react";
import { THREE, Stage } from "../Shared/Studio/Render.js";
import { ShapeOf } from "./PrimitiveInspector.jsx";
import { UvLayoutOf } from "./Workspaces.jsx";
import { CollectSceneUvs, ProjectedUv } from "./SceneUv.js";
import { UnwrapGeometry } from "./BoundSurface.js";
import { CheckerTexture } from "./WorkspaceGeometry.js";
import { Hue } from "./WorkspaceSurface.jsx";
import { ArrayTransforms } from "./ArrayModifier.js";
import { ForcefieldSettings } from "./ForcefieldPanel.jsx";
import { FernGeometry } from "./FernGeometry.js";
import { MaterialChannels, ResolveSlots, SectionSlots } from "./MaterialSpecification.js";
import { Solar } from "./Solar.mjs";
import { SkyMedium, Direction, SunColour, SunAngularRadius } from "./SkyShader.js";
import { MountOf, MountPoses, DefaultHeight } from "./CameraMounts.js";
import { SkyViewMap, SunBeam, SkyFill, StarCatalogue, StarCount, StarSettings, FlareAtlasMap } from "./BakedMaps.js";
import { FlareSettings, PaintFlare } from "./LensFlare.js";
import { CameraAsset, CameraBodyOf, StudioLit } from "./EditorAssets.js";
import { VehicleAsset } from "./VehicleAssets.js";
import { VehicleAssetPanel, PaintOf } from "./VehicleAssetInspector.jsx";
import { IsEditorCamera } from "./ScenePolicy.js";
import { LightPlacements, LightProp } from "./LightProps.js";
import { ConstructMeshGeometry, RetrieveMesh, useMeshRevision } from "./ImportInstance.jsx";
import { ComMark, CentroidMark, OverAll, MassCentreOf, CentroidOf, SolidParts } from "./DebugMarks.js";
import { AnemometerAsset, PaintScreen, CupHeight } from "./Anemometer.js";
import { SampleWind, Cardinal, Beaufort } from "./WindSample.js";
import { TraceBrush, PaintTrace } from "./LiveTrace.js";

export const ShowcaseSpacing = 1.8;
const Rad = Math.PI / 180;
const Accent = "#ffb238";

// Shape, size and lift (half its height, so it rests on the ground) for one geometry object.
export function ShapeGeometry(Shape, Read) {
  const P = (Key, Initial) => (Number.isFinite(+Read(Key)) && Read(Key) !== null && Read(Key) !== "" ? +Read(Key) : Initial);
  const Segments = Math.max(3, Math.min(96, Math.round(P("Geometry Segments", 32))));
  if (Shape === "sphere") {
    const R = P("Geometry Radius", 0.5);
    return { Geometry: new THREE.SphereGeometry(R, Segments, Math.max(2, Math.min(64, Math.round(P("Geometry Rings", 16))))), Lift: R };
  }
  if (Shape === "cylinder") {
    const R = P("Geometry Radius", 0.5), H = P("Geometry Height", 1);
    return { Geometry: new THREE.CylinderGeometry(R, R, H, Segments), Lift: H / 2 };
  }
  if (Shape === "cone") {
    const R = P("Geometry Radius", 0.5), H = P("Geometry Height", 1);
    return { Geometry: new THREE.ConeGeometry(R, H, Segments), Lift: H / 2 };
  }
  if (Shape === "torus") {
    const Major = P("Geometry Major Radius", 0.5), Minor = P("Geometry Minor Radius", 0.15);
    const Geometry = new THREE.TorusGeometry(Major, Minor, Math.max(3, Math.min(48, Math.round(P("Geometry Sides", 16)))), Math.max(3, Math.min(128, Math.round(P("Geometry Segments", 48)))));
    Geometry.rotateX(Math.PI / 2);
    return { Geometry, Lift: Minor };
  }
  const X = P("Geometry Size X", 1), Y = P("Geometry Size Y", 1), Z = P("Geometry Size Z", 1);
  return { Geometry: new THREE.BoxGeometry(X, Y, Z), Lift: Y / 2 };
}

// Where each geometry object stands: its slot on the Showcase line (if it is in the Showcase) plus its Position.
// Whether a row or any row above it is hidden.
export function HiddenUp(Rows, Hidden, Row) {
  const Seen = new Set();
  for (let At = Row; At && !Seen.has(At.Id); At = Rows.find((Each) => Each.Id === At.Parent)) {
    if (Hidden[At.Id]) return true;
    Seen.add(At.Id);
  }
  return false;
}
export function Placements(Rows, Values, Hidden) {
  const Shapes = Rows.filter((Row) => Row.Panel === "geometry" && ShapeOf(Row));
  const Showcase = Shapes.filter((Row) => Row.Parent === "showcase" || Row.ShowcaseOrigin);
  return Shapes.filter((Row) => !HiddenUp(Rows, Hidden, Row)).map((Row) => {
    const Slot = Showcase.indexOf(Row);
    const Along = Slot >= 0 ? (Slot - (Showcase.length - 1) / 2) * ShowcaseSpacing : 0;
    const Own = Values[Row.Id] || {};
    const Triple = (Key, Initial) => (Array.isArray(Own[Key]) && Own[Key].length === 3 ? Own[Key].map(Number) : Initial);
    return { Row, Shape: ShapeOf(Row), Along, Position: Triple("Position", [0, 0, 0]), Rotation: Triple("Rotation", [0, 0, 0]), Scale: Triple("Scale", [1, 1, 1]) };
  });
}

// Scene cameras: their bodies and optics, and Turn, where each stands on an arc in front and left of the Showcase (the viewport places
// them from the Showcase's bounds, aimed at its middle).
const LensFront = { film: [0, 0.13, -0.33], digital: [0, 0.08, -0.3], mirrorless: [0, 0.043, -0.13] };
export function CameraPlacements(Rows, Values, Hidden) {
  return Rows.filter((Row) => Row.Panel === "camera" && !IsEditorCamera(Row) && !HiddenUp(Rows, Hidden, Row)).map((Row, Index) => {
    const Own = Values[Row.Id] || {};
    const Read = (Name, Fallback) => (Number.isFinite(+Own[Name]) && Own[Name] !== null && Own[Name] !== "" ? +Own[Name] : Fallback);
    return {
      Row,
      Body: CameraBodyOf(Row.Id, Own["Camera body"]),
      Tripod: Own.Tripod !== false,
      Mount: MountOf(Own),
      Turn: (-34 - Index * 22) * Rad,
      Focal: Read("Focal Length", 35),
      Sensor: Read("Sensor Width", 36),
      Subject: Read("Subject Distance", 10),
      Aspect: Row.Id === "cine" ? 1.5 : 16 / 9,
    };
  });
}

// Level vehicles: where each parks, in a row 5 m apart and 9.5 m behind the Showcase line (shifted left, where the default view looks), turned to show its nose.
export const VehicleSpacing = 5;
export function VehiclePlacements(Rows, Values, Hidden) {
  const Shown = Rows.filter((Row) => Row.Panel === VehicleAssetPanel);
  return Shown.filter((Row) => !HiddenUp(Rows, Hidden, Row)).map((Row) => {
    const Slot = Shown.indexOf(Row);
    return { Row, Model: Row.Model, Paint: PaintOf(Row, Values[Row.Id] || {}), At: [(Slot - (Shown.length - 1) / 2) * VehicleSpacing - 3, 0, -9.5], Turn: Math.PI - 0.55 };
  });
}

// The sun for the viewport: direction, colour and strength.
export function SunLight(Sun, Medium) {
  const Manual = !!Sun("Manual direction");
  const Solved = Solar({ Year: Sun("Year"), UtcOffset: Sun("UTC offset"), Month: Sun("Month"), Day: Sun("Day of Month"), Latitude: Sun("Latitude"), Longitude: Sun("Longitude"), LocalHours: Sun("Local Hours") ?? 12 });
  const Elevation = Manual ? Sun("Manual elevation") ?? Solved.Elevation : Solved.Elevation;
  const Azimuth = Manual ? Sun("Manual azimuth") ?? Solved.Azimuth : Solved.Azimuth;
  const Tint = SunColour(Sun);
  const Beam = SunBeam(Medium, Tint, Elevation);
  return { Elevation, Azimuth, Direction: Direction(Elevation, Azimuth), Tint, Colour: Beam.Colour, Strength: Beam.Strength, Beam: Beam.Intensity, Latitude: +Sun("Latitude") || 0, Hours: +(Sun("Local Hours") ?? 12) };
}

// Star field: the Stars object's catalogue (BakedMaps.js, the same stars as its star map) as points drawn at a fixed size in pixels (so
// they stay sharp at any zoom, unlike stars baked into the sky image), kept around the camera at a fixed fraction of its far plane. A
// star's size and gain follow its magnitude under the limiting magnitude (StarLook), times Brightness and Point Size; they fade towards
// the horizon where the air is thickest, come out as the sun goes down (none above −4°, all by −14°) and are drawn behind the shapes.
// The field turns about the celestial pole (up at the Sun's latitude, due north) by Celestial rotation plus 15° an hour of the Sun's
// local time, so stars rise in the east. Twinkle is not drawn (it would keep the idle viewport redrawing).
export { StarCount };
function StarField() {
  const { Positions, Colours, Magnitudes } = StarCatalogue();
  const Geometry = new THREE.BufferGeometry();
  Geometry.setAttribute("position", new THREE.BufferAttribute(Positions, 3));
  Geometry.setAttribute("colour", new THREE.BufferAttribute(Colours, 3));
  Geometry.setAttribute("magnitude", new THREE.BufferAttribute(Magnitudes, 1));
  const Material = new THREE.ShaderMaterial({
    uniforms: { uRadius: { value: 100 }, uShown: { value: 0 }, uScale: { value: 1 }, uLimit: { value: 5.5 }, uGain: { value: 1 }, uSize: { value: 1 } },
    vertexShader: `
      attribute vec3 colour; attribute float magnitude;
      uniform float uRadius, uScale, uLimit, uGain, uSize; varying vec3 vColour; varying float vUp;
      void main() {
        float Lead = clamp((uLimit - magnitude) / (uLimit + 1.5), 0.0, 1.0), Bright = pow(Lead, 2.2);
        float Seen = smoothstep(0.0, 1.0, clamp((uLimit + 0.6 - magnitude) / 0.8, 0.0, 1.0));
        vColour = colour * (0.3 + 0.7 * Bright) * uGain * Seen;
        vUp = (modelMatrix * vec4(position, 0.0)).y;
        gl_Position = projectionMatrix * modelViewMatrix * vec4(position * uRadius, 1.0);
        gl_PointSize = Seen > 0.0 ? (1.1 + Bright * 2.6) * uSize * uScale : 0.0;
      }`,
    fragmentShader: `
      uniform float uShown; varying vec3 vColour; varying float vUp;
      void main() {
        float Fall = 1.0 - smoothstep(0.15, 0.5, length(gl_PointCoord - 0.5));
        float Air = smoothstep(0.0, 0.18, vUp);
        gl_FragColor = vec4(vColour * Fall * Air * uShown, 1.0);
      }`,
    blending: THREE.AdditiveBlending,
    transparent: true,
    depthWrite: false,
    fog: false,
    toneMapped: false,
  });
  const Stars = new THREE.Points(Geometry, Material);
  Stars.frustumCulled = false;
  Stars.renderOrder = -5;
  Stars.raycast = () => {};
  return Stars;
}

export default function Viewport3D({ CameraState = null, CaptureScene = null, Rows, Values, Hidden, Selected, Picked = [], Select, Air, Sun, Stars = () => undefined, Flare = () => undefined, StarsOff = false, FlareOff = false, FrameToken = 0, Grid = true, ShowCentres = true, ShowCentroids = true, Anemometer = true, AnemometerAt = [3.2, 4.2], MoveAnemometer = () => undefined, ObjectWorkspace = null, WorkspaceDebug = "lit", SceneBridge = null, OnSceneUv = null, ActiveLobby = "", RunMode = "EDIT" }) {
  const Host = useRef(null), Scene = useRef(null), Latest = useRef({}), Readout = useRef(null);
  const LastFrameToken = useRef(FrameToken);
  const [Failed, Fail] = useState("");
  const [LobbyLodRevision, SetLobbyLodRevision] = useState(0);
  const Drive = useRef(null), DriveInput = useRef({}), DriveStart = useRef(0), DriveCam = useRef(null);
  const [DriveCameraMode, SetDriveCameraMode] = useState("chase");
  const ChooseDriveCamera = mode => {DriveInput.current={}; DriveCam.current?.setMode(mode);SetDriveCameraMode(mode);Scene.current?.Touch();};
  const [DriveStatus, SetDriveStatus] = useState({state:"idle", speed:0});
  const Medium = SkyMedium(Air);
  const Light = SunLight(Sun, Medium);
  const Field = StarSettings(Stars);
  const Lens = FlareSettings(Flare);
  const Chosen = new Set(LobbyOf(ActiveLobby)?.Training && RunMode !== "EDIT" ? [] : [Selected, ...Picked]);
  const Placed = Placements(Rows, Values, Hidden);
  const FernRows = Rows.filter((Row) => Row.Panel === "fern");
  const Ferns = FernRows.filter((Row) => !HiddenUp(Rows, Hidden, Row));
  const MeshRevision = useMeshRevision(); // Follow-up 85: imported meshes arrive from IndexedDB after the first draw
  const Posed = CameraPlacements(Rows, Values, Hidden).filter(({Row}) => !Row.Lobby);
  const Parked = VehiclePlacements(Rows, Values, Hidden).filter(({Row}) => !Row.Lobby);
  const Lamps = LightPlacements(Rows, Values, (Row) => HiddenUp(Rows, Hidden, Row)).filter(({Row}) => !Row.Lobby);
  const WorldExamples = Rows.filter((Row) => ["landscape", "spline"].includes(Row.Panel) && !HiddenUp(Rows, Hidden, Row));
  const Fields = Rows.filter((Row) => Row.Panel === "forcefield" && !HiddenUp(Rows, Hidden, Row));

  // One renderer for the viewport's life.
  useEffect(() => {
    let Built;
    try {
      const Canvas = document.createElement("canvas");
      Canvas.className = "viewport-3d-canvas";
      Canvas.tabIndex = 0;
      Canvas.setAttribute("aria-label", "3D viewport");
      Host.current.appendChild(Canvas);
      // Lens flare: a 2D layer over the view, redrawn with every frame.
      const Layer = document.createElement("canvas");
      Layer.className = "viewport-3d-flare";
      Layer.setAttribute("aria-hidden", "true");
      Host.current.appendChild(Layer);
      const View = new Stage(Canvas, { background: "#0b0b0d", grid: true, shadows: true });
      DriveCam.current = new DriveCamera(View,Canvas,()=>Latest.current.DriveMode === "PLAY" || Latest.current.DriveMode === "PAUSE");
      // Sky: the sky-view map (BakedMaps.js, with the sun's disc in it) copied in and used as the scene background, which three.js
      // draws at infinity. It doesn't depend on the camera's position or its near and far planes, so zooming never cuts it.
      const SkyImage = document.createElement("canvas");
      SkyImage.width = 1024;
      SkyImage.height = 512;
      const SkyTexture = new THREE.CanvasTexture(SkyImage);
      SkyTexture.colorSpace = THREE.SRGBColorSpace;
      SkyTexture.mapping = THREE.EquirectangularReflectionMapping;
      View.scene.background = SkyTexture;
      const Stars = StarField();
      View.scene.add(Stars);
      const Lights = View.scene.children.filter((Each) => Each.isLight);
      const Hemisphere = Lights.find((Each) => Each.isHemisphereLight);
      const Fill = Lights.find((Each) => Each.isDirectionalLight && Each !== View.sun);
      if (Fill) Fill.intensity = 0;
      View.sun.shadow.mapSize.set(1024, 1024);
      View.sun.shadow.normalBias = .045;
      // Ground: the Atmosphere's ground colour. It follows the camera across and reaches just short of the far plane (which the camera
      // rig moves with the zoom), fading into haze the colour of the sky's own ground at the horizon, so it has no visible edge.
      View.ground.visible = false;
      const Ground = new THREE.Mesh(new THREE.CircleGeometry(1, 128), new THREE.MeshStandardMaterial({ color: "#808080", roughness: 0.95 }));
      Ground.rotation.x = -Math.PI / 2;
      Ground.position.y = -0.002;
      Ground.receiveShadow = true;
      Ground.raycast = () => {};
      View.scene.add(Ground);
      // The sun light follows the sun direction around whatever is out (frame() would put it back over the camera's shoulder).
      let Around = new THREE.Sphere(new THREE.Vector3(), 4);
      const AimSun = (Sphere = Around) => {
        Around = Sphere;
        const Toward = new THREE.Vector3(...(Latest.current.SunDirection || [0, 1, 0]));
        View.sun.position.copy(Around.center).addScaledVector(Toward, Around.radius + 30);
        View.sun.target.position.copy(Around.center);
        const Reach = Around.radius + 2;
        Object.assign(View.sun.shadow.camera, { left: -Reach, right: Reach, top: Reach, bottom: -Reach, near: 0.1, far: Around.radius * 2 + 60 });
        View.sun.shadow.camera.updateProjectionMatrix();
      };
      // The flare: where the sun lands on screen, how much of its disc the shapes leave showing (five rays: its centre and four points
      // on its drawn edge), faded as it nears the frame's edge and as it sets.
      const Caster = new THREE.Raycaster();
      const DrawFlare = () => {
        const Width = Canvas.clientWidth, Height = Canvas.clientHeight, Ratio = View.renderer.getPixelRatio();
        if (Layer.width !== Math.round(Width * Ratio) || Layer.height !== Math.round(Height * Ratio)) {
          Layer.width = Math.round(Width * Ratio);
          Layer.height = Math.round(Height * Ratio);
        }
        const Brush = Layer.getContext("2d");
        Brush.setTransform(1, 0, 0, 1, 0, 0);
        Brush.clearRect(0, 0, Layer.width, Layer.height);
        const Now = Latest.current;
        let Strength = 0, Drawn = 0;
        const Toward = new THREE.Vector3(...(Now.SunDirection || [0, 1, 0])).normalize();
        const Ahead = View.camera.getWorldDirection(new THREE.Vector3());
        if (Now.Lens?.Enabled && !Now.FlareOff && Now.FlareAtlas && Toward.dot(Ahead) > 0.05) {
          const At = View.camera.position.clone().addScaledVector(Toward, View.camera.near * 4 + 1).project(View.camera);
          const Edge = Math.max(0, Math.min(1, (1.2 - Math.max(Math.abs(At.x), Math.abs(At.y))) / 0.3));
          const Setting = Math.max(0, Math.min(1, (Now.SunElevation + 0.6) / 2));
          let Clear = 0;
          if (Edge > 0 && Setting > 0) {
            const Side = new THREE.Vector3().crossVectors(Toward, Math.abs(Toward.y) > 0.98 ? new THREE.Vector3(1, 0, 0) : new THREE.Vector3(0, 1, 0)).normalize();
            const Lift = new THREE.Vector3().crossVectors(Side, Toward);
            const Reach = Math.tan(SunAngularRadius * 4);
            // Light fixtures are editor props (where the lights are), not scene geometry, so they don't hide the sun.
            const Targets = Built?.Group ? Built.Group.children.filter((Each) => !Each.userData.light) : [];
            for (const [A, B] of [[0, 0], [1, 0], [-1, 0], [0, 1], [0, -1]]) {
              const Ray = Toward.clone().addScaledVector(Side, A * Reach).addScaledVector(Lift, B * Reach).normalize();
              Caster.set(View.camera.position, Ray);
              if (!Caster.intersectObjects(Targets, true).length) Clear += 0.2;
            }
          }
          Strength = Clear * Edge * Setting * (0.35 + 0.65 * Math.min(1, Now.SunStrength || 0));
          Brush.setTransform(Ratio, 0, 0, Ratio, 0, 0);
          Drawn = PaintFlare(Brush, Now.FlareAtlas, Now.Lens, { X: ((At.x + 1) / 2) * Width, Y: ((1 - At.y) / 2) * Height, Width, Height, Strength });
        }
        // Where the sun is on the canvas (fractions; off the canvas or behind the camera is "off"), for checks.
        const SunAt = View.camera.position.clone().addScaledVector(Toward, View.camera.near * 4 + 1).project(View.camera);
        Canvas.dataset.sunAt = Toward.dot(Ahead) > 0 && Math.abs(SunAt.x) <= 1 && Math.abs(SunAt.y) <= 1 ? [((SunAt.x + 1) / 2).toFixed(3), ((1 - SunAt.y) / 2).toFixed(3)].join(" ") : "off";
        Canvas.dataset.flare = (Strength * (Now.Lens?.Enabled && !Now.FlareOff ? Now.Lens.Intensity : 0)).toFixed(2);
        Canvas.dataset.flareSprites = String(Drawn);
      };
      // Follow-up 66: selection is an outline around what is chosen (no bounding boxes). The chosen objects' solid parts are on layer 5
      // (the selected one) or 6 (the others picked with it); they are drawn flat into a mask (red, green), and a full-screen pass draws
      // a 2–3 px line where the mask ends, in the accent colour (or pale gold for the others), with a faint tint over the selected one.
      const Mask = new THREE.WebGLRenderTarget(1, 1);
      const MaskCamera = new THREE.PerspectiveCamera();
      const Flat = (Hex) => new THREE.MeshBasicMaterial({ color: Hex, fog: false, toneMapped: false });
      const MaskSelected = Flat(0xff0000), MaskOthers = Flat(0x00ff00);
      const Linear = (Hex) => new THREE.Vector3(...[1, 3, 5].map((At) => parseInt(Hex.slice(At, At + 2), 16) / 255));
      const Line = new THREE.Mesh(
        new THREE.PlaneGeometry(2, 2),
        new THREE.ShaderMaterial({
          uniforms: { uMask: { value: Mask.texture }, uTexel: { value: new THREE.Vector2() }, uSelected: { value: Linear(Accent) }, uOthers: { value: Linear("#ffd98a") } },
          vertexShader: `varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }`,
          fragmentShader: `
            uniform sampler2D uMask; uniform vec2 uTexel; uniform vec3 uSelected, uOthers; varying vec2 vUv;
            void main() {
              vec4 Here = texture2D(uMask, vUv);
              float NearSelected = 0.0, NearOthers = 0.0;
              for (int Step = 0; Step < 16; Step++) {
                float Turn = float(Step) * 0.39269908;
                for (int Ring = 1; Ring <= 2; Ring++) {
                  vec4 Seen = texture2D(uMask, vUv + vec2(cos(Turn), sin(Turn)) * uTexel * float(Ring) * 1.35);
                  NearSelected = max(NearSelected, Seen.r);
                  NearOthers = max(NearOthers, Seen.g);
                }
              }
              float EdgeSelected = NearSelected * (1.0 - Here.r);
              float EdgeOthers = NearOthers * (1.0 - max(Here.r, Here.g));
              float Tint = Here.r * 0.07;
              vec3 Colour = EdgeSelected > 0.01 || EdgeOthers <= 0.01 ? uSelected : uOthers;
              gl_FragColor = vec4(Colour, max(max(EdgeSelected, EdgeOthers), Tint));
            }`,
          transparent: true,
          depthTest: false,
          depthWrite: false,
          toneMapped: false,
        }),
      );
      Line.frustumCulled = false;
      const LineScene = new THREE.Scene();
      LineScene.add(Line);
      const LineCamera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
      const Clear = new THREE.Color();
      const DrawOutline = () => {
        if (!Latest.current.Outlined) return;
        const Renderer = View.renderer, Size = Renderer.getDrawingBufferSize(new THREE.Vector2());
        if (Mask.width !== Size.x || Mask.height !== Size.y) Mask.setSize(Size.x, Size.y);
        Line.material.uniforms.uTexel.value.set(1 / Size.x, 1 / Size.y);
        const Background = View.scene.background, Haze = View.scene.fog, Shadows = Renderer.shadowMap.autoUpdate;
        const Alpha = Renderer.getClearAlpha();
        Renderer.getClearColor(Clear);
        View.scene.background = null;
        View.scene.fog = null;
        Renderer.shadowMap.autoUpdate = false;
        MaskCamera.copy(View.camera);
        Renderer.setRenderTarget(Mask);
        Renderer.setClearColor(0x000000, 0);
        Renderer.clear();
        Renderer.autoClear = false;
        for (const [Layer, Paint] of [[6, MaskOthers], [5, MaskSelected]]) {
          MaskCamera.layers.set(Layer);
          View.scene.overrideMaterial = Paint;
          Renderer.render(View.scene, MaskCamera);
        }
        View.scene.overrideMaterial = null;
        Renderer.setRenderTarget(null);
        Renderer.setClearColor(Clear, Alpha);
        Renderer.render(LineScene, LineCamera);
        Renderer.autoClear = true;
        Renderer.shadowMap.autoUpdate = Shadows;
        View.scene.background = Background;
        View.scene.fog = Haze;
      };
      // Follow-up 66: the centre-of-mass and centroid marks (the Grid and debug menu's switches) sit in their own group, outside the
      // shapes, so they never catch a click, a framing box or the flare's rays.
      const Marks = new THREE.Group();
      Marks.name = "Debug marks";
      View.scene.add(Marks);
      // Follow-up 69: the anemometer (Anemometer.js), standing in the scene outside the shapes so it never joins a framing box or a
      // pick. Its cups and vane are driven by the wind field at its own position (WindSample.js), and the readout card follows it.
      const Station = AnemometerAsset();
      View.scene.add(Station);
      const Gauge = Station.userData.instrument;
      // Follow-up 70: it is chosen by clicking it (a click elsewhere lets it go); only then does its readout card show, and a ring
      // marks it on the ground.
      const Halo = new THREE.Mesh(new THREE.RingGeometry(0.72, 0.78, 64), new THREE.MeshBasicMaterial({ color: Accent, transparent: true, opacity: 0.9, depthWrite: false }));
      Halo.rotation.x = -Math.PI / 2;
      Halo.position.y = 0.012;
      Halo.visible = false;
      Halo.raycast = () => {};
      Station.add(Halo);
      const ChooseStation = (On) => {
        if (Halo.visible === On) return;
        Halo.visible = On;
        Canvas.dataset.anemometerChosen = On ? "1" : "0";
        Dirty = true;
      };
      const Reading = { Trace: new Array(120).fill(null), Since: 0, Painted: 0, Spin: 0, Turn: null, Sample: null, Clock: 0 };
      const MoveStation = () => {
        const Wind = Latest.current.Wind || [];
        const At = Station.position;
        Station.visible = Latest.current.Anemometer !== false;
        if (!Station.visible) {
          if (Readout.current) Readout.current.hidden = true;
          return false;
        }
        Reading.Clock = performance.now() / 1000;
        const Sample = SampleWind(Wind, At.x, At.z, CupHeight, Reading.Clock);
        // The trace starts with half a minute of the field's history at this spot, so it never looks switched off (and a move
        // rewrites it for the new spot).
        const Spot = At.x.toFixed(2) + "," + At.z.toFixed(2) + "," + Wind.length;
        if (Reading.Spot !== Spot && !Carry) {
          Reading.Spot = Spot;
          Reading.Trace = Reading.Trace.map((_, Back) => SampleWind(Wind, At.x, At.z, CupHeight, Reading.Clock - (Reading.Trace.length - Back) * 0.25).Speed);
          Reading.Since = 0.25;
        }
        Reading.Sample = Sample;
        // A cup rotor runs at about a third of the wind speed at its cups' centres (a cup's arm is 16 cm).
        const Step = Math.min(0.05, Reading.Clock - (Reading.Last ?? Reading.Clock));
        Reading.Last = Reading.Clock;
        Reading.Spin += ((Sample.Speed / 3) / 0.16) * Step;
        Gauge.Rotor.rotation.y = Reading.Spin;
        // The vane's nose swings into the wind on a damped spring (a still day leaves it where it was).
        const Goal = Math.PI - (Sample.From * Math.PI) / 180;
        if (Reading.Turn === null) Reading.Turn = { Angle: Goal, Rate: 0 };
        if (Sample.Speed > 0.2) {
          const Off = Math.atan2(Math.sin(Goal - Reading.Turn.Angle), Math.cos(Goal - Reading.Turn.Angle));
          Reading.Turn.Rate += (Off * 26 - Reading.Turn.Rate * 6.5) * Step;
        } else Reading.Turn.Rate *= 0.9;
        Reading.Turn.Angle += Reading.Turn.Rate * Step;
        Gauge.Vane.rotation.y = Reading.Turn.Angle;
        Gauge.Beacon.material.color.set(Math.sin(Reading.Clock * 3.4) > 0.6 ? "#ff3b30" : "#5a1410");
        // Four samples a second into thirty seconds of history; the screen and the card redraw at that rate.
        Reading.Since += Step;
        if (Reading.Since >= 0.25) {
          Reading.Since = 0;
          Reading.Trace.push(Sample.Speed);
          Reading.Trace.shift();
          const Recent = Reading.Trace.slice(-40).filter((Each) => Each !== null);
          const Gust = Math.max(Sample.Speed, ...Recent);
          PaintScreen(Gauge, { Speed: Sample.Speed, From: Sample.From, Cardinal: Cardinal(Sample.From), Force: Beaufort(Sample.Speed), Gust });
          PaintReadout(Sample, Gust);
          Canvas.dataset.anemometer = JSON.stringify({ X: +At.x.toFixed(2), Z: +At.z.toFixed(2), Height: CupHeight, Speed: +Sample.Speed.toFixed(3), From: +Sample.From.toFixed(1), Steady: +Sample.Steady.toFixed(3), Sources: Wind.length });
          // Where the logger box lands on the canvas (fractions), for checks and tools that aim at the instrument.
          const Mast = new THREE.Vector3(At.x, 1.02, At.z).project(View.camera);
          Canvas.dataset.anemometerScreen = JSON.stringify([+((Mast.x + 1) / 2).toFixed(4), +((1 - Mast.y) / 2).toFixed(4)]);
        }
        // The card rides above the instrument; behind the camera it hides.
        const Card = Readout.current;
        if (Card && !Halo.visible) Card.hidden = true;
        else if (Card) {
          const Over = new THREE.Vector3(At.x, 2.45, At.z).project(View.camera);
          const Box = Host.current?.getBoundingClientRect();
          Card.hidden = Over.z > 1 || !Box;
          // It stays wholly inside the view (near an edge it slides along it, and its pointer hides).
          if (Box) {
            const Wide = Card.offsetWidth || 232, Tall = Card.offsetHeight || 150;
            const Left = ((Over.x + 1) / 2) * Box.width, Top = ((1 - Over.y) / 2) * Box.height;
            const SetLeft = Math.min(Box.width - Wide / 2 - 8, Math.max(Wide / 2 + 8, Left)), SetTop = Math.min(Box.height - 8, Math.max(Tall + 10, Top));
            Card.style.transform = `translate(${SetLeft}px, ${SetTop}px) translate(-50%, -100%)`;
            Card.classList.toggle("anemo-pinned", Math.abs(SetLeft - Left) > 1 || Math.abs(SetTop - Top) > 1);
          }
        }
        return true;
      };
      const PaintReadout = (Sample, Gust) => {
        const Card = Readout.current;
        if (!Card) return;
        const Put = (Name, Text) => {
          const Spot = Card.querySelector(`[data-read="${Name}"]`);
          if (Spot && Spot.textContent !== Text) Spot.textContent = Text;
        };
        Put("speed", Sample.Speed.toFixed(1));
        Put("from", `${Cardinal(Sample.From)} ${Math.round(Sample.From)}°`);
        Put("force", `F${Beaufort(Sample.Speed)}`);
        Put("gust", `${Gust.toFixed(1)}`);
        Put("mean", `${Sample.Steady.toFixed(1)}`);
        Put("where", `X ${Station.position.x.toFixed(1)} · Z ${Station.position.z.toFixed(1)} · ${CupHeight.toFixed(1)} m`);
        const Needle = Card.querySelector(".anemo-needle");
        if (Needle) Needle.style.transform = `rotate(${Sample.From}deg)`;
        const Plot = Card.querySelector("canvas");
        if (Plot) {
          const Brush = TraceBrush(Plot, 196, 46);
          const Kept = Reading.Trace.map((Each, At) => ({ X: At / (Reading.Trace.length - 1), Y: Each })).filter((Each) => Each.Y !== null);
          const Top = Math.max(2, ...Kept.map((Each) => Each.Y)) * 1.15;
          PaintTrace(Brush, { Width: 196, Height: 46, Points: Kept, Top, Plot: { Left: 2, Right: 24, Top: 4, Bottom: 4 }, Reference: Sample.Steady, Short: "below", Decimals: 0 });
        }
      };
      // Drag the instrument across the ground (a press on it takes over from the camera until release).
      const Sight = new THREE.Raycaster(), Level = new THREE.Plane(new THREE.Vector3(0, 1, 0), 0), Pointer = new THREE.Vector2();
      const Aim = (Event) => {
        const Box = Canvas.getBoundingClientRect();
        Pointer.set(((Event.clientX - Box.left) / Box.width) * 2 - 1, -((Event.clientY - Box.top) / Box.height) * 2 + 1);
        Sight.setFromCamera(Pointer, View.camera);
      };
      let PaintStroke = null;
      const PaintHit = (Event) => {
        Aim(Event);
        const Hit = Sight.intersectObjects(Built?.Group?.children || [], true).find((Each) => Each.object.userData.componentId && Each.uv);
        return ScenePaintHit(Hit, Latest.current.WorkspaceId);
      };
      const PaintDown = (Event) => {
        const Paint = Latest.current.SceneBridge?.current?.Painter;
        if (!Paint?.Active || Event.button !== 0 || Event.altKey || Event.shiftKey) return;
        const Hit = PaintHit(Event);
        if (!Hit) return;
        Event.stopImmediatePropagation(); Event.preventDefault();
        Canvas.setPointerCapture?.(Event.pointerId);
        PaintStroke = Event.pointerId;
        Paint.Down(Hit, Event);
      };
      const PaintMove = (Event) => { if (PaintStroke === Event.pointerId) Latest.current.SceneBridge?.current?.Painter?.Move(PaintHit(Event), Event); };
      const PaintUp = (Event) => { if (PaintStroke !== Event.pointerId) return; PaintStroke = null; Latest.current.SceneBridge?.current?.Painter?.Up(); Event.stopPropagation(); };
      Host.current.addEventListener("pointerdown", PaintDown, true);
      window.addEventListener("pointermove", PaintMove);
      window.addEventListener("pointerup", PaintUp, true);
      window.addEventListener("pointercancel", PaintUp, true);
      let Carry = null;
      const Grab = (Event) => {
        if (Event.button !== 0 || !Station.visible || Event.target !== Canvas) return;
        Aim(Event);
        if (!Sight.intersectObject(Station, true).length) return;
        Event.stopPropagation();
        Event.preventDefault();
        const Spot = Sight.ray.intersectPlane(Level, new THREE.Vector3());
        Carry = { Offset: Spot ? Station.position.clone().sub(Spot).setY(0) : new THREE.Vector3(), Moved: false };
        Canvas.dataset.anemometerDrag = "1";
      };
      const Carrying = (Event) => {
        if (!Carry) return;
        Aim(Event);
        const Spot = Sight.ray.intersectPlane(Level, new THREE.Vector3());
        if (!Spot) return;
        Station.position.set(Spot.x + Carry.Offset.x, 0, Spot.z + Carry.Offset.z);
        Carry.Moved = true;
        Dirty = true;
      };
      const Drop = (Event) => {
        if (!Carry) return;
        Event.stopPropagation();
        if (Carry.Moved) Latest.current.MoveAnemometer?.([+Station.position.x.toFixed(2), +Station.position.z.toFixed(2)]);
        // A press that lands on it chooses it, moved or not.
        ChooseStation(true);
        Carry = null;
        delete Canvas.dataset.anemometerDrag;
      };
      // A double-click on it brings the camera in close.
      Canvas.addEventListener("dblclick", (Event) => {
        if (!Station.visible) return;
        Aim(Event);
        if (!Sight.intersectObject(Station, true).length) return;
        View.frame(new THREE.Box3().setFromObject(Station), { keepAngle: true });
        AimSun();
        Dirty = true;
      });
      const Holder = Host.current;
      Holder.addEventListener("pointerdown", Grab, true);
      window.addEventListener("pointermove", Carrying);
      Holder.addEventListener("pointerup", Drop, true);
      window.addEventListener("pointerup", Drop);
      // Draw only when something changed: the camera moved, or the scene was touched.
      let Dirty = true, Last = "";
          View.renderer.setAnimationLoop(() => {
        if (!Canvas.offsetParent) return;
        const Now = performance.now();
        const Step = Math.min(0.05, (Now - View.lastTime) / 1000);
        View.lastTime = Now;
        // Driving levels can be hundreds of metres long; don't clamp their
        // authored overview camera to the small-object editor's 150 m limit.
        const maxViewDistance = 600;
        View.rig.goal.distance = Math.min(maxViewDistance, Math.max(0.6, View.rig.goal.distance));
        // The camera stays above the ground (8 cm up at least): from below, the ground vanishes and the shapes turn to silhouettes.
        const Goal = View.rig.goal;
        if(!Drive.current) {Goal.target.y = Math.max(0, Goal.target.y);
        Goal.pitch = Math.max(Goal.pitch, Math.asin(Math.max(-1, Math.min(1, (0.08 - Goal.target.y) / Goal.distance))));}
        View.rig.update(Step);
        Canvas.dataset.cameraDistance=View.rig.distance.toFixed(1);
        Canvas.dataset.cameraAngle=[View.rig.yaw,View.rig.pitch].map(v=>v.toFixed(5)).join(',');
        Canvas.dataset.cameraPose=JSON.stringify({target:View.rig.target.toArray(), yaw:View.rig.yaw, pitch:View.rig.pitch, distance:View.rig.distance, focal:View.rig.focal});
        if (CameraState && !Drive.current) CameraState.current = { ...CameraState.current, yaw:View.rig.yaw, pitch:View.rig.pitch, scene:{ target:View.rig.target.toArray(), distance:View.rig.distance, focal:View.rig.focal, lobby:Latest.current.ActiveLobby } };
        const driving = Drive.current;
        if (driving && Latest.current.DriveMode === "PLAY") {
          try {
            driving.accumulator = Math.min(.25, driving.accumulator + Math.max(0, (Now-driving.lastStep)/1000)); driving.lastStep=Now;
            while(driving.accumulator >= 1/120) { driving.physics.step(1/120,DriveInput.current); driving.accumulator -= 1/120; }
            const pose = driving.physics.pose();
            if (pose.position[1] < -8 || !pose.position.every(Number.isFinite)) driving.physics.reset();
            const car=Built.Group?.children.find(o=>o.userData.componentId==="vehicle-hero" && o.userData.lobbySurface);
            if(car){
              const q=new THREE.Quaternion(...pose.rotation);
              if(driving.wheelVisual?.car!==car){driving.wheelVisual?.dispose();driving.wheelVisual=animateVehicleWheels(car,Latest.current.ActiveLobby);}
              driving.wheelVisual?.update(pose.wheels);
              car.quaternion.copy(q).multiply(driving.modelYaw);
              car.position.set(...pose.position).sub(new THREE.Vector3(0,1.08,0).applyQuaternion(q));
              car.updateMatrixWorld(true);
              driving.lastPose=pose;
            }
            Canvas.dataset.driveVisualWheels=String(driving.wheelVisual?.count||0);Canvas.dataset.driveWheelAngles=pose.wheels.map(w=>w.rotation.toFixed(3)).join(",");Canvas.dataset.driveEngineRpm=pose.rpm.toFixed(0);Canvas.dataset.driveGear=String(pose.gear);Canvas.dataset.driveCameraRight=new THREE.Vector3(1,0,0).applyQuaternion(View.camera.quaternion).toArray().map(v=>v.toFixed(4)).join(",");Canvas.dataset.driveSpeed=pose.speed.toFixed(2);Canvas.dataset.drivePosition=pose.position.map(v=>v.toFixed(2)).join(",");Canvas.dataset.driveContacts=String(pose.contacts);
            if(Now-driving.lastHud>250){driving.lastHud=Now;SetDriveStatus({state:"ready",speed:pose.speed});}
            Dirty=true;
          } catch(error) { console.error("Training physics failed",error); Latest.current.DriveMode="PAUSE";SetDriveStatus({state:"error",message:String(error?.message||error),speed:0}); }
        }
        if (driving && ["PLAY","PAUSE"].includes(Latest.current.DriveMode)) {
          DriveCam.current?.update(driving.lastPose || driving.physics.pose(),Step);
          Canvas.dataset.driveCameraRight=new THREE.Vector3(1,0,0).applyQuaternion(View.camera.quaternion).toArray().map(v=>v.toFixed(4)).join(",");Dirty=true;
        }
        if (!driving && View.camera.position.y < 0.08) {
          View.rig.pitch = Math.max(View.rig.pitch, Math.asin(Math.max(-1, Math.min(1, (0.08 - View.rig.target.y) / View.rig.distance))));
          View.rig.apply();
        }
        // The anemometer turns whenever it is out, so the view redraws while it does.
        if (MoveStation()) Dirty = true;
        const Seen = View.camera.matrixWorld.elements.map((Each) => Each.toFixed(5)).join(",") + View.camera.fov.toFixed(3) + View.canvas.width + "x" + View.canvas.height;
        if (!Dirty && Seen === Last) return;
        Last = Seen;
        Dirty = false;
        const Reach = View.camera.far * 0.92;
        Stars.position.copy(View.camera.position);
        Stars.material.uniforms.uRadius.value = View.camera.far * 0.6;
        Stars.material.uniforms.uScale.value = View.renderer.getPixelRatio();
        Ground.position.set(View.camera.position.x, -0.002, View.camera.position.z);
        Ground.scale.setScalar(Reach);
        if (View.scene.fog) {
          // Haze starts well past the shapes at any zoom and is complete where the ground ends.
          View.scene.fog.near = Math.min(Reach * 0.5, View.rig.distance * 4 + 40);
          View.scene.fog.far = Reach;
        }
        // The dot grid only reads when looking down; edge-on its dots smear into streaks.
        View.grid.visible = Latest.current.Grid !== false && View.camera.position.y - View.rig.target.y > View.rig.distance * 0.2;
        const Floor = View.grid.material.uniforms;
        Floor.uFocus.value.copy(View.rig.target);
        Floor.uRadius.value = Math.max(6, View.rig.distance * 2.6);
        View.renderer.render(View.scene, View.camera);
        DrawOutline();
        DrawFlare();
        Canvas.dataset.frames = String(+(Canvas.dataset.frames || 0) + 1);
        // Where each object's centre lands on the canvas (fractions), for checks and tools that aim at objects.
        const Centres = {};
        for (const Each of View.content.children[0]?.children || []) {
          if (Each.userData.asset) continue;
          const At = Each.position.clone().project(View.camera);
          Centres[Each.userData.componentId] = [+((At.x + 1) / 2).toFixed(4), +((1 - At.y) / 2).toFixed(4)];
        }
        Canvas.dataset.centres = JSON.stringify(Centres);
        // Where each light prop's head lands (fractions), the same way.
        const Heads = {};
        for (const Each of View.content.children[0]?.children || []) {
          if (!Each.userData.light) continue;
          const At = Each.position.clone().setY(Each.userData.light.Height).project(View.camera);
          Heads[Each.userData.componentId] = [+((At.x + 1) / 2).toFixed(4), +((1 - At.y) / 2).toFixed(4)];
        }
        Canvas.dataset.lightHeads = JSON.stringify(Heads);
      });
      // Click (no drag) picks.
      let Down = null;
      Canvas.addEventListener("pointerdown", (Event) => (Down = { X: Event.clientX, Y: Event.clientY, Button: Event.button }));
      Canvas.addEventListener("pointerup", (Event) => {
        if (!Down || Down.Button !== 0 || Math.hypot(Event.clientX - Down.X, Event.clientY - Down.Y) > 4) return;
        ChooseStation(false);
        // A light's head (its invisible grab sphere, LightProps.js) wins over whatever else is under the cursor.
        const Heads = [];
        View.content.traverse((Each) => Each.userData.grab && Each.visible && Heads.push(Each));
        const Hit = (Heads.length && View.pick(Event.clientX, Event.clientY, Heads)) || View.pick(Event.clientX, Event.clientY);
        if (Hit) Latest.current.Select?.(Hit.componentId, { Add: Event.ctrlKey || Event.metaKey || Event.shiftKey });
      });
      Canvas.addEventListener("keydown", (Event) => {
        if (Event.key.toLowerCase() === "f" && !Latest.current.SceneBridge?.current?.Painter?.Active) Scene.current?.FrameChosen?.();
      });
      Built = { View, Canvas, Layer, SkyImage, SkyTexture, Hemisphere, Ground, AimSun, Stars, Marks, Station, Touch: () => (Dirty = true), Framed: false, Moved: false, Carrying: () => !!Carry };
      Built.Unhook = () => {
        Holder.removeEventListener("pointerdown", PaintDown, true);
        window.removeEventListener("pointermove", PaintMove);
        window.removeEventListener("pointerup", PaintUp, true);
        window.removeEventListener("pointercancel", PaintUp, true);
        Holder.removeEventListener("pointerdown", Grab, true);
        Holder.removeEventListener("pointerup", Drop, true);
        window.removeEventListener("pointermove", Carrying);
        window.removeEventListener("pointerup", Drop);
      };
      Scene.current = Built;
      if (CaptureScene) CaptureScene.current = (ExpectedLobby) => {
        if (Latest.current.ActiveLobby !== ExpectedLobby || Canvas.dataset.lobby !== ExpectedLobby || !Canvas.offsetParent || !Canvas.dataset.frames) return null;
        try {
          // Render without the editor's selection outlines or overlays; copy before WebGL discards its buffer.
          View.renderer.render(View.scene, View.camera);
          const image = document.createElement("canvas"); image.width=480; image.height=270;
          const context=image.getContext("2d");
          const sourceAspect=Canvas.width / Canvas.height, targetAspect=image.width / image.height;
          const w=sourceAspect > targetAspect ? Canvas.height*targetAspect : Canvas.width;
          const h=sourceAspect > targetAspect ? Canvas.height : Canvas.width/targetAspect;
          context.drawImage(Canvas,(Canvas.width-w)/2,(Canvas.height-h)/2,w,h,0,0,image.width,image.height);
          Built.Touch(); return image.toDataURL("image/jpeg", .8);
        } catch { return null; }
      };
      // Until the camera is moved by hand, keep the shapes framed when the viewport changes shape (it opens before the panels settle).
      for (const Name of ["pointerdown", "wheel"]) Canvas.addEventListener(Name, () => (Built.Moved = true), { passive: true });
      const Refit = new ResizeObserver(() => {
        if (Built.Moved || !Built.Bounds) return;
        View.resize();
        View.frame(Built.Bounds, { yaw: 24, pitch: 9, animate: false });
        Built.AimSun();
        Built.Touch();
      });
      Refit.observe(Host.current);
      Built.Refit = Refit;
    } catch (Problem) {
      Fail(String(Problem?.message || Problem));
    }
    return () => {
      if (!Built) return;
      DriveCam.current?.dispose();DriveCam.current=null;
      if (CaptureScene) CaptureScene.current = null;
      Built.View.resize = () => {}; // its ResizeObserver outlives the canvas
      Built.Refit.disconnect();
      Built.Unhook();
      Built.View.renderer.setAnimationLoop(null);
    Built.Group?.userData.uvTexture?.dispose();
    Built.Group?.traverse((Part) => { if (Part.userData.uvGeneratedGeometry || Part.userData.worldWorkspaceExample) Part.geometry?.dispose(); if (Part.userData.worldWorkspaceExample) Part.material?.dispose(); Part.userData.uvTexture?.dispose(); });
      Built.View.setContent(null);
      Built.View.renderer.dispose();
      Built.View.renderer.forceContextLoss();
      Built.Canvas.remove();
      Built.Layer.remove();
      Scene.current = null;
    };
  }, []);

  // The renderer's listeners read the latest props from here (the renderer itself is built once).
  Latest.current.ActiveLobby = ActiveLobby;
  Latest.current.DriveMode = LobbyOf(ActiveLobby)?.Training ? RunMode : "EDIT";
  Latest.current.Select = Select;
  Latest.current.SceneBridge = ObjectWorkspace?.Tool === "paint" ? SceneBridge : null;
  Latest.current.WorkspaceId = ObjectWorkspace?.Id;
  Latest.current.SunDirection = LobbyOf(ActiveLobby)?.Data.sun || Light.Direction;
  Latest.current.SunElevation = Light.Elevation;
  Latest.current.SunStrength = Light.Strength;
  Latest.current.Lens = Lens;
  Latest.current.FlareOff = FlareOff;
  Latest.current.Chosen = Chosen;
  Latest.current.Grid = ActiveLobby ? false : Grid;
  // Follow-up 69: the wind the anemometer reads, every Wind object that is out, and where it stands.
  Latest.current.Wind = Rows.filter((Row) => Row.Panel === "wind" && !HiddenUp(Rows, Hidden, Row)).map((Row) => Values[Row.Id] || {});
  Latest.current.Anemometer = ActiveLobby ? false : Anemometer;
  Latest.current.MoveAnemometer = MoveAnemometer;
  const StationKey = (AnemometerAt || []).join(",");
  useEffect(() => {
    const Built = Scene.current;
    if (!Built || Built.Carrying()) return;
    const [X = 3.2, Z = 4.2] = (AnemometerAt || []).map(Number);
    Built.Station.position.set(Number.isFinite(X) ? X : 3.2, 0, Number.isFinite(Z) ? Z : 4.2);
    Built.Touch();
  }, [StationKey]);
  useEffect(() => {
    Scene.current?.Touch();
  }, [Grid]);

  // Sky and sun.
  const SkyKey = JSON.stringify([Medium, Light.Elevation, Light.Azimuth, Light.Tint, Light.Latitude, Light.Hours, Field, StarsOff]);
  useEffect(() => {
    const Built = Scene.current;
    if (!Built) return;
    const lobby = LobbyOf(ActiveLobby);
    // Vector Yard spans 130 m. Give its sun map enough texels for cars and
    // cones, while keeping the smaller editor/lobby maps at their prior size.
    const shadowSize = lobby?.Training ? 2048 : 1024;
    const shadow = Built.View.sun.shadow;
    if (shadow.mapSize.x !== shadowSize) {
      shadow.mapSize.set(shadowSize, shadowSize);
      shadow.map?.dispose(); shadow.map = null;
    }
    shadow.normalBias = lobby?.Training ? .02 : .045;
    Built.Ground.visible = !lobby;
    Built.View.scene.background = lobby ? new THREE.Color().setRGB(...lobby.Data.sky) : Built.SkyTexture;
    if (lobby) {
      Built.View.scene.fog = null;
      Built.Hemisphere.color.setRGB(...lobby.Data.sky); Built.Hemisphere.groundColor.setRGB(...lobby.Data.sky); Built.Hemisphere.intensity = 3;
      Built.View.sun.color.setRGB(...lobby.Data.solar.map(v=>Math.min(1,v))); Built.View.sun.intensity = Math.max(...lobby.Data.solar);
      Built.Stars.visible = false; Built.AimSun(); Built.Touch(); return;
    }
    // The sky-view map (shared with the Atmosphere's BAKING section): the disc is drawn larger than life (×4) so it reads at viewport
    // sizes; below the horizon it carries on with the colour just above it (also the haze colour), so the thin sliver between the
    // ground's far edge and the true horizon doesn't show a seam; after dusk a faint airglow keeps the sky from going black.
    const SkyMap = SkyViewMap(Medium, Light);
    const Brush = Built.SkyImage.getContext("2d");
    Brush.drawImage(SkyMap.Canvas, 0, 0, Built.SkyImage.width, Built.SkyImage.height);
    Built.SkyTexture.needsUpdate = true;
    // Hemisphere light: the sky's colour 30–50° up, the ground bouncing the albedo; after dusk a moonlit blue fill takes over, so the
    // shapes stay readable at night (BakedMaps.js SkyFill, the same sums as the Sun's lighting LUT).
    const Fill = SkyFill(SkyMap.Band(50, 30), Light.Elevation, Medium, Light.Strength);
    Built.Hemisphere.color.setRGB(...Fill.Sky);
    Built.Hemisphere.groundColor.setRGB(...Fill.Ground);
    Built.Hemisphere.intensity = Fill.Intensity;
    // Haze: the sky's colour at the horizon, so distant ground fades into it the way it does outdoors.
    Built.View.scene.fog = new THREE.Fog(new THREE.Color().setRGB(...SkyMap.Band(1.4, 0.4)), 40, 300);
    const Beam = Built.View.sun;
    Beam.color.setRGB(...Light.Colour);
    Beam.intensity = Light.Beam;
    Built.AimSun();
    // Stars come out between −4° and −14° of sun, with the Stars object's settings, turned about the celestial pole.
    const Star = Built.Stars.material.uniforms;
    Star.uShown.value = Field.Shown && !StarsOff ? Math.max(0, Math.min(1, (-Light.Elevation - 4) / 10)) : 0;
    Star.uLimit.value = Field.Limit;
    Star.uGain.value = Field.Brightness;
    Star.uSize.value = Field.Size;
    Built.Stars.quaternion
      .setFromAxisAngle(new THREE.Vector3(1, 0, 0), (90 - Light.Latitude) * Rad)
      .multiply(new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), (Field.Rotation + Light.Hours * 15) * Rad));
    Built.Stars.visible = Star.uShown.value > 0;
    Built.Canvas.dataset.stars = Star.uShown.value.toFixed(2);
    Built.Canvas.dataset.starSettings = JSON.stringify({ shown: Field.Shown, brightness: Field.Brightness, size: Field.Size, limit: Field.Limit, rotation: Field.Rotation, visible: Star.uShown.value });
    Built.Ground.material.color.setRGB(...Medium.Ground);
    Built.Touch();
    Built.Canvas.dataset.sky = SkyKey;
  }, [SkyKey, ActiveLobby]);

  // Lens flare: its atlas (shared with the Lens Flare's BAKING section) is baked again when its shapes or the sun's colour change.
  const FlareKey = JSON.stringify([Lens, FlareOff, Light.Colour.map((C) => +C.toFixed(2))]);
  useEffect(() => {
    const Built = Scene.current;
    if (!Built) return;
    Latest.current.FlareAtlas = Lens.Enabled && !FlareOff ? FlareAtlasMap(Lens, Light.Colour).Canvas : null;
    Built.Touch();
  }, [FlareKey]);

  // Shapes.
  // Restore generated preview LODs when a saved draft is opened.
  const LobbyLodRequests=JSON.stringify(Rows.filter(r=>r.Lobby===ActiveLobby && r.LobbyKind==='surface' && Number(Values[r.Id]?.LobbyLod ?? 1)<1).map(r=>[r.Id,Number(Values[r.Id].LobbyLod)]));
  useEffect(()=>{let live=true; const requests=JSON.parse(LobbyLodRequests); if(requests.length) Promise.all(requests.map(([id,ratio])=>LobbyPrepareLod(ActiveLobby,id,ratio))).then(()=>{if(live)SetLobbyLodRevision(n=>n+1);}).catch(e=>console.error('LOD generation failed',e)); return ()=>{live=false;};},[ActiveLobby,LobbyLodRequests]);
  const ShapeKey = JSON.stringify(
    Placed.map(({ Row, Along, Position, Rotation, Scale }) => {
      const Own = Values[Row.Id] || {};
      const Slots = ResolveSlots(Own).map(({ Channels }) => [Channels.colour?.Fill, Channels.colour?.Source, Channels.colour?.Texture?.Data?.length, Channels.roughness?.Fill, Channels.metallic?.Fill]);
      return [Row.Id, Row.Components, Own.Array, Row.Mesh ? MeshRevision + ":" + !!RetrieveMesh(Row.Mesh, Row.MeshName) : 0, Along, Position, Rotation, Scale, Object.entries(Own).filter(([Key]) => Key.startsWith("Geometry ")), Slots, SectionSlots(Own, ShapeOf(Row))];
    }).concat([[ObjectWorkspace?.Tool, ObjectWorkspace?.Id, ObjectWorkspace?.Tool === "uv" ? MeshRevision : 0, ObjectWorkspace?.Checker, ObjectWorkspace?.Seams, ObjectWorkspace?.Cells, ObjectWorkspace?.DebugView, WorkspaceDebug, ObjectWorkspace?.Tool === "uv" || ObjectWorkspace?.Tool === "paint" || ObjectWorkspace?.Tool === "bake" ? Values[ObjectWorkspace?.Id]?.["UV Layout"] : null, Values[ObjectWorkspace?.Id]?.["Unwrapped UVs"], SceneBridge?.current?.Mode, SceneBridge?.current?.Showing ? SceneBridge.current.Focus : "lit", Object.entries(SceneBridge?.current?.Maps || {}).map(([Id, Map]) => Id + ":" + Map.At).join(","), !!SceneBridge?.current?.Live?.colour]], Ferns.map((Row) => [Row.Id, Row.Parent, Values[Row.Id], FernRows.indexOf(Row)]), Posed.map(({ Row, ...Pose }) => [Row.Id, Pose]), Parked.map(({ Row, ...Pose }) => [Row.Id, Pose]), Lamps.map(({ Row, Type, Props }) => [Row.Id, Type, Props]), Fields.map((Row) => [Row.Id, Values[Row.Id]]), WorldExamples.map((Row) => [Row.Id, Row.Panel, Values[Row.Id]]), [ActiveLobby, LobbyLodRevision, ...Rows.filter(Row => Row.Lobby === ActiveLobby && ActiveLobby).map(Row => [Row.Id, HiddenUp(Rows, Hidden, Row), Values[Row.Id]])]),
  );
  useEffect(() => {
    const Built = Scene.current;
    if (!Built) return;
    const Group = new THREE.Group();
    const Bounds = new THREE.Box3();
    for (const { Row, Shape, Along, Position, Rotation, Scale } of Placed) {
      const Own = Values[Row.Id] || {};
      const Imported = Row.Mesh ? RetrieveMesh(Row.Mesh, Row.MeshName) : null;
      let { Geometry, Lift } = Imported ? ConstructMeshGeometry(Imported, (Key, Initial) => (Own[Key] === undefined ? Initial : Own[Key]), ObjectWorkspace?.Tool === "uv" && ObjectWorkspace.Id === Row.Id) : ShapeGeometry(Shape, (Key) => Own[Key]);
      const Active = ObjectWorkspace?.Id === Row.Id && !Imported;
      const UvPreview = ObjectWorkspace?.Tool === "uv" && !Imported;
      const SurfacePreview = Active && ["paint", "bake"].includes(ObjectWorkspace.Tool);
      let Unwrap = null;
      if ((UvPreview && Active) || (SurfacePreview && Own["Unwrapped UVs"])) {
        Unwrap = UvLayoutOf(Row, Own);
        Geometry.dispose(); Geometry = UnwrapGeometry(Unwrap);
        // The unwrap is generated with absolute object scale baked in; the scene transform applies scale itself.
        Geometry.scale(...Scale.map((Each) => 1 / (Math.abs(Each) || 1)));
      }
      // Follow-up 68: one three.js material per slot; each section (box face, cylinder cap, …) draws with the slot it is assigned to.
      const Drawn = ResolveSlots(Own).map(({ Channels: Material }) => {
        const Colour = /^#[\da-f]{6}$/i.test(Material.colour?.Fill || "") ? Material.colour.Fill : "#c7ada0";
        // Follow-up 85: a colour channel fed by a texture (an image panel) draws the picture.
        const Picture = Material.colour?.Source === "Texture" && Material.colour.Texture?.Data ? new THREE.TextureLoader().load(Material.colour.Texture.Data, () => Built.Touch()) : null;
        if (Picture) Picture.colorSpace = THREE.SRGBColorSpace;
        return new THREE.MeshStandardMaterial({
          map: Picture,
          color: new THREE.Color(Picture ? "#ffffff" : Colour),
          roughness: Math.max(0.04, Math.min(1, +Material.roughness?.Fill || 0.32)),
          metalness: Math.max(0, Math.min(1, +Material.metallic?.Fill || 0)),
        });
      });
      if (UvPreview || SurfacePreview) {
        let Canvas = UvPreview && ObjectWorkspace.Checker !== false ? CheckerTexture(ObjectWorkspace.Cells || 8) : SurfacePreview ? (ObjectWorkspace.Tool === "paint" ? SceneBridge?.current?.Live?.colour : (ObjectWorkspace.DebugView && ObjectWorkspace.DebugView !== "lit" ? SceneBridge?.current?.Maps?.[ObjectWorkspace.DebugView]?.Canvas : null)) : null;
        if (UvPreview && ObjectWorkspace.Checker === false && Unwrap) {
          Canvas = document.createElement("canvas"); Canvas.width = Canvas.height = 512;
          const C = Canvas.getContext("2d"); C.fillStyle = "#222"; C.fillRect(0, 0, 512, 512);
          Unwrap.Layout.charts.forEach((Chart, Id) => { C.fillStyle = `hsl(${Hue(Id)} 45% 58%)`; C.beginPath(); for (const T of Chart.triangles) { const A=T*6; C.moveTo(Unwrap.Uvs[A]*512,(1-Unwrap.Uvs[A+1])*512); C.lineTo(Unwrap.Uvs[A+2]*512,(1-Unwrap.Uvs[A+3])*512); C.lineTo(Unwrap.Uvs[A+4]*512,(1-Unwrap.Uvs[A+5])*512); C.closePath(); } C.fill(); });
        }
        if (Canvas) {
          const Texture = new THREE.CanvasTexture(Canvas); Texture.colorSpace = THREE.SRGBColorSpace;
          Drawn.forEach((Mat) => { Mat.map?.dispose(); Mat.map = Texture; Mat.color.set("#ffffff"); });
        }
      }
      // Isolate the selected scene material channel (fill or embedded image).
      if (SurfacePreview && ObjectWorkspace.Tool === "paint" && ObjectWorkspace.DebugView && ObjectWorkspace.DebugView !== "lit") {
        const Field = MaterialChannels.find(F => F.Id === ObjectWorkspace.DebugView);
        if (Field) ResolveSlots(Own).forEach(({Channels}, Index) => {
          const Channel = Channels[Field.Id], Mat = Drawn[Index]; if (!Mat || !Channel) return;
          Mat.map?.dispose(); Mat.map = null;
          if (Channel.Source === "Texture" && Channel.Texture?.Data) { Mat.map = new THREE.TextureLoader().load(Channel.Texture.Data, () => Built.Touch()); Mat.map.colorSpace = THREE.SRGBColorSpace; Mat.color.set("#fff"); }
          else if (Field.Kind === "Colour") Mat.color.set(/^#[\da-f]{6}$/i.test(Channel.Fill) ? Channel.Fill : Field.Default);
          else { const Value = Math.max(0, Math.min(1, (+Channel.Fill - Field.Minimum) / (Field.Maximum - Field.Minimum))); Mat.color.setRGB(Value, Value, Value); }
          Mat.roughness = 1; Mat.metalness = 0;
        });
      }
      const Sections = SectionSlots(Own, Shape);
      Geometry.groups.forEach((Part, Index) => (Part.materialIndex = Index)); // cones skip the top cap's index
      const Mesh = new THREE.Mesh(
        Geometry,
        Geometry.groups.length && Drawn.length > 1 ? Geometry.groups.map((_, Index) => Drawn[Sections[Index] ?? 0]) : Drawn[Sections[0] ?? 0],
      );
      Mesh.castShadow = Mesh.receiveShadow = true;
      Mesh.position.set(Along + Position[0], Lift * Scale[1] + Position[1], Position[2]);
      Mesh.rotation.set(Rotation[0] * Rad, Rotation[1] * Rad, Rotation[2] * Rad);
      Mesh.scale.set(...Scale);
      Mesh.userData.componentId = Row.Id;
      if (UvPreview) Mesh.userData.workspaceUvMaterial = true;
      if (UvPreview && ObjectWorkspace.Seams !== false && Unwrap) {
        const Points = [], P = Unwrap.Mesh.Positions, I = Unwrap.Mesh.Indices;
        for (const Slot of Unwrap.Layout.seams) { const T = (Slot / 3) | 0, K = Slot % 3; for (const V of [I[T*3+K], I[T*3+(K+1)%3]]) Points.push(P[V*3] / (Math.abs(Scale[0]) || 1), P[V*3+1] / (Math.abs(Scale[1]) || 1), P[V*3+2] / (Math.abs(Scale[2]) || 1)); }
        const Lines = new THREE.BufferGeometry(); Lines.setAttribute("position", new THREE.Float32BufferAttribute(Points, 3));
        const Seam = new THREE.LineSegments(Lines, new THREE.LineBasicMaterial({ color: 0xffb15a, depthTest: true })); Seam.raycast = () => {}; Mesh.add(Seam);
      }
      const ArrayOn = Array.isArray(Row.Components) && Row.Components.some((Item) => Item.Component === "Array" && Item.Enabled !== false);
      const Copies = ArrayOn ? ArrayTransforms(Own.Array) : [{ Offset: [0, 0, 0], Turn: 0 }];
      Copies.forEach(({ Offset, Turn }, Index) => {
        const Copy = Index === 0 ? Mesh : Mesh.clone();
        Copy.position.set(Along + Position[0] + Offset[0], Lift * Scale[1] + Position[1] + Offset[1], Position[2] + Offset[2]);
        Copy.rotation.y += Turn;
        Copy.userData.componentId = Row.Id;
        Group.add(Copy);
        Copy.updateMatrixWorld(true);
        Bounds.expandByObject(Copy);
      });
    }
    // The lobbies' surfaces come from the native builders, not substitute boxes.
    for (const mesh of LobbyMeshes(ActiveLobby, Rows, Values, Row => HiddenUp(Rows, Hidden, Row))) { Group.add(mesh); mesh.updateMatrixWorld(true); Bounds.expandByObject(mesh); }
    for (const lamp of LobbyLights(ActiveLobby, Rows, Values, Row => HiddenUp(Rows, Hidden, Row))) Group.add(lamp);
    // The browser demo's fern mesher supplies real triangles, not a billboard.
    for (const Row of Ferns) {
      const Own = Values[Row.Id] || {};
      const Triple = (Key, Fallback) => Array.isArray(Own[Key]) && Own[Key].length === 3 && Own[Key].every((V) => Number.isFinite(+V)) ? Own[Key].map(Number) : Fallback;
      const Position = Triple("Position", Row.Id === "workspace-example-fern" ? [5, 0, -1] : [0, 0, 0]), Rotation = Triple("Rotation", [0, 0, 0]), Scale = Triple("Scale", [1, 1, 1]);
      const Plant = FernGeometry(Own);
      const Along = (Row.Parent === "showcase" || Row.ShowcaseOrigin) ? (Rows.filter((Each) => Each.Panel === "geometry" && (Each.Parent === "showcase" || Each.ShowcaseOrigin)).length - 1) * ShowcaseSpacing / 2 + (FernRows.indexOf(Row) + 1) * ShowcaseSpacing : FernRows.indexOf(Row) * ShowcaseSpacing;
      Plant.position.set(Along + Position[0], Position[1], Position[2]);
      Plant.rotation.set(...Rotation.map((Angle) => Angle * Rad));
      Plant.scale.set(...Scale);
      Plant.userData.componentId = Row.Id;
      Group.add(Plant);
      Plant.updateMatrixWorld(true);
      Bounds.expandByObject(Plant);
    }
    for (const Row of WorldExamples) {
      const Mesh = WorldWorkspaceGeometry(Row, Values[Row.Id]);
      if (!Mesh) continue;
      Group.add(Mesh); Mesh.updateMatrixWorld(true); Bounds.expandByObject(Mesh);
    }
    // Radial force-field authoring gizmos. They are markers only, never a physics simulation.
    for (const Row of Fields) {
      const Own = Values[Row.Id] || {}, Field = ForcefieldSettings(Own.Forcefield);
      const Position = Array.isArray(Own.Position) && Own.Position.length === 3 && Own.Position.every((N) => Number.isFinite(+N)) ? Own.Position.map(Number) : [0, 0, 0];
      const Root = new THREE.Group();
      Root.position.set(...Position);
      Root.userData.componentId = Row.Id;
      Root.userData.forcefield = true;
      const Tone = Field.Enabled ? "#ed9eb4" : "#777777";
      const Marker = new THREE.Mesh(new THREE.SphereGeometry(0.18, 12, 8), new THREE.MeshBasicMaterial({ color: Tone }));
      Root.add(Marker);
      const Shell = new THREE.Mesh(new THREE.SphereGeometry(Field.Radius, 24, 16), new THREE.MeshBasicMaterial({ color: Tone, wireframe: true, transparent: true, opacity: 0.17, depthWrite: false }));
      Shell.raycast = () => {};
      Root.add(Shell);
      Group.add(Root);
    }
    // Cameras on tripods, each aimed at the Showcase's middle, with a frustum to its subject distance.
    const Aim = Bounds.isEmpty() ? new THREE.Vector3(0, 0.5, 0) : Bounds.getCenter(new THREE.Vector3());
    const Radius = Bounds.isEmpty() ? 1 : Bounds.getSize(new THREE.Vector3()).length() / 2;
    // Follow-up 78: a camera's own position and angle (CameraMounts.js) when set; the tripod's legs follow its height; a floating
    // camera hangs with a drop line to a ring on the ground under it.
    for (const { Row, Body, Tripod, Mount, Turn, Focal, Sensor, Subject, Aspect } of Posed) {
      const Arc = [Aim.x + Math.sin(Turn) * (Radius * 0.75 + 1.2), 0, Aim.z + Math.cos(Turn) * (Radius * 0.75 + 1.2)];
      const At = Mount.Position ? [Mount.Position[0], 0, Mount.Position[2]] : Arc;
      const Height = Mount.Position ? Mount.Position[1] : DefaultHeight(Body);
      const Asset = CameraAsset(Body, { Stand: Tripod, Raised: !Tripod, Height });
      Asset.position.set(...At);
      const Head = Asset.userData.body;
      const Lens = new THREE.Vector3(...LensFront[Body]);
      const Pan = Mount.Aim || !Mount.Angle ? Math.atan2(At[0] - Aim.x, At[2] - Aim.z) : Mount.Angle[1] * Rad;
      const Tilt = Mount.Aim || !Mount.Angle ? -Math.atan2(Head.position.y + Lens.y - Aim.y, Math.hypot(At[0] - Aim.x, At[2] - Aim.z)) : Mount.Angle[0] * Rad;
      const Roll = Mount.Angle ? Mount.Angle[2] * Rad : 0;
      Asset.rotation.y = Pan;
      Head.rotation.set(Tilt, 0, Roll);
      MountPoses.set(Row.Id, { Position: [+At[0].toFixed(2), +Height.toFixed(2), +At[2].toFixed(2)], Angle: [+(Tilt / Rad).toFixed(1), +(Pan / Rad).toFixed(1), +(Roll / Rad).toFixed(1)] });
      const Marks = [];
      if (!Tripod) {
        const Drop = new THREE.Line(new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(0, Height - 0.05, 0), new THREE.Vector3(0, 0.01, 0)]), new THREE.LineDashedMaterial({ color: "#9fd0ff", dashSize: 0.06, gapSize: 0.05, transparent: true, opacity: 0.6, depthWrite: false }));
        Drop.computeLineDistances();
        const Ring = new THREE.Mesh(new THREE.RingGeometry(0.16, 0.19, 40), new THREE.MeshBasicMaterial({ color: "#9fd0ff", transparent: true, opacity: 0.55, depthWrite: false, side: THREE.DoubleSide }));
        Ring.rotation.x = -Math.PI / 2;
        Ring.position.y = 0.012;
        for (const Mark of [Drop, Ring]) {
          Mark.raycast = () => {};
          Mark.userData.mountMark = true;
          Marks.push(Mark);
        }
      }
      const Length = Math.min(Subject, 2.4), Wide = (Sensor / 2 / Focal) * Length, Tall = Wide / Aspect;
      const Far = [[-Wide, -Tall], [Wide, -Tall], [Wide, Tall], [-Wide, Tall]].map(([X, Y]) => new THREE.Vector3(Lens.x + X, Lens.y + Y, Lens.z - Length));
      const Lines = [];
      for (let Corner = 0; Corner < 4; Corner++) Lines.push(Lens, Far[Corner], Far[Corner], Far[(Corner + 1) % 4]);
      const Frustum = new THREE.LineSegments(new THREE.BufferGeometry().setFromPoints(Lines), new THREE.LineBasicMaterial({ color: "#ffd38a", transparent: true, opacity: 0.45, depthWrite: false }));
      Frustum.raycast = () => {};
      Head.add(Frustum);
      // Studio-lit (a matcap) so its metal and glass read in any scene light.
      StudioLit(Asset);
      for (const Mark of Marks) Asset.add(Mark);
      Asset.userData.componentId = Row.Id;
      Asset.userData.asset = true;
      Group.add(Asset);
    }
    // Vehicles, parked behind the Showcase.
    for (const { Row, Model, Paint, At, Turn } of Parked) {
      const Asset = VehicleAsset(Model, Paint);
      Asset.position.set(...At);
      Asset.rotation.y = Turn;
      Asset.userData.componentId = Row.Id;
      Asset.userData.asset = true;
      Group.add(Asset);
    }
    // The Lighting folder's lights, each a fixture on its stand with its own light (LightProps.js).
    for (const { Row, Type, Props } of Lamps) {
      const { Group: Prop } = LightProp(Type, Props);
      Prop.userData.componentId = Row.Id;
      Prop.userData.asset = true;
      Group.add(Prop);
    }
    if (ObjectWorkspace?.Tool === "uv") {
      const Target = Group.children.find((Root) => Root.userData.componentId === ObjectWorkspace.Id);
      const Subject = Rows.find((Row) => Row.Id === ObjectWorkspace.Id);
      const Editable = Subject?.Panel === "geometry" && !Subject.Mesh && ["editor-cube", "editor-sphere", "editor-cylinder", "editor-cone", "editor-torus"].includes(Subject.Icon);
      if (OnSceneUv && !Editable) {
        let Source = Target, Temporary = false;
        // A hidden object still has UVs; construct the same asset without adding it to the scene.
        if (!Source && Subject?.Panel === VehicleAssetPanel) { Source = VehicleAsset(Subject.Model, PaintOf(Subject, Values[Subject.Id] || {})); Temporary = true; }
        else if (!Source && Subject?.Panel === "fern") { Source = FernGeometry(Values[Subject.Id] || {}); Temporary = true; }
        else if (!Source && Subject?.Panel === "camera" && !IsEditorCamera(Subject)) { Source = CameraAsset(CameraBodyOf(Subject.Id, Values[Subject.Id]?.["Camera body"])); Temporary = true; }
        else if (!Source && Subject?.Panel === "light") {
          const Entry = LightPlacements(Rows, Values, () => false).find(({ Row }) => Row.Id === Subject.Id);
          if (Entry) { Source = LightProp(Entry.Type, Entry.Props).Group; Temporary = true; }
        }
        else if (!Source && Subject?.Panel === "geometry" && !Subject.Mesh) {
          const Own = Values[Subject.Id] || {}; Source = new THREE.Mesh(ShapeGeometry(ShapeOf(Subject), (Key) => Own[Key]).Geometry); Temporary = true;
        }
        else if (!Source && Subject?.Mesh) {
          const Data = RetrieveMesh(Subject.Mesh, Subject.MeshName);
          if (Data) { const Own = Values[Subject.Id] || {}; Source = new THREE.Mesh(ConstructMeshGeometry(Data, (Key, Initial) => Own[Key] === undefined ? Initial : Own[Key], true).Geometry); Temporary = true; }
        }
        OnSceneUv({ Id: ObjectWorkspace.Id, Data: Subject?.Mesh && !RetrieveMesh(Subject.Mesh, Subject.MeshName) ? null : CollectSceneUvs(Source) });
        if (Temporary) Source?.traverse((Part) => { Part.geometry?.dispose(); for (const Mat of Array.isArray(Part.material) ? Part.material : [Part.material]) Mat?.dispose(); });
      }
      // Every visible scene mesh gets the checker in UV mode, not only the selection.
      // Keep authored UVs; project only where a mesh has no UV attribute.
      if (ObjectWorkspace.Checker !== false) {
        const Texture = new THREE.CanvasTexture(CheckerTexture(ObjectWorkspace.Cells || 8)); Texture.colorSpace = THREE.SRGBColorSpace;
        const OriginalMaterials = new Set();
        Group.userData.uvTexture = Texture;
        Group.traverse((Part) => {
          if (!Part.isMesh || Part.userData.workspaceUvMaterial || !Part.geometry?.getAttribute("position")) return;
          if (!Part.geometry.getAttribute("uv")) { const Projection = ProjectedUv(Part.geometry); if (Projection) { Part.geometry = Part.geometry.clone(); Part.geometry.setAttribute("uv", new THREE.BufferAttribute(Projection, 2)); Part.userData.uvGeneratedGeometry = true; } }
          if (Part.geometry.getAttribute("uv")) { for (const Mat of Array.isArray(Part.material) ? Part.material : [Part.material]) if (Mat) OriginalMaterials.add(Mat); Part.material = new THREE.MeshStandardMaterial({ map: Texture, color: "#ffffff", roughness: 0.65, side: THREE.DoubleSide }); Part.userData.workspaceUvMaterial = true; }
        });
        OriginalMaterials.forEach((Mat) => { Mat.map?.dispose(); Mat.dispose(); });
      }
      Built.Canvas.dataset.uvCheckerMeshes = String((() => { let N = 0; Group.traverse(Part => { if (Part.isMesh && Part.userData.workspaceUvMaterial) N++; }); return N; })());
    }
      if (["wireframe", "normals"].includes(WorkspaceDebug) && !["uv", "paint", "bake", "lod"].includes(ObjectWorkspace?.Tool)) {
      Group.traverse(Part => {
        if (!Part.isMesh) return;
        const Mats = Array.isArray(Part.material) ? Part.material : [Part.material];
        if (WorkspaceDebug === "wireframe") Mats.forEach(Mat => { if (Mat) Mat.wireframe = true; });
        else { Mats.forEach(Mat => { Mat?.map?.dispose(); Mat?.dispose(); }); Part.material = new THREE.MeshNormalMaterial({side:THREE.DoubleSide}); }
      });
    }
    Built.Canvas.dataset.workspaceDebug = ObjectWorkspace?.DebugView || WorkspaceDebug;
    Built.Group?.userData.uvTexture?.dispose();
    Built.Group?.traverse((Part) => { if (Part.parent?.userData.fern || Part.parent?.userData.forcefield || Part.userData.worldWorkspaceExample || Part.userData.uvGeneratedGeometry) Part.geometry?.dispose(); if (Part.userData.worldWorkspaceExample) Part.material?.dispose(); Part.userData.uvTexture?.dispose(); });
    Built.View.setContent(Group);
    if (Built.ActiveLobby !== ActiveLobby) {
      const AlreadyMounted = Built.ActiveLobby !== undefined;
      Built.ActiveLobby = ActiveLobby;
      const savedCamera = CameraState?.current?.scene;
      if (AlreadyMounted) {
        // Switching scenes must not fly to that scene's authored preset.
        const rig = Built.View.rig;
        const FromPlay = Drive.current && savedCamera;
        rig.setNow(FromPlay ? {target:new THREE.Vector3(...savedCamera.target), yaw:CameraState.current.yaw, pitch:CameraState.current.pitch, distance:savedCamera.distance, focal:savedCamera.focal} : { target:rig.target.clone(), yaw:rig.yaw, pitch:rig.pitch, distance:rig.distance, focal:rig.focal });
        rig.velocity.yaw = rig.velocity.pitch = 0;
        Built.Bounds = null; Built.Framed = true; Built.Moved = true;
      } else if (savedCamera) {
        const angle = CameraState.current;
        Built.View.rig.setNow({target:new THREE.Vector3(...savedCamera.target), yaw:angle.yaw, pitch:angle.pitch, distance:savedCamera.distance, focal:savedCamera.focal});
        Built.Bounds = null; Built.Framed = true; Built.Moved = true;
      } else {
        // The first scene uses the original editor direction, including for an empty scene.
        const rig = Built.View.rig;
        rig.setNow({target:rig.target.clone(), yaw:24 * Math.PI/180, pitch:9 * Math.PI/180, distance:rig.distance, focal:rig.focal});
        Built.Framed = false;
      }
    }
    if (!Built.Framed && !Bounds.isEmpty()) {
      Built.Bounds = Bounds.clone().expandByScalar(0.45); // room for the workspace rail on the left
      Built.View.frame(Built.Bounds, { yaw: 24, pitch: 9, animate: false });
      Built.Framed = true;
    }
    // Shadows cover everything that's out (the parked vehicles too).
    const Lit = Bounds.clone();
    for (const Each of Group.children) if (Each.userData.asset) Lit.expandByObject(Each);
    const Sphere = Lit.isEmpty() ? new THREE.Sphere(new THREE.Vector3(), 4) : Lit.getBoundingSphere(new THREE.Sphere());
    Built.AimSun(Sphere);
    Built.Group = Group;
    Built.FrameChosen = () => {
      const Picks = new THREE.Box3();
      for (const Mesh of Built.Group.children) if (Latest.current.Chosen?.has(Mesh.userData.componentId)) Picks.expandByObject(Mesh);
      if (Picks.isEmpty()) return;
      Built.View.frame(Picks.expandByScalar(0.3), { keepAngle: true });
      Built.AimSun(Sphere);
    };
    Built.Touch();
    Built.Canvas.dataset.lobby = ActiveLobby;
    Built.Canvas.dataset.lobbySurfaces = String(Group.children.filter(each => each.userData.lobbySurface).length);
    Built.Canvas.dataset.lobbyShadowCasters = String(Group.children.filter(each => each.userData.lobbySurface && each.castShadow).length);
    Built.Canvas.dataset.lobbyShadowReceivers = String(Group.children.filter(each => each.userData.lobbySurface && each.receiveShadow).length);
    Built.Canvas.dataset.lobbyDeckReceivesShadow = String(!!Group.children.find(each => each.userData.componentId === "yard-deck")?.receiveShadow);
    Built.Canvas.dataset.sunShadowSize = String(Built.View.sun.shadow.mapSize.x);
    Built.Canvas.dataset.lobbyMeshDetails = JSON.stringify(Object.fromEntries(Group.children.filter(o=>o.userData.lobbySurface).map(o=>[o.userData.componentId,{triangles:(o.geometry.index?.count ?? o.geometry.getAttribute('position').count)/3,colours:(Array.isArray(o.material)?o.material:[o.material]).map(m=>m.color?.getHexString())}])));
    Built.Canvas.dataset.objects = String(Placed.length + Ferns.length);
    Built.Canvas.dataset.arrayCopies = String(Group.children.filter((Each) => Each.isMesh && Each.userData.componentId && Placed.some(({ Row }) => Row.Id === Each.userData.componentId)).length);
    Built.Canvas.dataset.ferns = Ferns.map((Row) => Row.Id).join(" ");
    Built.Canvas.dataset.forcefields = Fields.map((Row) => Row.Id).join(" ");
    Built.Canvas.dataset.windFields = Rows.filter(Row => Row.Panel === "wind" && !HiddenUp(Rows, Hidden, Row)).map(Row => Row.Id).join(" ");
    Built.Canvas.dataset.worldExamples = WorldExamples.map((Row) => Row.Id).join(" ");
    Built.Canvas.dataset.vehicles = Parked.map(({ Row, Model }) => Row.Id + ":" + Model).join(" ");
    Built.Canvas.dataset.lights = Group.children.filter((Each) => Each.userData.light).map((Each) => Each.userData.componentId + ":" + Each.userData.light.Type + ":" + Each.userData.light.Candela).join(" ");
    Built.Canvas.dataset.cameras = Posed.map(({ Row, Body, Tripod }) => Row.Id + ":" + Body + (Tripod ? "" : ":free")).join(" ");
    Built.Canvas.dataset.cameraPoses = Posed.map(({ Row }) => Row.Id + ":" + MountPoses.get(Row.Id)?.Position.join(",") + ":" + MountPoses.get(Row.Id)?.Angle.join(",")).join(" ");
  }, [ShapeKey, SkyKey]);

  // Selection outlines: only these change when the selection does, so picking doesn't rebuild the shapes.
  const ChosenKey = [RunMode, Selected, ...Chosen].join(" ") + "|" + ShapeKey.length;
  useEffect(() => {
    const Built = Scene.current;
    if (!Built?.Group) return;
    // Follow-up 66: an outline, not a box: the chosen objects' solid parts go on the outline's layers (5 the selected, 6 the others).
    let Outlined = false;
    for (const Root of Built.Group.children) {
      const Id = Root.userData.componentId;
      Root.traverse((Part) => {
        Part.layers.disable(5);
        Part.layers.disable(6);
      });
      if (!Chosen.has(Id)) continue;
      for (const Part of SolidParts(Root)) Part.layers.enable(Id === Selected ? 5 : 6);
      Outlined = true;
    }
    Latest.current.Outlined = Outlined;
    Built.Touch();
    Built.Canvas.dataset.chosen = Built.Group.children.map((Mesh) => Mesh.userData.componentId).filter((Id) => Chosen.has(Id)).join(" ");
  }, [ChosenKey, ShapeKey, SkyKey]);

  useEffect(() => {
    const Built = Scene.current, Paint = SceneBridge?.current;
    if (!Built || ObjectWorkspace?.Tool !== "paint") return;
    for (const Mesh of Built.Group?.children || []) if (Mesh.userData.componentId === ObjectWorkspace.Id) {
      for (const Mat of Array.isArray(Mesh.material) ? Mesh.material : [Mesh.material]) if (Mat?.map && Paint?.Live?.colour && Mat.map.image === Paint.Live.colour) Mat.map.needsUpdate = true;
    }
    Built.Touch();
  });

  // Follow-up 66: centre of mass (the checkered ball) and centroid (the hollow diamond) for every physical object (the Showcase's shapes
  // and the parked vehicles) and for whatever is chosen; the selected object's are in the accent colour.
  useEffect(() => {
    const Built = Scene.current;
    if (!Built?.Group || !Built.Marks) return;
    for (const Old of [...Built.Marks.children]) {
      Built.Marks.remove(Old);
      Old.traverse((Each) => {
        Each.geometry?.dispose();
        Each.material?.dispose();
      });
    }
    const Massed = [], Middles = [];
    if (ShowCentres || ShowCentroids)
      for (const Root of Built.Group.children) {
        // A fern is an assembly of thin botanical surfaces; do not report it as a solid mass.
        if (Root.userData.fern) continue;
        const Id = Root.userData.componentId;
        const Physical = !Root.userData.asset || Root.userData.vehicle || Parked.some(({ Row }) => Row.Id === Id);
        if (!Physical && !Chosen.has(Id)) continue;
        const Middle = CentroidOf(Root);
        if (!Middle) continue;
        const Radius = Math.max(0.035, Math.min(0.09, Middle.Size.length() * 0.035));
        const Picked = Id === Selected;
        if (ShowCentres) {
          const Centre = MassCentreOf(Root);
          if (Centre) {
            const Mark = OverAll(ComMark(Radius, Picked ? Accent : "#7fd1ff", Picked));
            Mark.position.copy(Centre);
            Built.Marks.add(Mark);
            Massed.push(Id + ":" + Centre.toArray().map((Each) => Each.toFixed(2)).join(","));
          }
        }
        if (ShowCentroids) {
          const Mark = OverAll(CentroidMark(Radius, Picked ? Accent : "#b8f28a"));
          Mark.position.copy(Middle.Centre);
          Built.Marks.add(Mark);
          Middles.push(Id + ":" + Middle.Centre.toArray().map((Each) => Each.toFixed(2)).join(","));
        }
      }
    Built.Canvas.dataset.massCentres = Massed.join(" ");
    Built.Canvas.dataset.centroids = Middles.join(" ");
    Built.Touch();
  }, [ChosenKey, ShapeKey, ShowCentres, ShowCentroids]);

  // The Jolt world lives only in driving levels' Play/Pause modes. Edit
  // state stays untouched; returning to Edit restores the authored transforms.
  useEffect(() => {
    const active=LobbyOf(ActiveLobby)?.Training && (RunMode === "PLAY" || RunMode === "PAUSE");
    if(!active) {
      DriveStart.current++;
      const wasDriving=!!Drive.current;
      if(Drive.current){Drive.current.wheelVisual?.dispose();Drive.current.physics.dispose();Drive.current=null;}
      DriveInput.current={};DriveCam.current?.setMode("chase");DriveCam.current?.clear();SetDriveCameraMode("chase"); SetDriveStatus({state:"idle",speed:0});
      if(Scene.current?.Canvas) {delete Scene.current.Canvas.dataset.driveVisualWheels;delete Scene.current.Canvas.dataset.driveWheelAngles;}
      const built=Scene.current;
      if(built && LobbyOf(ActiveLobby)?.Training && wasDriving) {
        const car=built.Group?.children.find(o=>o.userData.componentId==="vehicle-hero" && o.userData.lobbySurface);
        const source=LobbyOf(ActiveLobby)?.Data.rows.find(r=>r.id==="vehicle-hero"), own=Values["vehicle-hero"]||{};
        if(car&&source){car.position.fromArray(own.Position||source.position);car.rotation.set(...(own.Rotation||[0,0,0]).map(n=>n*Math.PI/180));car.updateMatrixWorld(true);}
        built.Touch();
      }
      if(built && wasDriving) {
        const saved=CameraState?.current?.scene;
        if(saved) built.View.rig.setNow({target:new THREE.Vector3(...saved.target),yaw:CameraState.current.yaw,pitch:CameraState.current.pitch,distance:saved.distance,focal:saved.focal});
        built.Touch();
      }
      return;
    }
    if(RunMode !== "PLAY")return;
    if(Drive.current){Drive.current.lastStep=performance.now();return;}
    const built=Scene.current, car=built?.Group?.children.find(o=>o.userData.componentId==="vehicle-hero" && o.userData.lobbySurface);
    if(!car){SetDriveStatus({state:"error",message:"Show the practice vehicle before starting Play.",speed:0});return;}
    const token=++DriveStart.current, spawn=car.position.toArray();
    SetDriveStatus({state:"loading",speed:0});
    createTrainingPhysics(built.Group.children,spawn).then(physics=>{
      if(token!==DriveStart.current || Latest.current.DriveMode!=="PLAY"){physics.dispose();return;}
      Drive.current={physics,accumulator:0,lastHud:0,lastStep:performance.now(),modelYaw:new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0,1,0),.98)};
      SetDriveStatus({state:"ready",speed:0}); built.Touch();
    }).catch(error=>{if(token===DriveStart.current){console.error("Jolt initialization failed",error);SetDriveStatus({state:"error",message:String(error?.message||error),speed:0});}});
    return ()=>{DriveStart.current++;};
  },[ActiveLobby,RunMode]);
  useEffect(()=>()=>{DriveStart.current++;Drive.current?.wheelVisual?.dispose();Drive.current?.physics.dispose();Drive.current=null;},[]);
  useEffect(()=>{
    if(!LobbyOf(ActiveLobby)?.Training || (RunMode!=="PLAY" && RunMode!=="PAUSE"))return;
    const keymap={KeyW:"forward",ArrowUp:"forward",KeyS:"reverse",ArrowDown:"reverse",KeyA:"left",ArrowLeft:"left",KeyD:"right",ArrowRight:"right",Space:"handbrake"};
    const cameraKeys=new Set(['KeyW','KeyA','KeyS','KeyD','ArrowUp','ArrowDown','ArrowLeft','ArrowRight','KeyQ','KeyE','ShiftLeft','ShiftRight']);
    const down=e=>{if(e.target?.closest?.('input,textarea,select,[contenteditable="true"]'))return;
      if(e.code==='F8'){e.preventDefault();if(!e.repeat)ChooseDriveCamera(DriveCam.current?.mode==='free'?'chase':'free');return;}
      if(DriveCam.current?.mode==='free' && cameraKeys.has(e.code)){e.preventDefault();DriveCam.current.key(e.code,true);return;}
      if(e.code==="KeyR"){e.preventDefault();if(!e.repeat)Drive.current?.physics.reset();return;}const key=keymap[e.code];if(key){e.preventDefault();DriveInput.current[key]=true;}};
    const up=e=>{DriveCam.current?.key(e.code,false);const key=keymap[e.code];if(key){e.preventDefault();DriveInput.current[key]=false;}};
    const clear=()=>{DriveInput.current={};DriveCam.current?.clear();};
    window.addEventListener("keydown",down);window.addEventListener("keyup",up);window.addEventListener("blur",clear);
    return()=>{clear();window.removeEventListener("keydown",down);window.removeEventListener("keyup",up);window.removeEventListener("blur",clear);};
  },[ActiveLobby,RunMode]);

  useEffect(() => {
    if (FrameToken && FrameToken !== LastFrameToken.current) Scene.current?.FrameChosen?.();
    LastFrameToken.current = FrameToken;
  }, [FrameToken]);

  return (
    <div className="viewport-3d" ref={Host} role="region" aria-label="3D viewport region">
      {Failed && <p className="viewport-3d-failed">The 3D viewport could not start: {Failed}</p>}
      {LobbyOf(ActiveLobby)?.Training && (RunMode === "PLAY" || RunMode === "PAUSE") && <div className="drive-hud" role="status" aria-label="Driving telemetry" data-drive-state={DriveStatus.state}>
        <div><small>{(LobbyOf(ActiveLobby)?.ShortName || "Driving").toUpperCase()} · {RunMode === "PAUSE" ? "PAUSED" : "JOLT DRIVE"}</small><strong>{Math.round(DriveStatus.speed || 0)} <em>km/h</em></strong></div>
        <p>{DriveStatus.state === "loading" ? "Starting Jolt physics…" : DriveStatus.state === "error" ? `Physics unavailable: ${DriveStatus.message}` : "W / ↑ accelerate · S / ↓ brake / reverse · A D / ← → steer · Space handbrake · Pacejka tyres · Jolt dynamics"}</p>
        <div className="drive-camera-controls" role="group" aria-label="Driving camera"><button type="button" aria-pressed={DriveCameraMode === "chase"} onClick={()=>ChooseDriveCamera("chase")}>Chase</button><button type="button" aria-pressed={DriveCameraMode === "free"} onClick={()=>ChooseDriveCamera("free")}>Free camera <kbd>F8</kbd></button></div>
        <p>{DriveCameraMode === "free" ? "Drag to look · WASD fly · Q / E down / up · Shift faster · wheel speed" : "Drag to orbit the car · wheel zoom · F8 free camera"}</p>
        <button type="button" onClick={()=>Drive.current?.physics.reset()}>Reset vehicle <kbd>R</kbd></button>
      </div>}
      {LobbyOf(ActiveLobby)?.Training && RunMode === "PLAY" && DriveCameraMode === "chase" && <div className="drive-touch" role="group" aria-label="On-screen driving controls">
        {[['left','Steer left','◀'],['right','Steer right','▶'],['reverse','Brake or reverse','▼'],['forward','Accelerate','▲'],['handbrake','Handbrake','BRAKE']].map(([key,label,glyph])=><button key={key} type="button" aria-label={label} onPointerDown={e=>{e.preventDefault();e.currentTarget.setPointerCapture(e.pointerId);DriveInput.current[key]=true;}} onPointerUp={()=>{DriveInput.current[key]=false;}} onPointerCancel={()=>{DriveInput.current[key]=false;}}>{glyph}</button>)}
      </div>}
      <span className="viewport-3d-caption">{ActiveLobby ? (LobbyOf(ActiveLobby)?.Training ? `${LobbyOf(ActiveLobby).ShortName.toUpperCase()} · DRIVING LEVEL PREVIEW` : "AUTOSPACE SOURCE MESHES · THREE.JS PREVIEW") : <>3D PREVIEW · THREE.JS · SHOWCASE LINE {ShowcaseSpacing} M APART</>}</span>
      {/* Follow-up 69: the anemometer's readout, riding above the instrument (filled in by the render loop, four times a second). */}
      <div className="anemo-card" ref={Readout} hidden data-anemometer-card aria-label="Anemometer reading">
        <div className="anemo-top">
          <span className="anemo-dot" />
          <span className="anemo-eyebrow">Anemometer · live field</span>
          <b data-read="force">F0</b>
        </div>
        <div className="anemo-main">
          <svg className="anemo-rose" viewBox="-30 -30 60 60" aria-hidden="true">
            <circle r="27" className="anemo-ring" />
            {Array.from({ length: 24 }, (_, Tick) => (
              <line key={Tick} x1="0" y1={Tick % 6 ? -24.5 : -22.5} x2="0" y2="-27" transform={`rotate(${Tick * 15})`} className={Tick % 6 ? "anemo-tick" : "anemo-tick major"} />
            ))}
            <text y="-13.5" className="anemo-north">N</text>
            <g className="anemo-needle">
              <path d="M0 -21 L5 3 L0 -1 L-5 3 Z" className="anemo-head" />
              <path d="M0 21 L2.4 6 L-2.4 6 Z" className="anemo-tail" />
            </g>
            <circle r="2.6" className="anemo-pivot" />
          </svg>
          <div className="anemo-figures">
            <div className="anemo-speed"><b data-read="speed">0.0</b><span>m/s</span></div>
            <div className="anemo-from">from <b data-read="from">N 0°</b></div>
            <div className="anemo-pair"><span>gust <b data-read="gust">0.0</b></span><span>mean <b data-read="mean">0.0</b></span></div>
          </div>
        </div>
        <canvas className="anemo-trace" />
        <div className="anemo-where" data-read="where" />
      </div>
    </div>
  );
}
