/*============================================================================================================================================
                                                  ROBOTBAYKINEMATICS.JS
============================================================================================================================================*/
// True 6-DOF Articulated Industrial Robot Kinematics:
// - R1/R2 Dual-Lane Electronic Tyre Tracks (Separate Outbound Used-Tyre Drop Lane & Inbound Fresh-Tyre Supply Lane + Tyre Compound Selection)
// - R3 TIG Arc Welder, R4 Dual-Mode EV 800V Charger / Fuel Pump
// - R5 Smooth Zero-Snap Adaptive Paint Gantry, R6 Water Wash & Polisher
// - R7 Crane-Carried Humanoid (Test Battery Terminals -> Replace Engine Part -> Clean Engine Bay)

export const PaintFinishSwatches = Object.freeze([
    { id: "obsidian", label: "Obsidian",  rgb: [0.11, 0.12, 0.15] },
    { id: "ember",    label: "Ember Red", rgb: [0.78, 0.16, 0.14] },
    { id: "sapphire", label: "Sapphire",  rgb: [0.12, 0.28, 0.58] },
    { id: "emerald",  label: "Emerald",   rgb: [0.09, 0.34, 0.24] },
    { id: "copper",   label: "Copper",    rgb: [0.72, 0.38, 0.19] },
]);

export const TyreCompoundCatalog = Object.freeze([
    { id: "touring", label: "Touring Silver", rimRgb: [0.68, 0.72, 0.78], tyreRgb: [0.06, 0.065, 0.075], ledRgb: [0.20, 0.86, 0.98] },
    { id: "track",   label: "Track Gold",     rimRgb: [0.88, 0.66, 0.22], tyreRgb: [0.035, 0.04, 0.048], ledRgb: [0.98, 0.72, 0.16] },
    { id: "carbon",  label: "Aero Carbon",    rimRgb: [0.16, 0.18, 0.23], tyreRgb: [0.03, 0.035, 0.045], ledRgb: [0.35, 0.62, 1.00] },
    { id: "rally",   label: "Rally Crimson",  rimRgb: [0.84, 0.22, 0.18], tyreRgb: [0.09, 0.08, 0.075],  ledRgb: [0.98, 0.32, 0.24] },
]);

export const AxleHubCoords = Object.freeze({
    FL: [ 1.7274,  1.0475, 0.50855],
    FR: [ 1.7274, -1.0475, 0.50855],
    RL: [-1.6686,  1.0475, 0.50855],
    RR: [-1.6686, -1.0475, 0.50855],
});

// Separate Dual-Lane Electronic Tyre Track Coordinates (Outbound Return != Inbound Supply!)
export const TyreTrackCoords = Object.freeze({
    FL: {
        outDrop: [2.62, 2.22, 0.50],
        outEnd:  [3.68, 2.22, 0.50],
        inFeed:  [3.68, 3.04, 0.50],
        inPick:  [2.72, 3.04, 0.50],
    },
    RR: {
        outDrop: [-2.56, -2.22, 0.50],
        outEnd:  [-3.62, -2.22, 0.50],
        inFeed:  [-3.62, -3.04, 0.50],
        inPick:  [-2.66, -3.04, 0.50],
    },
});

export const PartsStationCoords = Object.freeze({
    baySlot:   [2.05,  0.00, 1.04],
    freshTray: [3.38, -0.56, 1.12],
    usedBin:   [3.38,  0.56, 1.12],
});

// Accurate 2-Box Stepped Vehicle Safety Hull matching ControlVehicleBody silhouette:
const VehicleHullBoxes = Object.freeze([
    { minX: -3.14, maxX: 3.14, minY: -1.27, maxY: 1.27, minZ: 0.08, maxZ: 1.16 },
    { minX: -1.35, maxX: 1.15, minY: -1.02, maxY: 1.02, minZ: 1.10, maxZ: 1.77 },
]);

function clamp(v, lo, hi) { return v < lo ? lo : (v > hi ? hi : v); }
function smoothstep01(t) { const x = clamp(t, 0, 1); return x * x * (3 - 2 * x); }
function mix3(a, b, t) { return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]; }
function norm3(v) { const l = Math.hypot(v[0], v[1], v[2]) || 1; return [v[0] / l, v[1] / l, v[2] / l]; }

function wrapAngleDelta(target, current)
{
    let d = (target - current) % (Math.PI * 2);
    if (d > Math.PI) d -= Math.PI * 2;
    if (d < -Math.PI) d += Math.PI * 2;
    return d;
}

export function getVehicleRoofZ(x, y)
{
    let centerZ = 1.15;
    if (x < -1.95)      centerZ = 1.20 + Math.max(0, x + 3.0) * 0.04;
    else if (x < -1.05) centerZ = 1.24 + smoothstep01((x + 1.95) / 0.90) * 0.54;
    else if (x < 0.85)  centerZ = 1.78;
    else if (x < 1.85)  centerZ = 1.78 - smoothstep01((x - 0.85) / 1.00) * 0.62;
    else                centerZ = 1.16 - Math.max(0, x - 1.85) * 0.02;

    const lateralCurve = Math.min(0.14, (y * y) * 0.08);
    return centerZ - lateralCurve;
}

export function getVehicleHalfWidth(x)
{
    if (Math.abs(x) > 2.8) return 1.18;
    return 1.25;
}

function distSqPointToSegment(p, a, b)
{
    const abx = b[0] - a[0], aby = b[1] - a[1], abz = b[2] - a[2];
    const lenSq = abx * abx + aby * aby + abz * abz;
    if (lenSq < 1e-6) return (p[0] - a[0]) ** 2 + (p[1] - a[1]) ** 2 + (p[2] - a[2]) ** 2;
    const t = clamp(((p[0] - a[0]) * abx + (p[1] - a[1]) * aby + (p[2] - a[2]) * abz) / lenSq, 0, 1);
    const qx = a[0] + abx * t, qy = a[1] + aby * t, qz = a[2] + abz * t;
    return (p[0] - qx) ** 2 + (p[1] - qy) ** 2 + (p[2] - qz) ** 2;
}

function signedDistancePointToBox(pt, box)
{
    const dx = Math.max(box.minX - pt[0], 0, pt[0] - box.maxX);
    const dy = Math.max(box.minY - pt[1], 0, pt[1] - box.maxY);
    const dz = Math.max(box.minZ - pt[2], 0, pt[2] - box.maxZ);
    if (dx > 0 || dy > 0 || dz > 0) return Math.hypot(dx, dy, dz);
    return -Math.min(pt[0] - box.minX, box.maxX - pt[0], pt[1] - box.minY, box.maxY - pt[1], pt[2] - box.minZ, box.maxZ - pt[2]);
}

