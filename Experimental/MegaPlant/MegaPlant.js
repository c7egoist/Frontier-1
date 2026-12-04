/*============================================================================================================================================
                                                               MEGAPLANT.JS
============================================================================================================================================*/
// FERRO facility navigation, equipment inspection and deterministic mechanical animation. No engine modifications.

import * as THREE from '../ParticleEditor/Vendor/three.esm.min.js';
import { OrbitControls } from '../ParticleEditor/Vendor/orbit-controls.esm.min.js';
import {
    ConstructMaterials, ConstructArchitecture, ConstructHeavyRobot, ConstructRobotArm,
    ConstructCrane, ConstructPress, ConstructConveyor, ConstructThermalPlant,
    ConstructMachining, ConstructSecondaryProps, ConstructMaintenance
} from './PlantGeometry.js';
import { ConstructIllumination, ConstructAtmosphere, ConstructPlantOptics } from './PlantOptics.js';

const Query = Selector => document.querySelector(Selector);
const QueryAll = Selector => [...document.querySelectorAll(Selector)];
const Viewport = Query('#Viewport');
const IconPaths = {
    equipment: '<path d="M3 7h4l3-4h4l3 4h4v13H3z"/><path d="M7 11h10v5H7zM11 3v4M14 3v4M6 20v1M18 20v1"/>',
    help: '<circle cx="12" cy="12" r="9"/><path d="M9.5 9a2.6 2.6 0 0 1 5 .9c0 1.8-2.5 2-2.5 3.8M12 17h.01"/>',
    expand: '<path d="M8 3H3v5M16 3h5v5M21 16v5h-5M8 21H3v-5"/>',
    layers: '<path d="m12 3 9 5-9 5-9-5zM3 12l9 5 9-5M3 16l9 5 9-5"/>',
    orbit: '<circle cx="12" cy="12" r="3"/><ellipse cx="12" cy="12" rx="10" ry="5" transform="rotate(-35 12 12)"/><path d="m3 5 1 4 3-3"/>',
    explore: '<path d="m3 10 18-7-7 18-3-8zM11 13l5-5"/>',
    pause: '<path d="M8 5v14M16 5v14"/>',
    play: '<path d="m8 4 12 8-12 8z"/>',
    sun: '<circle cx="12" cy="12" r="4"/><path d="M12 1v3M12 20v3M1 12h3M20 12h3M4 4l2 2M18 18l2 2M4 20l2-2M18 6l2-2"/>',
    section: '<path d="m3 8 9-5 9 5v11H3zM3 8l9 5 9-5M12 13v6M12 3v5"/><path d="M1 12h22" stroke-dasharray="2 2"/>',
    reset: '<path d="M4 11a8 8 0 1 1 1 5M4 4v7h7"/>',
    camera: '<path d="M3 7h5l2-3h4l2 3h5v13H3z"/><circle cx="12" cy="13" r="4"/>',
    locate: '<circle cx="12" cy="12" r="6"/><path d="M12 2v5M12 17v5M2 12h5M17 12h5"/>',
    chevron: '<path d="m9 5 7 7-7 7"/>'
};
function ApplyIcons(Root = document)
{
    Root.querySelectorAll('[data-icon]').forEach(Icon =>
    {
        Icon.innerHTML = `<svg viewBox="0 0 24 24" aria-hidden="true">${IconPaths[Icon.dataset.icon] || IconPaths.equipment}</svg>`;
    });
}
ApplyIcons();

const Levels = [
    { Title: 'The production hall', Description: 'Heavy machines. Extraordinary scale. Zero human footprint.', Eye: [25, 7.8, 31], Target: [-2, 12.2, -29], Elevation: 0, Selection: 'LFT-02' },
    { Title: 'The fabrication deck', Description: 'Precision machining, articulated tooling and automated material transfer.', Eye: [-32, 17.5, 12], Target: [-54, 12.7, -24], Elevation: 9, Selection: 'CNC-01' },
    { Title: 'The engineering deck', Description: 'Pressure vessels, thermal circuits and the infrastructure behind every cycle.', Eye: [33, 26, 10], Target: [55, 21.5, -15], Elevation: 18, Selection: 'PMP-01' },
    { Title: 'The overhead gantry', Description: 'A hundred-tonne lifting envelope above an entire autonomous factory.', Eye: [38, 31, 40], Target: [-5, 25.5, -22], Elevation: 29, Selection: 'CRN-01' }
];
const Parameters = new URLSearchParams(location.search);
const ReducedMotion = matchMedia('(prefers-reduced-motion: reduce)').matches;
let ActiveLevel = Math.max(0, Math.min(3, Number(Parameters.get('level')) || 0));
let Selected = null;
let Paused = Parameters.has('capture') || ReducedMotion;
let NightLighting = false;
let ExploreEnabled = false;
let SimulationSeconds = 0;
let LastTimestamp = 0;
let UiElapsed = 0;
let Transition = null;
let ToastTimeout = 0;
let TickCount = 0;
let RenderRequested = true;
const Keys = new Set();
const Equipment = [];
const LabelEntries = [];
const Raycaster = new THREE.Raycaster();
const Pointer = new THREE.Vector2();
const Drag = { Active: false, X: 0, Y: 0, Distance: 0, Button: 0 };
const FlyAngles = new THREE.Euler(0, 0, 0, 'YXZ');
const Motion = new THREE.Vector3();
const Forward = new THREE.Vector3();
const Right = new THREE.Vector3();
const ScreenPoint = new THREE.Vector3();
let Renderer;
let Scene;
let Camera;
let Controls;
let Optics;
let Lighting;
let Architecture;
let Props;
let Dust;

