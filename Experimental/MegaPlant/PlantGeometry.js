/*============================================================================================================================================
                                                            PLANTGEOMETRY.JS
============================================================================================================================================*/
// Original, metre-scaled industrial architecture and articulated equipment. Browser prototype only.

import * as THREE from '../ParticleEditor/Vendor/three.esm.min.js';

//------------------------------------------------------------------------------------------------------------------------
//                                                     GEOMETRY REUSE
//------------------------------------------------------------------------------------------------------------------------

const UnitBox = new THREE.BoxGeometry(1, 1, 1);
const UnitCylinder = new THREE.CylinderGeometry(1, 1, 1, 20);
const UnitHexagon = new THREE.CylinderGeometry(1, 1, 1, 6);
const UnitSphere = new THREE.SphereGeometry(1, 12, 8);
const UnitRing = new THREE.TorusGeometry(1, 0.035, 6, 64);
const UnitDisc = new THREE.CircleGeometry(1, 32);
const UpAxis = new THREE.Vector3(0, 1, 0);
const Placement = new THREE.Object3D();
let Seed = 70419;

function NextNoise()
{
    Seed = (Math.imul(Seed, 1664525) + 1013904223) >>> 0;
    return Seed / 4294967296;
}

function ConstructChamferGeometry()
{
    const Profile = new THREE.Shape();
    Profile.moveTo(-0.43, -0.46);
    Profile.lineTo(0.43, -0.46);
    Profile.lineTo(0.46, -0.43);
    Profile.lineTo(0.46, 0.43);
    Profile.lineTo(0.43, 0.46);
    Profile.lineTo(-0.43, 0.46);
    Profile.lineTo(-0.46, 0.43);
    Profile.lineTo(-0.46, -0.43);
    Profile.closePath();
    const ShapeGeometry = new THREE.ExtrudeGeometry(Profile, { depth: 0.92, bevelEnabled: true, bevelSize: 0.035, bevelThickness: 0.04, bevelSegments: 1, steps: 1 });
    ShapeGeometry.translate(0, 0, -0.46);
    return ShapeGeometry;
}

const UnitChamfer = ConstructChamferGeometry();

function ConstructPartBatch(Root)
{
    const Buckets = new Map();
    function Append(Geometry, Material, Position, Scale, Rotation = [0, 0, 0], Quaternion = null)
    {
        const Key = `${Geometry.uuid}:${Material.uuid}`;
        if (!Buckets.has(Key)) Buckets.set(Key, { Geometry, Material, Placements: [] });
        Placement.position.set(...Position);
        Placement.scale.set(...Scale);
        Placement.rotation.set(...Rotation);
        if (Quaternion) Placement.quaternion.copy(Quaternion);
        Placement.updateMatrix();
        Buckets.get(Key).Placements.push(Placement.matrix.clone());
    }
    return {
        Box(Position, Scale, Material, Rotation = [0, 0, 0], Bevel = false)
        {
            Append(Bevel ? UnitChamfer : UnitBox, Material, Position, Scale, Rotation);
        },
        Cylinder(Position, Radius, Length, Material, Rotation = [0, 0, 0], Hexagonal = false)
        {
            Append(Hexagonal ? UnitHexagon : UnitCylinder, Material, Position, [Radius, Length, Radius], Rotation);
        },
        Sphere(Position, Scale, Material)
        {
            Append(UnitSphere, Material, Position, Scale);
        },
        Disc(Position, Radius, Material, Rotation = [0, 0, 0])
        {
            Append(UnitDisc, Material, Position, [Radius, Radius, 1], Rotation);
        },
        Ring(Position, Radius, Material, Rotation = [0, 0, 0])
        {
            Append(UnitRing, Material, Position, [Radius, Radius, Radius], Rotation);
        },
        Beam(Start, End, Width, Depth, Material)
        {
            const Beginning = new THREE.Vector3(...Start);
            const Ending = new THREE.Vector3(...End);
            const Direction = Ending.clone().sub(Beginning);
            const Centre = Beginning.add(Ending).multiplyScalar(0.5);
            const Rotation = new THREE.Quaternion().setFromUnitVectors(UpAxis, Direction.clone().normalize());
            Append(UnitBox, Material, Centre.toArray(), [Width, Direction.length(), Depth], [0, 0, 0], Rotation);
        },
        Rod(Start, End, Radius, Material)
        {
            const Beginning = new THREE.Vector3(...Start);
            const Ending = new THREE.Vector3(...End);
            const Direction = Ending.clone().sub(Beginning);
            const Centre = Beginning.add(Ending).multiplyScalar(0.5);
            const Rotation = new THREE.Quaternion().setFromUnitVectors(UpAxis, Direction.clone().normalize());
            Append(UnitCylinder, Material, Centre.toArray(), [Radius, Direction.length(), Radius], [0, 0, 0], Rotation);
        },
        Finalize()
        {
            for (const Bucket of Buckets.values())
            {
                const Instances = new THREE.InstancedMesh(Bucket.Geometry, Bucket.Material, Bucket.Placements.length);
                Bucket.Placements.forEach((Transform, Index) => Instances.setMatrixAt(Index, Transform));
                Instances.castShadow = Bucket.Material.userData.Shadow !== false;
                Instances.receiveShadow = true;
                Instances.computeBoundingSphere();
                Root.add(Instances);
            }
            Buckets.clear();
        }
    };
}

function ConstructTexture(Category)
{
    const Sheet = document.createElement('canvas');
    Sheet.width = Sheet.height = 512;
    const Pen = Sheet.getContext('2d');
    Pen.fillStyle = Category === 'floor' ? '#777c77' : '#b5b7ac';
    Pen.fillRect(0, 0, 512, 512);
    for (let Index = 0; Index < 18000; ++Index)
    {
        const Lightness = Math.floor(NextNoise() * 130 + 60);
        Pen.fillStyle = `rgba(${Lightness},${Lightness},${Lightness},${NextNoise() * 0.12})`;
        const X = NextNoise() * 512;
        const Y = NextNoise() * 512;
        Pen.fillRect(X, Y, NextNoise() * (Category === 'floor' ? 9 : 28) + 1, NextNoise() * 2 + 0.2);
    }
    for (let Index = 0; Index < 60; ++Index)
    {
        const X = NextNoise() * 512;
        const Y = NextNoise() * 512;
        const Radius = NextNoise() * 110 + 5;
        const Smudge = Pen.createRadialGradient(X, Y, 0, X, Y, Radius);
        Smudge.addColorStop(0, `rgba(13,20,16,${NextNoise() * 0.14})`);
        Smudge.addColorStop(1, 'rgba(13,20,16,0)');
        Pen.fillStyle = Smudge;
        Pen.fillRect(X - Radius, Y - Radius, Radius * 2, Radius * 2);
    }
    if (Category === 'floor')
    {
        Pen.strokeStyle = '#1d28235c';
        Pen.lineWidth = 3;
        Pen.strokeRect(3, 3, 506, 506);
        Pen.strokeStyle = '#b6bab044';
        Pen.lineWidth = 1;
        Pen.strokeRect(6, 6, 500, 500);
        for (const X of [17, 495])
        {
            for (const Y of [17, 495])
            {
                Pen.fillStyle = '#242b28';
                Pen.beginPath();
                Pen.arc(X, Y, 3, 0, Math.PI * 2);
                Pen.fill();
                Pen.fillStyle = '#b2b5a7';
                Pen.fillRect(X - 2, Y, 4, 1);
            }
        }
        for (let Index = 0; Index < 70; ++Index)
        {
            Pen.strokeStyle = `rgba(190,198,182,${NextNoise() * 0.12})`;
            Pen.lineWidth = NextNoise() * 1.5;
            const X = NextNoise() * 512;
            const Y = NextNoise() * 512;
            Pen.beginPath();
            Pen.moveTo(X, Y);
            Pen.lineTo(X + NextNoise() * 65, Y + NextNoise() * 50);
            Pen.stroke();
        }
    }
    const Texture = new THREE.CanvasTexture(Sheet);
    Texture.colorSpace = THREE.SRGBColorSpace;
    Texture.wrapS = Texture.wrapT = THREE.RepeatWrapping;
    Texture.anisotropy = 8;
    return Texture;
}

function ConstructInstrumentTexture()
{
    const Sheet = document.createElement('canvas');
    Sheet.width = Sheet.height = 256;
    const Pen = Sheet.getContext('2d');
    Pen.fillStyle = '#e0dfcb';
    Pen.fillRect(0, 0, 256, 256);
    Pen.strokeStyle = '#263839';
    Pen.fillStyle = '#263839';
    Pen.textAlign = 'center';
    Pen.textBaseline = 'middle';
    for (let Index = 0; Index <= 32; ++Index)
    {
        const Angle = Math.PI * (0.75 + Index / 32 * 1.5);
        const Inner = Index % 4 ? 88 : 78;
        Pen.lineWidth = Index % 4 ? 2 : 4;
        Pen.beginPath();
        Pen.moveTo(128 + Math.cos(Angle) * Inner, 128 + Math.sin(Angle) * Inner);
        Pen.lineTo(128 + Math.cos(Angle) * 103, 128 + Math.sin(Angle) * 103);
        Pen.stroke();
        if (Index % 8 === 0)
        {
            Pen.font = '19px monospace';
            Pen.fillText(String(Index / 2), 128 + Math.cos(Angle) * 62, 128 + Math.sin(Angle) * 62);
        }
    }
    Pen.font = '17px monospace';
    Pen.fillText('bar', 128, 179);
    Pen.font = '11px monospace';
    Pen.fillText('FERRO', 128, 197);
    Pen.strokeStyle = '#a94827';
    Pen.lineWidth = 5;
    Pen.beginPath();
    Pen.moveTo(147, 144);
    Pen.lineTo(68, 76);
    Pen.stroke();
    Pen.fillStyle = '#263839';
    Pen.beginPath();
    Pen.arc(128, 128, 9, 0, Math.PI * 2);
    Pen.fill();
    const Texture = new THREE.CanvasTexture(Sheet);
    Texture.colorSpace = THREE.SRGBColorSpace;
    Texture.anisotropy = 8;
    return Texture;
}

export function ConstructMaterials()
{
    const SteelTexture = ConstructTexture('steel');
    const FloorTexture = ConstructTexture('floor');
    const Metal = (Colour, Roughness = 0.5, Metallic = 0.7) => new THREE.MeshStandardMaterial({ color: Colour, roughness: Roughness, metalness: Metallic, map: SteelTexture });
    const Luminous = (Colour, Strength = 3) =>
    {
        const Material = new THREE.MeshStandardMaterial({ color: Colour, emissive: Colour, emissiveIntensity: Strength, roughness: 0.25, metalness: 0.2 });
        Material.userData.Shadow = false;
        return Material;
    };
    const Paint = Metal('#889697', 0.49, 0.52);
    const Materials = {
        Structure: Metal('#35474a', 0.58, 0.72),
        Steel: Metal('#536164', 0.42, 0.87),
        Edge: Metal('#98a6a2', 0.31, 0.82),
        Dark: Metal('#182426', 0.56, 0.62),
        Black: Metal('#101919', 0.64, 0.35),
        Rubber: Metal('#131d1b', 0.92, 0.05),
        Ochre: Metal('#dca84b', 0.5, 0.48),
        Orange: Metal('#d57543', 0.48, 0.5),
        Cream: Metal('#d0cbb0', 0.58, 0.48),
        Paint,
        Teal: Metal('#648b89', 0.5, 0.55),
        Chrome: Metal('#c1cbcb', 0.19, 0.97),
        Red: Metal('#a64937', 0.58, 0.4),
        Floor: new THREE.MeshStandardMaterial({ color: '#5c6968', roughness: 0.49, metalness: 0.55, map: FloorTexture, bumpMap: FloorTexture, bumpScale: 0.035 }),
        Concrete: new THREE.MeshStandardMaterial({ color: '#505856', roughness: 0.9, metalness: 0.06, map: FloorTexture }),
        Light: Luminous('#d8f2ee', 4.5),
        WarmLight: Luminous('#ffd28b', 3.2),
        Cyan: Luminous('#80d9d8', 2.3),
        Amber: Luminous('#ff9d3f', 3),
        Glass: new THREE.MeshStandardMaterial({ color: '#6d9696', roughness: 0.18, metalness: 0.12, transparent: true, opacity: 0.32, depthWrite: false }),
        Gauge: new THREE.MeshStandardMaterial({ map: ConstructInstrumentTexture(), roughness: 0.38, metalness: 0.1 }),
        FloorVariants: []
    };
    Materials.Glass.userData.Shadow = false;
    for (let Index = 0; Index < 5; ++Index)
    {
        const Variant = Materials.Floor.clone();
        Variant.color.multiplyScalar(0.85 + Index * 0.045);
        Materials.FloorVariants.push(Variant);
    }
    return Materials;
}