function pushPointOutsideBox(pt, box, margin)
{
    const ex = {
        minX: box.minX - margin, maxX: box.maxX + margin,
        minY: box.minY - margin, maxY: box.maxY + margin,
        minZ: box.minZ - margin, maxZ: box.maxZ + margin,
    };
    if (pt[0] > ex.minX && pt[0] < ex.maxX && pt[1] > ex.minY && pt[1] < ex.maxY && pt[2] > ex.minZ && pt[2] < ex.maxZ)
    {
        const dMinX = pt[0] - ex.minX, dMaxX = ex.maxX - pt[0];
        const dMinY = pt[1] - ex.minY, dMaxY = ex.maxY - pt[1];
        const dMaxZ = ex.maxZ - pt[2];
        const m = Math.min(dMinX, dMaxX, dMinY, dMaxY, dMaxZ);
        if (m === dMinX) pt[0] = ex.minX;
        else if (m === dMaxX) pt[0] = ex.maxX;
        else if (m === dMinY) pt[1] = ex.minY;
        else if (m === dMaxY) pt[1] = ex.maxY;
        else pt[2] = ex.maxZ;
    }
    if (pt[2] < 0.24) pt[2] = 0.24;
}

function signedDistanceToVehicleHull(pt, liftZ = 0.0)
{
    let minD = 999.0;
    for (const box of VehicleHullBoxes)
    {
        const shifted = { minX: box.minX, maxX: box.maxX, minY: box.minY, maxY: box.maxY, minZ: box.minZ + liftZ, maxZ: box.maxZ + liftZ };
        const d = signedDistancePointToBox(pt, shifted);
        if (d < minD) minD = d;
    }
    return minD;
}

function pushPointOutsideVehicleHull(pt, margin, liftZ = 0.0)
{
    for (const box of VehicleHullBoxes)
    {
        const shifted = { minX: box.minX, maxX: box.maxX, minY: box.minY, maxY: box.maxY, minZ: box.minZ + liftZ, maxZ: box.maxZ + liftZ };
        pushPointOutsideBox(pt, shifted, margin);
    }
}

export class RobotBayKinematics
{
    constructor()
    {
        this.elapsedSec = 0.0;
        this.autoSequence = true;
        this.selectedRobotId = "r1";
        this.collisionCount = 0;
        this.minClearanceM = 0.42;

        // Player-selectable Tyre Compound & Fuel/Charge Mode
        this.tyreTypeIndex = 1; // Default Track Gold so swap contrast is dramatic
        this.r4Mode = "ev";     // "ev" = 800V Fast-Charge | "fuel" = Automatic Fuel Pump

        this.paintIndex = 1;
        this.prevPaintRgb = [...PaintFinishSwatches[0].rgb];
        this.targetPaintRgb = [...PaintFinishSwatches[1].rgb];
        this.paintSweepX = -3.2;

        this.fuelPct = 42.0;
        this.repairPct = 68.0;
        this.polishPct = 35.0;
        this.hoodOpen01 = 1.0;

        // Hydraulic Chassis Lift / Jack Machine (raises car 0.34m off bay floor so tyres clear safely!)
        this.liftEnabled = true;
        this.maxLiftZ = 0.34;
        this.vehicleLiftZ = 0.34;

        // Distinct Mounted/Old wheel (A) vs Fresh Track-Fed wheel (B) for FL & RR
        this.flWheelA = { pos: [AxleHubCoords.FL[0], AxleHubCoords.FL[1], AxleHubCoords.FL[2] + this.vehicleLiftZ] };
        this.flWheelB = { pos: [...TyreTrackCoords.FL.inPick] };
        this.rrWheelA = { pos: [AxleHubCoords.RR[0], AxleHubCoords.RR[1], AxleHubCoords.RR[2] + this.vehicleLiftZ] };
        this.rrWheelB = { pos: [...TyreTrackCoords.RR.inPick] };
        this.flSwappedParity = 0;
        this.rrSwappedParity = 0;

        // R7 Engine-Bay Parts Replacement state
        this.r7OldPartPos = [...PartsStationCoords.baySlot];
        this.r7NewPartPos = [...PartsStationCoords.freshTray];
        this.r7PartSwapped = false;
        this.r7PhaseKind = "battery"; // "battery" | "parts" | "clean"

        this.particles = [];
        this.gantrySmooth = { x: -2.60, y: 0.0, z: getVehicleRoofZ(-2.60, 0) + 0.56, aim: [0, 0, -1] };

        this.robots = [
            {
                id: "r1", code: "R1", title: "Tyre Switch FL",
                role: "Front-Left Electronic Track Swap", equipment: "Impact Drill + Dual-Lane Track",
                type: "pedestal", brandCol: [0.95, 0.45, 0.06], accent: [0.96, 0.62, 0.14],
                basePos: [1.73, 2.68, 0.0], shoulderZ: 0.78, shoulderOffset: 0.16, lenUpper: 1.24, lenFore: 1.14,
                parkTarget: [1.73, 2.12, 1.32], toolDir: [0, -1, 0],
                j1Yaw: -Math.PI * 0.5, j2Pitch: 1.0, j3Pitch: -1.1,
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Unbolting Old FL",
                joints: [[1.73, 2.68, 0.78], [1.73, 2.4, 1.6], [1.73, 1.8, 1.0], [1.73, 1.45, 0.6]],
            },
            {
                id: "r2", code: "R2", title: "Tyre Switch RR",
                role: "Rear-Right Electronic Track Swap", equipment: "Impact Drill + Dual-Lane Track",
                type: "pedestal", brandCol: [0.95, 0.45, 0.06], accent: [0.96, 0.62, 0.14],
                basePos: [-1.67, -2.68, 0.0], shoulderZ: 0.78, shoulderOffset: 0.16, lenUpper: 1.24, lenFore: 1.14,
                parkTarget: [-1.67, -2.12, 1.32], toolDir: [0, 1, 0],
                j1Yaw: Math.PI * 0.5, j2Pitch: 1.0, j3Pitch: -1.1,
                enabled: true, speedMult: 1.0, cycleTime: 4.5, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Loading Fresh Tyre",
                joints: [[-1.67, -2.68, 0.78], [-1.67, -2.4, 1.6], [-1.67, -1.8, 1.0], [-1.67, -1.45, 0.6]],
            },
            {
                id: "r3", code: "R3", title: "Arc Welder",
                role: "Chassis & Sill Repair", equipment: "TIG Arc Welding Torch",
                type: "pedestal", brandCol: [0.16, 0.52, 0.88], accent: [0.28, 0.78, 1.0],
                basePos: [1.10, -2.68, 0.0], shoulderZ: 0.80, shoulderOffset: 0.16, lenUpper: 1.26, lenFore: 1.16,
                parkTarget: [1.10, -2.12, 1.48], toolDir: [0, 1, -0.25],
                j1Yaw: Math.PI * 0.5, j2Pitch: 1.0, j3Pitch: -1.1,
                enabled: true, speedMult: 1.0, cycleTime: 0.6, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Arc Welding Sill",
                joints: [[1.10, -2.68, 0.80], [1.10, -2.3, 1.7], [0.95, -1.7, 1.1], [0.85, -1.40, 0.72]],
            },
            {
                id: "r4", code: "R4", title: "Fuel / Charge",
                role: "Dual EV Charge / Fuel Pump", equipment: "800V Cryo CCS / Fuel Nozzle",
                type: "pedestal", brandCol: [0.12, 0.68, 0.48], accent: [0.18, 0.88, 0.62],
                basePos: [-1.65, 2.68, 0.0], shoulderZ: 0.80, shoulderOffset: 0.16, lenUpper: 1.22, lenFore: 1.12,
                parkTarget: [-1.65, 2.12, 1.42], toolDir: [0, -1, -0.15],
                j1Yaw: -Math.PI * 0.5, j2Pitch: 1.0, j3Pitch: -1.1,
                enabled: true, speedMult: 1.0, cycleTime: 0.4, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "EV Fast-Charging",
                joints: [[-1.65, 2.68, 0.80], [-1.65, 2.3, 1.7], [-1.60, 1.8, 1.2], [-1.52, 1.42, 1.02]],
            },
            {
                id: "r5", code: "R5", title: "Paint Gantry",
                role: "Smooth Height/Width Paint", equipment: "Rotating HVLP Atomizer",
                type: "gantry", brandCol: [0.82, 0.24, 0.34], accent: [0.94, 0.34, 0.44],
                basePos: [0.0, 0.0, 3.15],
                parkTarget: [-2.8, 0.0, 2.55], toolDir: [0, 0, -1],
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Top Coat Pass",
                joints: [[-2.6, 0, 3.15], [-2.6, 0, 3.08], [-2.6, 0, 2.15], [-2.6, 0, 1.92]],
            },
            {
                id: "r6", code: "R6", title: "Water Polish",
                role: "High-Gloss Wash & Buff", equipment: "Rotary Buffer + Water Jet",
                type: "pedestal", brandCol: [0.14, 0.64, 0.82], accent: [0.32, 0.86, 0.98],
                basePos: [0.05, 2.68, 0.0], shoulderZ: 0.80, shoulderOffset: 0.16, lenUpper: 1.28, lenFore: 1.18,
                parkTarget: [0.05, 2.12, 1.52], toolDir: [0, -1, -0.35],
                j1Yaw: -Math.PI * 0.5, j2Pitch: 1.0, j3Pitch: -1.1,
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Water Pressure Rinse",
                joints: [[0.05, 2.68, 0.80], [0.05, 2.2, 1.8], [0.05, 1.65, 1.4], [0.05, 1.38, 1.12]],
            },
            {
                id: "r7", code: "R7", title: "Engine Humanoid",
                role: "Battery Test, Parts & Clean", equipment: "Multimeter + Part Gripper + Vapor",
                type: "craneHumanoid", brandCol: [0.88, 0.60, 0.12], accent: [0.22, 0.92, 0.88],
                basePos: [4.25, 0.0, 0.0],
                parkTarget: [3.75, 0.0, 1.95], toolDir: [-1, 0, -0.5],
                j1Yaw: Math.PI, j2Pitch: 0.0, j3Pitch: 0.0,
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Testing Battery Terminals",
                joints: [[4.25, 0, 2.25], [3.55, 0, 2.65], [2.85, 0, 2.25], [2.78, 0, 1.72]],
                humanoid: {
                    torsoPos: [2.78, 0.0, 1.72],
                    headYaw: 0.0, headPitch: 0.55,
                    leftArm: [[2.72, 0.22, 1.80], [2.52, 0.26, 1.56], [2.32, 0.16, 1.24]],
                    rightArm: [[2.72, -0.22, 1.80], [2.52, -0.26, 1.56], [2.32, -0.16, 1.24]],
                    scanTarget: [2.20, 0.0, 1.02],
                    activeCheckIndex: 0,
                    pulse01: 0.0,
                },
            },
        ];
    }

