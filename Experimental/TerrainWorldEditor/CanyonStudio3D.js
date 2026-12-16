/*==========================================================================================================================================
                                                      CANYONSTUDIO3D.JS  ·  ROCK STUDIO 3.0 PLAYABLE SCENE
==========================================================================================================================================*/
// Playable runtime for the Rock Studio 3.0 canyon/paths/tunnels engine:
// an analytic cliff-bench canyon heightfield whose drivable surface IS the
// graded path network (vehicle roads carved to <=12%, animal trails/switchbacks
// to <=24-30%), bored vehicle tunnels through rim spurs, an arcade vehicle for
// the player, and animal agents that walk the trails at gait speeds derived
// from the same path data the editor exports.
//
//   CanyonStudio3D.html?preset=grand-canyon|slot-canyon|zion-canyon|box-mesa

import * as THREE from 'three';
import {
    CANYON3_PRESETS, BuildCanyonStudioScene, PathPointAt, TunnelFloorAt,
    TunnelContainsPoint, AnimalSpeedKmhAt
} from './Engine/CanyonPathTunnelStudio3.js';

const Clamp = (V, Lo, Hi) => (V < Lo ? Lo : V > Hi ? Hi : V);
const Mix = (A, B, T) => A + (B - A) * T;
const Smooth01 = T => { T = Clamp(T, 0, 1); return T * T * (3 - 2 * T); };

const Query = new URLSearchParams(location.search);
const StorageGet = K => { try { return localStorage.getItem(K); } catch { return null; } };
const StorageSet = (K, V) => { try { localStorage.setItem(K, V); } catch { /* private mode */ } };
const PresetId = Query.get('preset') || StorageGet('frontier-canyon3-preset') || 'grand-canyon';
StorageSet('frontier-canyon3-preset', PresetId);
const Scene3 = BuildCanyonStudioScene(PresetId);
const Preset = Scene3.preset;
const Size = Scene3.sizeM;
const HalfSize = Scene3.halfM;

/*==========================================================================================================================================
                                        DRIVABLE SURFACE = heightfield carved by the graded path network
==========================================================================================================================================*/
function SurfaceHeight(X, Z)
{
    let H = Scene3.heightAt(X, Z);
    const S = Scene3.network.sample(X, Z, 42);
    if (S)
    {
        const IsTrail = S.surfaceType === 'animal_trail' || S.surfaceType === 'switchback';
        const Shoulder = IsTrail ? 4.5 : 11.0;
        const HalfW = S.widthM * 0.5;
        if (S.distM < HalfW + Shoulder)
        {
            const W = S.distM <= HalfW ? 1.0 : 1.0 - Smooth01((S.distM - HalfW) / Shoulder);
            H = Mix(H, S.y, W);
        }
    }
    // Inside a tunnel bore the graded floor is the surface, exactly.
    for (const T of Scene3.tunnels)
    {
        const F = TunnelFloorAt(T, X, Z, T.widthM * 0.62);
        if (F !== null) H = F;
    }
    return H;
}

/*==========================================================================================================================================
                                        RENDERER / SKY / LIGHTS
==========================================================================================================================================*/
const App = document.getElementById('app');
const Renderer = new THREE.WebGLRenderer({ antialias: true });
Renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
Renderer.setSize(innerWidth, innerHeight);
Renderer.outputColorSpace = THREE.SRGBColorSpace;
Renderer.toneMapping = THREE.ACESFilmicToneMapping;
Renderer.toneMappingExposure = 1.12;
App.appendChild(Renderer.domElement);

const Scene = new THREE.Scene();
Scene.background = new THREE.Color(0xc7d9e8);
Scene.fog = new THREE.Fog(0xd8c9ae, 900, 4200);
const Camera = new THREE.PerspectiveCamera(58, innerWidth / innerHeight, 0.3, 9000);

const Sun = new THREE.DirectionalLight(0xfff1d6, 2.6);
Sun.position.set(-900, 1400, 600);
Scene.add(Sun);
Scene.add(new THREE.HemisphereLight(0xbfd6e8, 0x8a6a4a, 0.95));