function Announce(Message)
{
    Query('#Toast').textContent = Message;
    Query('#Toast').hidden = false;
    clearTimeout(ToastTimeout);
    ToastTimeout = setTimeout(() => { Query('#Toast').hidden = true; }, 3800);
}

async function Loading(Percent, Message)
{
    Query('#LoadingProgress').style.width = `${Percent}%`;
    Query('#LoadingMessage').textContent = Message;
    await new Promise(Resolve => requestAnimationFrame(Resolve));
}

function ConfigureEquipmentList()
{
    Query('#EquipmentCount').textContent = Equipment.length;
    Query('#EquipmentList').innerHTML = Equipment.map(Machine => `<button class="EquipmentEntry" data-equipment="${Machine.Token}"><span class="DirectoryNumber">${Machine.Token}</span><span class="DirectoryName">${Machine.Title}<small>${Machine.Category}</small></span><span>↗</span></button>`).join('');
    QueryAll('[data-equipment]').forEach(Button => Button.addEventListener('click', () =>
    {
        SelectEquipment(Button.dataset.equipment, true);
        ToggleEquipmentDirectory(false);
    }));
    const LabelTokens = ['LFT-01', 'LFT-02', 'LFT-03', 'CRN-01', 'PRS-01', 'CNC-01', 'PMP-01'];
    for (const Token of LabelTokens)
    {
        const Machine = Equipment.find(Entry => Entry.Token === Token);
        const Button = document.createElement('button');
        Button.className = 'Hotspot';
        Button.ariaLabel = `Inspect ${Machine.Title} ${Machine.Token}`;
        Button.innerHTML = `<span class="HotspotDot"></span><span>${Machine.Token}</span>`;
        Button.addEventListener('click', () => SelectEquipment(Token));
        Query('#EquipmentLabels').append(Button);
        LabelEntries.push({ Machine, Button });
    }
}

function ToggleEquipmentDirectory(Enabled)
{
    Query('#EquipmentDrawer').hidden = !Enabled;
    Query('#EquipmentToggle').setAttribute('aria-expanded', String(Enabled));
}

function SelectEquipment(Token, Focus = false)
{
    const Machine = Equipment.find(Entry => Entry.Token === Token);
    if (!Machine) return;
    Selected = Machine;
    Query('#Inspector').hidden = false;
    Query('#InspectorRestore').hidden = true;
    const CraneControls = Machine.Operation === 'crane' ? `
        <label class="ControlRange"><span>Rail travel <output id="TravelReading">${Machine.Travel.toFixed(1)} m</output></span><input id="CraneTravel" aria-label="Crane rail travel" type="range" min="-48" max="42" step="0.5" value="${Machine.Travel}"></label>
        <label class="ControlRange"><span>Trolley traverse <output id="TraverseReading">${Machine.Traverse.toFixed(1)} m</output></span><input id="CraneTraverse" aria-label="Crane trolley traverse" type="range" min="-42" max="42" step="0.5" value="${Machine.Traverse}"></label>
        <label class="ControlRange"><span>Hoist drop <output id="HoistReading">${Machine.Hoist.toFixed(1)} m</output></span><input id="CraneHoist" aria-label="Crane hoist drop" type="range" min="3" max="24" step="0.1" value="${Machine.Hoist}"></label>` : '';
    Query('#InspectorContent').innerHTML = `
        <div class="EquipmentEyebrow">${Machine.Token} <span>/</span> ${Machine.Operation === 'robot' ? 'SERIES H' : Machine.Operation === 'crane' ? '100 T CLASS' : 'AUTOMATED'}</div>
        <div class="EquipmentName"><h2>${Machine.Title}</h2><span class="EquipmentStatus" id="MachineStatus">${Machine.Enabled ? 'ONLINE' : 'STANDBY'}</span></div>
        <p class="EquipmentDescription">${Machine.Description}</p>
        <div class="SpecificationGrid">${Machine.Specs.map(Spec => `<div><label>${Spec[0]}</label><strong>${Spec[1]} <small>${Spec[2]}</small></strong></div>`).join('')}</div>
        ${CraneControls}
        <button id="MachineOperate" class="PrimaryButton"><span id="MachineOperateText">${OperationText(Machine)}</span><span class="Icon" data-icon="play"></span></button>
        <button id="FocusMachine" class="SecondaryControl">Focus this equipment<span class="Icon" data-icon="locate"></span></button>`;
    ApplyIcons(Query('#InspectorContent'));
    Query('#MachineOperate').addEventListener('click', () => OperateMachine(Machine));
    Query('#FocusMachine').addEventListener('click', () => FocusEquipment(Machine));
    if (Machine.Operation === 'crane')
    {
        for (const [Suffix, Property, Readout] of [['Travel', 'Travel', 'TravelReading'], ['Traverse', 'Traverse', 'TraverseReading'], ['Hoist', 'Hoist', 'HoistReading']])
        {
            Query(`#Crane${Suffix}`).addEventListener('input', Event =>
            {
                Machine.TransferClock = 0;
                Machine[Property] = Number(Event.target.value);
                Query(`#${Readout}`).textContent = `${Machine[Property].toFixed(1)} m`;
                Query('#MachineOperateText').textContent = OperationText(Machine);
                if (Paused) Announce('Machinery is paused. Press Space or Resume to move the crane.');
            });
        }
    }
    LabelEntries.forEach(Entry => Entry.Button.classList.toggle('Selected', Entry.Machine === Machine));
    if (Focus) FocusEquipment(Machine);
}