    getRobot(id) { return this.robots.find((r) => r.id === id) ?? this.robots[0]; }
    getSelectedTyreCompound() { return TyreCompoundCatalog[this.tyreTypeIndex % TyreCompoundCatalog.length]; }

    setRobotEnabled(id, enabled)
    {
        const r = this.getRobot(id);
        r.enabled = !!enabled;
        if (!r.enabled) r.statusText = "Parked";
    }

    triggerRobotCycle(id)
    {
        const r = this.getRobot(id);
        r.enabled = true;
        r.cycleTime = 0.0;
        if (id === "r5") this.paintSweepX = -3.2;
    }

    selectTyreCompound(idx)
    {
        this.tyreTypeIndex = ((idx % TyreCompoundCatalog.length) + TyreCompoundCatalog.length) % TyreCompoundCatalog.length;
        // Restart R1/R2 smoothly to feed & mount the newly requested tyre type from the Inbound track
        for (const id of ["r1", "r2"])
        {
            const r = this.getRobot(id);
            r.enabled = true;
        }
    }

    setR4Mode(mode)
    {
        this.r4Mode = (mode === "fuel") ? "fuel" : "ev";
        const r4 = this.getRobot("r4");
        if (this.r4Mode === "fuel")
        {
            r4.brandCol = [0.85, 0.44, 0.10];
            r4.accent   = [0.98, 0.62, 0.18];
            r4.equipment = "Automated Fuel Pump Nozzle";
        }
        else
        {
            r4.brandCol = [0.12, 0.68, 0.48];
            r4.accent   = [0.18, 0.88, 0.62];
            r4.equipment = "800V Cryo CCS Fast-Charger";
        }
    }

    selectPaintSwatch(idx)
    {
        const next = PaintFinishSwatches[idx % PaintFinishSwatches.length];
        this.prevPaintRgb = [...this.targetPaintRgb];
        this.paintIndex = idx % PaintFinishSwatches.length;
        this.targetPaintRgb = [...next.rgb];
        this.paintSweepX = -3.2;
        const r5 = this.getRobot("r5");
        r5.accent = [...next.rgb];
        r5.enabled = true;
        r5.cycleTime = 0.0;
    }

    setLiftEnabled(enabled)
    {
        this.liftEnabled = !!enabled;
    }

    setAllEnabled(enabled)
    {
        for (const r of this.robots)
        {
            r.enabled = enabled;
            if (!enabled) r.statusText = "Parked";
        }
    }