/*==========================================================================================================================================
                                        TERRAIN MESH (strata-banded, path-tinted, flat facets)
==========================================================================================================================================*/
function BuildTerrainMesh()
{
    const N = 176;
    const Step = Size / N;
    const Heights = new Float32Array((N + 1) * (N + 1));
    const PathSamples = new Array((N + 1) * (N + 1)).fill(null);
    for (let J = 0; J <= N; ++J)
    {
        for (let I = 0; I <= N; ++I)
        {
            const X = -HalfSize + I * Step, Z = -HalfSize + J * Step;
            Heights[J * (N + 1) + I] = SurfaceHeight(X, Z);
            PathSamples[J * (N + 1) + I] = Scene3.network.sample(X, Z, 30);
        }
    }
    const Palette = Preset.strataPalette.map(c => new THREE.Color(c[0], c[1], c[2]));
    const BedH = Math.max(8, Preset.canyon.depthM / Math.max(2, Preset.canyon.strataSteps));
    const FloorRef = Preset.canyon.floorBaseY ?? 10;
    const SandCol = new THREE.Color(0.76, 0.62, 0.42);
    const ScreeCol = new THREE.Color(0.68, 0.54, 0.38);
    const CliffCol = new THREE.Color(0.42, 0.30, 0.22);
    const RiparianCol = new THREE.Color(0.38, 0.46, 0.26);
    const RoadCol = new THREE.Color(0.60, 0.47, 0.31);
    const TrailCol = new THREE.Color(0.66, 0.58, 0.42);
    const VertexColor = (I, J) =>
    {
        const Idx = J * (N + 1) + I;
        const H = Heights[Idx];
        const HL = Heights[J * (N + 1) + Math.max(0, I - 1)], HR = Heights[J * (N + 1) + Math.min(N, I + 1)];
        const HU = Heights[Math.max(0, J - 1) * (N + 1) + I], HD = Heights[Math.min(N, J + 1) * (N + 1) + I];
        const Slope = Math.hypot((HR - HL) / (2 * Step), (HD - HU) / (2 * Step)); // rise/run
        const Band = Math.abs(Math.floor(H / BedH)) % Palette.length;
        const Col = Palette[Band].clone();
        if (Slope > 1.15) Col.lerp(CliffCol, Smooth01((Slope - 1.15) / 1.4) * 0.75);
        else if (Slope > 0.45) Col.lerp(ScreeCol, Smooth01((Slope - 0.45) / 0.7) * 0.55);
        else if (H < FloorRef + 22)
        {
            // Canyon floor: sandy wash with riparian green hugging the river.
            Col.lerp(SandCol, 0.55);
            const X = -HalfSize + I * Step, Z = -HalfSize + J * Step;
            const DC = Math.abs(Z - Scene3.heightfield.centreZAt(X));
            if (DC < (Preset.canyon.gorgeHalfWidthM ?? 15) + 42) Col.lerp(RiparianCol, 0.38 * (1 - DC / ((Preset.canyon.gorgeHalfWidthM ?? 15) + 42)));
        }
        const PS = PathSamples[Idx];
        if (PS && PS.distM < PS.widthM * 0.5 + 1.2)
        {
            const IsTrail = PS.surfaceType === 'animal_trail' || PS.surfaceType === 'switchback';
            Col.lerp(IsTrail ? TrailCol : RoadCol, 0.85);
        }
        return Col;
    };
    const Positions = [], Colors = [], Indices = [];
    // Indexed grid first (for colour we need it), then converted for flat facets.
    for (let J = 0; J <= N; ++J)
    {
        for (let I = 0; I <= N; ++I)
        {
            Positions.push(-HalfSize + I * Step, Heights[J * (N + 1) + I], -HalfSize + J * Step);
            const C = VertexColor(I, J);
            Colors.push(C.r, C.g, C.b);
        }
    }
    for (let J = 0; J < N; ++J)
    {
        for (let I = 0; I < N; ++I)
        {
            const A = J * (N + 1) + I, B = A + 1, C = A + N + 1, D = C + 1;
            Indices.push(A, C, D, A, D, B);
        }
    }
    let Geo = new THREE.BufferGeometry();
    Geo.setAttribute('position', new THREE.Float32BufferAttribute(Positions, 3));
    Geo.setAttribute('color', new THREE.Float32BufferAttribute(Colors, 3));
    Geo.setIndex(Indices);
    Geo = Geo.toNonIndexed();
    Geo.computeVertexNormals(); // flat facets after toNonIndexed
    const Mat = new THREE.MeshStandardMaterial({ vertexColors: true, flatShading: true, roughness: 0.96, metalness: 0.0 });
    const Mesh = new THREE.Mesh(Geo, Mat);
    Scene.add(Mesh);
}
BuildTerrainMesh();

/*==========================================================================================================================================
                                        RIVER RIBBON
==========================================================================================================================================*/
{
    const RiverW = Math.max(3, Preset.canyon.riverWidthM ?? 10);
    const Positions = [], Indices = [];
    let V = 0;
    for (let X = -HalfSize + 30; X <= HalfSize - 30; X += 28)
    {
        const Z = Scene3.heightfield.centreZAt(X);
        const Z2 = Scene3.heightfield.centreZAt(X + 14);
        let Px = -(Z2 - Z), Pz = 14;
        const Pl = Math.hypot(Px, Pz) || 1; Px /= Pl; Pz /= Pl;
        const Y = Scene3.heightfield.waterYAt(X) + 0.5;
        Positions.push(X - Px * RiverW * 0.5, Y, Z - Pz * RiverW * 0.5, X + Px * RiverW * 0.5, Y, Z + Pz * RiverW * 0.5);
        if (V > 0) Indices.push(V - 2, V - 1, V, V - 1, V + 1, V);
        V += 2;
    }
    const Geo = new THREE.BufferGeometry();
    Geo.setAttribute('position', new THREE.Float32BufferAttribute(Positions, 3));
    Geo.setIndex(Indices);
    Geo.computeVertexNormals();
    const River = new THREE.Mesh(Geo, new THREE.MeshStandardMaterial({
        color: 0x2e6f7a, transparent: true, opacity: 0.82, roughness: 0.18, metalness: 0.05, side: THREE.DoubleSide
    }));
    Scene.add(River);
}