function ConstructLabel(Root, Text, Position, Width, Height, Colour = '#c4d1cc', Background = null, Rotation = [0, 0, 0])
{
    const Sheet = document.createElement('canvas');
    Sheet.width = 1024;
    Sheet.height = Math.max(64, Math.round(1024 * Height / Width));
    const Pen = Sheet.getContext('2d');
    if (Background)
    {
        Pen.fillStyle = Background;
        Pen.fillRect(0, 0, Sheet.width, Sheet.height);
    }
    Pen.fillStyle = Colour;
    Pen.font = `600 ${Math.round(Sheet.height * 0.7)}px Chakra, monospace`;
    Pen.textAlign = 'center';
    Pen.textBaseline = 'middle';
    Pen.fillText(Text, Sheet.width * 0.5, Sheet.height * 0.53, Sheet.width * 0.94);
    const Texture = new THREE.CanvasTexture(Sheet);
    Texture.colorSpace = THREE.SRGBColorSpace;
    Texture.anisotropy = 4;
    const Material = new THREE.MeshBasicMaterial({ map: Texture, transparent: true, side: THREE.DoubleSide, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -2 });
    const Plaque = new THREE.Mesh(new THREE.PlaneGeometry(Width, Height), Material);
    Plaque.position.set(...Position);
    Plaque.rotation.set(...Rotation);
    Root.add(Plaque);
    return Plaque;
}

function ConstructCable(Root, Coordinates, Radius, Material)
{
    const Curve = new THREE.CatmullRomCurve3(Coordinates.map(Coordinate => new THREE.Vector3(...Coordinate)));
    const Cable = new THREE.Mesh(new THREE.TubeGeometry(Curve, 18, Radius, 6, false), Material);
    Cable.castShadow = Radius > 0.1;
    Root.add(Cable);
    return Cable;
}

function ConstructBolts(Batch, Centre, Width, Height, Material, Radius = 0.075)
{
    for (const X of [-Width * 0.5, Width * 0.5])
    {
        for (const Y of [-Height * 0.5, Height * 0.5])
        {
            Batch.Cylinder([Centre[0] + X, Centre[1] + Y, Centre[2]], Radius, 0.07, Material, [Math.PI * 0.5, 0, 0], true);
        }
    }
}

function ConstructIBeam(Batch, X, Y, Z, Height, Width, Depth, Material)
{
    Batch.Box([X, Y, Z], [Width * 0.22, Height, Depth], Material);
    Batch.Box([X - Width * 0.5, Y, Z], [Width * 0.17, Height, Depth * 1.3], Material);
    Batch.Box([X + Width * 0.5, Y, Z], [Width * 0.17, Height, Depth * 1.3], Material);
}

function ConstructRail(Batch, Start, End, Height, Materials)
{
    const Beginning = new THREE.Vector3(...Start);
    const Ending = new THREE.Vector3(...End);
    const Length = Beginning.distanceTo(Ending);
    for (const Rise of [Height, Height * 0.48])
    {
        Batch.Rod([Start[0], Start[1] + Rise, Start[2]], [End[0], End[1] + Rise, End[2]], 0.055, Materials.Ochre);
    }
    const Steps = Math.ceil(Length / 2.6);
    for (let Index = 0; Index <= Steps; ++Index)
    {
        const Point = Beginning.clone().lerp(Ending, Index / Steps);
        Batch.Cylinder([Point.x, Point.y + Height * 0.5, Point.z], 0.065, Height, Materials.Ochre);
        Batch.Box([Point.x, Point.y + 0.05, Point.z], [0.3, 0.1, 0.3], Materials.Dark);
    }
    Batch.Beam([Start[0], Start[1] + 0.1, Start[2]], [End[0], End[1] + 0.1, End[2]], 0.16, 0.08, Materials.Ochre);
}

function ConstructSteps(Batch, Root, Position, Rise, Length, Width, Materials, Reverse = false)
{
    const Count = Math.round(Rise / 0.3);
    const Direction = Reverse ? -1 : 1;
    const [X, Y, Z] = Position;
    for (let Index = 0; Index < Count; ++Index)
    {
        const StepZ = Z + Direction * Length * (Index + 0.5) / Count;
        const StepY = Y + Rise * (Index + 1) / Count;
        Batch.Box([X, StepY, StepZ], [Width, 0.12, Length / Count + 0.04], Materials.Structure);
        Batch.Box([X, StepY + 0.065, StepZ - Direction * Length / Count * 0.4], [Width, 0.035, 0.065], Materials.Ochre);
    }
    for (const Side of [-1, 1])
    {
        const SideX = X + Side * (Width * 0.5 + 0.05);
        Batch.Beam([SideX, Y - 0.16, Z], [SideX, Y + Rise - 0.16, Z + Direction * Length], 0.16, 0.28, Materials.Steel);
        Batch.Rod([SideX, Y + 1.15, Z], [SideX, Y + Rise + 1.15, Z + Direction * Length], 0.06, Materials.Ochre);
        for (let Index = 0; Index <= 5; ++Index)
        {
            Batch.Cylinder([SideX, Y + Rise * Index / 5 + 0.58, Z + Direction * Length * Index / 5], 0.055, 1.16, Materials.Ochre);
        }
    }
}

function ConstructCrate(Batch, Position, Scale, Materials, Colour = null)
{
    const [X, Y, Z] = Position;
    const [Width, Height, Depth] = Scale;
    Batch.Box([X, Y + Height * 0.5, Z], Scale, Colour || Materials.Teal, [0, 0, 0], true);
    for (const Side of [-1, 1])
    {
        Batch.Box([X + Side * Width * 0.37, Y + Height * 0.5, Z], [Width * 0.07, Height * 1.03, Depth * 1.03], Materials.Dark);
        Batch.Box([X, Y + Height * 0.5, Z + Side * Depth * 0.37], [Width * 1.03, Height * 1.03, Depth * 0.055], Materials.Dark);
        Batch.Box([X, Y + Height * 0.38, Z + Side * Depth * 0.51], [Width * 0.32, Height * 0.13, 0.06], Materials.Black);
    }
    Batch.Box([X, Y + 0.12, Z], [Width * 1.06, 0.24, Depth * 1.06], Materials.Black);
    for (const Side of [-1, 1]) Batch.Box([X, Y + Height, Z + Side * Depth * 0.36], [Width * 1.02, 0.1, 0.1], Materials.Edge);
}

function ConstructCabinet(Batch, Root, Position, Materials, Token = 'HV-07')
{
    const [X, Y, Z] = Position;
    Batch.Box([X, Y + 1.55, Z], [1.55, 3.1, 0.9], Materials.Paint, [0, 0, 0], true);
    Batch.Box([X, Y + 1.55, Z + 0.46], [1.36, 2.9, 0.06], Materials.Dark);
    Batch.Box([X, Y + 2.14, Z + 0.51], [0.95, 0.55, 0.035], Materials.Black);
    Batch.Box([X, Y + 2.14, Z + 0.54], [0.78, 0.38, 0.02], Materials.Cyan);
    for (let Index = 0; Index < 3; ++Index) Batch.Cylinder([X - 0.3 + Index * 0.3, Y + 1.65, Z + 0.54], 0.06, 0.04, Index === 2 ? Materials.Red : Materials.Ochre, [Math.PI * 0.5, 0, 0]);
    for (let Index = 0; Index < 6; ++Index) Batch.Box([X, Y + 0.45 + Index * 0.1, Z + 0.51], [0.95, 0.035, 0.04], Materials.Steel);
    ConstructLabel(Root, Token, [X, Y + 2.72, Z + 0.51], 1.18, 0.25, '#d6d5b6');
}