    _solveArticulatedPedestal(robot, wristTarget, toolTipTarget, dt)
    {
        const liftZ = this.vehicleLiftZ;
        const bx = robot.basePos[0], by = robot.basePos[1], sz = robot.shoulderZ;
        const safeWrist = [...wristTarget];
        pushPointOutsideVehicleHull(safeWrist, 0.14, liftZ);

        const desiredYaw = Math.atan2(safeWrist[1] - by, safeWrist[0] - bx);
        const yawDelta = wrapAngleDelta(desiredYaw, robot.j1Yaw);
        const maxTurn = 3.2 * dt * Math.max(0.7, robot.speedMult);
        robot.j1Yaw += clamp(yawDelta, -maxTurn, maxTurn);

        const ux = Math.cos(robot.j1Yaw), uy = Math.sin(robot.j1Yaw);
        const shoulderJoint = [
            bx + ux * robot.shoulderOffset,
            by + uy * robot.shoulderOffset,
            sz,
        ];

        const dx = safeWrist[0] - shoulderJoint[0];
        const dy = safeWrist[1] - shoulderJoint[1];
        const horiz = Math.max(0.15, dx * ux + dy * uy);
        const dz = safeWrist[2] - sz;

        const L1 = robot.lenUpper, L2 = robot.lenFore;
        const reach = clamp(Math.hypot(horiz, dz), 0.35, L1 + L2 - 0.04);
        const baseAngle = Math.atan2(dz, horiz);
        const cosAlpha = clamp((L1 * L1 + reach * reach - L2 * L2) / (2 * L1 * reach), -0.98, 0.98);
        const targetJ2 = baseAngle + Math.acos(cosAlpha);
        const cosBeta = clamp((L1 * L1 + L2 * L2 - reach * reach) / (2 * L1 * L2), -0.98, 0.98);
        const targetJ3 = targetJ2 - (Math.PI - Math.acos(cosBeta));

        const blend = 1.0 - Math.exp(-dt * 9.5);
        robot.j2Pitch += (targetJ2 - robot.j2Pitch) * blend;
        robot.j3Pitch += (targetJ3 - robot.j3Pitch) * blend;

        const elHoriz = Math.cos(robot.j2Pitch) * L1;
        const elZ = sz + Math.sin(robot.j2Pitch) * L1;
        const elbowJoint = [shoulderJoint[0] + ux * elHoriz, shoulderJoint[1] + uy * elHoriz, elZ];
        pushPointOutsideVehicleHull(elbowJoint, 0.14, liftZ);

        const wrHoriz = elHoriz + Math.cos(robot.j3Pitch) * L2;
        const wrZ = elZ + Math.sin(robot.j3Pitch) * L2;
        const wristJoint = [shoulderJoint[0] + ux * wrHoriz, shoulderJoint[1] + uy * wrHoriz, wrZ];
        pushPointOutsideVehicleHull(wristJoint, 0.12, liftZ);

        const tipSafe = [...toolTipTarget];
        pushPointOutsideVehicleHull(tipSafe, 0.09, liftZ);

        robot.joints = [shoulderJoint, elbowJoint, wristJoint, tipSafe];
        robot.toolDir = norm3([tipSafe[0] - wristJoint[0], tipSafe[1] - wristJoint[1], tipSafe[2] - wristJoint[2]]);
    }

    // Dual-Lane Electronic Conveyor Tyre Swap:
    // Old wheel goes to Outbound Drop Lane (and glides away down the conveyor!),
    // Fresh wheel feeds forward along the SEPARATE Inbound Supply Lane!
    _solveTyreSwapper(robot, hubPos, track, sideSign, wheelA, wheelB, dt)
    {
        const prevCycle = robot.cycleTime;
        robot.cycleTime = (robot.cycleTime + dt * robot.speedMult) % 12.0;
        const t = robot.cycleTime;
        if (t < prevCycle)
        {
            if (robot.id === "r1") this.flSwappedParity = 1 - this.flSwappedParity;
            else this.rrSwappedParity = 1 - this.rrSwappedParity;
        }

        const mountedWheel  = (robot.id === "r1" ? this.flSwappedParity : this.rrSwappedParity) === 0 ? wheelA : wheelB;
        const freshWheel    = (robot.id === "r1" ? this.flSwappedParity : this.rrSwappedParity) === 0 ? wheelB : wheelA;

        const hubDock    = [hubPos[0], hubPos[1] + sideSign * 0.25, hubPos[2]];
        const hubPullOut = [hubPos[0], hubPos[1] + sideSign * 0.68, hubPos[2] + 0.06];
        const midOutArc  = [hubPos[0] + (track.outDrop[0] - hubPos[0]) * 0.45, sideSign * 1.98, 0.96];
        const dropStage  = [track.outDrop[0], track.outDrop[1], track.outDrop[2] + 0.22];
        const midInArc   = [hubPos[0] + (track.inPick[0] - hubPos[0]) * 0.45, sideSign * 2.25, 1.02];

        if (t < 2.0)
        {
            // Phase 1: Unbolt mounted wheel; fresh wheel glides onto Inbound Pickup Dock!
            const u = smoothstep01(t / 1.0);
            const tip = mix3([hubPos[0], hubPos[1] + sideSign * 0.72, 0.96], [hubDock[0], hubDock[1] + sideSign * 0.15, hubDock[2]], u);
            this._solveArticulatedPedestal(robot, [tip[0], tip[1] + sideSign * 0.34, tip[2] + 0.08], tip, dt);
            mountedWheel.pos = [...hubPos];
            freshWheel.pos   = mix3(track.inFeed, track.inPick, smoothstep01(t / 1.8));
            robot.toolSpinRad += dt * 36.0;
            robot.toolPower = t > 0.6 ? 1.0 : 0.25;
            robot.statusText = `Unbolting Old ${robot.id === "r1" ? "FL" : "RR"}`;
        }
        else if (t < 4.8)
        {
            // Phase 2: Carry old wheel to the Outbound Return Track (distinct from Inbound!)
            const u = (t - 2.0) / 2.8;
            let wPos;
            if (u < 0.28) wPos = mix3(hubPos, hubPullOut, smoothstep01(u / 0.28));
            else if (u < 0.68) wPos = mix3(hubPullOut, midOutArc, smoothstep01((u - 0.28) / 0.40));
            else wPos = mix3(midOutArc, dropStage, smoothstep01((u - 0.68) / 0.32));

            mountedWheel.pos = wPos;
            freshWheel.pos   = [...track.inPick];
            const tip = [wPos[0], wPos[1] + sideSign * 0.20, wPos[2]];
            this._solveArticulatedPedestal(robot, [tip[0], tip[1] + sideSign * 0.34, tip[2] + 0.10], tip, dt);
            robot.toolPower = 0.45;
            robot.statusText = "Placing on Outbound Track";
        }
        else if (t < 6.4)
        {
            // Phase 3: Drop old wheel onto Outbound Track -> Conveyor conveys old wheel away while turret turns to Inbound Supply Lane!
            const u = smoothstep01((t - 4.8) / 1.6);
            mountedWheel.pos = mix3(dropStage, track.outDrop, clamp(u * 2.0, 0, 1));
            if (u > 0.5) mountedWheel.pos = mix3(track.outDrop, track.outEnd, smoothstep01((u - 0.5) * 2.0));
            freshWheel.pos = [...track.inPick];

            const releaseTip = [track.outDrop[0], track.outDrop[1] - sideSign * 0.12, track.outDrop[2] + 0.28];
            const pickTip    = [track.inPick[0], track.inPick[1] - sideSign * 0.20, track.inPick[2] + 0.12];
            const tip = mix3(releaseTip, pickTip, u);
            this._solveArticulatedPedestal(robot, [tip[0], tip[1] - sideSign * 0.24, tip[2] + 0.34], tip, dt);
            robot.toolPower = 0.35;
            robot.statusText = `Gripping ${this.getSelectedTyreCompound().label}`;
        }
        else if (t < 9.6)
        {
            // Phase 4: Swing fresh selected wheel from Inbound Supply Lane onto axle hub; old wheel clears down Outbound track
            const u = (t - 6.4) / 3.2;
            let wPos;
            if (u < 0.32) wPos = mix3(track.inPick, midInArc, smoothstep01(u / 0.32));
            else if (u < 0.72) wPos = mix3(midInArc, hubPullOut, smoothstep01((u - 0.32) / 0.40));
            else wPos = mix3(hubPullOut, hubPos, smoothstep01((u - 0.72) / 0.28));

            mountedWheel.pos = [...track.outEnd];
            freshWheel.pos   = wPos;
            const tip = [wPos[0], wPos[1] + sideSign * 0.20, wPos[2]];
            this._solveArticulatedPedestal(robot, [tip[0], tip[1] + sideSign * 0.34, tip[2] + 0.10], tip, dt);
            robot.toolPower = 0.55;
            robot.statusText = "Mounting New Tyre";
        }
        else
        {
            // Phase 5: Torque 140Nm lugs while Outbound track clears old tyre & queues next wheel
            mountedWheel.pos = [...track.outEnd];
            freshWheel.pos   = [...hubPos];
            const lugAngle = ((t - 9.6) / 2.4) * Math.PI * 2;
            const tip = [hubPos[0] + Math.cos(lugAngle) * 0.08, hubPos[1] + sideSign * 0.34, hubPos[2] + Math.sin(lugAngle) * 0.08];
            this._solveArticulatedPedestal(robot, [tip[0], tip[1] + sideSign * 0.34, tip[2] + 0.06], tip, dt);
            robot.toolSpinRad += dt * 42.0;
            robot.toolPower = 1.0;
            robot.statusText = "Torquing Lugs 140Nm";
        }
    }