/*==========================================================================================================================================
                                        TUNNEL RIDGE (spur hill + portal frames + bore lamps)
==========================================================================================================================================*/
function BuildTunnelRidge(Tunnel)
{
    const A = Tunnel.portals[0], B = Tunnel.portals[1];
    const Mx = (A.x + B.x) * 0.5, Mz = (A.z + B.z) * 0.5;
    const Dx = B.x - A.x, Dz = B.z - A.z;
    const Len = Math.hypot(Dx, Dz) || 1;
    const Group = new THREE.Group();
    Group.position.set(Mx, 0, Mz);
    Group.rotation.y = Math.atan2(-Dz, Dx); // local +X -> A->B direction
    const FloorMin = Math.min(A.floorY, B.floorY), FloorMax = Math.max(A.floorY, B.floorY);
    const BaseY = FloorMin - 16;
    const TopY = FloorMax + Tunnel.clearanceM + 36;
    const RidgeW = 118;
    const PaletteMats = Preset.strataPalette.map(c => new THREE.MeshStandardMaterial({
        color: new THREE.Color(c[0] * 0.92, c[1] * 0.92, c[2] * 0.92), roughness: 0.97, flatShading: true
    }));
    const MatForY = Y => PaletteMats[Math.abs(Math.floor(Y / Math.max(8, Preset.canyon.depthM / Preset.canyon.strataSteps))) % PaletteMats.length];
    const AddBox = (SX, SY, SZ, CX, CY, CZ, Mat) =>
    {
        const M = new THREE.Mesh(new THREE.BoxGeometry(SX, SY, SZ), Mat);
        M.position.set(CX, CY, CZ);
        Group.add(M);
        return M;
    };
    const WallW = Math.max(8, (RidgeW - Tunnel.widthM) * 0.5);
    // Side walls (bore walls) in stacked strata slices, up to the bore crown.
    const RoofBottomY = FloorMax + Tunnel.clearanceM;
    const Slices = 5;
    for (const SideSign of [-1, 1])
    {
        const WallCZ = SideSign * (Tunnel.widthM * 0.5 + WallW * 0.5);
        for (let S = 0; S < Slices; ++S)
        {
            const Y0 = BaseY + (RoofBottomY - BaseY) * (S / Slices);
            const Y1 = BaseY + (RoofBottomY - BaseY) * ((S + 1) / Slices);
            AddBox(Len + 10, Y1 - Y0 + 0.6, WallW, 0, (Y0 + Y1) * 0.5, WallCZ, MatForY((Y0 + Y1) * 0.5));
        }
    }
    // Roof slab above the bore (bottom face = bore ceiling).
    for (let S = 0; S < 3; ++S)
    {
        const Y0 = RoofBottomY + (TopY - RoofBottomY) * (S / 3);
        const Y1 = RoofBottomY + (TopY - RoofBottomY) * ((S + 1) / 3);
        AddBox(Len + 10, Y1 - Y0 + 0.6, RidgeW, 0, (Y0 + Y1) * 0.5, 0, MatForY((Y0 + Y1) * 0.5));
    }
    // Dark interior lining just below the roof (reads as shadowed bore crown).
    const Lining = new THREE.Mesh(
        new THREE.BoxGeometry(Len + 20, 1.2, Tunnel.widthM + 1.5),
        new THREE.MeshStandardMaterial({ color: 0x2b241e, roughness: 1 })
    );
    Lining.position.set(0, RoofBottomY - 0.4, 0);
    Group.add(Lining);
    // Portal frames (pillars + lintel) protruding at both ends.
    const PortalMat = new THREE.MeshStandardMaterial({ color: new THREE.Color(0.52, 0.40, 0.27), roughness: 0.95, flatShading: true });
    const PortalDark = new THREE.MeshStandardMaterial({ color: new THREE.Color(0.40, 0.30, 0.20), roughness: 0.95, flatShading: true });
    for (const [EndSign, Portal] of [[-1, A], [1, B]])
    {
        const PX = EndSign * (Len * 0.5 + 5); // proud of the ridge end face
        for (const SideSign of [-1, 1])
        {
            AddBox(5, Tunnel.clearanceM + 7, 4.6, PX, Portal.floorY + Tunnel.clearanceM * 0.5 + 1.5, SideSign * (Tunnel.widthM * 0.5 + 2.3), PortalMat);
        }
        AddBox(5.4, 4.6, Tunnel.widthM + 14, PX, Portal.floorY + Tunnel.clearanceM + 2.2, 0, PortalDark);
        // Wing walls angling back into the hillside.
        for (const SideSign of [-1, 1])
        {
            const Wing = AddBox(16, Tunnel.clearanceM * 0.8, 3.2, PX + EndSign * 6, Portal.floorY + Tunnel.clearanceM * 0.34, SideSign * (Tunnel.widthM * 0.5 + 7), PortalDark);
            Wing.rotation.y = SideSign * EndSign * 0.35;
        }
    }
    // Ceiling lamps along the bore (emissive blocks on the graded floor samples).
    const LampGeo = new THREE.BoxGeometry(1.6, 0.35, 0.5);
    const LampMat = new THREE.MeshStandardMaterial({ color: 0x554411, emissive: 0xffc266, emissiveIntensity: 2.2 });
    const DirX = Dx / Len, DirZ = Dz / Len;
    Tunnel.samples.forEach((S, Idx) =>
    {
        if (Idx % 9 !== 4) return;
        const Lamp = new THREE.Mesh(LampGeo, LampMat);
        const Wx = S.x - Mx, Wz = S.z - Mz;
        // World offset -> ridge-local (dot with bore direction / its perpendicular).
        Lamp.position.set(Wx * DirX + Wz * DirZ, S.y + Tunnel.clearanceM - 1.1, -Wx * DirZ + Wz * DirX);
        Group.add(Lamp);
    });
    Scene.add(Group);
}
for (const T of Scene3.tunnels) BuildTunnelRidge(T);