function OperationText(Machine)
{
    if (Machine.Operation === 'robot') return Machine.Calibration > 0 ? 'Calibration in progress…' : 'Run joint calibration';
    if (Machine.Operation === 'crane') return Machine.TransferClock > 0 ? 'Lift sequence running…' : 'Run lift sequence';
    return Machine.Enabled ? 'Suspend operation' : 'Start operation';
}

function OperateMachine(Machine)
{
    if (Paused) ConfigurePause(false);
    if (Machine.Operation === 'robot')
    {
        if (Machine.Calibration > 0) return;
        Machine.Calibration = 0.001;
        Machine.Enabled = true;
        Announce(`${Machine.Token} — six-second rotary joint calibration initiated.`);
    }
    else if (Machine.Operation === 'crane')
    {
        if (Machine.TransferClock > 0) return;
        Machine.TransferClock = 0.001;
        Machine.TransferOrigin = Machine.Traverse;
        Machine.DropOrigin = Machine.Hoist;
        Announce('CRN-01 — raising the coupler, traversing the trolley, then lowering to the working elevation.');
    }
    else
    {
        Machine.Enabled = !Machine.Enabled;
        Announce(`${Machine.Token} — ${Machine.Enabled ? 'operation resumed' : 'operation suspended'}.`);
    }
    Query('#MachineOperateText').textContent = OperationText(Machine);
    Query('#MachineStatus').textContent = Machine.Enabled ? 'ONLINE' : 'STANDBY';
}

function TravelTo(Eye, Target, Instant = false)
{
    ConfigureExplore(false, false);
    if (Instant || ReducedMotion)
    {
        Camera.position.set(...Eye);
        Controls.target.set(...Target);
        Controls.update();
        Transition = null;
    }
    else
    {
        Transition = {
            StartEye: Camera.position.clone(), StartTarget: Controls.target.clone(),
            EndEye: new THREE.Vector3(...Eye), EndTarget: new THREE.Vector3(...Target), Progress: 0, Beginning: performance.now()
        };
    }
}

function FocusEquipment(Machine)
{
    if (Machine.Operation === 'crane')
    {
        const Target = [Machine.Traverse, 27.5, Machine.Travel];
        TravelTo([Machine.Traverse + 25, 28.5, Machine.Travel + 38], Target);
    }
    else TravelTo(Machine.Focus.Eye, Machine.Focus.Target);
}

function ConfigureLevel(Index, Instant = false)
{
    ActiveLevel = Index;
    const Level = Levels[Index];
    Query('#LevelTitle').innerHTML = `${Level.Title}<span>.</span>`;
    Query('#LevelDescription').textContent = Level.Description;
    QueryAll('[data-level]').forEach(Button =>
    {
        const Active = Number(Button.dataset.level) === Index;
        Button.classList.toggle('Active', Active);
        Button.setAttribute('aria-pressed', String(Active));
    });
    QueryAll('[data-plan]').forEach(Part => Part.classList.toggle('Active', Number(Part.dataset.plan) === Index));
    document.querySelector('.FooterRight>span').textContent = `07 — F0${Index + 1}`;
    TravelTo(Level.Eye, Level.Target, Instant);
    SelectEquipment(Level.Selection);
    if (!Instant) Announce(`Level 0${Index + 1} — elevation ${Level.Elevation ? '+' + Level.Elevation : '±0'}.0 m`);
}

function ConfigurePause(Enabled)
{
    Paused = Enabled;
    Query('#PauseToggle').classList.toggle('Active', Enabled);
    Query('#PauseToggle').setAttribute('aria-pressed', String(Enabled));
    Query('#PauseToggle .Icon').dataset.icon = Enabled ? 'play' : 'pause';
    Query('#PauseText').textContent = Enabled ? 'Resume' : 'Pause';
    Query('#OperationLabel').textContent = Enabled ? 'MACHINERY PAUSED' : 'FACILITY OPERATIONAL';
    ApplyIcons(Query('#PauseToggle'));
}

function ConfigureExplore(Enabled, Notify = true)
{
    ExploreEnabled = Enabled;
    if (Enabled)
    {
        Transition = null;
        FlyAngles.setFromQuaternion(Camera.quaternion, 'YXZ');
        if (Notify) Announce('Explore: drag to look, WASD to move, Q / E for elevation, Shift to accelerate.');
    }
    else
    {
        Camera.getWorldDirection(Forward);
        Controls.target.copy(Camera.position).addScaledVector(Forward, 40);
    }
    Controls.enabled = !Enabled;
    Query('#OrbitMode').classList.toggle('Active', !Enabled);
    Query('#ExploreMode').classList.toggle('Active', Enabled);
    Query('#OrbitMode').setAttribute('aria-pressed', String(!Enabled));
    Query('#ExploreMode').setAttribute('aria-pressed', String(Enabled));
    Query('#CenterReticle').hidden = !Enabled;
    Query('#TouchNavigation').hidden = !Enabled;
    Query('#NavigationHint').innerHTML = Enabled
        ? 'W A S D — MOVE <i>·</i> Q / E — ELEVATION <i>·</i> DRAG — LOOK <i>·</i> SHIFT — FASTER'
        : '<span class="MouseIcon"></span> DRAG TO ORBIT <i>·</i> SCROLL TO ZOOM <i>·</i> CLICK EQUIPMENT';
}