    _updateRobotTrajectories(dt)
    {
        const liftZ = this.vehicleLiftZ;
        const flHub = [AxleHubCoords.FL[0], AxleHubCoords.FL[1], AxleHubCoords.FL[2] + liftZ];
        const rrHub = [AxleHubCoords.RR[0], AxleHubCoords.RR[1], AxleHubCoords.RR[2] + liftZ];

        // R1 & R2: Dual-Lane Electronic Tyre Switchers (hubs raised by hydraulic chassis jack liftZ!)
        const r1 = this.getRobot("r1");
        if (r1.enabled) this._solveTyreSwapper(r1, flHub, TyreTrackCoords.FL, 1.0, this.flWheelA, this.flWheelB, dt);
        else { r1.toolPower = 0.0; this._solveArticulatedPedestal(r1, [1.73, 2.28, 1.32], r1.parkTarget, dt); }

        const r2 = this.getRobot("r2");
        if (r2.enabled) this._solveTyreSwapper(r2, rrHub, TyreTrackCoords.RR, -1.0, this.rrWheelA, this.rrWheelB, dt);
        else { r2.toolPower = 0.0; this._solveArticulatedPedestal(r2, [-1.67, -2.28, 1.32], r2.parkTarget, dt); }

        // R3: TIG Arc Welder
        const r3 = this.getRobot("r3");
        if (r3.enabled)
        {
            r3.cycleTime = (r3.cycleTime + dt * r3.speedMult) % 6.0;
            const u = 0.5 + 0.5 * Math.sin(r3.cycleTime * Math.PI * 0.65);
            const tip = [0.25 + u * 1.15, -1.39, 0.52 + liftZ + Math.sin(u * Math.PI) * 0.08];
            this._solveArticulatedPedestal(r3, [tip[0] + 0.04, tip[1] - 0.36, tip[2] + 0.08], tip, dt);
            r3.toolPower = 0.72 + 0.28 * Math.sin(this.elapsedSec * 28.0);
            r3.statusText = "Arc Welding Sill";
            this.repairPct = Math.min(100, this.repairPct + dt * 4.5);
            if (this.repairPct >= 100 && this.autoSequence) this.repairPct = 22.0;

            if (Math.random() < 0.78)
            {
                this.particles.push({
                    pos: [tip[0], tip[1] + 0.04, tip[2]],
                    vel: [(Math.random() - 0.5) * 1.5, -0.4 - Math.random() * 1.3, 0.4 + Math.random() * 1.3],
                    col: [0.45, 0.85, 1.0], life: 0.0, maxLife: 0.32 + Math.random() * 0.22, size: 0.025,
                });
            }
        }
        else
        {
            r3.toolPower = 0.0;
            this._solveArticulatedPedestal(r3, [1.10, -2.28, 1.48], r3.parkTarget, dt);
        }

        // R4: Dual-Mode Fuel Pump OR 800V Fast-Charger Arm
        const r4 = this.getRobot("r4");
        if (r4.enabled)
        {
            r4.cycleTime = (r4.cycleTime + dt * r4.speedMult) % 8.0;
            const isFuel = this.r4Mode === "fuel";
            const dockTip = [-1.62, 1.38, 1.08 + liftZ];
            const hoverTip = [-1.68, 1.82, 1.24 + liftZ];
            let tip = dockTip;
            if (r4.cycleTime < 1.5)
            {
                tip = mix3(hoverTip, dockTip, smoothstep01(r4.cycleTime / 1.5));
                r4.toolPower = 0.25;
                r4.statusText = isFuel ? "Aligning Fuel Flap" : "Aligning CCS2 Port";
            }
            else if (r4.cycleTime < 6.5)
            {
                tip = dockTip;
                r4.toolPower = 1.0;
                this.fuelPct = Math.min(100, this.fuelPct + dt * 8.5);
                if (this.fuelPct >= 99.5 && this.autoSequence) this.fuelPct = 24.0;
                r4.statusText = isFuel ? `Fueling ${Math.round(this.fuelPct)}%` : `800V Charging ${Math.round(this.fuelPct)}%`;
                if (Math.random() < 0.42)
                {
                    this.particles.push({
                        pos: [tip[0], tip[1] + 0.10, tip[2]],
                        vel: [(Math.random() - 0.5) * 0.16, -0.65, (Math.random() - 0.5) * 0.16],
                        col: isFuel ? [0.98, 0.68, 0.18] : [0.18, 0.92, 0.68],
                        life: 0.0, maxLife: 0.36, size: 0.025,
                    });
                }
            }
            else
            {
                tip = mix3(dockTip, hoverTip, smoothstep01((r4.cycleTime - 6.5) / 1.5));
                r4.toolPower = 0.15;
                r4.statusText = isFuel ? "Retracting Fuel Nozzle" : "Unlocking Charge Port";
            }
            this._solveArticulatedPedestal(r4, [tip[0] - 0.08, tip[1] + 0.36, tip[2] + 0.14], tip, dt);
        }
        else
        {
            r4.toolPower = 0.0;
            this._solveArticulatedPedestal(r4, [-1.65, 2.28, 1.44], r4.parkTarget, dt);
        }

        // R5: ZERO-SNAP Continuous C1 Trajectory Paint Gantry
        const r5 = this.getRobot("r5");
        if (r5.enabled)
        {
            const totalLoop = 18.4;
            r5.cycleTime = (r5.cycleTime + dt * r5.speedMult) % totalLoop;
            const t = r5.cycleTime;
            let tx = 0, ty = 0, tz = 2.15 + liftZ, tAim = [0, 0, -1], spraying = false;

            if (t < 4.2)
            {
                const u = smoothstep01(t / 4.2);
                tx = -2.60 + u * 5.20;
                ty = Math.sin(u * Math.PI * 5.0) * (getVehicleHalfWidth(tx) * 0.58);
                tz = getVehicleRoofZ(tx, ty) + liftZ + 0.54;
                tAim = norm3([0.0, -ty * 0.16, -1.0]);
                spraying = true;
                r5.statusText = `Top Coat (${tz.toFixed(2)}m Z)`;
                this.paintSweepX = tx + 0.32;
            }
            else if (t < 6.0)
            {
                const u = smoothstep01((t - 4.2) / 1.8);
                const startY = Math.sin(Math.PI * 5.0) * (getVehicleHalfWidth(2.60) * 0.58);
                const endY = getVehicleHalfWidth(2.40) + 0.48;
                tx = mix3([2.60, 0, 0], [2.40, 0, 0], u)[0];
                ty = startY + (endY - startY) * u;
                tz = (getVehicleRoofZ(2.60, 0) + liftZ + 0.54) * (1 - u) + (1.36 + liftZ) * u + Math.sin(u * Math.PI) * 0.38;
                tAim = norm3([0.0, -u, -(1.0 - 0.88 * u)]);
                r5.statusText = "Rotating to Left Side";
            }
            else if (t < 9.6)
            {
                const u = smoothstep01((t - 6.0) / 3.6);
                tx = 2.40 - u * 4.80;
                ty = getVehicleHalfWidth(tx) + 0.48;
                const dipToLower = smoothstep01((1.25 - tx) / 1.90);
                tz = (1.36 * (1 - dipToLower) + 0.72 * dipToLower) + liftZ + Math.sin(u * Math.PI * 4.0) * 0.04;
                tAim = norm3([0.0, -1.0, -0.10]);
                spraying = true;
                r5.statusText = "Painting Left Side";
                this.paintSweepX = Math.max(this.paintSweepX, 3.2);
            }
            else if (t < 12.6)
            {
                const u = smoothstep01((t - 9.6) / 3.0);
                tx = -2.40;
                const leftY = getVehicleHalfWidth(-2.40) + 0.48;
                const rightY = -(getVehicleHalfWidth(-2.40) + 0.48);
                ty = leftY + (rightY - leftY) * u;
                tz = (0.72 * (1 - u) + 1.06 * u) + liftZ + Math.pow(Math.sin(u * Math.PI), 0.68) * 1.38;
                const yawRoll = -1.0 + u * 2.0;
                tAim = norm3([0.0, yawRoll, -0.22 - Math.sin(u * Math.PI) * 0.78]);
                r5.statusText = "Crossing Over Roof";
            }
            else if (t < 15.6)
            {
                const u = smoothstep01((t - 12.6) / 3.0);
                tx = -2.40 + u * 4.80;
                ty = -(getVehicleHalfWidth(tx) + 0.48);
                tz = 1.06 + liftZ + Math.sin(u * Math.PI * 4.0) * 0.06;
                tAim = norm3([0.0, 1.0, -0.14]);
                spraying = true;
                r5.statusText = "Painting Right Side";
            }
            else
            {
                const u = smoothstep01((t - 15.6) / 2.8);
                const startY = -(getVehicleHalfWidth(2.40) + 0.48);
                tx = 2.40 + (-2.60 - 2.40) * u;
                ty = startY * (1.0 - u);
                const endZ = getVehicleRoofZ(-2.60, 0) + liftZ + 0.54;
                tz = (1.06 + liftZ) * (1 - u) + endZ * u + Math.sin(u * Math.PI) * 1.15;
                tAim = norm3([0.0, 1.0 - u, -0.18 - 0.82 * u]);
                r5.statusText = "Returning Overhead";
            }

            const sBlend = 1.0 - Math.exp(-dt * 9.0);
            this.gantrySmooth.x += (tx - this.gantrySmooth.x) * sBlend;
            this.gantrySmooth.y += (ty - this.gantrySmooth.y) * sBlend;
            this.gantrySmooth.z += (tz - this.gantrySmooth.z) * sBlend;
            this.gantrySmooth.aim = norm3(mix3(this.gantrySmooth.aim, tAim, sBlend));

            const gx = this.gantrySmooth.x, gy = this.gantrySmooth.y, gz = this.gantrySmooth.z;
            const aim = this.gantrySmooth.aim;
            const bridge = [gx, 0.0, 3.15];
            const carriage = [gx, gy, 3.08];
            const wrist = [gx, gy, gz];
            const tip = [wrist[0] + aim[0] * 0.24, wrist[1] + aim[1] * 0.24, wrist[2] + aim[2] * 0.24];
            pushPointOutsideVehicleHull(wrist, 0.16, liftZ);
            pushPointOutsideVehicleHull(tip, 0.12, liftZ);
            r5.joints = [bridge, carriage, wrist, tip];
            r5.toolDir = aim;
            r5.toolPower = spraying ? 1.0 : 0.15;

            if (spraying)
            {
                for (let s = 0; s < 2; s++)
                {
                    this.particles.push({
                        pos: [tip[0], tip[1], tip[2]],
                        vel: [
                            aim[0] * 1.9 + (Math.random() - 0.5) * 0.45,
                            aim[1] * 1.9 + (Math.random() - 0.5) * 0.45,
                            aim[2] * 1.9 + (Math.random() - 0.5) * 0.32,
                        ],
                        col: [...this.targetPaintRgb], life: 0.0, maxLife: 0.42, size: 0.045,
                    });
                }
            }
        }
        else
        {
            r5.toolPower = 0.0;
            const park = [-2.8, 0.0, 2.55];
            r5.joints = [[park[0], 0, 3.15], [park[0], 0, 3.08], park, [park[0], 0, 2.35]];
        }

        // R6: Water Pressure Wash & Rotary Polisher
        const r6 = this.getRobot("r6");
        if (r6.enabled)
        {
            r6.cycleTime = (r6.cycleTime + dt * r6.speedMult) % 8.0;
            const t = r6.cycleTime;
            const px = -0.35 + Math.sin(t * 1.3) * 0.55;
            const isWashing = t < 3.8;
            const tip = isWashing
                ? [px, 1.36, 1.38 + liftZ + Math.cos(t * 2.2) * 0.06]
                : [px, 1.32, 1.34 + liftZ + Math.sin(t * 2.8) * 0.06];
            this._solveArticulatedPedestal(r6, [tip[0], tip[1] + 0.36, tip[2] + 0.18], tip, dt);
            r6.toolSpinRad += dt * (isWashing ? 4.0 : 34.0);
            r6.toolPower = 1.0;
            r6.statusText = isWashing ? "Water Pressure Rinse" : "Rotary Buffing";
            this.polishPct = Math.min(100, this.polishPct + dt * 5.0);
            if (this.polishPct >= 100 && this.autoSequence) this.polishPct = 20.0;

            if (isWashing && Math.random() < 0.72)
            {
                this.particles.push({
                    pos: [tip[0], tip[1], tip[2]],
                    vel: [(Math.random() - 0.5) * 0.45, -1.65, -0.35 + Math.random() * 0.45],
                    col: [0.55, 0.92, 1.0], life: 0.0, maxLife: 0.34, size: 0.030,
                });
            }
        }
        else
        {
            r6.toolPower = 0.0;
            this._solveArticulatedPedestal(r6, [0.05, 2.28, 1.52], r6.parkTarget, dt);
        }

        // R7: Crane-Carried Humanoid 2-Arm Engine Inspector:
        const r7 = this.getRobot("r7");
        const baySlotLifted = [PartsStationCoords.baySlot[0], PartsStationCoords.baySlot[1], PartsStationCoords.baySlot[2] + liftZ];
        if (r7.enabled)
        {
            const prevCycle = r7.cycleTime;
            r7.cycleTime = (r7.cycleTime + dt * r7.speedMult) % 13.5;
            const t = r7.cycleTime;
            if (t < prevCycle) this.r7PartSwapped = !this.r7PartSwapped;
            this.hoodOpen01 = Math.min(1.0, this.hoodOpen01 + dt * 2.4);

            let scanTarget = [2.15, 0.0, 1.02 + liftZ];
            let lTarget = [2.42, 0.24, 1.24 + liftZ];
            let rTarget = [2.42, -0.24, 1.24 + liftZ];
            let torsoPos = [2.88, 0.0, 1.72 + liftZ * 0.65];

            if (t < 4.5)
            {
                this.r7PhaseKind = "battery";
                const u = smoothstep01(Math.min(1.0, t / 1.2));
                const probeDip = Math.sin(t * 3.5) * 0.03;
                scanTarget = [2.25, 0.0, 1.02 + liftZ];
                lTarget = mix3([2.55, 0.28, 1.40 + liftZ], [2.36,  0.22, 1.25 + liftZ + probeDip], u);
                rTarget = mix3([2.55, -0.28, 1.40 + liftZ], [2.36, -0.22, 1.25 + liftZ + probeDip], u);
                torsoPos = [2.85, 0.0, 1.72 + liftZ * 0.65];
                r7.statusText = t > 1.2 ? "Testing Battery Terminals (802V OK)" : "Probing Battery Posts";

                if (t > 1.2 && Math.random() < 0.35)
                {
                    const side = Math.random() < 0.5 ? 0.22 : -0.22;
                    this.particles.push({
                        pos: [2.24, side, 1.05 + liftZ],
                        vel: [(Math.random() - 0.5) * 0.6, (Math.random() - 0.5) * 0.6, 0.6 + Math.random() * 0.5],
                        col: side > 0 ? [1.0, 0.35, 0.25] : [0.22, 0.96, 0.65],
                        life: 0.0, maxLife: 0.26, size: 0.024,
                    });
                }
            }
            else if (t < 9.5)
            {
                this.r7PhaseKind = "parts";
                const u = (t - 4.5) / 5.0;
                const liftBay   = [2.12, 0.0, 1.46 + liftZ];
                const overUsed  = [3.38, 0.56, 1.46 + liftZ * 0.4];
                const overFresh = [3.38, -0.56, 1.46 + liftZ * 0.4];

                if (u < 0.25)
                {
                    const k = smoothstep01(u / 0.25);
                    this.r7OldPartPos = mix3(baySlotLifted, liftBay, k);
                    this.r7NewPartPos = [...PartsStationCoords.freshTray];
                    const handBase = [this.r7OldPartPos[0] + 0.14, this.r7OldPartPos[1], Math.max(1.26 + liftZ, this.r7OldPartPos[2] + 0.16)];
                    lTarget = [handBase[0], handBase[1] + 0.18, handBase[2]];
                    rTarget = [handBase[0], handBase[1] - 0.18, handBase[2]];
                    torsoPos = [2.95, 0.0, 1.76 + liftZ * 0.65];
                    scanTarget = [...this.r7OldPartPos];
                    r7.statusText = "Extracting Worn Inverter";
                }
                else if (u < 0.50)
                {
                    const k = smoothstep01((u - 0.25) / 0.25);
                    this.r7OldPartPos = mix3(liftBay, k < 0.7 ? overUsed : PartsStationCoords.usedBin, k);
                    this.r7NewPartPos = [...PartsStationCoords.freshTray];
                    const handBase = [this.r7OldPartPos[0], this.r7OldPartPos[1], Math.max(1.28 + liftZ * 0.5, this.r7OldPartPos[2] + 0.16)];
                    lTarget = [handBase[0], handBase[1] + 0.18, handBase[2]];
                    rTarget = [handBase[0], handBase[1] - 0.18, handBase[2]];
                    torsoPos = [3.18, this.r7OldPartPos[1] * 0.45, 1.82 + liftZ * 0.5];
                    scanTarget = [...this.r7OldPartPos];
                    r7.statusText = "Discarding Worn Part";
                }
                else if (u < 0.75)
                {
                    const k = smoothstep01((u - 0.50) / 0.25);
                    this.r7OldPartPos = [...PartsStationCoords.usedBin];
                    this.r7NewPartPos = k < 0.35 ? [...PartsStationCoords.freshTray] : mix3(PartsStationCoords.freshTray, overFresh, smoothstep01((k - 0.35) / 0.65));
                    const handBase = [this.r7NewPartPos[0], this.r7NewPartPos[1], Math.max(1.28 + liftZ * 0.5, this.r7NewPartPos[2] + 0.16)];
                    lTarget = [handBase[0], handBase[1] + 0.18, handBase[2]];
                    rTarget = [handBase[0], handBase[1] - 0.18, handBase[2]];
                    torsoPos = [3.18, this.r7NewPartPos[1] * 0.45, 1.82 + liftZ * 0.5];
                    scanTarget = [...this.r7NewPartPos];
                    r7.statusText = "Picking New 800V Module";
                }
                else
                {
                    const k = smoothstep01((u - 0.75) / 0.25);
                    this.r7OldPartPos = [...PartsStationCoords.usedBin];
                    this.r7NewPartPos = k < 0.5 ? mix3(overFresh, liftBay, smoothstep01(k / 0.5)) : mix3(liftBay, baySlotLifted, smoothstep01((k - 0.5) / 0.5));
                    const handBase = [this.r7NewPartPos[0] + 0.14, this.r7NewPartPos[1], Math.max(1.26 + liftZ, this.r7NewPartPos[2] + 0.16)];
                    lTarget = [handBase[0], handBase[1] + 0.18, handBase[2]];
                    rTarget = [handBase[0], handBase[1] - 0.18, handBase[2]];
                    torsoPos = [2.95, this.r7NewPartPos[1] * 0.45, 1.76 + liftZ * 0.65];
                    scanTarget = [...this.r7NewPartPos];
                    r7.statusText = "Installing New Inverter";
                }
            }
            else
            {
                this.r7PhaseKind = "clean";
                this.r7OldPartPos = [...PartsStationCoords.usedBin];
                this.r7NewPartPos = [...baySlotLifted];
                const u = (t - 9.5) / 4.0;
                const sweepY = Math.sin(u * Math.PI * 4.0) * 0.36;
                const sweepX = 2.02 + Math.cos(u * Math.PI * 2.0) * 0.18;
                scanTarget = [sweepX, sweepY, 1.02 + liftZ];
                lTarget = [sweepX + 0.20, sweepY + 0.18, 1.26 + liftZ];
                rTarget = [sweepX + 0.20, sweepY - 0.18, 1.26 + liftZ];
                torsoPos = [2.85, sweepY * 0.55, 1.72 + liftZ * 0.65];
                r7.statusText = "Cleaning Engine Bay";

                if (Math.random() < 0.78)
                {
                    this.particles.push({
                        pos: [sweepX, sweepY, 1.08 + liftZ],
                        vel: [(Math.random() - 0.5) * 0.85, (Math.random() - 0.5) * 0.85, 0.75 + Math.random() * 0.55],
                        col: [0.68, 0.96, 1.0], life: 0.0, maxLife: 0.34, size: 0.032,
                    });
                }
            }

            const swayY = torsoPos[1];
            const craneBase  = [4.25, 0.0, 2.25];
            const boomElbow  = [3.55, swayY * 0.45, 2.65];
            const craneWrist = [torsoPos[0] + 0.03, swayY * 0.92, torsoPos[2] + 0.54];

            r7.joints = [craneBase, boomElbow, craneWrist, torsoPos];
            r7.toolPower = 1.0;

            const lShoulder = [torsoPos[0] - 0.08, torsoPos[1] + 0.22, torsoPos[2] + 0.06];
            const rShoulder = [torsoPos[0] - 0.08, torsoPos[1] - 0.22, torsoPos[2] + 0.06];
            const lElbow    = mix3(lShoulder, lTarget, 0.50);
            lElbow[2] += 0.14; lElbow[1] += 0.10;
            const rElbow    = mix3(rShoulder, rTarget, 0.50);
            rElbow[2] += 0.14; rElbow[1] -= 0.10;

            pushPointOutsideVehicleHull(lTarget, 0.08, liftZ);
            pushPointOutsideVehicleHull(rTarget, 0.08, liftZ);

            r7.humanoid = {
                torsoPos,
                headYaw: Math.atan2(scanTarget[1] - torsoPos[1], -(scanTarget[0] - torsoPos[0])),
                headPitch: 0.55,
                leftArm: [lShoulder, lElbow, lTarget],
                rightArm: [rShoulder, rElbow, rTarget],
                scanTarget,
                phaseKind: this.r7PhaseKind,
            };
            r7.toolDir = norm3([scanTarget[0] - torsoPos[0], scanTarget[1] - torsoPos[1], scanTarget[2] - torsoPos[2]]);
        }
        else
        {
            r7.toolPower = 0.0;
            this.hoodOpen01 = Math.max(0.0, this.hoodOpen01 - dt * 2.2);
            const torsoPos = [3.75, 0.0, 1.95];
            r7.joints = [[4.25, 0, 2.25], [3.95, 0, 2.62], [3.78, 0, 2.38], torsoPos];
            r7.humanoid = {
                torsoPos,
                headYaw: 0, headPitch: 0.1,
                leftArm: [[3.68, 0.22, 2.02], [3.62, 0.26, 1.78], [3.55, 0.22, 1.56]],
                rightArm: [[3.68, -0.22, 2.02], [3.62, -0.26, 1.78], [3.55, -0.22, 1.56]],
                scanTarget: [3.0, 0, 1.3],
                phaseKind: "parked",
            };
        }
    }