/*==========================================================================================================================================
                                        SCATTERED BOULDERS (off-path talus blocks)
==========================================================================================================================================*/
{
    const BoulderGeo = new THREE.IcosahedronGeometry(1, 0);
    const BoulderMat = new THREE.MeshStandardMaterial({ color: 0x8a6a4c, roughness: 1, flatShading: true });
    let Placed = 0, Guard = 0;
    while (Placed < 130 && Guard++ < 4000)
    {
        const X = (Math.random() * 2 - 1) * (HalfSize - 80);
        const Z = (Math.random() * 2 - 1) * (HalfSize - 80);
        const PS = Scene3.network.sample(X, Z, 40);
        if (PS && PS.distM < PS.widthM + 14) continue;
        const Y = Scene3.heightAt(X, Z);
        const S = 1.2 + Math.random() * 4.2;
        const Rock = new THREE.Mesh(BoulderGeo, BoulderMat);
        Rock.position.set(X, Y + S * 0.25, Z);
        Rock.scale.set(S, S * (0.6 + Math.random() * 0.5), S);
        Rock.rotation.set(Math.random() * 3, Math.random() * 3, Math.random() * 3);
        Scene.add(Rock);
        Placed++;
    }
}

/*==========================================================================================================================================
                                        VEHICLE (player)
==========================================================================================================================================*/
function BuildCarMesh()
{
    const Car = new THREE.Group();
    const Paint = new THREE.MeshStandardMaterial({ color: 0xd8542e, metalness: 0.35, roughness: 0.42, flatShading: true });
    const Dark = new THREE.MeshStandardMaterial({ color: 0x17181c, metalness: 0.3, roughness: 0.7, flatShading: true });
    const Glass = new THREE.MeshStandardMaterial({ color: 0x1c2733, metalness: 0.6, roughness: 0.2, flatShading: true });
    const Body = new THREE.Mesh(new THREE.BoxGeometry(1.9, 0.55, 4.3), Paint);
    Body.position.y = 0.62; Car.add(Body);
    const Nose = new THREE.Mesh(new THREE.BoxGeometry(1.8, 0.34, 0.9), Paint);
    Nose.position.set(0, 0.5, -2.0); Car.add(Nose); // nose toward -Z (heading convention below)
    const Cabin = new THREE.Mesh(new THREE.BoxGeometry(1.6, 0.5, 1.9), Glass);
    Cabin.position.set(0, 1.05, 0.3); Car.add(Cabin);
    const Stripe = new THREE.Mesh(new THREE.BoxGeometry(0.5, 0.06, 4.35), Dark);
    Stripe.position.set(0, 0.92, 0); Car.add(Stripe);
    const LensF = new THREE.Mesh(new THREE.BoxGeometry(1.5, 0.13, 0.07),
        new THREE.MeshStandardMaterial({ color: 0xdfe8ff, emissive: 0x8899bb, emissiveIntensity: 1.4 }));
    LensF.position.set(0, 0.55, -2.46); Car.add(LensF);
    const WheelGeo = new THREE.CylinderGeometry(0.36, 0.36, 0.28, 14);
    WheelGeo.rotateZ(Math.PI / 2);
    const TyreMat = new THREE.MeshStandardMaterial({ color: 0x0c0c0e, roughness: 0.95 });
    const Wheels = [];
    for (const [WX, WZ] of [[-0.85, -1.45], [0.85, -1.45], [-0.85, 1.45], [0.85, 1.45]])
    {
        const Pivot = new THREE.Group();
        Pivot.position.set(WX, 0.36, WZ);
        const Wheel = new THREE.Mesh(WheelGeo, TyreMat);
        Pivot.add(Wheel);
        Car.add(Pivot);
        Wheels.push(Wheel);
    }
    // Headlight beam (matters inside tunnels).
    const Beam = new THREE.SpotLight(0xffe6b8, 900, 160, 0.52, 0.65, 1.4);
    Beam.position.set(0, 0.9, -2.2);
    Beam.target.position.set(0, 0.2, -30);
    Car.add(Beam); Car.add(Beam.target);
    Car.userData.wheels = Wheels;
    return Car;
}
class Vehicle
{
    constructor(Spawn)
    {
        this.x = Spawn.x; this.z = Spawn.z; this.heading = Spawn.headingRad || 0;
        this.vx = 0; this.vz = 0; this.speed = 0;
        this.y = SurfaceHeight(this.x, this.z); this.vy = 0; this.grounded = true;
        this.steerVis = 0; this.wheelSpin = 0; this.pitch = 0; this.roll = 0;
        this.mesh = BuildCarMesh();
        Scene.add(this.mesh);
        this.updateMesh();
    }
    Forward() { return { x: Math.sin(this.heading), z: Math.cos(this.heading) }; }
    SurfaceInfo() { return Scene3.network.sample(this.x, this.z, 45); }
    update(Dt, Input)
    {
        const Fwd = this.Forward();
        // NOTE heading convention: Forward=(sin,cos); mesh faces -Z when heading=0,
        // so mesh yaw = heading + PI. (Car nose built toward -Z at heading 0 = +Z world.)
        let VF = this.vx * Fwd.x + this.vz * Fwd.z;
        let VLx = this.vx - VF * Fwd.x, VLz = this.vz - VF * Fwd.z;
        const Ahead = SurfaceHeight(this.x + Fwd.x * 2.3, this.z + Fwd.z * 2.3);
        const Behind = SurfaceHeight(this.x - Fwd.x * 2.3, this.z - Fwd.z * 2.3);
        const Slope = (Ahead - Behind) / 4.6;
        const Info = this.SurfaceInfo();
        const OnVehicleSurface = !Info || Info.travelBy.includes('vehicle');
        const MaxF = OnVehicleSurface ? 27.0 : 8.0;
        const Accel = 13.5 * (this.grounded ? Math.max(0.22, 1 - Math.max(0, Slope) * 1.15) * (OnVehicleSurface ? 1 : 0.45) : 0.15);
        if (Input.throttle > 0) VF += Accel * Input.throttle * Dt * (VF < 0 ? 2.2 : 1.0);
        if (Input.brake > 0) { if (VF > 0.4) VF -= 24 * Input.brake * Dt; else VF = Math.max(-9, VF - 7.5 * Input.brake * Dt); }
        if (this.grounded) VF -= Slope * 9.5 * Dt;
        VF -= VF * 0.20 * Dt + Math.sign(VF) * 0.35 * Dt;
        if (Math.abs(VF) < 0.12 && Input.throttle === 0 && Input.brake === 0) VF = 0;
        VF = Clamp(VF, -9, MaxF);
        const SteerTarget = Input.steer * 0.58 / (1.0 + Math.abs(VF) * 0.045);
        this.steerVis += (SteerTarget - this.steerVis) * Math.min(1, Dt * 9);
        if (Math.abs(VF) > 0.05 && this.grounded) this.heading -= (VF / 2.55) * Math.tan(this.steerVis) * (Input.handbrake ? 1.25 : 1.0) * Dt;
        const LatDecay = Math.exp(-(this.grounded ? (Input.handbrake ? 4.2 : 8.5) : 0.4) * Dt);
        VLx *= LatDecay; VLz *= LatDecay;
        const NF = this.Forward();
        this.vx = NF.x * VF + VLx; this.vz = NF.z * VF + VLz;
        this.x += this.vx * Dt; this.z += this.vz * Dt;
        this.x = Clamp(this.x, -HalfSize + 12, HalfSize - 12);
        this.z = Clamp(this.z, -HalfSize + 12, HalfSize - 12);
        // Tunnel walls: keep the vehicle inside the bore while in it.
        for (const T of Scene3.tunnels)
        {
            if (!TunnelContainsPoint(T, this.x, this.y + 1.2, this.z)) continue;
            let Best = null;
            for (const S of T.samples) { const D = Math.hypot(this.x - S.x, this.z - S.z); if (!Best || D < Best.d) Best = { d: D, s: S }; }
            if (Best && Best.d > T.widthM * 0.5 - 1.3)
            {
                const K = (T.widthM * 0.5 - 1.3) / Math.max(0.001, Best.d);
                this.x = Best.s.x + (this.x - Best.s.x) * K;
                this.z = Best.s.z + (this.z - Best.s.z) * K;
            }
        }
        const Ground = SurfaceHeight(this.x, this.z);
        if (this.y <= Ground + 0.03 && this.vy <= 0.1) { this.y = Ground; this.vy = 0; this.grounded = true; }
        else
        {
            this.grounded = false;
            this.vy -= 24 * Dt; this.y += this.vy * Dt;
            if (this.y <= Ground) { this.y = Ground; this.vy = 0; this.grounded = true; }
        }
        const Rx = -NF.z, Rz = NF.x;
        const HF2 = SurfaceHeight(this.x + NF.x * 1.4, this.z + NF.z * 1.4);
        const HR2 = SurfaceHeight(this.x - NF.x * 1.4, this.z - NF.z * 1.4);
        const HL2 = SurfaceHeight(this.x - Rx * 0.95, this.z - Rz * 0.95);
        const HRt = SurfaceHeight(this.x + Rx * 0.95, this.z + Rz * 0.95);
        const K2 = Math.min(1, Dt * (this.grounded ? 9 : 2.5));
        this.pitch += (Clamp(Math.atan2(HR2 - HF2, 2.8), -0.6, 0.6) - this.pitch) * K2;
        this.roll += (Clamp(Math.atan2(HRt - HL2, 1.9), -0.6, 0.6) - this.roll) * K2;
        this.wheelSpin += (VF / 0.36) * Dt;
        this.speed = VF;
        this.updateMesh();
    }
    updateMesh()
    {
        this.mesh.position.set(this.x, this.y, this.z);
        this.mesh.rotation.order = 'YXZ';
        this.mesh.rotation.y = this.heading + Math.PI; // nose -Z convention (see update)
        this.mesh.rotation.x = this.pitch;
        this.mesh.rotation.z = this.roll;
        const W = this.mesh.userData.wheels;
        if (W) for (const Wheel of W) Wheel.rotation.x = this.wheelSpin;
    }
    Reset(Spawn)
    {
        this.x = Spawn.x; this.z = Spawn.z; this.heading = Spawn.headingRad || 0;
        this.vx = 0; this.vz = 0; this.speed = 0; this.vy = 0;
        this.y = SurfaceHeight(this.x, this.z);
        this.updateMesh();
    }
}
const Vehicle1 = new Vehicle(Scene3.spawn);