function ConfigureLighting()
{
    NightLighting = !NightLighting;
    RenderRequested = true;
    Lighting.Hemisphere.intensity = NightLighting ? 0.48 : 1.6;
    Lighting.Key.intensity = NightLighting ? 0.65 : 2.8;
    Lighting.Fill.intensity = NightLighting ? 0.3 : 0.65;
    Lighting.Rim.intensity = NightLighting ? 0.9 : 2;
    Lighting.Practicals.forEach(Light => { Light.intensity = NightLighting ? 5600 : 4300; });
    Scene.environmentIntensity = NightLighting ? 0.4 : 0.85;
    Scene.fog.color.set(NightLighting ? '#14252e' : '#293d46');
    Scene.background.copy(Scene.fog.color);
    Optics.DisplayMaterial.uniforms.Exposure.value = NightLighting ? 1.22 : 1.13;
    Query('#LightingToggle').classList.toggle('Active', NightLighting);
    Query('#LightingToggle').setAttribute('aria-pressed', String(NightLighting));
    Announce(NightLighting ? 'Night shift — task luminaires and safety lighting.' : 'Day shift — overhead daylight and work lighting.');
}

function TickMachines(Delta)
{
    if (Paused) return;
    SimulationSeconds += Delta;
    RenderRequested = true;
    Renderer.shadowMap.needsUpdate = true;
    for (const Machine of Equipment)
    {
        if (!Machine.Enabled) continue;
        if (Machine.Operation === 'robot')
        {
            let CalibrationWeight = 0;
            if (Machine.Calibration > 0)
            {
                Machine.Calibration += Delta / 6;
                CalibrationWeight = Math.sin(Math.min(Machine.Calibration, 1) * Math.PI);
                if (Machine.Calibration >= 1)
                {
                    Machine.Calibration = 0;
                    Machine.CalibrationCount += 1;
                    Announce(`${Machine.Token} — calibration complete. Joint groups returned to neutral.`);
                    if (Selected === Machine) Query('#MachineOperateText').textContent = OperationText(Machine);
                }
            }
            Machine.Torso.rotation.y = Math.sin(SimulationSeconds * 0.18 + Machine.Ordinal) * 0.025 + CalibrationWeight * 0.14;
            Machine.Arms.forEach(({ Arm, Forearm, Side }) =>
            {
                Arm.rotation.z = Side * (0.13 + Math.sin(SimulationSeconds * 0.25 + Machine.Ordinal) * 0.018 + CalibrationWeight * 0.25);
                Arm.rotation.x = -CalibrationWeight * 0.7;
                Forearm.rotation.x = -0.2 - CalibrationWeight * (Side > 0 ? 0.85 : 0.45);
            });
        }
        else if (Machine.Operation === 'arm')
        {
            Machine.Clock = (Machine.Clock || 0) + Delta;
            Machine.Turret.rotation.y = Math.sin(Machine.Clock * 0.3 + Machine.Ordinal) * 0.45;
            Machine.Shoulder.rotation.z = -0.7 + Math.sin(Machine.Clock * 0.55 + Machine.Ordinal) * 0.24;
            Machine.Elbow.rotation.z = -1.5 + Math.cos(Machine.Clock * 0.55 + Machine.Ordinal) * 0.4;
        }
        else if (Machine.Operation === 'press')
        {
            Machine.Clock = (Machine.Clock || 0) + Delta;
            Machine.Ram.position.y = 4.85 + Math.sin(Machine.Clock * Math.PI * 2 / 8.4 + Machine.Ordinal) * 1.1;
        }
        else if (Machine.Operation === 'conveyor')
        {
            Machine.Parcels.forEach(Parcel =>
            {
                Parcel.position.z += Delta * 0.45;
                if (Parcel.position.z > Machine.Length * 0.5 - 1.8) Parcel.position.z = -Machine.Length * 0.5 + 1.8;
            });
        }
        else if (Machine.Operation === 'pump') Machine.Rotors.forEach(Rotor => { Rotor.rotation.z += Delta * 5; });
        else if (Machine.Operation === 'cnc') Machine.Spindles.forEach((Spindle, Index) =>
        {
            Spindle.userData.Cutter.rotation.y += Delta * 18;
            Spindle.position.x = Math.sin(SimulationSeconds * 0.35 + Index) * 0.7;
            Spindle.position.y = 3.1 + Math.cos(SimulationSeconds * 0.4 + Index) * 0.15;
            Spindle.position.z = Spindle.userData.ReferenceZ + Math.cos(SimulationSeconds * 0.23 + Index) * 0.4;
        });
        else if (Machine.Operation === 'crane')
        {
            if (Machine.TransferClock > 0)
            {
                Machine.TransferClock += Delta / 10;
                const Progress = Math.min(1, Machine.TransferClock);
                const LiftWeight = Math.sin(Progress * Math.PI);
                Machine.Hoist = Machine.DropOrigin - LiftWeight * Math.min(6, Machine.DropOrigin - 3);
                const Eased = THREE.MathUtils.smoothstep(Progress, 0.2, 0.8);
                Machine.Traverse = THREE.MathUtils.clamp(Machine.TransferOrigin + Eased * 16, -42, 42);
                if (Progress >= 1)
                {
                    Machine.TransferClock = 0;
                    Announce('CRN-01 — lift sequence complete. Coupler at working elevation.');
                    if (Selected === Machine) SelectEquipment(Machine.Token);
                }
            }
            const Weight = 1 - Math.exp(-Delta * 4);
            Machine.Root.position.z = THREE.MathUtils.lerp(Machine.Root.position.z, Machine.Travel, Weight);
            Machine.Trolley.position.x = THREE.MathUtils.lerp(Machine.Trolley.position.x, Machine.Traverse, Weight);
            Machine.Load.position.y = THREE.MathUtils.lerp(Machine.Load.position.y, -Machine.Hoist, Weight);
            Machine.Cables.forEach(Cable =>
            {
                const Length = 1.5 - Machine.Load.position.y - 0.75;
                Cable.scale.y = Length;
                Cable.position.y = 1.5 - Length * 0.5;
            });
            Machine.Anchor.set(Machine.Trolley.position.x, Machine.Root.position.y + Machine.Load.position.y - 0.8, Machine.Root.position.z);
        }
    }
    Props.Vehicles.forEach((Vehicle, Index) =>
    {
        const Circuit = (SimulationSeconds * 1.5 + Index * 131) % 264;
        if (Circuit < 112)
        {
            Vehicle.Root.position.set(14, 0, 54 - Circuit);
            Vehicle.Root.rotation.y = Math.PI;
        }
        else if (Circuit < 132)
        {
            Vehicle.Root.position.set(14 - (Circuit - 112) * 1.4, 0, -58);
            Vehicle.Root.rotation.y = -Math.PI * 0.5;
        }
        else if (Circuit < 244)
        {
            Vehicle.Root.position.set(-14, 0, -58 + Circuit - 132);
            Vehicle.Root.rotation.y = 0;
        }
        else
        {
            Vehicle.Root.position.set(-14 + (Circuit - 244) * 1.4, 0, 54);
            Vehicle.Root.rotation.y = Math.PI * 0.5;
        }
    });
    Dust.rotation.y = Math.sin(SimulationSeconds * 0.014) * 0.025;
}