    _enforceInterRobotSafety()
    {
        let minClr = 2.0;
        let collisions = 0;

        for (const r of this.robots)
        {
            for (let j = 1; j < r.joints.length; j++)
            {
                const p = r.joints[j];
                const d = signedDistanceToVehicleHull(p, this.vehicleLiftZ);
                if (d < minClr) minClr = d;
                if (d < 0.03)
                {
                    pushPointOutsideVehicleHull(p, 0.08, this.vehicleLiftZ);
                    collisions++;
                }
            }
        }

        for (let i = 0; i < this.robots.length; i++)
        {
            for (let k = i + 1; k < this.robots.length; k++)
            {
                const a = this.robots[i].joints[2];
                const b = this.robots[i].joints[3];
                const c = this.robots[k].joints[2];
                const d = this.robots[k].joints[3];
                const sep = Math.sqrt(Math.min(
                    distSqPointToSegment(a, c, d),
                    distSqPointToSegment(b, c, d),
                    distSqPointToSegment(c, a, b),
                    distSqPointToSegment(d, a, b)
                ));
                if (sep < minClr) minClr = sep;
                if (sep < 0.20)
                {
                    this.robots[i].joints[2][2] += 0.14;
                    this.robots[i].joints[3][2] += 0.14;
                    collisions++;
                }
            }
        }

        this.minClearanceM = Math.max(0.04, minClr);
        this.collisionCount = collisions;
    }