/*==========================================================================================================================================
                                        ANIMALS (trail users — gait speed from path grade)
==========================================================================================================================================*/
function BuildAnimalMesh(Kind)
{
    const G = new THREE.Group();
    const Palette = {
        deer: { body: 0xb08954, dark: 0x8a6a42, scale: 1.0 },
        ram: { body: 0x8a7a68, dark: 0x6b5d4f, scale: 1.05 },
        goat: { body: 0xcbb59a, dark: 0x9a8468, scale: 0.78 }
    }[Kind] || { body: 0xb08954, dark: 0x8a6a42, scale: 1.0 };
    const Mat = new THREE.MeshStandardMaterial({ color: Palette.body, roughness: 0.95, flatShading: true });
    const DarkMat = new THREE.MeshStandardMaterial({ color: Palette.dark, roughness: 0.95, flatShading: true });
    const S = Palette.scale;
    const Body = new THREE.Mesh(new THREE.BoxGeometry(0.62 * S, 0.66 * S, 1.35 * S), Mat);
    Body.position.y = 1.02 * S; G.add(Body);
    const Neck = new THREE.Mesh(new THREE.BoxGeometry(0.3 * S, 0.55 * S, 0.34 * S), Mat);
    Neck.position.set(0, 1.32 * S, 0.78 * S); Neck.rotation.x = -0.5; G.add(Neck);
    const Head = new THREE.Mesh(new THREE.BoxGeometry(0.36 * S, 0.4 * S, 0.55 * S), Mat);
    Head.position.set(0, 1.55 * S, 1.02 * S); G.add(Head);
    const Snout = new THREE.Mesh(new THREE.BoxGeometry(0.24 * S, 0.24 * S, 0.3 * S), DarkMat);
    Snout.position.set(0, 1.48 * S, 1.34 * S); G.add(Snout);
    for (const Side of [-1, 1])
    {
        const Ear = new THREE.Mesh(new THREE.ConeGeometry(0.11 * S, 0.3 * S, 5), DarkMat);
        Ear.position.set(Side * 0.24 * S, 1.82 * S, 0.92 * S);
        Ear.rotation.z = -Side * 0.5;
        G.add(Ear);
        if (Kind === 'ram')
        {
            const Horn = new THREE.Mesh(new THREE.TorusGeometry(0.22 * S, 0.055 * S, 6, 10, Math.PI * 1.25), DarkMat);
            Horn.position.set(Side * 0.2 * S, 1.66 * S, 0.95 * S);
            Horn.rotation.set(0.4, Side * 0.9, Side * 1.9);
            G.add(Horn);
        }
    }
    const Legs = [];
    for (const [LX, LZ] of [[-0.2, 0.48], [0.2, 0.48], [-0.2, -0.48], [0.2, -0.48]])
    {
        const Pivot = new THREE.Group();
        Pivot.position.set(LX * S, 0.78 * S, LZ * S);
        const Leg = new THREE.Mesh(new THREE.BoxGeometry(0.13 * S, 0.8 * S, 0.13 * S), DarkMat);
        Leg.position.y = -0.38 * S;
        Pivot.add(Leg);
        G.add(Pivot);
        Legs.push(Pivot);
    }
    const Tail = new THREE.Mesh(new THREE.BoxGeometry(0.1 * S, 0.42 * S, 0.1 * S), DarkMat);
    Tail.position.set(0, 1.12 * S, -0.72 * S); Tail.rotation.x = 0.7; G.add(Tail);
    G.userData.legs = Legs;
    G.userData.bodyScale = S;
    return G;
}
class AnimalAgent
{
    constructor(Path, Kind, StartFrac, Dir, LaneOffsetM, Label)
    {
        this.path = Path;
        this.kind = Kind;
        this.label = Label;
        this.distM = Path.lengthM * StartFrac;
        this.dir = Dir;
        this.lane = LaneOffsetM;
        this.phase = Math.random() * 6;
        this.speedMs = 0;
        this.mesh = BuildAnimalMesh(Kind);
        Scene.add(this.mesh);
        this.Place(0);
    }
    Place(Dt)
    {
        const P = PathPointAt(this.path, this.distM);
        const GradeAlong = P.grade * this.dir;
        const SpeedKmh = AnimalSpeedKmhAt(this.path.surfaceType, GradeAlong);
        this.speedMs = SpeedKmh / 3.6;
        const Px = -P.tz, Pz = P.tx;
        const X = P.x + Px * this.lane, Z = P.z + Pz * this.lane;
        const Y = SurfaceHeight(X, Z);
        this.x = X; this.z = Z; this.y = Y; this.grade = GradeAlong;
        this.heading = Math.atan2(P.tx * this.dir, P.tz * this.dir);
        const GaitFreq = 5.2 * (this.kind === 'goat' ? 1.25 : 1.0);
        this.phase += Dt * GaitFreq * (0.5 + this.speedMs * 0.35);
        this.mesh.position.set(X, Y + Math.abs(Math.sin(this.phase)) * 0.05, Z);
        this.mesh.rotation.order = 'YXZ';
        this.mesh.rotation.y = this.heading; // animal built facing +Z
        this.mesh.rotation.x = -Math.atan(GradeAlong) * 0.75;
        const Swing = 0.5 * Clamp(this.speedMs / 2.2, 0.15, 1.0);
        const Legs = this.mesh.userData.legs;
        Legs[0].rotation.x = Math.sin(this.phase) * Swing;
        Legs[3].rotation.x = Math.sin(this.phase) * Swing;
        Legs[1].rotation.x = Math.sin(this.phase + Math.PI) * Swing;
        Legs[2].rotation.x = Math.sin(this.phase + Math.PI) * Swing;
        if (Dt > 0)
        {
            this.distM += this.dir * this.speedMs * Dt;
            if (this.distM >= this.path.lengthM) { this.distM = this.path.lengthM; this.dir = -1; }
            if (this.distM <= 0) { this.distM = 0; this.dir = 1; }
        }
    }
}
const Animals = [];
{
    const ById = Id => Scene3.paths.find(p => p.id === Id);
    const Add = (Path, Kind, Frac, Dir, Lane, Label) => { if (Path) Animals.push(new AnimalAgent(Path, Kind, Frac, Dir, Lane, Label)); };
    Add(ById('switchback'), 'deer', 0.15, 1, 0.5, 'Deer · switchback');
    Add(ById('switchback'), 'ram', 0.62, -1, -0.5, 'Bighorn · switchback');
    Add(ById('river-trail'), 'deer', 0.35, 1, 0.4, 'Deer · river trail');
    Add(ById('lookout-trail'), 'goat', 0.3, 1, 0.3, 'Goat · lookout trail');
    const TunnelPath = Scene3.tunnels.length ? Scene3.tunnels[0].floorPath : null;
    Add(TunnelPath, 'deer', 0.2, 1, 1.6, 'Deer · tunnel walk');
    if (!TunnelPath) Add(ById('floor-road'), 'ram', 0.7, -1, 1.2, 'Bighorn · wash track');
}