function TickNavigation(Delta)
{
    if (Transition)
    {
        Transition.Progress = Math.min(1, (performance.now() - Transition.Beginning) / 1600);
        const Progress = Transition.Progress;
        const Easing = Progress * Progress * (3 - 2 * Progress);
        Camera.position.lerpVectors(Transition.StartEye, Transition.EndEye, Easing);
        Controls.target.lerpVectors(Transition.StartTarget, Transition.EndTarget, Easing);
        if (Progress >= 1) Transition = null;
    }
    if (ExploreEnabled)
    {
        Camera.getWorldDirection(Forward);
        Right.crossVectors(Forward, UpVector).normalize();
        Motion.set(0, 0, 0);
        if (Keys.has('KeyW') || Keys.has('ArrowUp')) Motion.add(Forward);
        if (Keys.has('KeyS') || Keys.has('ArrowDown')) Motion.sub(Forward);
        if (Keys.has('KeyD') || Keys.has('ArrowRight')) Motion.add(Right);
        if (Keys.has('KeyA') || Keys.has('ArrowLeft')) Motion.sub(Right);
        if (Keys.has('KeyE')) Motion.y += 1;
        if (Keys.has('KeyQ')) Motion.y -= 1;
        const Speed = Keys.has('ShiftLeft') || Keys.has('ShiftRight') ? 27 : 10;
        if (Motion.lengthSq())
        {
            Camera.position.addScaledVector(Motion.normalize(), Speed * Delta);
            RenderRequested = true;
        }
        Camera.position.x = THREE.MathUtils.clamp(Camera.position.x, -63, 63);
        Camera.position.y = THREE.MathUtils.clamp(Camera.position.y, 1.3, 39.3);
        Camera.position.z = THREE.MathUtils.clamp(Camera.position.z, -74, 74);
    }
    else
    {
        Controls.update();
        Camera.position.y = Math.max(Camera.position.y, 1.3);
    }
}
const UpVector = new THREE.Vector3(0, 1, 0);

