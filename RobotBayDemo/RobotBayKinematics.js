/*============================================================================================================================================
                                                  ROBOTBAYKINEMATICS.JS
============================================================================================================================================*/
// 7-Robot Articulated Kinematics: Actual Tyre Swapping (R1/R2), Arc Welder (R3), Refueler (R4),
// Height/Width-Adaptive Rotating Paint Gantry (R5), Water-Wash Polisher (R6), & Crane-Mounted Humanoid Engine Inspector (R7)

export const PaintFinishSwatches = Object.freeze([
    { id: "obsidian", label: "Obsidian",  rgb: [0.11, 0.12, 0.15] },
    { id: "ember",    label: "Ember Red", rgb: [0.78, 0.16, 0.14] },
    { id: "sapphire", label: "Sapphire",  rgb: [0.12, 0.28, 0.58] },
    { id: "emerald",  label: "Emerald",   rgb: [0.09, 0.34, 0.24] },
    { id: "copper",   label: "Copper",    rgb: [0.72, 0.38, 0.19] },
]);

export const AxleHubCoords = Object.freeze({
    FL: [ 1.7274,  1.0475, 0.50855],
    FR: [ 1.7274, -1.0475, 0.50855],
    RL: [-1.6686,  1.0475, 0.50855],
    RR: [-1.6686, -1.0475, 0.50855],
});

export const SpareRackCoords = Object.freeze({
    FL: [ 2.66,  2.42, 0.54],
    RR: [-2.60, -2.42, 0.54],
});

// Vehicle Safety Exclusion Box (RH Z-up, meters) enclosing ControlVehicle body
const VehicleSafetyBox = Object.freeze({
    minX: -2.42, maxX: 2.48,
    minY: -1.08, maxY: 1.08,
    minZ: 0.08,  maxZ: 1.44,
});