/*==========================================================================================================================================
                                        INPUT + CAMERAS
==========================================================================================================================================*/
const Keys = {};
addEventListener('keydown', e => { Keys[e.code] = true; if (e.code === 'Space') e.preventDefault(); });
addEventListener('keyup', e => { Keys[e.code] = false; });
let CamMode = 0; // 0 chase vehicle, 1 animal, 2 free orbit
let AnimalCamIdx = 0;
let OrbitYaw = 0.8, OrbitPitch = 0.42, OrbitDist = 180;
let Dragging = false, LastMX = 0, LastMY = 0;
Renderer.domElement.addEventListener('pointerdown', e => { Dragging = true; LastMX = e.clientX; LastMY = e.clientY; });
addEventListener('pointerup', () => Dragging = false);
addEventListener('pointermove', e =>
{
    if (!Dragging) return;
    const Dx = e.clientX - LastMX, Dy = e.clientY - LastMY;
    LastMX = e.clientX; LastMY = e.clientY;
    if (CamMode === 2) { OrbitYaw -= Dx * 0.005; OrbitPitch = Clamp(OrbitPitch + Dy * 0.004, 0.06, 1.35); }
});
addEventListener('wheel', e => { if (CamMode === 2) OrbitDist = Clamp(OrbitDist + e.deltaY * 0.25, 25, 900); }, { passive: true });
let CamPosSmooth = new THREE.Vector3(Vehicle1.x, Vehicle1.y + 6, Vehicle1.z - 14);
function UpdateCamera(Dt)
{
    if (CamMode === 0)
    {
        const F = Vehicle1.Forward();
        const Target = new THREE.Vector3(Vehicle1.x - F.x * 13, Vehicle1.y + 5.2, Vehicle1.z - F.z * 13);
        const GroundY = SurfaceHeight(Target.x, Target.z) + 2.2;
        Target.y = Math.max(Target.y, GroundY);
        CamPosSmooth.lerp(Target, Math.min(1, Dt * 4.5));
        Camera.position.copy(CamPosSmooth);
        Camera.lookAt(Vehicle1.x + F.x * 9, Vehicle1.y + 1.6, Vehicle1.z + F.z * 9);
    }
    else if (CamMode === 1 && Animals.length)
    {
        const A = Animals[AnimalCamIdx % Animals.length];
        const Fx = Math.sin(A.heading), Fz = Math.cos(A.heading);
        const Target = new THREE.Vector3(A.x - Fx * 7.5, A.y + 3.0, A.z - Fz * 7.5);
        Target.y = Math.max(Target.y, SurfaceHeight(Target.x, Target.z) + 1.6);
        CamPosSmooth.lerp(Target, Math.min(1, Dt * 5));
        Camera.position.copy(CamPosSmooth);
        Camera.lookAt(A.x + Fx * 4, A.y + 1.3, A.z + Fz * 4);
    }
    else
    {
        const T = new THREE.Vector3(Vehicle1.x, Vehicle1.y + 2, Vehicle1.z);
        const Px = T.x + Math.sin(OrbitYaw) * Math.cos(OrbitPitch) * OrbitDist;
        const Pz = T.z + Math.cos(OrbitYaw) * Math.cos(OrbitPitch) * OrbitDist;
        const Py = T.y + Math.sin(OrbitPitch) * OrbitDist;
        Camera.position.set(Px, Math.max(Py, SurfaceHeight(Px, Pz) + 3), Pz);
        Camera.lookAt(T);
        CamPosSmooth.copy(Camera.position);
    }
}