function TickLabels()
{
    const Width = innerWidth;
    const Height = innerHeight;
    for (const Entry of LabelEntries)
    {
        const { Machine, Button } = Entry;
        ScreenPoint.copy(Machine.Anchor).project(Camera);
        const X = (ScreenPoint.x * 0.5 + 0.5) * Width;
        const Y = (-ScreenPoint.y * 0.5 + 0.5) * Height;
        const CoveredByLeft = X < (Width < 600 ? 180 : 265) && Y < 520;
        const CoveredByInspector = !Query('#Inspector').hidden && X > Width - 310 && Y > Height - 510;
        const Distant = Camera.position.distanceTo(Machine.Anchor) > 115;
        const Visible = ScreenPoint.z < 1 && ScreenPoint.z > -1 && X > 35 && X < Width - 40 && Y > 120 && Y < Height - 180 && !CoveredByLeft && !CoveredByInspector && !Distant;
        Button.style.display = Visible ? '' : 'none';
        Button.style.left = `${X}px`;
        Button.style.top = `${Y}px`;
    }
    const X = 24 + (Camera.position.x + 66) / 132 * 144;
    const Y = 8 + (Camera.position.z + 78) / 156 * 108;
    Camera.getWorldDirection(Forward);
    const Angle = Math.atan2(-Forward.x, Forward.z) * 180 / Math.PI;
    Query('#PlanCamera').setAttribute('transform', `translate(${X},${Y}) rotate(${Angle})`);
    const NumberText = Number => `${Number >= 0 ? '+' : ''}${Number.toFixed(1)}`;
    Query('#CameraCoordinates').innerHTML = `X ${NumberText(Camera.position.x)} <i>/</i> Y ${NumberText(Camera.position.y)} <i>/</i> Z ${NumberText(Camera.position.z)} m`;
    if (Selected)
    {
        const Status = Paused ? 'PAUSED' : Selected.Calibration > 0 ? 'CALIBRATING' : Selected.Enabled ? 'ONLINE' : 'STANDBY';
        const StatusLabel = Query('#MachineStatus');
        if (StatusLabel) StatusLabel.textContent = Status;
        if (Selected.Operation === 'crane' && Selected.TransferClock > 0)
        {
            for (const [Property, Readout] of [['Travel', 'TravelReading'], ['Traverse', 'TraverseReading'], ['Hoist', 'HoistReading']])
            {
                Query(`#Crane${Property}`).value = Selected[Property];
                Query(`#${Readout}`).textContent = `${Selected[Property].toFixed(1)} m`;
            }
        }
    }
}

function Render(Timestamp)
{
    const Delta = LastTimestamp ? Math.min((Timestamp - LastTimestamp) / 1000, 0.07) : 0.016;
    LastTimestamp = Timestamp;
    TickNavigation(Delta);
    TickMachines(Delta);
    UiElapsed += Delta;
    if (UiElapsed > 0.07)
    {
        TickLabels();
        UiElapsed = 0;
    }
    if (RenderRequested)
    {
        if (!Paused) Renderer.shadowMap.needsUpdate = true;
        if (Optics.Render())
        {
            RenderRequested = false;
            TickCount += 1;
        }
    }
    requestAnimationFrame(Render);
}

function Resize()
{
    Camera.aspect = innerWidth / innerHeight;
    Camera.updateProjectionMatrix();
    Renderer.setPixelRatio(Math.min(devicePixelRatio, innerWidth < 600 ? 1.5 : 1.35));
    Renderer.setSize(innerWidth, innerHeight);
    const Dimensions = Renderer.getDrawingBufferSize(new THREE.Vector2());
    Optics.Resize(Dimensions.x, Dimensions.y);
    RenderRequested = true;
    TickLabels();
}

async function SaveCapture()
{
    const RestorePause = Paused;
    ConfigurePause(true);
    while (!Optics.QueryReady()) await new Promise(Resolve => setTimeout(Resolve, 20));
    Optics.Render();
    const Download = document.createElement('a');
    Download.download = `Ferro-Plant07-Level0${ActiveLevel + 1}.png`;
    Download.href = Renderer.domElement.toDataURL('image/png');
    Download.click();
    ConfigurePause(RestorePause);
    Announce('Saved the actual rendered 3D view as a PNG.');
}

function SelectAt(ClientX, ClientY)
{
    Pointer.set(ClientX / innerWidth * 2 - 1, 1 - ClientY / innerHeight * 2);
    Raycaster.setFromCamera(Pointer, Camera);
    const Intersections = Raycaster.intersectObjects(Equipment.map(Machine => Machine.Root), true);
    if (Intersections.length)
    {
        let Part = Intersections[0].object;
        while (Part && !Part.userData.EquipmentToken) Part = Part.parent;
        if (Part) SelectEquipment(Part.userData.EquipmentToken);
    }
}