function clamp(v, lo, hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

function smoothstep01(t)
{
    const x = clamp(t, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

function mix3(a, b, t)
{
    return [
        a[0] + (b[0] - a[0]) * t,
        a[1] + (b[1] - a[1]) * t,
        a[2] + (b[2] - a[2]) * t,
    ];
}

function norm3(v)
{
    const l = Math.hypot(v[0], v[1], v[2]) || 1.0;
    return [v[0] / l, v[1] / l, v[2] / l];
}

// Analytical surface height & width profile of ControlVehicle so R5 Painter & R6 Polisher follow body curvature accurately
export function getVehicleRoofZ(x, y)
{
    const ay = Math.abs(y);
    let centerZ = 1.02;
    if (x > 1.05)       centerZ = 0.94 + Math.max(0, 2.35 - x) * 0.14;        // Hood slope
    else if (x > 0.25)  centerZ = 1.12 + (1.05 - x) * 0.40;                   // Windshield
    else if (x > -1.05) centerZ = 1.44 - Math.abs(x + 0.35) * 0.04;           // Roof crown
    else                centerZ = 1.10 + Math.max(0, x + 2.35) * 0.22;        // Fastback rear deck
    return centerZ - ay * ay * 0.14;
}

export function getVehicleHalfWidth(x)
{
    if (x > 2.0) return 0.88;
    if (x < -2.0) return 0.90;
    return 1.04;
}

function distSqPointToSegment(p, a, b)
{
    const abx = b[0] - a[0], aby = b[1] - a[1], abz = b[2] - a[2];
    const lenSq = abx * abx + aby * aby + abz * abz;
    if (lenSq < 1e-6) return (p[0] - a[0]) ** 2 + (p[1] - a[1]) ** 2 + (p[2] - a[2]) ** 2;
    const t = clamp(((p[0] - a[0]) * abx + (p[1] - a[1]) * aby + (p[2] - a[2]) * abz) / lenSq, 0.0, 1.0);
    const qx = a[0] + abx * t, qy = a[1] + aby * t, qz = a[2] + abz * t;
    return (p[0] - qx) ** 2 + (p[1] - qy) ** 2 + (p[2] - qz) ** 2;
}

function signedDistancePointToBox(pt, box)
{
    const dx = Math.max(box.minX - pt[0], 0.0, pt[0] - box.maxX);
    const dy = Math.max(box.minY - pt[1], 0.0, pt[1] - box.maxY);
    const dz = Math.max(box.minZ - pt[2], 0.0, pt[2] - box.maxZ);
    if (dx > 0 || dy > 0 || dz > 0) return Math.hypot(dx, dy, dz);
    const insideX = Math.min(pt[0] - box.minX, box.maxX - pt[0]);
    const insideY = Math.min(pt[1] - box.minY, box.maxY - pt[1]);
    const insideZ = Math.min(pt[2] - box.minZ, box.maxZ - pt[2]);
    return -Math.min(insideX, insideY, insideZ);
}

function pushPointOutsideBox(pt, box, margin)
{
    const expanded = {
        minX: box.minX - margin, maxX: box.maxX + margin,
        minY: box.minY - margin, maxY: box.maxY + margin,
        minZ: box.minZ - margin, maxZ: box.maxZ + margin,
    };
    if (
        pt[0] > expanded.minX && pt[0] < expanded.maxX &&
        pt[1] > expanded.minY && pt[1] < expanded.maxY &&
        pt[2] > expanded.minZ && pt[2] < expanded.maxZ
    ) {
        const dMinX = pt[0] - expanded.minX;
        const dMaxX = expanded.maxX - pt[0];
        const dMinY = pt[1] - expanded.minY;
        const dMaxY = expanded.maxY - pt[1];
        const dMaxZ = expanded.maxZ - pt[2];
        const m = Math.min(dMinX, dMaxX, dMinY, dMaxY, dMaxZ);
        if (m === dMinX) pt[0] = expanded.minX;
        else if (m === dMaxX) pt[0] = expanded.maxX;
        else if (m === dMinY) pt[1] = expanded.minY;
        else if (m === dMaxY) pt[1] = expanded.maxY;
        else pt[2] = expanded.maxZ;
    }
    if (pt[2] < 0.22) pt[2] = 0.22;
}

export class RobotBayKinematics
{
    constructor()
    {
        this.elapsedSec = 0.0;
        this.selectedRobotId = "r1";
        this.autoSequence = true;
        this.collisionCount = 0;
        this.minClearanceM = 0.35;

        this.fuelPct = 42.0;
        this.repairPct = 36.0;
        this.polishPct = 28.0;
        this.hoodOpen01 = 1.0;

        // Actual two-wheel swap world coordinates & style index (0=Stock Silver, 1=Motorsport Gold)
        this.flWheelA = { pos: [...AxleHubCoords.FL], style: 0 };
        this.flWheelB = { pos: [...SpareRackCoords.FL], style: 1 };
        this.flSwappedParity = 0;

        this.rrWheelA = { pos: [...AxleHubCoords.RR], style: 0 };
        this.rrWheelB = { pos: [...SpareRackCoords.RR], style: 1 };
        this.rrSwappedParity = 0;

        this.paintIndex = 1;
        this.prevPaintRgb = [0.14, 0.16, 0.20];
        this.targetPaintRgb = [...PaintFinishSwatches[1].rgb];
        this.paintSweepX = -2.8;

        this.particles = [];

        // 7 Industrial Robots positioned cleanly in non-overlapping bay zones
        this.robots = [
            {
                id: "r1", code: "R1", title: "Tyre Switch FL",
                role: "Front-Left Wheel Swap", equipment: "Impact Drill + Wheel Gripper",
                type: "pedestal", accent: [0.96, 0.62, 0.14],
                basePos: [1.73, 2.42, 0.0], shoulderZ: 0.72, lenUpper: 1.18, lenFore: 1.06,
                parkTarget: [1.73, 1.95, 1.25], toolDir: [0, -1, 0],
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Unbolting Old FL",
                joints: [[1.73, 2.42, 0.72], [1.73, 2.2, 1.5], [1.73, 1.6, 1.0], [1.73, 1.4, 0.6]],
            },
            {
                id: "r2", code: "R2", title: "Tyre Switch RR",
                role: "Rear-Right Wheel Swap", equipment: "Dual-Spindle Drill + Clamp",
                type: "pedestal", accent: [0.96, 0.62, 0.14],
                basePos: [-1.67, -2.42, 0.0], shoulderZ: 0.72, lenUpper: 1.18, lenFore: 1.06,
                parkTarget: [-1.67, -1.95, 1.25], toolDir: [0, 1, 0],
                enabled: true, speedMult: 1.0, cycleTime: 4.5, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Fetching Fresh RR",
                joints: [[-1.67, -2.42, 0.72], [-1.67, -2.2, 1.5], [-1.67, -1.6, 1.0], [-1.67, -1.4, 0.6]],
            },
            {
                id: "r3", code: "R3", title: "Arc Welder",
                role: "Chassis & Sill Repair", equipment: "TIG Arc Welding Torch",
                type: "pedestal", accent: [0.28, 0.78, 1.0],
                basePos: [1.05, -2.42, 0.0], shoulderZ: 0.76, lenUpper: 1.18, lenFore: 1.06,
                parkTarget: [1.05, -2.02, 1.42], toolDir: [0, 1, -0.25],
                enabled: true, speedMult: 1.0, cycleTime: 0.6, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Seam Welding",
                joints: [[1.05, -2.42, 0.76], [1.05, -2.1, 1.6], [0.95, -1.5, 1.1], [0.85, -1.25, 0.72]],
            },
            {
                id: "r4", code: "R4", title: "Refuel Arm",
                role: "800V Liquid Refuel", equipment: "Automated Coupling Nozzle",
                type: "pedestal", accent: [0.18, 0.88, 0.62],
                basePos: [-1.55, 2.42, 0.0], shoulderZ: 0.76, lenUpper: 1.14, lenFore: 1.02,
                parkTarget: [-1.55, 2.00, 1.38], toolDir: [0, -1, -0.15],
                enabled: true, speedMult: 1.0, cycleTime: 0.4, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Docking Nozzle",
                joints: [[-1.55, 2.42, 0.76], [-1.55, 2.1, 1.6], [-1.45, 1.5, 1.2], [-1.36, 1.24, 0.95]],
            },
            {
                id: "r5", code: "R5", title: "Paint Gantry",
                role: "Height/Width Adaptive Paint", equipment: "Rotating HVLP Atomizer",
                type: "gantry", accent: [0.94, 0.34, 0.44],
                basePos: [0.0, 0.0, 2.75],
                parkTarget: [-2.1, 0.0, 2.25], toolDir: [0, 0, -1],
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Painting Top Profile",
                joints: [[0, 0, 2.75], [0, 0, 2.40], [0, 0, 1.85], [0, 0, 1.68]],
            },
            {
                id: "r6", code: "R6", title: "Water Polish",
                role: "High-Gloss Wash & Buff", equipment: "Rotary Buffer + Water Jet",
                type: "pedestal", accent: [0.32, 0.86, 0.98],
                basePos: [0.05, 2.42, 0.0], shoulderZ: 0.76, lenUpper: 1.22, lenFore: 1.10,
                parkTarget: [0.05, 2.00, 1.48], toolDir: [0, -1, -0.35],
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Rinsing & Buffing",
                joints: [[0.05, 2.42, 0.76], [0.05, 2.0, 1.7], [0.05, 1.45, 1.4], [0.05, 1.18, 1.12]],
            },
            {
                id: "r7", code: "R7", title: "Engine Inspector",
                role: "Crane-Carried Humanoid", equipment: "Stereo Cam + 2 Diagnostic Arms",
                type: "craneHumanoid", accent: [0.22, 0.92, 0.88],
                basePos: [3.26, 0.0, 0.0],
                parkTarget: [2.90, 0.0, 1.90], toolDir: [-1, 0, -0.5],
                enabled: true, speedMult: 1.0, cycleTime: 0.0, toolSpinRad: 0.0, toolPower: 0.0,
                statusText: "Scanning Engine Bay",
                joints: [[3.26, 0, 1.95], [2.80, 0, 2.15], [2.36, 0, 1.88], [2.22, 0, 1.44]],
                humanoid: {
                    torsoPos: [2.22, 0.0, 1.44],
                    headYaw: 0.0,
                    headPitch: 0.45,
                    leftArm: [[2.18, 0.20, 1.50], [2.00, 0.24, 1.32], [1.85, 0.16, 1.18]],
                    rightArm: [[2.18, -0.20, 1.50], [2.00, -0.24, 1.32], [1.85, -0.16, 1.18]],
                    scanTarget: [1.75, 0.0, 0.96],
                },
            },
        ];
    }

    getRobot(id)
    {
        return this.robots.find((r) => r.id === id) ?? this.robots[0];
    }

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
        if (id === "r5") this.paintSweepX = -2.6;
    }

    selectPaintSwatch(idx)
    {
        const next = PaintFinishSwatches[idx % PaintFinishSwatches.length];
        this.prevPaintRgb = [...this.targetPaintRgb];
        this.paintIndex = idx % PaintFinishSwatches.length;
        this.targetPaintRgb = [...next.rgb];
        this.paintSweepX = -2.6;
        const r5 = this.getRobot("r5");
        r5.accent = [...next.rgb];
        r5.enabled = true;
        r5.cycleTime = 0.0;
    }

    setAllEnabled(enabled)
    {
        for (const r of this.robots)
        {
            r.enabled = enabled;
            if (!enabled) r.statusText = "Parked";
        }
    }

    _solvePedestalIk(robot, wristTarget, toolTipTarget, elbowUpBias = 1.0)
    {
        const bx = robot.basePos[0], by = robot.basePos[1], sz = robot.shoulderZ;
        const baseJoint = [bx, by, sz];

        const safeWrist = [...wristTarget];
        pushPointOutsideBox(safeWrist, VehicleSafetyBox, 0.14);

        const dx = safeWrist[0] - bx;
        const dy = safeWrist[1] - by;
        const dz = safeWrist[2] - sz;
        const horiz = Math.hypot(dx, dy);
        const reach = clamp(Math.hypot(horiz, dz), 0.35, robot.lenUpper + robot.lenFore - 0.04);

        const ux = horiz > 1e-4 ? dx / horiz : 0.0;
        const uy = horiz > 1e-4 ? dy / horiz : 1.0;

        const L1 = robot.lenUpper;
        const L2 = robot.lenFore;
        const baseAngle = Math.atan2(dz, horiz);
        const cosAlpha = clamp((L1 * L1 + reach * reach - L2 * L2) / (2 * L1 * reach), -0.99, 0.99);
        const alpha = Math.acos(cosAlpha);
        const shoulderAngle = baseAngle + elbowUpBias * alpha;

        const elHoriz = Math.cos(shoulderAngle) * L1;
        const elZ = sz + Math.sin(shoulderAngle) * L1;
        const elbowJoint = [bx + ux * elHoriz, by + uy * elHoriz, elZ];
        pushPointOutsideBox(elbowJoint, VehicleSafetyBox, 0.14);

        const tipSafe = [...toolTipTarget];
        pushPointOutsideBox(tipSafe, VehicleSafetyBox, 0.085);

        robot.joints = [baseJoint, elbowJoint, safeWrist, tipSafe];
    }

    _solveTyreSwapper(robot, hubPos, rackPos, sideSign, wheelA, wheelB, dt)
    {
        // 12-second complete 2-wheel swap choreography:
        // 0.0..2.2s : Unbolt old wheel on hub
        // 2.2..5.2s : Carry old wheel along safe outer arc to drop spot near rack
        // 5.2..6.2s : Swing over to pick up fresh spare wheel from rack
        // 6.2..9.4s : Carry fresh wheel along outer arc back to hub
        // 9.4..12.0s: Torque lugs on newly installed wheel!
        const prevCycle = robot.cycleTime;
        robot.cycleTime = (robot.cycleTime + dt * robot.speedMult) % 12.0;
        const t = robot.cycleTime;
        const wrapped = t < prevCycle;

        const activeWheel = (robot.id === "r1" ? this.flSwappedParity : this.rrSwappedParity) === 0 ? wheelA : wheelB;
        const spareWheel  = (robot.id === "r1" ? this.flSwappedParity : this.rrSwappedParity) === 0 ? wheelB : wheelA;

        if (wrapped)
        {
            if (robot.id === "r1") this.flSwappedParity = 1 - this.flSwappedParity;
            else this.rrSwappedParity = 1 - this.rrSwappedParity;
        }

        const hubPullOut = [hubPos[0], hubPos[1] + sideSign * 0.48, hubPos[2] + 0.05];
        const midArc     = [hubPos[0] + (rackPos[0] - hubPos[0]) * 0.48, sideSign * 1.92, 0.96];
        const rackStage  = [rackPos[0], rackPos[1] - sideSign * 0.14, rackPos[2] + 0.24];

        if (t < 2.2)
        {
            const u = smoothstep01(t / 1.0);
            const tip = mix3([hubPos[0], hubPos[1] + sideSign * 0.65, 0.92], [hubPos[0], hubPos[1] + sideSign * 0.24, hubPos[2]], u);
            this._solvePedestalIk(robot, [tip[0], tip[1] + sideSign * 0.34, tip[2] + 0.06], tip);
            activeWheel.pos = [...hubPos];
            spareWheel.pos  = [...rackPos];
            robot.toolSpinRad += dt * 36.0;
            robot.toolPower = t > 0.7 ? 1.0 : 0.25;
            robot.statusText = `Unbolting Old ${robot.id === "r1" ? "FL" : "RR"}`;
        }
        else if (t < 5.2)
        {
            const u = (t - 2.2) / 3.0;
            let wPos;
            if (u < 0.30) wPos = mix3(hubPos, hubPullOut, smoothstep01(u / 0.30));
            else if (u < 0.68) wPos = mix3(hubPullOut, midArc, smoothstep01((u - 0.30) / 0.38));
            else wPos = mix3(midArc, rackStage, smoothstep01((u - 0.68) / 0.32));

            activeWheel.pos = wPos;
            spareWheel.pos  = [...rackPos];
            const tip = [wPos[0], wPos[1] + sideSign * 0.22, wPos[2]];
            this._solvePedestalIk(robot, [tip[0], tip[1] + sideSign * 0.32, tip[2] + 0.08], tip);
            robot.toolPower = 0.45;
            robot.statusText = "Removing Old Tyre";
        }
        else if (t < 6.4)
        {
            // Place old wheel on rack & shift grip to the fresh spare wheel
            const u = smoothstep01((t - 5.2) / 1.2);
            activeWheel.pos = mix3(rackStage, rackPos, u);
            spareWheel.pos  = [...rackPos];
            const tip = [rackPos[0], rackPos[1] - sideSign * 0.22, rackPos[2] + (1 - u) * 0.14];
            this._solvePedestalIk(robot, [tip[0], tip[1] - sideSign * 0.18, tip[2] + 0.32], tip);
            robot.toolPower = 0.3;
            robot.statusText = "Picking Fresh Tyre";
        }
        else if (t < 9.6)
        {
            // Carry fresh spare wheel from rack back onto the axle hub
            const u = (t - 6.4) / 3.2;
            let wPos;
            if (u < 0.32) wPos = mix3(rackPos, midArc, smoothstep01(u / 0.32));
            else if (u < 0.72) wPos = mix3(midArc, hubPullOut, smoothstep01((u - 0.32) / 0.40));
            else wPos = mix3(hubPullOut, hubPos, smoothstep01((u - 0.72) / 0.28));

            activeWheel.pos = [...rackPos];
            spareWheel.pos  = wPos;
            const tip = [wPos[0], wPos[1] + sideSign * 0.22, wPos[2]];
            this._solvePedestalIk(robot, [tip[0], tip[1] + sideSign * 0.32, tip[2] + 0.08], tip);
            robot.toolPower = 0.55;
            robot.statusText = "Mounting New Tyre";
        }
        else
        {
            // Torque newly switched wheel on hub
            activeWheel.pos = [...rackPos];
            spareWheel.pos  = [...hubPos];
            const lugAngle = ((t - 9.6) / 2.4) * Math.PI * 2;
            const tip = [hubPos[0] + Math.cos(lugAngle) * 0.08, hubPos[1] + sideSign * 0.23, hubPos[2] + Math.sin(lugAngle) * 0.08];
            this._solvePedestalIk(robot, [tip[0], tip[1] + sideSign * 0.32, tip[2] + 0.05], tip);
            robot.toolSpinRad += dt * 42.0;
            robot.toolPower = 1.0;
            robot.statusText = "Torquing New Tyre";
        }
        robot.toolDir = [0, -sideSign, 0];
    }

    _updateRobotTrajectories(dt)
    {
        // R1 & R2: Real Wheel Switchers
        const r1 = this.getRobot("r1");
        if (r1.enabled)
        {
            this._solveTyreSwapper(r1, AxleHubCoords.FL, SpareRackCoords.FL, 1.0, this.flWheelA, this.flWheelB, dt);
        }
        else
        {
            r1.toolPower = 0.0;
            this._solvePedestalIk(r1, [1.73, 2.08, 1.25], r1.parkTarget);
            r1.toolDir = [0, -1, 0];
        }

        const r2 = this.getRobot("r2");
        if (r2.enabled)
        {
            this._solveTyreSwapper(r2, AxleHubCoords.RR, SpareRackCoords.RR, -1.0, this.rrWheelA, this.rrWheelB, dt);
        }
        else
        {
            r2.toolPower = 0.0;
            this._solvePedestalIk(r2, [-1.67, -2.08, 1.25], r2.parkTarget);
            r2.toolDir = [0, 1, 0];
        }

        // R3: TIG Arc Welder (Front-Right Sill / Quarter Seam)
        const r3 = this.getRobot("r3");
        if (r3.enabled)
        {
            r3.cycleTime = (r3.cycleTime + dt * r3.speedMult) % 6.0;
            const u = 0.5 + 0.5 * Math.sin(r3.cycleTime * Math.PI * 0.65);
            const tip = [0.25 + u * 0.90, -1.20, 0.56 + Math.sin(u * Math.PI) * 0.14];
            const wrist = [tip[0] + 0.04, tip[1] - 0.34, tip[2] + 0.18];
            this._solvePedestalIk(r3, wrist, tip);
            r3.toolDir = norm3([tip[0] - wrist[0], tip[1] - wrist[1], tip[2] - wrist[2]]);
            r3.toolPower = 0.72 + 0.28 * Math.sin(this.elapsedSec * 28.0);
            r3.statusText = "Arc Welding Sill";
            this.repairPct = Math.min(100, this.repairPct + dt * 4.5);
            if (this.repairPct >= 100 && this.autoSequence) this.repairPct = 22.0;

            if (Math.random() < 0.75)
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
            this._solvePedestalIk(r3, [1.05, -2.10, 1.44], r3.parkTarget);
            r3.toolDir = [0, 1, -0.2];
        }

        // R4: 800V Refuel Coupling Arm (Rear-Left Port)
        const r4 = this.getRobot("r4");
        if (r4.enabled)
        {
            r4.cycleTime = (r4.cycleTime + dt * r4.speedMult) % 8.0;
            const dockTip = [-1.32, 1.22, 0.94];
            const hoverTip = [-1.44, 1.62, 1.15];
            let tip = dockTip;
            if (r4.cycleTime < 1.5)
            {
                tip = mix3(hoverTip, dockTip, r4.cycleTime / 1.5);
                r4.toolPower = 0.25;
                r4.statusText = "Aligning Refuel Port";
            }
            else if (r4.cycleTime < 6.5)
            {
                tip = dockTip;
                r4.toolPower = 1.0;
                this.fuelPct = Math.min(100, this.fuelPct + dt * 8.5);
                if (this.fuelPct >= 99.5 && this.autoSequence) this.fuelPct = 24.0;
                r4.statusText = `Refueling ${Math.round(this.fuelPct)}%`;
                if (Math.random() < 0.38)
                {
                    this.particles.push({
                        pos: [tip[0], tip[1] + 0.14, tip[2]],
                        vel: [(Math.random() - 0.5) * 0.15, -0.65, (Math.random() - 0.5) * 0.15],
                        col: [0.18, 0.92, 0.68], life: 0.0, maxLife: 0.36, size: 0.024,
                    });
                }
            }
            else
            {
                tip = mix3(dockTip, hoverTip, (r4.cycleTime - 6.5) / 1.5);
                r4.toolPower = 0.15;
                r4.statusText = "Purging Nozzle";
            }
            const wrist = [tip[0] - 0.08, tip[1] + 0.34, tip[2] + 0.10];
            this._solvePedestalIk(r4, wrist, tip);
            r4.toolDir = norm3([tip[0] - wrist[0], tip[1] - wrist[1], tip[2] - wrist[2]]);
        }
        else
        {
            r4.toolPower = 0.0;
            this._solvePedestalIk(r4, [-1.55, 2.10, 1.40], r4.parkTarget);
            r4.toolDir = [0, -1, -0.15];
        }

        // R5: Height/Width Adaptive + Rotating Side/Top Spray-Paint Gantry
        const r5 = this.getRobot("r5");
        if (r5.enabled)
        {
            r5.cycleTime = (r5.cycleTime + dt * r5.speedMult) % 10.5;
            const t = r5.cycleTime;
            let gx = 0.0, gy = 0.0, gz = 1.9, aim = [0, 0, -1];

            if (t < 4.5)
            {
                // Phase 1: Sweep top hood -> roof -> rear deck, retracting mast vertically to match exact body height!
                const u = t / 4.5;
                gx = -2.15 + u * 4.30;
                gy = Math.sin(u * Math.PI * 5.0) * (getVehicleHalfWidth(gx) * 0.72);
                const roofZ = getVehicleRoofZ(gx, gy);
                gz = roofZ + 0.38; // Telescoping mast retracts/extends dynamically with vehicle height!
                aim = norm3([gx > 0.2 ? -0.15 : 0.10, -gy * 0.25, -1.0]);
                r5.statusText = `Top Coat (${gz.toFixed(2)}m Z)`;
                this.paintSweepX = gx + 0.28;
            }
            else if (t < 7.5)
            {
                // Phase 2: Rotate wrist +90 deg inward & telescope down to paint Left Flank (Y > 0), respecting vehicle width!
                const u = (t - 4.5) / 3.0;
                gx = 1.95 - u * 3.90;
                const halfW = getVehicleHalfWidth(gx);
                gy = halfW + 0.40; // Width-adaptive standoff
                gz = 0.86 + Math.sin(u * Math.PI * 4.0) * 0.16;
                aim = norm3([0.0, -1.0, -0.18]); // Rotated inward to spray left side panels
                r5.statusText = "Rotating: Left Flank";
                this.paintSweepX = Math.max(this.paintSweepX, 2.5);
            }
            else
            {
                // Phase 3: Swing overhead & rotate wrist -90 deg inward to paint Right Flank (Y < 0)!
                const u = (t - 7.5) / 3.0;
                gx = -1.95 + u * 3.90;
                const halfW = getVehicleHalfWidth(gx);
                gy = -(halfW + 0.40);
                gz = 0.86 + Math.sin(u * Math.PI * 4.0) * 0.16;
                aim = norm3([0.0, 1.0, -0.18]); // Rotated inward to spray right side panels
                r5.statusText = "Rotating: Right Flank";
            }

            const bridge = [gx, 0.0, 2.75];
            const carriage = [gx, gy, 2.70];
            const wrist = [gx, gy, gz];
            const tip = [wrist[0] + aim[0] * 0.22, wrist[1] + aim[1] * 0.22, wrist[2] + aim[2] * 0.22];
            pushPointOutsideBox(wrist, VehicleSafetyBox, 0.16);
            pushPointOutsideBox(tip, VehicleSafetyBox, 0.10);
            r5.joints = [bridge, carriage, wrist, tip];
            r5.toolDir = aim;
            r5.toolPower = 1.0;

            for (let s = 0; s < 2; s++)
            {
                this.particles.push({
                    pos: [tip[0], tip[1], tip[2]],
                    vel: [
                        aim[0] * 1.9 + (Math.random() - 0.5) * 0.48,
                        aim[1] * 1.9 + (Math.random() - 0.5) * 0.48,
                        aim[2] * 1.9 + (Math.random() - 0.5) * 0.35,
                    ],
                    col: [...this.targetPaintRgb], life: 0.0, maxLife: 0.42, size: 0.046,
                });
            }
        }
        else
        {
            r5.toolPower = 0.0;
            r5.joints = [[r5.parkTarget[0], 0, 2.75], [r5.parkTarget[0], r5.parkTarget[1], 2.70], r5.parkTarget, [r5.parkTarget[0], r5.parkTarget[1], r5.parkTarget[2] - 0.22]];
            r5.toolDir = [0, 0, -1];
        }

        // R6: Surface Polisher & High-Pressure Water Wash Robot (Left Mid-Bay [0.05, +2.42, 0])
        const r6 = this.getRobot("r6");
        if (r6.enabled)
        {
            r6.cycleTime = (r6.cycleTime + dt * r6.speedMult) % 8.0;
            const t = r6.cycleTime;
            const px = -0.65 + Math.sin(t * 1.4) * 0.72;
            const isWashing = t < 3.6;
            const tip = isWashing
                ? [px, 1.24, 1.10 + Math.cos(t * 2.5) * 0.10]
                : [px, 1.18, 0.94 + Math.sin(t * 3.0) * 0.12];
            const wrist = [tip[0], tip[1] + 0.34, tip[2] + 0.16];
            this._solvePedestalIk(r6, wrist, tip);
            r6.toolDir = norm3([tip[0] - wrist[0], tip[1] - wrist[1], tip[2] - wrist[2]]);
            r6.toolSpinRad += dt * (isWashing ? 4.0 : 34.0);
            r6.toolPower = 1.0;
            r6.statusText = isWashing ? "Water Pressure Wash" : "Rotary Buffing";
            this.polishPct = Math.min(100, this.polishPct + dt * 5.0);
            if (this.polishPct >= 100 && this.autoSequence) this.polishPct = 20.0;

            if (isWashing && Math.random() < 0.7)
            {
                // Translucent cyan-white water spray droplets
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
            this._solvePedestalIk(r6, [0.05, 2.08, 1.48], r6.parkTarget);
            r6.toolDir = [0, -1, -0.35];
        }

        // R7: Crane-Mounted Humanoid 2-Arm Engine Inspector (Front Bay [3.26, 0, 0])
        const r7 = this.getRobot("r7");
        if (r7.enabled)
        {
            r7.cycleTime += dt * r7.speedMult;
            this.hoodOpen01 = Math.min(1.0, this.hoodOpen01 + dt * 2.0);
            const swayY = Math.sin(r7.cycleTime * 0.85) * 0.24;
            const bobZ  = Math.sin(r7.cycleTime * 1.7) * 0.04;

            const craneBase  = [3.26, 0.0, 2.10];
            const boomElbow  = [2.88, swayY * 0.4, 2.38];
            const craneWrist = [2.62, swayY * 0.85, 1.98 + bobZ];
            const torsoPos   = [2.60, swayY, 1.56 + bobZ];

            r7.joints = [craneBase, boomElbow, craneWrist, torsoPos];
            r7.toolPower = 1.0;
            r7.statusText = "Inspecting 800V Bay";

            // Humanoid left & right 2-arm kinematics inspecting front engine bay (X ~ 2.0..2.2)
            const lWave = Math.sin(r7.cycleTime * 2.1) * 0.12;
            const rWave = Math.cos(r7.cycleTime * 1.9) * 0.12;
            const lShoulder = [torsoPos[0] - 0.06, torsoPos[1] + 0.20, torsoPos[2] + 0.06];
            const rShoulder = [torsoPos[0] - 0.06, torsoPos[1] - 0.20, torsoPos[2] + 0.06];
            const lElbow    = [torsoPos[0] - 0.22, torsoPos[1] + 0.26, torsoPos[2] - 0.12];
            const rElbow    = [torsoPos[0] - 0.22, torsoPos[1] - 0.26, torsoPos[2] - 0.12];
            const lHand     = [2.22, torsoPos[1] + 0.16 + lWave, 1.24 + Math.sin(r7.cycleTime * 3.0) * 0.05];
            const rHand     = [2.20, torsoPos[1] - 0.16 + rWave, 1.22 + Math.cos(r7.cycleTime * 2.6) * 0.05];

            pushPointOutsideBox(lHand, VehicleSafetyBox, 0.09);
            pushPointOutsideBox(rHand, VehicleSafetyBox, 0.09);

            r7.humanoid = {
                torsoPos,
                headYaw: swayY * 0.4,
                headPitch: 0.42 + Math.sin(r7.cycleTime * 1.4) * 0.08,
                leftArm: [lShoulder, lElbow, lHand],
                rightArm: [rShoulder, rElbow, rHand],
                scanTarget: [1.85, swayY * 0.5, 0.94],
            };
            r7.toolDir = norm3([r7.humanoid.scanTarget[0] - torsoPos[0], r7.humanoid.scanTarget[1] - torsoPos[1], r7.humanoid.scanTarget[2] - torsoPos[2]]);
        }
        else
        {
            r7.toolPower = 0.0;
            this.hoodOpen01 = Math.max(0.0, this.hoodOpen01 - dt * 2.0);
            const torsoPos = [2.95, 0.0, 1.66];
            r7.joints = [[3.26, 0, 2.10], [3.05, 0, 2.38], [2.96, 0, 2.05], torsoPos];
            r7.humanoid = {
                torsoPos,
                headYaw: 0, headPitch: 0.1,
                leftArm: [[2.90, 0.20, 1.72], [2.88, 0.24, 1.48], [2.85, 0.22, 1.28]],
                rightArm: [[2.90, -0.20, 1.72], [2.88, -0.24, 1.48], [2.85, -0.22, 1.28]],
                scanTarget: [2.3, 0, 1.1],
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
                const d = signedDistancePointToBox(p, VehicleSafetyBox);
                if (d < minClr) minClr = d;
                if (d < 0.03)
                {
                    pushPointOutsideBox(p, VehicleSafetyBox, 0.08);
                    collisions++;
                }
            }
        }

        // Pairwise separation across all 7 robots' active wrist/tip links
        for (let i = 0; i < this.robots.length; i++)
        {
            for (let k = i + 1; k < this.robots.length; k++)
            {
                const a = this.robots[i].joints[2];
                const b = this.robots[i].joints[3];
                const c = this.robots[k].joints[2];
                const d = this.robots[k].joints[3];
                const sep = Math.sqrt(Math.min(
                    distSqPointToSegment(c, a, b),
                    distSqPointToSegment(d, a, b),
                    distSqPointToSegment(a, c, d),
                    distSqPointToSegment(b, c, d)
                ));
                if (sep < minClr) minClr = sep;
                if (sep < 0.26)
                {
                    const dx = c[0] - a[0], dy = c[1] - a[1], dz = c[2] - a[2];
                    const l = Math.hypot(dx, dy, dz) || 1.0;
                    const push = (0.32 - sep) * 0.5;
                    c[0] += (dx / l) * push; c[1] += (dy / l) * push; c[2] += (dz / l) * push;
                    a[0] -= (dx / l) * push; a[1] -= (dy / l) * push; a[2] -= (dz / l) * push;
                }
            }
        }

        this.minClearanceM = Math.max(0.08, minClr);
        this.collisionCount = collisions;
    }

    step(dtSec)
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.elapsedSec += dt;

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
            p.vel[2] -= 2.4 * dt;
            if (p.pos[2] < 0.04)
            {
                p.pos[2] = 0.04;
                p.vel[2] *= -0.25;
            }
        }
        if (this.particles.length > 320)
        {
            this.particles.splice(0, this.particles.length - 320);
        }
    }
}