/*==========================================================================================================================================
                                        HUD + MINIMAP + PRESET BUTTONS
==========================================================================================================================================*/
const $ = Id => document.getElementById(Id);
$('hudPreset').textContent = Preset.name.toUpperCase();
$('presetDesc').textContent = Preset.desc;
{
    const Wrap = $('presetBtns');
    for (const P of CANYON3_PRESETS)
    {
        const A = document.createElement('a');
        A.href = `?preset=${P.id}`;
        A.textContent = P.name.split('·')[0].trim();
        if (P.id === PresetId) A.className = 'active';
        else A.className = 'alt';
        Wrap.appendChild(A);
    }
}
const MinimapCtx = $('minimap').getContext('2d');
function DrawMinimap()
{
    const W = 208, Hh = 208;
    const ToMap = (X, Z) => [((X + HalfSize) / Size) * W, ((Z + HalfSize) / Size) * Hh];
    MinimapCtx.fillStyle = '#241207';
    MinimapCtx.fillRect(0, 0, W, Hh);
    // River
    MinimapCtx.strokeStyle = 'rgba(80,160,190,0.8)';
    MinimapCtx.lineWidth = 2;
    MinimapCtx.beginPath();
    for (let X = -HalfSize + 30; X <= HalfSize - 30; X += 60)
    {
        const [Mx, Mz] = ToMap(X, Scene3.heightfield.centreZAt(X));
        if (X === -HalfSize + 30) MinimapCtx.moveTo(Mx, Mz); else MinimapCtx.lineTo(Mx, Mz);
    }
    MinimapCtx.stroke();
    // Paths
    for (const P of Scene3.paths)
    {
        const IsTunnelFloor = P.surfaceType === 'tunnel_road';
        const IsTrail = P.surfaceType === 'animal_trail' || P.surfaceType === 'switchback';
        MinimapCtx.strokeStyle = IsTunnelFloor ? '#7dd7ff' : IsTrail ? 'rgba(230,210,160,0.75)' : 'rgba(255,176,102,0.9)';
        MinimapCtx.lineWidth = IsTunnelFloor ? 3 : IsTrail ? 1.4 : 2.2;
        MinimapCtx.beginPath();
        P.samples.forEach((S, Idx) =>
        {
            const [Mx, Mz] = ToMap(S.x, S.z);
            if (Idx % 3 === 0) { if (Idx === 0) MinimapCtx.moveTo(Mx, Mz); else MinimapCtx.lineTo(Mx, Mz); }
        });
        MinimapCtx.stroke();
    }
    const Dot = (X, Z, Colour, R) =>
    {
        const [Mx, Mz] = ToMap(X, Z);
        MinimapCtx.fillStyle = Colour;
        MinimapCtx.beginPath(); MinimapCtx.arc(Mx, Mz, R, 0, Math.PI * 2); MinimapCtx.fill();
    };
    for (const A of Animals) Dot(A.x, A.z, '#b7e08a', 2.6);
    Dot(Vehicle1.x, Vehicle1.z, '#ffffff', 3.4);
}
function ZoneNameFor(X, Y, Z)
{
    for (const T of Scene3.tunnels) if (TunnelContainsPoint(T, X, Y + 1.5, Z)) return 'Tunnel Bore';
    const Cz = Scene3.heightfield.centreZAt(X);
    const D = Math.abs(Z - Cz);
    if (D < Preset.canyon.floorWidthM * 0.5 + 26) return 'Canyon Floor';
    if (D < Preset.canyon.wallHalfWidthM) return 'Canyon Wall (cliff-bench strata)';
    return Z > Cz ? 'South Rim Plateau' : 'North Rim Plateau';
}
let HudTimer = 0;
function UpdateHud(Dt)
{
    HudTimer -= Dt;
    if (HudTimer > 0) return;
    HudTimer = 0.12;
    const Info = Vehicle1.SurfaceInfo();
    $('hudCam').textContent = CamMode === 0 ? 'Chase Vehicle' : CamMode === 1 ? `Animal · ${Animals[AnimalCamIdx % Animals.length]?.label || ''}` : 'Free Orbit';
    $('hudSurface').textContent = Info ? (Info.surfaceType === 'tunnel_road' ? 'Tunnel Road' : Info.pathName) : 'Off-path rock';
    $('hudGrade').textContent = Info ? `${(Info.grade * 100).toFixed(0)}% (${Info.pathId})` : '—';
    $('hudAlt').textContent = `${Vehicle1.y.toFixed(0)} m`;
    $('hudSpeed').textContent = `${Math.abs(Vehicle1.speed * 3.6).toFixed(0)} km/h`;
    const Zone = $('hudZone');
    Zone.textContent = ZoneNameFor(Vehicle1.x, Vehicle1.y, Vehicle1.z);
    Zone.className = Zone.textContent === 'Tunnel Bore' ? 'tunnel' : 'zone';
    $('hudAnimals').textContent = Animals.map(A => `${A.label.split('·')[0].trim()} ${A.speedMs.toFixed(1)}m/s`).join(' · ');
    DrawMinimap();
}