    step(dtSec)
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.elapsedSec += dt;

        // Hydraulic Chassis Lift raises smoothly whenever liftEnabled or R1/R2 tyre switchers are active
        const targetLift = (this.liftEnabled || this.getRobot("r1").enabled || this.getRobot("r2").enabled) ? this.maxLiftZ : 0.0;
        const liftRate = 0.45 * dt;
        if (this.vehicleLiftZ < targetLift) this.vehicleLiftZ = Math.min(targetLift, this.vehicleLiftZ + liftRate);
        else if (this.vehicleLiftZ > targetLift) this.vehicleLiftZ = Math.max(targetLift, this.vehicleLiftZ - liftRate);

        this._updateRobotTrajectories(dt);
        this._enforceInterRobotSafety();

        for (let i = this.particles.length - 1; i >= 0; i--)
        {
            const p = this.particles[i];
            p.life += dt;
            if (p.life >= p.maxLife)
            {
                this.particles.splice(i, 1);
                continue;
            }
            p.pos[0] += p.vel[0] * dt;
            p.pos[1] += p.vel[1] * dt;
            p.pos[2] += p.vel[2] * dt;
            p.vel[2] -= 3.2 * dt;
            if (p.pos[2] < 0.02) { p.pos[2] = 0.02; p.vel[2] *= -0.25; }
        }
        if (this.particles.length > 360) this.particles.splice(0, this.particles.length - 360);
    }
}