function ConfigureInput()
{
    QueryAll('[data-level]').forEach(Button => Button.addEventListener('click', () => ConfigureLevel(Number(Button.dataset.level))));
    QueryAll('[data-plan]').forEach(Part =>
    {
        Part.addEventListener('click', () => ConfigureLevel(Number(Part.dataset.plan)));
        Part.addEventListener('keydown', Event => { if (Event.code === 'Enter' || Event.code === 'Space') ConfigureLevel(Number(Part.dataset.plan)); });
    });
    Query('#EquipmentToggle').addEventListener('click', () => ToggleEquipmentDirectory(Query('#EquipmentDrawer').hidden));
    Query('#EquipmentClose').addEventListener('click', () => ToggleEquipmentDirectory(false));
    Query('#InspectorClose').addEventListener('click', () =>
    {
        Query('#Inspector').hidden = true;
        Query('#InspectorRestore').hidden = false;
    });
    Query('#InspectorRestore').addEventListener('click', () => SelectEquipment(Selected?.Token || 'LFT-02'));
    Query('#HelpToggle').addEventListener('click', () => Query('#HelpDialog').showModal());
    Query('#HelpClose').addEventListener('click', () => Query('#HelpDialog').close());
    Query('#HelpDone').addEventListener('click', () => Query('#HelpDialog').close());
    Query('#FullscreenToggle').addEventListener('click', async () =>
    {
        try
        {
            if (document.fullscreenElement) await document.exitFullscreen();
            else await document.documentElement.requestFullscreen();
        }
        catch
        {
            Announce('Fullscreen is restricted by this browser. The 3D explorer remains fully interactive.');
        }
    });
    Query('#OrbitMode').addEventListener('click', () => ConfigureExplore(false));
    Query('#ExploreMode').addEventListener('click', () => ConfigureExplore(true));
    Query('#PauseToggle').addEventListener('click', () => ConfigurePause(!Paused));
    Query('#LightingToggle').addEventListener('click', ConfigureLighting);
    Query('#StructureToggle').addEventListener('click', () =>
    {
        Architecture.RoofRoot.visible = !Architecture.RoofRoot.visible;
        Renderer.shadowMap.needsUpdate = true;
        RenderRequested = true;
        Query('#StructureToggle').classList.toggle('Active', !Architecture.RoofRoot.visible);
        Query('#StructureToggle').setAttribute('aria-pressed', String(!Architecture.RoofRoot.visible));
        Announce(Architecture.RoofRoot.visible ? 'Roof section restored.' : 'Roof section opened for overhead inspection.');
    });
    Query('#ResetView').addEventListener('click', () => ConfigureLevel(ActiveLevel));
    Query('#CaptureButton').addEventListener('click', SaveCapture);
    const Canvas = Renderer.domElement;
    Canvas.addEventListener('pointerdown', Event =>
    {
        Drag.Active = true;
        Drag.X = Event.clientX;
        Drag.Y = Event.clientY;
        Drag.Distance = 0;
        Drag.Button = Event.button;
        Transition = null;
        if (ExploreEnabled) Canvas.setPointerCapture(Event.pointerId);
    });
    Canvas.addEventListener('pointermove', Event =>
    {
        if (!Drag.Active) return;
        const X = Event.clientX - Drag.X;
        const Y = Event.clientY - Drag.Y;
        Drag.Distance += Math.abs(X) + Math.abs(Y);
        if (ExploreEnabled)
        {
            FlyAngles.y -= X * 0.003;
            FlyAngles.x = THREE.MathUtils.clamp(FlyAngles.x - Y * 0.003, -1.45, 1.45);
            Camera.quaternion.setFromEuler(FlyAngles);
            RenderRequested = true;
        }
        Drag.X = Event.clientX;
        Drag.Y = Event.clientY;
    });
    Canvas.addEventListener('pointerup', Event =>
    {
        if (Drag.Active && Drag.Distance < 5 && Drag.Button === 0) SelectAt(Event.clientX, Event.clientY);
        Drag.Active = false;
        if (Canvas.hasPointerCapture(Event.pointerId)) Canvas.releasePointerCapture(Event.pointerId);
    });
    Canvas.addEventListener('pointercancel', () => { Drag.Active = false; });
    addEventListener('pointerup', () => { Drag.Active = false; });
    addEventListener('blur', () => { Keys.clear(); Drag.Active = false; });
    addEventListener('keydown', Event =>
    {
        if (Event.target.matches('input,textarea,select,[contenteditable="true"]') || Query('#HelpDialog').open) return;
        if (Event.code === 'Space' && Event.target.closest('button,a,[role="button"]')) return;
        Keys.add(Event.code);
        if (['Space', 'ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight'].includes(Event.code)) Event.preventDefault();
        if (Event.repeat) return;
        if (Event.code === 'Space') ConfigurePause(!Paused);
        if (Event.code === 'KeyR') ConfigureLevel(ActiveLevel);
        if (Event.code === 'Escape')
        {
            ToggleEquipmentDirectory(false);
            if (ExploreEnabled) ConfigureExplore(false, false);
            Keys.clear();
        }
        if (/Digit[1-4]/.test(Event.code)) ConfigureLevel(Number(Event.code.at(-1)) - 1);
    });
    QueryAll('[data-movement]').forEach(Button =>
    {
        Button.addEventListener('pointerdown', Event =>
        {
            Event.preventDefault();
            Button.setPointerCapture(Event.pointerId);
            Keys.add(Button.dataset.movement);
            Button.classList.add('Active');
        });
        const Release = () =>
        {
            Keys.delete(Button.dataset.movement);
            Button.classList.remove('Active');
        };
        Button.addEventListener('pointerup', Release);
        Button.addEventListener('pointercancel', Release);
        Button.addEventListener('lostpointercapture', Release);
    });
    addEventListener('keyup', Event => Keys.delete(Event.code));
    addEventListener('resize', Resize);
    Canvas.addEventListener('webglcontextlost', Event =>
    {
        Event.preventDefault();
        Announce('The graphics device was reset. Reload to reinitialize the 3D facility.');
    });
}