/*==========================================================================================================================================
                                        MAIN LOOP
==========================================================================================================================================*/
const Clock = new THREE.Clock();
let CamCycleCooldown = 0;
function Animate()
{
    requestAnimationFrame(Animate);
    const Dt = Math.min(0.05, Clock.getDelta());
    const Input = {
        throttle: (Keys.KeyW || Keys.ArrowUp ? 1 : 0),
        brake: (Keys.KeyS || Keys.ArrowDown ? 1 : 0),
        steer: (Keys.KeyA || Keys.ArrowLeft ? 1 : 0) - (Keys.KeyD || Keys.ArrowRight ? 1 : 0),
        handbrake: !!Keys.Space
    };
    if (Keys.KeyR) Vehicle1.Reset(Scene3.spawn);
    CamCycleCooldown -= Dt;
    if (Keys.KeyC && CamCycleCooldown <= 0)
    {
        CamMode = (CamMode + 1) % 3;
        if (CamMode === 1 && Animals.length) AnimalCamIdx = (AnimalCamIdx + 1) % Animals.length;
        CamCycleCooldown = 0.35;
    }
    Vehicle1.update(Dt, Input);
    for (const A of Animals) A.Place(Dt);
    UpdateCamera(Dt);
    UpdateHud(Dt);
    Renderer.render(Scene, Camera);
}
addEventListener('resize', () =>
{
    Camera.aspect = innerWidth / innerHeight;
    Camera.updateProjectionMatrix();
    Renderer.setSize(innerWidth, innerHeight);
});
UpdateCamera(1);
DrawMinimap();
document.getElementById('loading').style.display = 'none';
Animate();