function ConstructContactShade(Root, Position, Width, Depth, Opacity = 0.6)
{
    const Sheet = document.createElement('canvas');
    Sheet.width = Sheet.height = 128;
    const Pen = Sheet.getContext('2d');
    const Gradient = Pen.createRadialGradient(64, 64, 8, 64, 64, 64);
    Gradient.addColorStop(0, `rgba(0,8,9,${Opacity})`);
    Gradient.addColorStop(0.55, `rgba(0,8,9,${Opacity * 0.5})`);
    Gradient.addColorStop(1, 'rgba(0,8,9,0)');
    Pen.fillStyle = Gradient;
    Pen.fillRect(0, 0, 128, 128);
    const Shade = new THREE.Mesh(new THREE.PlaneGeometry(Width, Depth), new THREE.MeshBasicMaterial({ map: new THREE.CanvasTexture(Sheet), transparent: true, depthWrite: false }));
    Shade.rotation.x = -Math.PI * 0.5;
    Shade.position.set(...Position);
    Root.add(Shade);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                 HALL / DECKS / STRUCTURE
//------------------------------------------------------------------------------------------------------------------------

export function ConstructArchitecture(Scene, Materials)
{
    const Root = new THREE.Group();
    Root.name = 'FacilitySteelwork';
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    const RoofRoot = new THREE.Group();
    RoofRoot.name = 'RemovableRoofSection';
    Scene.add(RoofRoot);
    const Roof = ConstructPartBatch(RoofRoot);
    Batch.Box([0, -0.7, 0], [132, 1.4, 156], Materials.Concrete);
    for (let X = -61; X <= 61; X += 8)
    {
        for (let Z = -73; Z <= 73; Z += 8)
        {
            Batch.Box([X, 0.015, Z], [7.96, 0.1, 7.96], Materials.FloorVariants[Math.floor(NextNoise() * 5)]);
        }
    }
    for (const Side of [-1, 1])
    {
        const X = Side * 65.6;
        Batch.Box([X, 20.5, 0], [0.8, 41, 156], Materials.Dark);
        for (let Z = -68; Z <= 68; Z += 17)
        {
            ConstructIBeam(Batch, X - Side * 0.8, 20, Z, 40, 1.65, 1.4, Materials.Structure);
            Batch.Box([X - Side * 0.8, 0.4, Z], [3.6, 0.8, 3.8], Materials.Black);
            for (let Index = 0; Index < 5; ++Index) Batch.Box([X - Side * 0.8, 1.1 + Index * 0.34, Z + 0.75], [1.6, 0.14, 0.08], Index % 2 ? Materials.Black : Materials.Ochre);
            Batch.Beam([X - Side * 0.8, 31.5, Z], [X - Side * 9.8, 39, Z], 1.1, 1.1, Materials.Structure);
            Batch.Beam([X - Side * 1.5, 31.5, Z], [X - Side * 7.6, 37, Z], 0.23, 0.3, Materials.Ochre);
            for (let Index = 0; Index < 3; ++Index)
            {
                const PanelZ = Z - 5.5 + Index * 5.5;
                Batch.Box([X - Side * 0.54, 7.1, PanelZ], [0.22, 9.5, 5.1], Materials.Structure);
                Batch.Box([X - Side * 0.75, 7.1, PanelZ], [0.12, 7.6, 4.6], Materials.Dark);
                Batch.Box([X - Side * 0.88, 4.5, PanelZ], [0.1, 0.18, 4.3], Materials.Light);
                Batch.Box([X - Side * 0.55, 24.5, PanelZ], [0.2, 4.6, 4.4], Materials.Glass);
                Batch.Box([X - Side * 0.75, 24.5, PanelZ], [0.22, 4.6, 0.08], Materials.Steel);
                Batch.Box([X - Side * 0.75, 24.5, PanelZ], [0.22, 0.08, 4.4], Materials.Steel);
            }
        }
        for (let Index = 0; Index < 4; ++Index)
        {
            const PipeX = X - Side * (2.1 + Index * 0.6);
            Batch.Rod([PipeX, 34 + Index * 0.5, -77], [PipeX, 34 + Index * 0.5, 77], 0.18 + Index * 0.025, Index === 2 ? Materials.Ochre : Materials.Steel);
            for (let Z = -68; Z < 77; Z += 12) Batch.Cylinder([PipeX, 34 + Index * 0.5, Z], 0.29, 0.12, Materials.Dark, [Math.PI * 0.5, 0, 0]);
        }
        Batch.Box([Side * 52, 30.7, 0], [1.1, 2, 148], Materials.Structure);
        Batch.Box([Side * 52, 31.83, 0], [1.8, 0.25, 148], Materials.Edge);
        Batch.Box([Side * 52, 29.6, 0], [2.3, 0.24, 148], Materials.Steel);
        for (let Z = -66; Z < 68; Z += 17)
        {
            Batch.Beam([Side * 63, 24.5, Z], [Side * 52, 30, Z], 0.5, 0.65, Materials.Structure);
        }
    }
    Batch.Box([0, 20.5, -77.7], [132, 41, 0.9], Materials.Dark);
    Batch.Box([0, 27, 77.7], [132, 30, 0.9], Materials.Structure);
    for (let X = -56; X <= 56; X += 16)
    {
        Batch.Box([X, 17, -76.9], [14.8, 33, 0.4], Materials.Structure);
        Batch.Box([X, 15, -76.64], [13.4, 19, 0.12], Materials.Dark);
        Batch.Box([X, 31, -76.5], [13.4, 7.2, 0.2], Materials.Glass);
        for (let Index = 0; Index < 4; ++Index) Batch.Box([X - 5.1 + Index * 3.4, 31, -76.3], [0.1, 7.4, 0.3], Materials.Steel);
        Batch.Box([X, 31, -76.25], [13.7, 0.11, 0.3], Materials.Steel);
        ConstructIBeam(Batch, X + 8, 20, -76.1, 40, 1.5, 1.4, Materials.Steel);
    }
    ConstructLabel(Root, 'FERRO', [1, 26.3, -75.8], 25, 4.3, '#c0ccc5');
    ConstructLabel(Root, 'AUTONOMOUS HEAVY MANUFACTURING', [1, 22.9, -75.7], 24, 0.9, '#92a59d');
    ConstructLabel(Root, '07', [-51, 22, -75.8], 11, 10, '#b4c0b2');
    ConstructLabel(Root, '07', [51, 22, -75.8], 11, 10, '#b4c0b2');
    for (let Z = -68; Z <= 68; Z += 17)
    {
        Roof.Box([0, 40.4, Z], [130, 1.2, 0.7], Materials.Structure);
        Roof.Box([0, 37.3, Z], [112, 0.7, 0.6], Materials.Steel);
        for (let X = -52; X < 52; X += 8)
        {
            Roof.Beam([X, 37.4, Z], [X + 4, 40, Z], 0.2, 0.3, Materials.Structure);
            Roof.Beam([X + 4, 40, Z], [X + 8, 37.4, Z], 0.2, 0.3, Materials.Structure);
        }
        for (const Side of [-1, 1])
        {
            Roof.Box([Side * 39, 41.2, Z], [49, 0.35, 16.3], Materials.Dark);
            Roof.Box([Side * 18, 40.75, Z - 1], [8, 0.13, 11], Materials.Light);
            for (let Index = 0; Index < 5; ++Index) Roof.Box([Side * 18, 40.6, Z - 6 + Index * 2.5], [8.3, 0.2, 0.2], Materials.Steel);
            Roof.Box([Side * 41, 36.6, Z], [8.5, 0.4, 2], Materials.Black);
            Roof.Box([Side * 41, 36.3, Z], [7.7, 0.08, 1.55], Materials.Light);
            Roof.Rod([Side * 44, 36.8, Z], [Side * 44, 40, Z], 0.05, Materials.Steel);
            Roof.Rod([Side * 38, 36.8, Z], [Side * 38, 40, Z], 0.05, Materials.Steel);
        }
        Roof.Box([0, 41.2, Z], [25, 0.15, 16], Materials.Glass);
        Roof.Box([0, 41, Z], [0.17, 0.4, 17], Materials.Edge);
    }
    for (const X of [-19, 19])
    {
        Batch.Box([X, 0.09, 3], [0.16, 0.035, 142], Materials.Ochre);
        for (let Z = -62; Z < 73; Z += 5) Batch.Box([X + (X < 0 ? 0.5 : -0.5), 0.1, Z], [0.18, 0.03, 1.4], Materials.Ochre);
    }
    Batch.Box([0, 0.09, 49], [36, 0.03, 0.25], Materials.Ochre);
    for (const Side of [-1, 1])
    {
        for (let Index = 0; Index < 28; ++Index)
        {
            const X = Side * 35 + (Index - 13.5) * 0.45;
            Batch.Box([X, 0.08, 25], [0.2, 0.03, 2.7], Materials.Ochre, [0, -0.5, 0]);
        }
        Batch.Box([Side * 25.3, 0.12, 8], [0.13, 0.05, 129], Materials.Light);
        Batch.Box([Side * 25, 0.08, 8], [0.35, 0.12, 130], Materials.Black);
        for (let Z = -55; Z <= 71; Z += 0.7) Batch.Box([Side * 25, 0.16, Z], [0.65, 0.045, 0.12], Materials.Steel);
    }
    ConstructLabel(Root, 'HEAVY LIFT / KEEP CLEAR', [0, 0.11, 40], 20, 1.45, '#bfb28a', null, [-Math.PI * 0.5, 0, 0]);
    ConstructLabel(Root, '←  FABRICATION', [-40, 0.13, 32], 12, 1.3, '#c5ba8d', null, [-Math.PI * 0.5, 0, 0]);
    ConstructLabel(Root, 'ENGINEERING  →', [41, 0.13, 32], 12, 1.3, '#c5ba8d', null, [-Math.PI * 0.5, 0, 0]);

    // Elevated steel decks leave the main production volume unobstructed.
    for (const Side of [-1, 1])
    {
        const X = Side * 56.5;
        for (const Elevation of [9, 18])
        {
            Batch.Box([X, Elevation - 0.35, -8], [16.5, 0.7, 118], Materials.Structure);
            Batch.Box([X, Elevation + 0.04, -8], [16.3, 0.08, 118], Materials.Floor);
            for (let Z = -64; Z <= 48; Z += 4)
            {
                Batch.Box([X, Elevation - 0.8, Z], [16.5, 0.3, 0.22], Materials.Steel);
            }
            ConstructRail(Batch, [Side * 48.3, Elevation + 0.1, -67], [Side * 48.3, Elevation + 0.1, 37], 1.3, Materials);
            ConstructRail(Batch, [Side * 48.3, Elevation + 0.1, 47], [Side * 64.5, Elevation + 0.1, 47], 1.3, Materials);
            for (let Z = -61; Z < 44; Z += 17)
            {
                Batch.Beam([Side * 64, Elevation - 4.7, Z], [Side * 48.5, Elevation - 0.7, Z], 0.3, 0.45, Materials.Structure);
                Batch.Box([Side * 48.5, Elevation + 0.3, Z], [0.15, 0.3, 1.3], Materials.Ochre);
            }
        }
        ConstructSteps(Batch, Root, [Side * 52, 0, 62], 9, 15, 2.8, Materials, true);
        ConstructSteps(Batch, Root, [Side * 60, 9, 61], 9, 14, 2.8, Materials, true);
        ConstructSteps(Batch, Root, [Side * 56.5, 18, 47], 5.5, 11, 2.8, Materials);
        ConstructSteps(Batch, Root, [Side * 50.5, 23.5, 58], 5.5, 11, 2.8, Materials, true);
        Batch.Box([Side * 53.5, 23.4, 58], [9, 0.3, 3.2], Materials.Structure);
        Batch.Box([Side * 49.5, 28.85, 47], [5, 0.3, 3.2], Materials.Structure);
        ConstructRail(Batch, [Side * 49, 23.6, 59.5], [Side * 58, 23.6, 59.5], 1.2, Materials);
        Batch.Box([Side * 56, 9, 48], [10, 0.3, 4], Materials.Structure);
        Batch.Box([Side * 56, 18, 48], [10, 0.3, 4], Materials.Structure);
        Batch.Box([Side * 47.5, 28.8, -8], [4.5, 0.4, 118], Materials.Structure);
        ConstructRail(Batch, [Side * 45.4, 29, -66], [Side * 45.4, 29, 49], 1.3, Materials);
        ConstructRail(Batch, [Side * 49.4, 29, -66], [Side * 49.4, 29, 49], 1.3, Materials);
        for (const Elevation of [9, 18, 29]) ConstructLabel(Root, `${Elevation === 9 ? '02' : Elevation === 18 ? '03' : '04'}  /  +${Elevation}.0 M`, [Side * 56, Elevation - 0.35, 51.1], 10, 0.7, '#d5c49c', '#263433');
    }
    Batch.Box([0, 17.65, -67], [129, 0.7, 14], Materials.Structure);
    Batch.Box([0, 18.02, -67], [129, 0.08, 13.8], Materials.Floor);
    ConstructRail(Batch, [-64, 18.1, -59.8], [64, 18.1, -59.8], 1.3, Materials);
    Batch.Box([0, 28.7, -62], [97, 0.6, 5], Materials.Structure);
    ConstructRail(Batch, [-47.5, 29, -59.5], [47.5, 29, -59.5], 1.3, Materials);
    ConstructRail(Batch, [-47.5, 29, -64.5], [47.5, 29, -64.5], 1.3, Materials);
    for (const Side of [-1, 1])
    {
        for (let Index = 0; Index < 3; ++Index)
        {
            ConstructCrate(Batch, [Side * (34 + Index * 3.8), 0.12, 53 + Index * 2], [3.4, Index === 1 ? 3.2 : 2.2, 2.8], Materials, Index === 2 ? Materials.Cream : Materials.Teal);
            if (Index === 0) ConstructCrate(Batch, [Side * 34, 2.4, 53], [3.2, 2.1, 2.6], Materials, Materials.Dark);
        }
        for (let Index = 0; Index < 3; ++Index) ConstructCabinet(Batch, Root, [Side * 62, 0.1, -4 - Index * 4], Materials, `MCC-${Index + 11}`);
    }
    Batch.Finalize();
    Roof.Finalize();
    return { Root, RoofRoot };
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    HEAVY LIFTER ROBOTS
//------------------------------------------------------------------------------------------------------------------------

export function ConstructHeavyRobot(Scene, Materials, Position, Ordinal, Armour)
{
    const Root = new THREE.Group();
    Root.position.set(...Position);
    Root.rotation.y = Ordinal === 1 ? 0.1 : Ordinal === 3 ? -0.15 : 0;
    const Token = `LFT-0${Ordinal}`;
    Root.userData.EquipmentToken = Token;
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    Batch.Cylinder([0, 0.19, 0], 8.5, 0.38, Materials.Black);
    Batch.Cylinder([0, 0.43, 0], 7.8, 0.16, Materials.Steel);
    Batch.Ring([0, 0.53, 0], 8.15, Materials.WarmLight, [Math.PI * 0.5, 0, 0]);
    Batch.Ring([0, 0.54, 0], 7.5, Materials.Ochre, [Math.PI * 0.5, 0, 0]);
    for (let Index = 0; Index < 24; ++Index)
    {
        const Angle = Index * Math.PI / 12;
        Batch.Box([Math.cos(Angle) * 8, 0.54, Math.sin(Angle) * 8], [0.4, 0.06, 0.75], Index % 2 ? Materials.Black : Materials.Ochre, [0, -Angle, 0]);
        Batch.Cylinder([Math.cos(Angle) * 7.25, 0.58, Math.sin(Angle) * 7.25], 0.09, 0.07, Materials.Edge, [0, 0, 0], true);
    }
    ConstructContactShade(Root, [0, 0.55, 0], 16, 13, 0.7);
    for (const Side of [-1, 1])
    {
        const X = Side * 2.2;
        Batch.Box([X, 1.17, 1.1], [3.5, 1.4, 5.4], Materials.Dark, [0, Side * -0.06, 0], true);
        Batch.Box([X, 1.53, 1.75], [3.32, 0.85, 3.5], Armour, [0.12, Side * -0.06, 0], true);
        Batch.Box([X, 0.75, 1.4], [3.4, 0.3, 5.1], Materials.Rubber, [0, Side * -0.06, 0]);
        for (let Index = 0; Index < 5; ++Index) Batch.Box([X, 0.84, 3.2 - Index * 0.85], [3.6, 0.15, 0.1], Materials.Steel);
        Batch.Cylinder([X, 2.63, 0], 1.04, 1.8, Materials.Steel, [0, 0, Math.PI * 0.5]);
        Batch.Cylinder([X + Side * 0.96, 2.63, 0], 0.58, 0.12, Materials.Ochre, [0, 0, Math.PI * 0.5]);
        Batch.Box([X, 4.65, -0.15], [2.35, 4.2, 2.65], Materials.Dark, [-0.08, 0, Side * 0.02], true);
        Batch.Box([X, 4.65, 1.13], [2.48, 3.8, 0.63], Armour, [-0.13, 0, Side * 0.02], true);
        Batch.Box([X, 4.78, 1.49], [1.7, 2.8, 0.1], Materials.Paint, [-0.13, 0, 0], true);
        Batch.Box([X, 3.25, 1.7], [2.5, 0.3, 0.45], Materials.Ochre, [0, 0, 0], true);
        for (let Index = 0; Index < 5; ++Index) Batch.Box([X, 3.95 + Index * 0.28, 1.63 - Index * 0.035], [1.52, 0.095, 0.08], Materials.Black);
        ConstructBolts(Batch, [X, 5.0, 1.55], 1.98, 2.8, Materials.Edge);
        Batch.Cylinder([X + Side * 1.12, 4.7, -0.28], 0.22, 3.5, Materials.Chrome);
        Batch.Cylinder([X + Side * 1.12, 3.6, -0.28], 0.34, 1.5, Materials.Steel);
        Batch.Cylinder([X, 7.12, 0.4], 1.23, 2.9, Materials.Dark, [0, 0, Math.PI * 0.5]);
        Batch.Cylinder([X + Side * 1.5, 7.12, 0.4], 0.95, 0.18, Materials.Edge, [0, 0, Math.PI * 0.5]);
        Batch.Cylinder([X + Side * 1.62, 7.12, 0.4], 0.6, 0.12, Materials.Ochre, [0, 0, Math.PI * 0.5]);
        Batch.Box([X, 7.1, 1.73], [2.3, 1.8, 0.75], Armour, [0.18, 0, 0], true);
        Batch.Box([X * 0.9, 9.05, -0.48], [2.8, 3.4, 3.1], Materials.Dark, [0.12, 0, Side * -0.065], true);
        Batch.Box([X * 0.9, 9.15, 1.13], [2.65, 3.1, 0.8], Armour, [0.12, 0, Side * -0.065], true);
        ConstructBolts(Batch, [X * 0.9, 9.1, 1.6], 1.96, 2.2, Materials.Steel, 0.09);
        Batch.Rod([X + Side * 0.6, 8, -1.38], [X + Side * 0.8, 10.7, -1.9], 0.23, Materials.Chrome);
        Batch.Rod([X + Side * 0.8, 10.0, -1.76], [X + Side * 0.9, 11.0, -1.96], 0.38, Materials.Dark);
        for (let Index = 0; Index < 6; ++Index) Batch.Box([X, 10 + Index * 0.15, 1.28], [2.0, 0.04, 0.26], Materials.Edge);
        ConstructCable(Root, [[X + Side * 1.3, 9.8, -1.1], [X + Side * 1.9, 8.5, -1.4], [X + Side * 1.8, 7, -1.35], [X + Side * 1.32, 6.2, -1.0]], 0.095, Materials.Rubber);
    }
    Batch.Box([0, 11.5, -0.45], [7.5, 2.3, 3.9], Materials.Dark, [0, 0, 0], true);
    Batch.Box([0, 11.6, 1.8], [3.2, 1.9, 1.1], Materials.Ochre, [-0.2, 0, 0], true);
    Batch.Cylinder([0, 12.85, -0.3], 2.35, 1.5, Materials.Steel);
    for (let Index = 0; Index < 5; ++Index) Batch.Cylinder([0, 12.45 + Index * 0.18, -0.3], 2.45, 0.07, Materials.Dark);
    for (const Side of [-1, 1])
    {
        Batch.Box([Side * 5.3, 0.75, -5.7], [1.3, 1.2, 1.4], Materials.Ochre, [0, 0, 0], true);
        Batch.Cylinder([Side * 5.3, 8.6, -5.7], 0.18, 15.4, Materials.Chrome);
        Batch.Box([Side * 5.3, 13.7, -5.7], [0.85, 3.8, 0.85], Materials.Dark, [0, 0, 0], true);
        Batch.Beam([Side * 5.3, 14, -5.7], [Side * 4.3, 15.7, -2.4], 0.65, 0.85, Materials.Ochre);
        Batch.Cylinder([Side * 5.3, 15, -5.7], 0.33, 0.55, Materials.Edge);
    }
    const Torso = new THREE.Group();
    Torso.position.set(0, 13.5, -0.3);
    Root.add(Torso);
    const Chest = ConstructPartBatch(Torso);
    Chest.Box([0, 2.15, 0], [8.2, 5.4, 4.6], Materials.Dark, [-0.055, 0, 0], true);
    for (const Side of [-1, 1])
    {
        Chest.Box([Side * 2.1, 2.7, 2.2], [3.9, 3.8, 0.9], Armour, [-0.11, Side * -0.13, Side * -0.07], true);
        Chest.Box([Side * 3.58, 0.4, 1.75], [1.45, 1.7, 1.1], Materials.Steel, [-0.2, Side * 0.2, 0], true);
        ConstructBolts(Chest, [Side * 2.1, 2.65, 2.78], 2.7, 2.7, Materials.Dark, 0.11);
        Chest.Box([Side * 2.1, 1.15, 2.89], [2.65, 0.28, 0.12], Materials.Steel);
        Chest.Box([Side * 2.1, 3.55, 2.89], [2.65, 0.65, 0.12], Materials.Structure);
        for (let Index = 0; Index < 9; ++Index)
        {
            Chest.Box([Side * 2.1 + (Index - 4) * 0.25, 3.55, 2.98], [0.07, 0.5, 0.12], Materials.Edge, [0, 0, -0.15]);
        }
        Chest.Box([Side * 3.95, 3.2, 1.9], [0.35, 2.4, 1.45], Materials.Steel, [-0.1, Side * 0.16, 0], true);
        Chest.Box([Side * 3.95, 3.2, 2.65], [0.4, 0.6, 0.08], Materials.Ochre);
        Chest.Rod([Side * 1.2, 0.7, 1.7], [Side * 2.8, -0.6, 1.9], 0.13, Materials.Chrome);
        for (let Index = 0; Index < 6; ++Index)
        {
            Chest.Cylinder([Side * 2.5, 5.25 + Index * 0.1, -1.85], 0.42, 0.045, Materials.Edge);
        }
        Chest.Box([Side * 3.0, 4.36, 2.25], [1.1, 0.3, 0.22], Materials.Light, [0, 0, 0], true);
        Chest.Box([Side * 3.48, 2.3, -2.58], [1.45, 4.5, 1.5], Materials.Structure, [0, 0, 0], true);
        for (let Index = 0; Index < 10; ++Index) Chest.Box([Side * 3.48, 0.6 + Index * 0.34, -3.4], [1.22, 0.14, 0.25], Materials.Black, [0.25, 0, 0]);
        Chest.Cylinder([Side * 2.5, 5.45, -1.85], 0.34, 1.8, Materials.Dark);
        Chest.Cylinder([Side * 2.5, 6.28, -1.85], 0.47, 0.16, Materials.Steel);
        Chest.Rod([Side * 4.0, 4.2, -1.5], [Side * 4.8, 2.0, -1.9], 0.18, Materials.Chrome);
        ConstructCable(Torso, [[Side * 3.4, 4.3, -1.4], [Side * 5.1, 4.0, -1.8], [Side * 5.6, 2, -1.9], [Side * 4.1, 0.2, -1.4]], 0.16, Materials.Rubber);
    }
    Chest.Box([0, 2.1, 2.72], [1.1, 3.2, 0.24], Materials.Black, [0, 0, 0], true);
    for (let Index = 0; Index < 5; ++Index) Chest.Box([0, 1.1 + Index * 0.43, 2.88], [0.66, 0.16, 0.07], Materials.Edge);
    Chest.Box([0, -0.35, 1.65], [4.5, 1.3, 1.5], Armour, [-0.14, 0, 0], true);
    Chest.Cylinder([0, 5.0, 0], 1.25, 0.7, Materials.Steel);
    Chest.Box([0, 5.8, 0.55], [2.8, 1.65, 2.7], Materials.Structure, [-0.08, 0, 0], true);
    Chest.Box([0, 5.96, 1.97], [2.23, 0.62, 0.16], Materials.Black, [-0.08, 0, 0], true);
    Chest.Box([0, 5.99, 2.07], [1.71, 0.16, 0.05], Materials.Cyan);
    for (const Side of [-1, 1]) Chest.Cylinder([Side * 1.52, 5.75, 0.6], 0.44, 0.4, Materials.Ochre, [0, 0, Math.PI * 0.5]);
    Chest.Box([0, 6.65, 0.3], [3.0, 0.2, 2.7], Armour, [0, 0, 0], true);
    ConstructLabel(Torso, `F / 0${Ordinal}`, [-2.25, 3.25, 2.84], 2.4, 0.7, '#18292a');
    ConstructLabel(Torso, 'HEAVY LIFT', [2.15, 1.8, 2.82], 2.1, 0.35, '#273738');
    Chest.Finalize();
    const Arms = [];
    for (const Side of [-1, 1])
    {
        const Arm = new THREE.Group();
        Arm.position.set(Side * 5.15, 3.5, 0);
        Arm.rotation.z = Side * 0.13;
        Torso.add(Arm);
        const Upper = ConstructPartBatch(Arm);
        Upper.Cylinder([0, 0, 0], 1.35, 2.4, Materials.Dark, [0, 0, Math.PI * 0.5]);
        Upper.Cylinder([Side * 1.22, 0, 0], 1.1, 0.18, Materials.Edge, [0, 0, Math.PI * 0.5]);
        Upper.Cylinder([Side * 1.35, 0, 0], 0.74, 0.18, Materials.Ochre, [0, 0, Math.PI * 0.5]);
        Upper.Box([Side * 0.15, 0.62, 0.25], [3.6, 1.75, 3.5], Armour, [0.04, Side * 0.03, Side * 0.09], true);
        Upper.Box([Side * 0.25, -1.85, 0], [2.1, 3.2, 2.35], Materials.Structure, [0.13, 0, 0], true);
        Upper.Box([Side * 0.25, -1.85, 1.24], [1.9, 2.6, 0.45], Armour, [0.13, 0, 0], true);
        Upper.Rod([Side * 0.98, -0.4, -0.4], [Side * 1.18, -3.2, 0.4], 0.2, Materials.Chrome);
        Upper.Rod([Side * 0.98, -0.4, -0.4], [Side * 1.1, -1.9, 0.03], 0.33, Materials.Dark);
        Upper.Cylinder([Side * 0.25, -3.65, 0.45], 0.98, 2.5, Materials.Steel, [0, 0, Math.PI * 0.5]);
        Upper.Cylinder([Side * 1.58, -3.65, 0.45], 0.7, 0.15, Materials.Dark, [0, 0, Math.PI * 0.5]);
        ConstructBolts(Upper, [Side * 0.25, 0.8, 2.05], 2.7, 0.85, Materials.Dark, 0.1);
        Upper.Finalize();
        const Forearm = new THREE.Group();
        Forearm.position.set(Side * 0.25, -3.65, 0.45);
        Forearm.rotation.x = -0.2;
        Arm.add(Forearm);
        const Lower = ConstructPartBatch(Forearm);
        Lower.Box([0, -1.5, 0.3], [2.6, 3.2, 2.6], Armour, [-0.12, 0, 0], true);
        Lower.Box([0, -1.6, 1.76], [1.7, 2.4, 0.45], Materials.Dark, [-0.12, 0, 0], true);
        for (let Index = 0; Index < 4; ++Index) Lower.Box([0, -0.85 - Index * 0.43, 2.04], [1.42, 0.14, 0.1], Materials.Steel);
        Lower.Cylinder([0, -3.45, 0.65], 0.74, 1.15, Materials.Dark);
        Lower.Box([0, -4.1, 0.6], [2.1, 1.25, 1.7], Materials.Structure, [0, 0, 0], true);
        for (let Index = -1; Index <= 1; ++Index)
        {
            Lower.Cylinder([Index * 0.68, -4.4, 1.54], 0.22, 0.35, Materials.Edge, [Math.PI * 0.5, 0, 0]);
            Lower.Box([Index * 0.68, -5, 1.1], [0.44, 1.25, 0.65], Materials.Steel, [-0.18, 0, 0], true);
            Lower.Box([Index * 0.68, -5.5, 0.75], [0.43, 0.65, 0.6], Materials.Dark, [-0.5, 0, 0], true);
        }
        Lower.Box([Side * 1.07, -4.65, 0.22], [0.52, 1.5, 0.65], Materials.Edge, [0, 0, Side * -0.32], true);
        for (const Offset of [-1, 1])
        {
            Lower.Box([Offset * 1.34, -1.4, 0.65], [0.18, 2.5, 0.35], Materials.Edge);
            Lower.Cylinder([Offset * 1.38, -2.35, 0.65], 0.16, 0.22, Materials.Ochre, [0, 0, Math.PI * 0.5]);
        }
        ConstructBolts(Lower, [0, -1.5, 2.18], 1.12, 1.9, Materials.Dark, 0.065);
        ConstructCable(Forearm, [[Side * 1.1, 0.3, -0.6], [Side * 1.6, -1.0, -0.9], [Side * 1.5, -2.7, -0.7], [Side * 0.7, -3.4, 0.3]], 0.11, Materials.Rubber);
        Lower.Finalize();
        Arms.push({ Arm, Forearm, Side });
    }
    ConstructLabel(Root, `LFT-0${Ordinal}`, [0, 0.63, 6.2], 6, 0.85, '#1a2726', '#b3a065', [-Math.PI * 0.5, 0, 0]);
    Batch.Finalize();
    return {
        Token, Title: 'Heavy lifter', Category: 'HEAVY ROBOTICS',
        Description: 'Electro-hydraulic cargo chassis. Independent rotary joints, cooled drive packs and articulated load grippers.',
        Specs: [['OPERATING MASS', '86', 't'], ['REACH', '22.4', 'm'], ['DRIVE PRESSURE', '315', 'bar'], ['JOINT GROUPS', '12', 'axes']],
        Root, Anchor: new THREE.Vector3(Position[0] + 4, 17.8, Position[2] + 4),
        Focus: { Eye: [Position[0] + 17, 12.5, Position[2] + 29], Target: [Position[0], 11.5, Position[2]] },
        Torso, Arms, Enabled: true, Calibration: 0, CalibrationCount: 0, Operation: 'robot', Ordinal
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                                              SIX-AXIS MANUFACTURING ARMS
//------------------------------------------------------------------------------------------------------------------------

export function ConstructRobotArm(Scene, Materials, Position, Ordinal, Rotation = 0, Scale = 1)
{
    const Root = new THREE.Group();
    Root.position.set(...Position);
    Root.rotation.y = Rotation;
    Root.scale.setScalar(Scale);
    const Token = `ARM-${String(Ordinal).padStart(2, '0')}`;
    Root.userData.EquipmentToken = Token;
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    Batch.Box([0, 0.15, 0], [2.5, 0.3, 2.5], Materials.Dark, [0, 0, 0], true);
    Batch.Cylinder([0, 0.6, 0], 0.94, 0.85, Materials.Ochre);
    Batch.Cylinder([0, 1.1, 0], 1, 0.22, Materials.Dark);
    for (let Index = 0; Index < 8; ++Index) Batch.Cylinder([Math.cos(Index * Math.PI / 4) * 1.05, 0.34, Math.sin(Index * Math.PI / 4) * 1.05], 0.075, 0.08, Materials.Edge, [0, 0, 0], true);
    const Turret = new THREE.Group();
    Turret.position.y = 1.2;
    Root.add(Turret);
    const Upper = ConstructPartBatch(Turret);
    Upper.Box([0, 0.65, 0], [1.6, 1.3, 1.45], Materials.Ochre, [0, 0, 0], true);
    Upper.Cylinder([0, 1.1, 0], 0.72, 2.0, Materials.Dark, [Math.PI * 0.5, 0, 0]);
    Upper.Cylinder([0, 1.1, 1.05], 0.51, 0.18, Materials.Edge, [Math.PI * 0.5, 0, 0]);
    Upper.Finalize();
    const Shoulder = new THREE.Group();
    Shoulder.position.y = 1.1;
    Shoulder.rotation.z = -0.7;
    Turret.add(Shoulder);
    const Link = ConstructPartBatch(Shoulder);
    Link.Box([0, 1.7, 0], [1.1, 3.3, 1.05], Materials.Ochre, [0, 0, 0], true);
    Link.Box([0, 1.7, 0.58], [0.55, 2.8, 0.15], Materials.Dark, [0, 0, 0], true);
    Link.Rod([-0.44, 0.35, -0.7], [-0.44, 3.15, -0.7], 0.13, Materials.Chrome);
    Link.Cylinder([0, 3.3, 0], 0.65, 1.6, Materials.Dark, [Math.PI * 0.5, 0, 0]);
    Link.Cylinder([0, 3.3, 0.84], 0.47, 0.15, Materials.Steel, [Math.PI * 0.5, 0, 0]);
    Link.Finalize();
    const Elbow = new THREE.Group();
    Elbow.position.y = 3.3;
    Elbow.rotation.z = -1.5;
    Shoulder.add(Elbow);
    const Wrist = ConstructPartBatch(Elbow);
    Wrist.Box([0, 1.45, 0], [0.78, 2.9, 0.78], Materials.Ochre, [0, 0, 0], true);
    Wrist.Box([0, 1.55, 0.44], [0.46, 2.1, 0.11], Materials.Structure, [0, 0, 0], true);
    Wrist.Cylinder([0, 2.9, 0], 0.43, 0.8, Materials.Dark);
    Wrist.Cylinder([0, 3.35, 0], 0.3, 0.3, Materials.Edge);
    Wrist.Box([0, 3.75, 0], [0.45, 0.7, 0.45], Materials.Dark, [0, 0, 0], true);
    for (const Side of [-1, 1]) Wrist.Box([Side * 0.38, 3.9, 0], [0.12, 0.85, 0.25], Materials.Edge, [0, 0, Side * 0.25]);
    Wrist.Box([0, 3.25, 0.39], [0.18, 0.13, 0.06], Materials.Cyan);
    Wrist.Finalize();
    ConstructCable(Shoulder, [[0, 0.2, -0.7], [0.4, 1.1, -1.05], [0.5, 2.8, -0.95], [0, 3.3, -0.7]], 0.08, Materials.Rubber);
    Batch.Finalize();
    return {
        Token, Title: 'Robotic manipulator', Category: 'SIX-AXIS FABRICATION',
        Description: 'Articulated industrial arm with rotary actuators, guarded cabling and a precision end effector.',
        Specs: [['PAYLOAD', '850', 'kg'], ['REACH', '6.8', 'm'], ['REPEATABILITY', '±0.12', 'mm'], ['AXES', '6', 'servo']],
        Root, Turret, Shoulder, Elbow, Ordinal, Enabled: true, Operation: 'arm',
        Anchor: new THREE.Vector3(Position[0], Position[1] + 5 * Scale, Position[2]),
        Focus: { Eye: [Position[0] + 12, Position[1] + 8, Position[2] + 15], Target: [Position[0] + 1.4, Position[1] + 3, Position[2]] }
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                                                OVERHEAD TRAVELLING CRANE
//------------------------------------------------------------------------------------------------------------------------

export function ConstructCrane(Scene, Materials)
{
    const Root = new THREE.Group();
    Root.position.set(0, 32.9, -12);
    Root.userData.EquipmentToken = 'CRN-01';
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    for (const Side of [-1, 1])
    {
        Batch.Box([0, 0, Side * 2.0], [105, 2.1, 1.35], Materials.Ochre);
        Batch.Box([0, 1.15, Side * 2.0], [105, 0.22, 1.8], Materials.Steel);
        Batch.Box([0, -1.15, Side * 2.0], [105, 0.22, 1.8], Materials.Black);
        Batch.Box([Side * 52, 0, 0], [3.7, 2.5, 9], Materials.Structure, [0, 0, 0], true);
        for (const Z of [-3.5, 3.5])
        {
            Batch.Cylinder([Side * 52, -0.18, Z], 0.76, 1.4, Materials.Black, [0, 0, Math.PI * 0.5]);
            Batch.Cylinder([Side * 52 - Side * 0.8, -0.18, Z], 0.48, 0.18, Materials.Edge, [0, 0, Math.PI * 0.5]);
        }
        Batch.Box([Side * 51.5, 1.6, 0], [3.5, 0.6, 4.5], Materials.Ochre, [0, 0, 0], true);
    }
    for (let X = -48; X <= 48; X += 4)
    {
        Batch.Box([X, 0, 0], [0.28, 0.7, 4], Materials.Structure);
        Batch.Box([X, 1.45, 3.1], [0.08, 1.4, 0.08], Materials.Ochre);
    }
    Batch.Box([0, 2.15, 3.1], [101, 0.08, 0.08], Materials.Ochre);
    Batch.Box([0, 1.4, 3.1], [101, 0.07, 0.07], Materials.Ochre);
    ConstructLabel(Root, 'FERRO  /  100 t', [0, 0, 2.72], 14, 1.4, '#27312c');
    ConstructLabel(Root, 'CRN — 01', [-35, 0, 2.72], 8.5, 1.2, '#27312c');
    for (let Index = 0; Index < 12; ++Index) Batch.Box([36 + Index * 0.65, 0, 2.71], [0.3, 2, 0.035], Materials.Black, [0, 0, -0.4]);
    Batch.Finalize();
    const Trolley = new THREE.Group();
    Trolley.position.x = -10;
    Root.add(Trolley);
    const Cart = ConstructPartBatch(Trolley);
    Cart.Box([0, 1.75, 0], [7, 0.75, 6.5], Materials.Structure, [0, 0, 0], true);
    Cart.Cylinder([0, 2.65, 0], 0.8, 4.4, Materials.Steel, [0, 0, Math.PI * 0.5]);
    for (let X = -2; X <= 2; X += 0.35) Cart.Cylinder([X, 2.65, 0], 0.9, 0.08, Materials.Dark, [0, 0, Math.PI * 0.5]);
    Cart.Box([3, 2.55, 0], [1.4, 1.7, 1.6], Materials.Ochre, [0, 0, 0], true);
    for (const Side of [-1, 1])
    {
        Cart.Cylinder([Side * 2.6, 1.3, 2.0], 0.5, 0.5, Materials.Black, [Math.PI * 0.5, 0, 0]);
        Cart.Cylinder([Side * 2.6, 1.3, -2.0], 0.5, 0.5, Materials.Black, [Math.PI * 0.5, 0, 0]);
    }
    Cart.Box([0, 3.1, 2.5], [0.3, 0.4, 0.3], Materials.Amber, [0, 0, 0], true);
    Cart.Finalize();
    const Cables = [];
    for (const X of [-1.5, 1.5])
    {
        for (const Z of [-0.6, 0.6])
        {
            const Cable = new THREE.Mesh(UnitCylinder, Materials.Dark);
            Cable.position.set(X, -5, Z);
            Cable.scale.set(0.065, 12, 0.065);
            Cable.castShadow = true;
            Trolley.add(Cable);
            Cables.push(Cable);
        }
    }
    const Load = new THREE.Group();
    Trolley.add(Load);
    Load.position.y = -12;
    const LoadBatch = ConstructPartBatch(Load);
    LoadBatch.Box([0, 0.15, 0], [4.6, 1.5, 1.8], Materials.Ochre, [0, 0, 0], true);
    for (let Index = 0; Index < 7; ++Index) LoadBatch.Box([-1.8 + Index * 0.6, 0.15, 0.95], [0.26, 1.4, 0.05], Materials.Black, [0, 0, -0.3]);
    LoadBatch.Cylinder([0, -0.9, 0], 0.36, 1.1, Materials.Chrome);
    const Coupler = new THREE.Mesh(new THREE.TorusGeometry(0.78, 0.23, 8, 20, Math.PI * 1.6), Materials.Steel);
    Coupler.position.set(0, -1.75, 0);
    Coupler.rotation.z = Math.PI * 0.3;
    Load.add(Coupler);
    LoadBatch.Finalize();
    return {
        Token: 'CRN-01', Title: 'Overhead crane', Category: 'HEAVY LIFT LOGISTICS',
        Description: 'Twin-girder travelling crane. Operate the rail carriage, transverse trolley and four-fall wire-rope hoist.',
        Specs: [['RATED CAPACITY', '100', 't'], ['SPAN', '104', 'm'], ['RAIL ELEVATION', '31.8', 'm'], ['ROPE FALLS', '4', 'lines']],
        Root, Trolley, Cables, Load, Enabled: true, Operation: 'crane', Travel: -12, Traverse: -10, Hoist: 12,
        Anchor: new THREE.Vector3(-10, 25, -12),
        Focus: { Eye: [30, 26, 36], Target: [0, 29, -12] }
    };
}

//------------------------------------------------------------------------------------------------------------------------
//                                               PRESSES / CONVEYORS / PUMPS
//------------------------------------------------------------------------------------------------------------------------

export function ConstructPress(Scene, Materials, Position, Ordinal = 1, Scale = 1)
{
    const Root = new THREE.Group();
    Root.position.set(...Position);
    Root.scale.setScalar(Scale);
    const Token = `PRS-0${Ordinal}`;
    Root.userData.EquipmentToken = Token;
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    Batch.Box([0, 0.6, 0], [8.4, 1.2, 6], Materials.Dark, [0, 0, 0], true);
    Batch.Box([0, 1.4, 0.5], [6.6, 0.5, 4.9], Materials.Steel, [0, 0, 0], true);
    for (const X of [-3, 3])
    {
        Batch.Box([X, 5, 0], [1.5, 8, 3.8], Materials.Paint, [0, 0, 0], true);
        Batch.Cylinder([X * 0.72, 4.5, 0.7], 0.27, 6.5, Materials.Chrome);
        Batch.Box([X, 5.5, 1.97], [0.8, 5.3, 0.12], Materials.Ochre);
        for (let Index = 0; Index < 9; ++Index) Batch.Box([X, 3.4 + Index * 0.53, 2.05], [0.86, 0.2, 0.06], Materials.Black, [0, 0, -0.35]);
    }
    Batch.Box([0, 9.3, 0], [8.2, 2.4, 4.4], Materials.Paint, [0, 0, 0], true);
    Batch.Box([0, 9.35, 2.3], [7, 1.2, 0.18], Materials.Dark, [0, 0, 0], true);
    Batch.Cylinder([0, 8.05, 0], 0.85, 2.9, Materials.Steel);
    Batch.Cylinder([0, 6.55, 0], 0.42, 2, Materials.Chrome);
    Batch.Cylinder([-3.5, 10.8, -0.6], 0.6, 1.3, Materials.Dark, [0, 0, Math.PI * 0.5]);
    Batch.Box([3.6, 10.7, 0], [0.18, 0.5, 0.18], Materials.Amber);
    ConstructCabinet(Batch, Root, [5.6, 0, 1.5], Materials, 'HYD / 315');
    ConstructLabel(Root, `FERRO  ${Token}`, [0, 9.4, 2.43], 5.6, 0.55, '#bbc5b6');
    ConstructCable(Root, [[2, 10, -1.5], [5.4, 9, -2], [5.8, 4, -1.8], [5.6, 1, 1.2]], 0.14, Materials.Rubber);
    const Ram = new THREE.Group();
    Ram.position.y = 5.4;
    Root.add(Ram);
    const RamBatch = ConstructPartBatch(Ram);
    RamBatch.Box([0, 0, 0], [5, 1.25, 4], Materials.Ochre, [0, 0, 0], true);
    RamBatch.Box([0, -0.75, 0.4], [3.5, 0.35, 2.7], Materials.Dark);
    RamBatch.Box([0, 1, 0], [0.8, 1.5, 0.8], Materials.Chrome);
    RamBatch.Finalize();
    Batch.Finalize();
    ConstructContactShade(Root, [0, 0.14, 0], 13, 10, 0.7);
    return {
        Token, Title: 'Hydraulic forming press', Category: 'METAL FABRICATION',
        Description: 'Four-column forming station with guided platen, hydraulic power unit and a guarded working envelope.',
        Specs: [['FORMING FORCE', '2,500', 'kN'], ['STROKE', '1,400', 'mm'], ['WORKING PRESSURE', '315', 'bar'], ['CYCLE', '8.4', 's']],
        Root, Ram, Ordinal, Enabled: true, Operation: 'press',
        Anchor: new THREE.Vector3(Position[0], Position[1] + 8 * Scale, Position[2] + 2),
        Focus: { Eye: [Position[0] + 15, Position[1] + 10, Position[2] + 21], Target: [Position[0], Position[1] + 4.5, Position[2]] }
    };
}

export function ConstructConveyor(Scene, Materials, Position, Ordinal = 1, Length = 24)
{
    const Root = new THREE.Group();
    Root.position.set(...Position);
    Root.rotation.y = Math.PI * 0.5;
    const Token = `CNV-0${Ordinal}`;
    Root.userData.EquipmentToken = Token;
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    for (const Side of [-1, 1])
    {
        Batch.Box([Side * 1.55, 1.45, 0], [0.3, 0.7, Length], Materials.Structure);
        Batch.Box([Side * 1.73, 1.85, 0], [0.13, 0.2, Length], Materials.Ochre);
        for (let Z = -Length * 0.5 + 1; Z < Length * 0.5; Z += 4)
        {
            Batch.Box([Side * 1.3, 0.7, Z], [0.3, 1.4, 0.3], Materials.Steel);
            Batch.Box([Side * 1.3, 0.1, Z], [0.65, 0.2, 0.6], Materials.Black);
        }
    }
    for (let Z = -Length * 0.5 + 0.3; Z < Length * 0.5; Z += 0.58)
    {
        Batch.Cylinder([0, 1.7, Z], 0.22, 2.9, Materials.Chrome, [0, 0, Math.PI * 0.5]);
    }
    Batch.Box([2, 1.1, 2], [0.75, 0.85, 1.5], Materials.Dark, [0, 0, 0], true);
    const Parcels = [];
    for (let Index = 0; Index < 3; ++Index)
    {
        const Parcel = new THREE.Group();
        Parcel.position.set(0, 1.95, -Length * 0.35 + Index * Length * 0.3);
        Root.add(Parcel);
        const Cargo = ConstructPartBatch(Parcel);
        ConstructCrate(Cargo, [0, 0, 0], [2.3, 1.3 + Index * 0.2, 2.7], Materials, Index === 1 ? Materials.Cream : Materials.Teal);
        Cargo.Finalize();
        Parcels.push(Parcel);
    }
    Batch.Finalize();
    return {
        Token, Title: 'Powered roller conveyor', Category: 'AUTONOMOUS MATERIAL HANDLING',
        Description: 'Motor-driven roller bed carries sealed components between machining stations and robotic cells.',
        Specs: [['BED LENGTH', String(Length), 'm'], ['BELT SPEED', '0.45', 'm/s'], ['UNIT LOAD', '1,200', 'kg'], ['DRIVE', '3.7', 'kW']],
        Root, Parcels, Length, Enabled: true, Operation: 'conveyor',
        Anchor: new THREE.Vector3(Position[0], Position[1] + 3, Position[2]),
        Focus: { Eye: [Position[0] + 16, Position[1] + 9, Position[2] + 19], Target: [Position[0], Position[1] + 2, Position[2]] }
    };
}

export function ConstructThermalPlant(Scene, Materials)
{
    const Root = new THREE.Group();
    Root.position.set(55, 18.1, -14);
    Root.userData.EquipmentToken = 'PMP-01';
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    const Rotors = [];
    for (let Index = 0; Index < 4; ++Index)
    {
        const Z = Index * -10;
        Batch.Box([0, 0.3, Z], [9, 0.6, 7.8], Materials.Dark, [0, 0, 0], true);
        for (const X of [-2.2, 2.2])
        {
            Batch.Cylinder([X, 3.8, Z], 1.35, 6.4, Materials.Steel);
            Batch.Sphere([X, 7.05, Z], [1.35, 0.75, 1.35], Materials.Steel);
            Batch.Sphere([X, 0.75, Z], [1.35, 0.65, 1.35], Materials.Dark);
            for (const Y of [1.4, 3, 5.8])
            {
                Batch.Cylinder([X, Y, Z], 1.43, 0.15, Materials.Dark);
                Batch.Cylinder([X, Y + 0.17, Z], 1.42, 0.1, Materials.Edge);
            }
            Batch.Cylinder([X, 7.75, Z], 0.22, 0.7, Materials.Chrome);
            Batch.Cylinder([X, 8.15, Z], 0.43, 0.13, Materials.Red);
            Batch.Rod([X, 4.9, Z + 1.3], [X, 4.9, Z + 3.3], 0.21, Materials.Teal);
            Batch.Rod([X, 1.9, Z + 1.3], [X, 1.9, Z + 3.3], 0.2, Materials.Ochre);
            for (const Y of [1.9, 4.9])
            {
                Batch.Cylinder([X, Y, Z + 2.25], 0.35, 0.11, Materials.Edge, [Math.PI * 0.5, 0, 0]);
                Batch.Rod([X, Y, Z + 2.5], [X, Y + 0.7, Z + 2.5], 0.065, Materials.Chrome);
                Batch.Ring([X, Y + 0.7, Z + 2.5], 0.32, Materials.Red, [Math.PI * 0.5, 0, 0]);
            }
            Batch.Cylinder([X, 3.8, Z + 1.38], 0.3, 0.16, Materials.Cream, [Math.PI * 0.5, 0, 0]);
            Batch.Disc([X, 3.8, Z + 1.47], 0.25, Materials.Gauge);
            ConstructCable(Root, [[X, 4.9, Z + 3.3], [X, 4.75, Z + 3.8], [X, 3.9, Z + 3.9], [X, 2.75, Z + 3.3]], 0.2, Materials.Teal);
            Batch.Box([X, 2.2, Z + 3.3], [1.9, 1.55, 1.5], Materials.Structure, [0, 0, 0], true);
            const Rotor = new THREE.Group();
            Rotor.position.set(X, 2.35, Z + 4.08);
            Root.add(Rotor);
            const Fan = ConstructPartBatch(Rotor);
            Fan.Cylinder([0, 0, 0], 0.68, 0.1, Materials.Black, [Math.PI * 0.5, 0, 0]);
            for (let Blade = 0; Blade < 6; ++Blade) Fan.Box([0, 0, 0.08], [1.1, 0.14, 0.05], Materials.Edge, [0, 0, Blade * Math.PI / 3]);
            Fan.Cylinder([0, 0, 0.12], 0.16, 0.15, Materials.Steel, [Math.PI * 0.5, 0, 0]);
            Fan.Finalize();
            Rotors.push(Rotor);
        }
        ConstructLabel(Root, `THERMAL / 0${Index + 1}`, [0, 6, Z + 1.55], 3.6, 0.5, '#cbd5c1', '#23322e');
    }
    for (let Index = 0; Index < 3; ++Index) Batch.Rod([-4.5 + Index * 1.7, 0.85, 5], [-4.5 + Index * 1.7, 0.85, -39], 0.19, Index === 1 ? Materials.Ochre : Materials.Teal);
    ConstructCabinet(Batch, Root, [-4, 0, 7], Materials, 'HT / 24');
    Batch.Finalize();
    return {
        Token: 'PMP-01', Title: 'Thermal circulation plant', Category: 'ENGINEERING / LEVEL 03',
        Description: 'Duplex buffer vessels, motor-driven pumps, flanged distribution pipes and manual isolation valves.',
        Specs: [['DESIGN PRESSURE', '16', 'bar'], ['CIRCULATION', '240', 'm³/h'], ['VESSEL DIAMETER', '2.7', 'm'], ['PUMP GROUPS', '8', 'units']],
        Root, Rotors, Enabled: true, Operation: 'pump', Anchor: new THREE.Vector3(53, 24, -10),
        Focus: { Eye: [37, 24.5, 11], Target: [55, 22, -13] }
    };
}

export function ConstructMachining(Scene, Materials)
{
    const Root = new THREE.Group();
    Root.position.set(-56, 9.1, -20);
    Root.userData.EquipmentToken = 'CNC-01';
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    const Spindles = [];
    for (let Index = 0; Index < 3; ++Index)
    {
        const Z = Index * -12;
        Batch.Box([0, 0.65, Z], [7, 1.3, 8.2], Materials.Dark, [0, 0, 0], true);
        Batch.Box([0, 3.8, Z - 2.5], [6.5, 5.3, 2.8], Materials.Paint, [0, 0, 0], true);
        Batch.Box([-2.8, 3.6, Z], [1, 4.8, 5.4], Materials.Structure, [0, 0, 0], true);
        for (const Offset of [-2.3, 2.3]) Batch.Box([2.8, 3.6, Z + Offset], [1, 4.8, 0.8], Materials.Cream, [0, 0, 0], true);
        for (const Height of [1.7, 5.5]) Batch.Box([2.8, Height, Z], [1, 0.8, 4.2], Materials.Cream, [0, 0, 0], true);
        Batch.Box([3.31, 3.6, Z], [0.04, 3, 3.85], Materials.Glass);
        Batch.Box([0, 6.2, Z], [6.9, 0.7, 5.6], Materials.Paint, [0, 0, 0], true);
        Batch.Box([0, 1.65, Z], [4.5, 0.6, 4.5], Materials.Chrome);
        Batch.Box([0, 6, Z], [4.4, 0.08, 0.55], Materials.Light);
        for (let Slat = 0; Slat < 9; ++Slat) Batch.Box([-1.8 + Slat * 0.45, 2.01, Z], [0.12, 0.09, 4.2], Materials.Black);
        Batch.Box([0, 5.9, Z - 0.7], [5.5, 0.25, 0.4], Materials.Chrome);
        Batch.Box([0, 2.4, Z - 0.5], [2.1, 0.7, 1.8], Materials.Edge, [0, 0.2, 0], true);
        for (const Side of [-1, 1]) Batch.Box([Side * 1.25, 2.3, Z - 0.5], [0.35, 0.5, 1.1], Materials.Ochre);
        const Spindle = new THREE.Group();
        Spindle.position.set(0, 3.1, Z - 0.65);
        Spindle.userData.ReferenceZ = Z - 0.65;
        Root.add(Spindle);
        const Head = ConstructPartBatch(Spindle);
        Head.Box([0, 1.8, -0.35], [1.2, 1.6, 1.5], Materials.Dark, [0, 0, 0], true);
        Head.Cylinder([0, 0.7, 0], 0.35, 1.3, Materials.Chrome);
        Head.Finalize();
        const Cutter = new THREE.Mesh(UnitHexagon, Materials.Edge);
        Cutter.scale.set(0.16, 0.8, 0.16);
        Cutter.castShadow = true;
        Spindle.add(Cutter);
        Spindle.userData.Cutter = Cutter;
        Spindles.push(Spindle);
        Batch.Box([0, 4.1, Z + 2.7], [4.4, 3.1, 0.05], Materials.Glass);
        Batch.Box([0, 4.1, Z + 2.76], [0.09, 3.25, 0.12], Materials.Steel);
        Batch.Box([1.4, 4, Z + 2.83], [0.08, 0.8, 0.13], Materials.Edge);
        ConstructCabinet(Batch, Root, [4.7, 0, Z + 2], Materials, `CNC-${Index + 1}`);
        ConstructLabel(Root, 'PRECISION / 5-AXIS', [0, 6.35, Z + 2.87], 5.6, 0.4, '#c7d1bf', '#25322d');
    }
    Batch.Finalize();
    return {
        Token: 'CNC-01', Title: 'Precision machining cell', Category: 'FABRICATION / LEVEL 02',
        Description: 'Enclosed five-axis milling cells with guarded glazing, slotted fixture beds and independently driven spindles.',
        Specs: [['SPINDLE', '18,000', 'rpm'], ['AXES', '5', 'servo'], ['POSITIONING', '±0.008', 'mm'], ['MACHINING CELLS', '3', 'units']],
        Root, Spindles, Enabled: true, Operation: 'cnc', Anchor: new THREE.Vector3(-53, 15.5, -17),
        Focus: { Eye: [-38, 17, 1], Target: [-55, 12.5, -23] }
    };
}

export function ConstructSecondaryProps(Scene, Materials)
{
    const Root = new THREE.Group();
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    for (const Side of [-1, 1])
    {
        for (let Index = 0; Index < 4; ++Index)
        {
            const X = Side * 57;
            const Z = -62 + Index * 19;
            Batch.Box([X, 3, Z], [8, 6, 4], Materials.Dark, [0, 0, 0], true);
            for (const Y of [0.25, 2.5, 4.75])
            {
                Batch.Box([X, Y, Z], [8.5, 0.24, 4.5], Materials.Ochre);
                for (const Offset of [-2.1, 2.1]) ConstructCrate(Batch, [X + Offset, Y + 0.15, Z], [3.5, 1.8, 3.4], Materials, Index % 2 ? Materials.Teal : Materials.Paint);
            }
            for (const Offset of [-4, 4]) Batch.Box([X + Offset, 3, Z + 2.1], [0.24, 6.5, 0.24], Materials.Steel);
        }
    }
    for (let Index = 0; Index < 6; ++Index)
    {
        const X = -40 + Index * 16;
        ConstructCabinet(Batch, Root, [X, 18.1, -70], Materials, `PDU-${Index + 1}`);
        Batch.Box([X + 3, 20, -70], [3.5, 3.8, 1.6], Materials.Dark, [0, 0, 0], true);
        for (let Vent = 0; Vent < 14; ++Vent) Batch.Box([X + 3, 18.5 + Vent * 0.24, -69.1], [3, 0.07, 0.12], Materials.Steel);
    }
    for (let Index = 0; Index < 8; ++Index)
    {
        const X = Index % 2 ? 30 : -29;
        const Z = 10 + Math.floor(Index / 2) * 9;
        Batch.Cylinder([X, 0.85, Z], 0.6, 1.7, Index % 3 ? Materials.Teal : Materials.Ochre);
        for (const Y of [0.15, 0.6, 1.2, 1.65]) Batch.Cylinder([X, Y, Z], 0.63, 0.07, Materials.Dark);
        Batch.Cylinder([X + 0.25, 1.75, Z], 0.065, 0.05, Materials.Steel, [0, 0, 0], true);
    }
    for (const Side of [-1, 1])
    {
        for (let Index = 0; Index < 4; ++Index)
        {
            const X = Side * (13 + Index * 2);
            Batch.Box([X, 0.8, 56], [0.24, 1.6, 0.24], Materials.Ochre);
            Batch.Box([X, 0.6, 56], [0.28, 0.2, 0.28], Materials.Black);
        }
    }
    for (let Index = 0; Index < 7; ++Index)
    {
        const Z = -60 + Index * 18;
        Batch.Rod([-44, 21.8, Z], [-44, 26.5, Z], 0.25, Materials.Steel);
        Batch.Rod([-44, 26.5, Z], [-38, 26.5, Z], 0.25, Materials.Steel);
        Batch.Cylinder([-44, 24.3, Z], 0.45, 0.2, Materials.Dark);
        Batch.Box([-38, 26.5, Z], [2, 1, 1], Materials.Black, [0, 0, 0], true);
        Batch.Box([-37, 26.3, Z], [0.1, 0.6, 0.65], Materials.Light);
    }
    // Service connections and sagged cable bundles are actual geometry.
    for (let Index = 0; Index < 5; ++Index)
    {
        ConstructCable(Root, [[-63, 32, -50 + Index * 5], [-49, 31, -50 + Index * 5], [-42, 28.5, -50 + Index * 5], [-32, 32, -50 + Index * 5]], 0.08, Materials.Rubber);
    }
    for (let Index = 0; Index < 2; ++Index)
    {
        const X = 37 + Index * 6;
        Batch.Cylinder([X, 4.2, -64], 1.8, 7, Materials.Structure);
        Batch.Sphere([X, 7.7, -64], [1.8, 1.3, 1.8], Materials.Steel);
        Batch.Rod([X, 8.7, -64], [X, 30, -64], 0.32, Materials.Steel);
        for (let Y = 9; Y < 30; Y += 2.4) Batch.Cylinder([X, Y, -64], 0.42, 0.16, Materials.Dark);
    }
    Batch.Finalize();
    const Vehicles = [];
    for (let Index = 0; Index < 2; ++Index)
    {
        const Vehicle = new THREE.Group();
        Scene.add(Vehicle);
        const Parts = ConstructPartBatch(Vehicle);
        Parts.Box([0, 0.6, 0], [3.4, 1.1, 5.4], Materials.Dark, [0, 0, 0], true);
        Parts.Box([0, 1.2, 0], [3.2, 0.25, 5.2], Materials.Ochre, [0, 0, 0], true);
        Parts.Box([0, 0.6, 2.8], [2.8, 0.22, 0.05], Materials.Cyan);
        for (const Side of [-1, 1])
        {
            for (const Z of [-1.7, 1.7]) Parts.Cylinder([Side * 1.65, 0.45, Z], 0.45, 0.32, Materials.Rubber, [0, 0, Math.PI * 0.5]);
        }
        Parts.Cylinder([1.25, 1.6, -1.8], 0.17, 0.65, Materials.Dark);
        Parts.Cylinder([1.25, 1.95, -1.8], 0.2, 0.15, Materials.Amber);
        ConstructCrate(Parts, [0, 1.35, -0.3], [2.6, 1.9, 3.3], Materials, Materials.Teal);
        Parts.Finalize();
        Vehicles.push({ Root: Vehicle, Offset: Index * Math.PI });
    }
    return { Root, Vehicles };
}


//------------------------------------------------------------------------------------------------------------------------
//                                               MAINTENANCE BAYS / WORKSHOP FITTINGS
//------------------------------------------------------------------------------------------------------------------------

export function ConstructMaintenance(Scene, Materials)
{
    const Root = new THREE.Group();
    Root.name = 'MaintenanceSteelwork';
    Scene.add(Root);
    const Batch = ConstructPartBatch(Root);
    const Bays = [[-32, -28], [0, -28], [33, -34]];
    Bays.forEach(([CentreX, CentreZ], Ordinal) =>
    {
        const RearZ = CentreZ - 8;
        for (const Side of [-1, 1])
        {
            const X = CentreX + Side * 11;
            ConstructIBeam(Batch, X, 13, RearZ, 26, 1.2, 1.6, Materials.Structure);
            Batch.Box([X, 0.65, RearZ], [2.6, 1.3, 3.1], Materials.Dark, [0, 0, 0], true);
            Batch.Box([X, 2.8, RearZ + 0.9], [1.1, 3.3, 0.1], Materials.Ochre);
            for (let Index = 0; Index < 8; ++Index)
            {
                Batch.Box([X, 1.5 + Index * 0.38, RearZ + 0.97], [1.12, 0.18, 0.07], Materials.Black, [0, 0, -0.25]);
            }
            Batch.Beam([X, 20.5, RearZ], [X - Side * 4, 24.3, RearZ], 0.55, 0.6, Materials.Ochre);
            Batch.Box([X - Side * 0.8, 12, RearZ + 0.4], [0.22, 12, 0.3], Materials.Chrome);
            Batch.Box([X - Side * 0.8, 8, RearZ + 0.4], [0.55, 4.5, 0.6], Materials.Steel, [0, 0, 0], true);
            Batch.Box([X, 17.5, RearZ + 0.9], [0.4, 4.5, 0.25], Materials.Dark);
            Batch.Box([X, 17.5, RearZ + 1.05], [0.2, 4.2, 0.1], Materials.Light);
            for (let Y = 1; Y < 24; Y += 2)
            {
                Batch.Box([X + Side * 0.8, Y, RearZ], [0.12, 0.08, 1.5], Materials.Edge);
            }
            for (const Height of [8.8, 15.8])
            {
                Batch.Box([X - Side * 1.6, Height, RearZ + 0.1], [4.2, 0.3, 4.5], Materials.Steel);
                ConstructRail(Batch, [X - Side * 3.7, Height + 0.2, RearZ + 2.3], [X + Side * 0.4, Height + 0.2, RearZ + 2.3], 1.1, Materials);
                Batch.Beam([X, Height - 2.5, RearZ], [X - Side * 3.2, Height - 0.2, RearZ], 0.18, 0.2, Materials.Structure);
            }
            const PowerX = CentreX + Side * 9.2;
            ConstructCabinet(Batch, Root, [PowerX, 0.12, CentreZ + 1], Materials, `HPU-${Ordinal + 1}${Side > 0 ? 'R' : 'L'}`);
            Batch.Box([PowerX, 1.8, CentreZ - 1], [2, 3.5, 1.6], Materials.Dark, [0, 0, 0], true);
            for (let Index = 0; Index < 11; ++Index)
            {
                Batch.Box([PowerX, 0.6 + Index * 0.22, CentreZ - 0.15], [1.5, 0.08, 0.1], Materials.Steel);
            }
            ConstructCable(Root, [[PowerX, 0.3, CentreZ + 0.5], [PowerX, 0.2, CentreZ + 4], [CentreX + Side * 6, 0.15, CentreZ + 6], [CentreX + Side * 5.5, 0.7, CentreZ + 2]], 0.11, Materials.Rubber);
            ConstructCable(Root, [[X, 24, RearZ], [X - Side * 1, 22, RearZ + 0.6], [X - Side * 1.2, 14, RearZ + 0.8], [X - Side * 3, 11, RearZ + 1]], 0.13, Materials.Rubber);
        }
        Batch.Box([CentreX, 24.2, RearZ], [23.5, 1.4, 1.5], Materials.Structure);
        Batch.Box([CentreX, 24.2, RearZ + 0.85], [18, 0.5, 0.12], Materials.Ochre);
        ConstructLabel(Root, `0${Ordinal + 1}  /  ROBOT INTEGRATION`, [CentreX, 24.25, RearZ + 0.94], 14, 0.65, '#243433');
        for (let Index = 0; Index < 12; ++Index)
        {
            const X = CentreX - 9.5 + Index * 1.7;
            Batch.Box([X, 15.7, RearZ - 1.7], [1.55, 0.25, 3.5], Materials.Structure);
            Batch.Rod([X, 16.9, RearZ - 0.1], [X + 1.5, 16.9, RearZ - 0.1], 0.045, Materials.Ochre);
        }
        Batch.Box([CentreX, 15.3, RearZ - 1.7], [22, 0.45, 0.2], Materials.Steel);
        Batch.Box([CentreX, 15.3, RearZ - 3.1], [22, 0.45, 0.2], Materials.Steel);
    });
    // Material stillages carry real individual lengths of bar stock and flanged pipe.
    for (const [X, Z] of [[-34, 35], [39, 28], [-56, 9]])
    {
        for (const Side of [-1, 1])
        {
            Batch.Box([X + Side * 4, 0.25, Z], [0.6, 0.5, 4.4], Materials.Dark);
            Batch.Box([X + Side * 4, 1.1, Z + 2], [0.22, 1.8, 0.22], Materials.Ochre);
            Batch.Box([X + Side * 4, 1.1, Z - 2], [0.22, 1.8, 0.22], Materials.Ochre);
        }
        for (let Index = 0; Index < 5; ++Index)
        {
            const PipeZ = Z - 1.5 + Index * 0.75;
            Batch.Rod([X - 4.8, 0.85, PipeZ], [X + 4.8, 0.85, PipeZ], 0.32, Materials.Steel);
            for (const Side of [-1, 1])
            {
                Batch.Cylinder([X + Side * 4.7, 0.85, PipeZ], 0.5, 0.16, Materials.Edge, [0, 0, Math.PI * 0.5]);
                Batch.Cylinder([X + Side * 4.8, 0.85, PipeZ], 0.25, 0.06, Materials.Black, [0, 0, Math.PI * 0.5]);
                for (let Bolt = 0; Bolt < 6; ++Bolt)
                {
                    const Angle = Bolt * Math.PI / 3;
                    Batch.Cylinder([X + Side * 4.81, 0.85 + Math.cos(Angle) * 0.4, PipeZ + Math.sin(Angle) * 0.4], 0.045, 0.1, Materials.Dark, [0, 0, Math.PI * 0.5], true);
                }
            }
        }
        ConstructContactShade(Root, [X, 0.07, Z], 12, 6, 0.4);
    }
    for (const [X, Z] of [[-26, 39], [28, 42]])
    {
        const Width = 4.6;
        Batch.Box([X, 1.85, Z], [Width, 0.2, 2.5], Materials.Steel);
        Batch.Box([X, 1.65, Z], [Width - 0.2, 0.2, 2.1], Materials.Ochre);
        for (const Side of [-1, 1])
        {
            Batch.Box([X + Side * 1.9, 0.88, Z], [0.22, 1.65, 1.85], Materials.Dark);
            for (const Offset of [-0.8, 0.8])
            {
                Batch.Cylinder([X + Side * 1.9, 0.3, Z + Offset], 0.28, 0.2, Materials.Rubber, [0, 0, Math.PI * 0.5]);
            }
        }
        Batch.Box([X + 1.3, 2.4, Z], [1.05, 0.75, 0.8], Materials.Structure, [0, 0, 0], true);
        Batch.Cylinder([X + 1.3, 2.5, Z + 0.55], 0.38, 0.5, Materials.Edge, [Math.PI * 0.5, 0, 0]);
        for (let Index = 0; Index < 4; ++Index)
        {
            Batch.Box([X - 1.5 + Index * 0.55, 2.05, Z + 0.2], [0.4, 0.12, 1.3], Materials.Edge, [0, 0.2, 0]);
        }
        ConstructLabel(Root, 'TOOLING / 07', [X, 1.65, Z + 1.1], 3.7, 0.3, '#202c29');
    }
    // High-voltage cable reel on a transport skid, plus a compressor with a bolted receiver.
    Batch.Cylinder([-35, 2.3, 43], 1.7, 2.2, Materials.Rubber, [0, 0, Math.PI * 0.5]);
    for (const Side of [-1, 1])
    {
        Batch.Cylinder([-35 + Side * 1.2, 2.3, 43], 2.1, 0.16, Materials.Ochre, [0, 0, Math.PI * 0.5]);
        Batch.Cylinder([-35 + Side * 1.3, 2.3, 43], 0.6, 0.18, Materials.Dark, [0, 0, Math.PI * 0.5]);
    }
    Batch.Box([-35, 0.15, 43], [4.2, 0.3, 4.4], Materials.Dark);
    Batch.Cylinder([35, 1.8, 45], 1.15, 4.7, Materials.Teal, [0, 0, Math.PI * 0.5]);
    for (const Side of [-1, 1])
    {
        Batch.Sphere([35 + Side * 2.3, 1.8, 45], [0.7, 1.15, 1.15], Materials.Teal);
        Batch.Box([35 + Side * 1.6, 0.5, 45], [0.3, 1, 2.4], Materials.Dark);
    }
    Batch.Box([35, 3.05, 45], [2.8, 0.2, 1.6], Materials.Steel);
    Batch.Box([35, 3.5, 45], [2.6, 0.8, 1.4], Materials.Dark, [0, 0, 0], true);
    for (let Index = 0; Index < 10; ++Index) Batch.Box([34.1 + Index * 0.2, 3.5, 45.75], [0.07, 0.65, 0.2], Materials.Edge);
    Batch.Cylinder([36.5, 3.8, 45.4], 0.26, 0.15, Materials.Cream, [Math.PI * 0.5, 0, 0]);
    ConstructCable(Root, [[35, 2, 46], [37, 0.2, 47], [39, 0.2, 45], [39, 0.2, 42]], 0.07, Materials.Rubber);
    Batch.Finalize();
    return Root;
}