async function Initialize()
{
    await document.fonts.load('600 16px Chakra');
    await Loading(8, 'Initializing physically based materials…');
    Scene = new THREE.Scene();
    Renderer = new THREE.WebGLRenderer({ antialias: false, powerPreference: 'high-performance', preserveDrawingBuffer: true });
    Renderer.setPixelRatio(Math.min(devicePixelRatio, 1.35));
    Renderer.setSize(innerWidth, innerHeight);
    Renderer.outputColorSpace = THREE.LinearSRGBColorSpace;
    Renderer.toneMapping = THREE.NoToneMapping;
    Renderer.shadowMap.enabled = true;
    Renderer.shadowMap.type = THREE.PCFShadowMap;
    Renderer.shadowMap.autoUpdate = false;
    Renderer.shadowMap.needsUpdate = true;
    Renderer.domElement.ariaLabel = 'Live 3D autonomous manufacturing hall';
    Renderer.domElement.tabIndex = 0;
    Viewport.append(Renderer.domElement);
    Camera = new THREE.PerspectiveCamera(51, innerWidth / innerHeight, 0.2, 300);
    Camera.position.set(...Levels[ActiveLevel].Eye);
    Controls = new OrbitControls(Camera, Renderer.domElement);
    Controls.target.set(...Levels[ActiveLevel].Target);
    Controls.enableDamping = true;
    Controls.dampingFactor = 0.075;
    Controls.minDistance = 4;
    Controls.maxDistance = 145;
    Controls.minPolarAngle = 0.08;
    Controls.maxPolarAngle = Math.PI * 0.74;
    Controls.rotateSpeed = 0.4;
    Controls.panSpeed = 0.75;
    Controls.zoomSpeed = 0.7;
    Controls.update();
    Controls.addEventListener('change', () => { RenderRequested = true; });
    const Materials = ConstructMaterials();
    await Loading(20, 'Erecting structural steel and four connected decks…');
    Architecture = ConstructArchitecture(Scene, Materials);
    await Loading(43, 'Installing electro-hydraulic lifter robots…');
    Equipment.push(ConstructHeavyRobot(Scene, Materials, [-32, 0, -28], 1, Materials.Paint));
    Equipment.push(ConstructHeavyRobot(Scene, Materials, [0, 0, -28], 2, Materials.Cream));
    Equipment.push(ConstructHeavyRobot(Scene, Materials, [33, 0, -34], 3, Materials.Teal));
    await Loading(58, 'Routing the crane, conveyors and robotic work cells…');
    Equipment.push(ConstructCrane(Scene, Materials));
    Equipment.push(ConstructPress(Scene, Materials, [-36, 0, 7], 1));
    Equipment.push(ConstructPress(Scene, Materials, [37, 0, -2], 2, 0.85));
    Equipment.push(ConstructConveyor(Scene, Materials, [-37, 0, 20], 1, 22));
    Equipment.push(ConstructConveyor(Scene, Materials, [-54, 9.1, 10], 2, 14));
    Equipment.push(ConstructRobotArm(Scene, Materials, [-16, 0.1, -22], 1, 0.4, 1.1));
    Equipment.push(ConstructRobotArm(Scene, Materials, [15, 0.1, -22], 2, Math.PI + 0.2, 1.1));
    Equipment.push(ConstructRobotArm(Scene, Materials, [-44, 0.1, -24], 3, -0.4, 1.1));
    Equipment.push(ConstructRobotArm(Scene, Materials, [45, 0.1, -29], 4, Math.PI + 0.3, 1.1));
    Equipment.push(ConstructRobotArm(Scene, Materials, [-58, 9.2, -2], 5, 0.4, 0.8));
    Equipment.push(ConstructRobotArm(Scene, Materials, [-50, 9.2, -3], 6, Math.PI, 0.8));
    Equipment.push(ConstructThermalPlant(Scene, Materials));
    Equipment.push(ConstructMachining(Scene, Materials));
    await Loading(73, 'Fitting pipework, cable runs and industrial props…');
    Props = ConstructSecondaryProps(Scene, Materials);
    ConstructMaintenance(Scene, Materials);
    Lighting = ConstructIllumination(Scene, Renderer);
    Dust = ConstructAtmosphere(Scene);
    Optics = ConstructPlantOptics(Renderer, Scene, Camera);
    await Loading(86, 'Calibrating task lighting and reflective metal…');
    ConfigureEquipmentList();
    ConfigureInput();
    ConfigureLevel(ActiveLevel, true);
    if (innerWidth < 600)
    {
        Query('#Inspector').hidden = true;
        Query('#InspectorRestore').hidden = false;
    }
    ConfigurePause(Paused);
    TickMachines(0);
    Resize();
    await Renderer.compileAsync(Scene, Camera);
    await Loading(100, 'Plant 07 ready. All machinery accounted for.');
    Optics.Render();
    Query('#LoadingScreen').classList.add('Complete');
    window.Ferro = {
        Ready: true, Scene, Camera, Renderer, Equipment, Architecture, Levels,
        SelectEquipment, ConfigureLevel, ConfigurePause, TickMachines,
        QueryViewSettled: () => !Transition && !RenderRequested && Optics.QueryReady(),
        Inspect()
        {
            return {
                Ready: true, ActiveLevel, Selected: Selected?.Token, Paused, ExploreEnabled, NightLighting,
                SimulationSeconds, TickCount, EquipmentCount: Equipment.length,
                Camera: Camera.position.toArray(), RoofVisible: Architecture.RoofRoot.visible,
                Triangles: Optics.Reading.SceneTriangles,
                RenderCalls: Optics.Reading.SceneCalls
            };
        },
        Render: () => Optics.Render()
    };
    requestAnimationFrame(Render);
}

Initialize().catch(Error =>
{
    console.error('FERRO initialization failed:', Error);
    Query('#LoadingMessage').textContent = 'The 3D renderer could not start. This level requires WebGL 2.';
    Query('#LoadingMessage').style.color = '#ed9259';
    const Retry = document.createElement('button');
    Retry.className = 'OutlineButton';
    Retry.textContent = 'Retry initialization';
    Retry.addEventListener('click', () => location.reload());
    Query('#LoadingScreen').append(Retry);
    window.Ferro = { Ready: false, Diagnostic: Error.message };
});
