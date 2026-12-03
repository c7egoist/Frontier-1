/*============================================================================================================================================
                                                  ROBOTBAYKINEMATICS.JS
============================================================================================================================================*/
// 5-Robot 6-DOF Articulated Kinematics, Synchronized Service Cycles & Capsule-vs-Vehicle/Robot Collision Avoidance

export const PaintFinishSwatches = Object.freeze([
    { id: "obsidian", label: "Obsidian", rgb: [0.11, 0.12, 0.15] },
    { id: "ember",    label: "Ember Red", rgb: [0.78, 0.16, 0.14] },
    { id: "sapphire", label: "Sapphire", rgb: [0.12, 0.28, 0.58] },
    { id: "emerald",  label: "Emerald",  rgb: [0.09, 0.34, 0.24] },
    { id: "copper",   label: "Copper",   rgb: [0.72, 0.38, 0.19] },
]);

// Vehicle Safety Exclusion Box (RH Z-up, meters) enclosing ControlVehicle body
const VehicleSafetyBox = Object.freeze({
    minX: -2.42, maxX: 2.48,
    minY: -1.10, maxY: 1.10,
    minZ: 0.08,  maxZ: 1.44,
});

function clamp(v, lo, hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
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

function distSqPointToSegment(p, a, b)
{
    const abx = b[0] - a[0], aby = b[1] - a[1], abz = b[2] - a[2];
    const lenSq = abx * abx + aby * aby + abz * abz;
    if (lenSq < 1e-6)
    {
        return (p[0] - a[0]) ** 2 + (p[1] - a[1]) ** 2 + (p[2] - a[2]) ** 2;
    }
    const t = clamp(((p[0] - a[0]) * abx + (p[1] - a[1]) * aby + (p[2] - a[2]) * abz) / lenSq, 0.0, 1.0);
    const qx = a[0] + abx * t, qy = a[1] + aby * t, qz = a[2] + abz * t;
    return (p[0] - qx) ** 2 + (p[1] - qy) ** 2 + (p[2] - qz) ** 2;
}

function signedDistancePointToBox(pt, box)
{
    const dx = Math.max(box.minX - pt[0], 0.0, pt[0] - box.maxX);
    const dy = Math.max(box.minY - pt[1], 0.0, pt[1] - box.maxY);
    const dz = Math.max(box.minZ - pt[2], 0.0, pt[2] - box.maxZ);
    if (dx > 0 || dy > 0 || dz > 0)
    {
        return Math.hypot(dx, dy, dz);
    }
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

        // Shared vehicle service readouts
        this.fuelPct = 42.0;
        this.repairPct = 36.0;
        this.flTyreFresh01 = 0.0;
        this.rrTyreFresh01 = 0.0;
        this.flWheelOffset = [0, 0, 0];
        this.rrWheelOffset = [0, 0, 0];

        this.paintIndex = 1; // Default target Ember Red
        this.prevPaintRgb = [0.14, 0.16, 0.20];
        this.targetPaintRgb = [...PaintFinishSwatches[1].rgb];
        this.paintSweepX = -2.8;
        this.paintActive = true;

        this.particles = []; // { pos:[x,y,z], vel:[x,y,z], col:[r,g,b], life, maxLife, size }

        // 5 Industrial Robots positioned cleanly in non-overlapping bay zones
        this.robots = [
            {
                id: "r1",
                code: "R1",
                title: "Tyre Drill FL",
                role: "Front-Left Wheel Change",
                equipment: "Pneumatic Impact Drill",
                type: "pedestal",
                accent: [0.96, 0.62, 0.14], // Industrial Amber
                basePos: [1.73, 2.38, 0.0],
                shoulderZ: 0.72,
                lenUpper: 1.05,
                lenFore: 0.96,
                toolLen: 0.34,
                parkTarget: [1.73, 1.92, 1.15],
                targetPos: [1.73, 1.92, 1.15],
                toolDir: [0, -1, 0],
                enabled: true,
                speedMult: 1.0,
                cycleTime: 0.0,
                toolSpinRad: 0.0,
                toolPower: 0.0,
                statusText: "Unbolting FL",
                joints: [[1.73, 2.38, 0.72], [1.73, 2.2, 1.5], [1.73, 1.6, 1.0], [1.73, 1.4, 0.6]],
            },
            {
                id: "r2",
                code: "R2",
                title: "Tyre Drill RR",
                role: "Rear-Right Wheel Change",
                equipment: "Dual-Spindle Impact Drill",
                type: "pedestal",
                accent: [0.96, 0.62, 0.14], // Industrial Amber
                basePos: [-1.67, -2.38, 0.0],
                shoulderZ: 0.72,
                lenUpper: 1.05,
                lenFore: 0.96,
                toolLen: 0.34,
                parkTarget: [-1.67, -1.92, 1.15],
                targetPos: [-1.67, -1.92, 1.15],
                toolDir: [0, 1, 0],
                enabled: true,
                speedMult: 1.0,
                cycleTime: 1.8,
                toolSpinRad: 0.0,
                toolPower: 0.0,
                statusText: "Torque Check RR",
                joints: [[-1.67, -2.38, 0.72], [-1.67, -2.2, 1.5], [-1.67, -1.6, 1.0], [-1.67, -1.4, 0.6]],
            },
            {
                id: "r3",
                code: "R3",
                title: "Arc Welder",
                role: "Chassis & Sill Repair",
                equipment: "TIG Arc Welding Torch",
                type: "pedestal",
                accent: [0.28, 0.78, 1.0], // Electric Plasma Blue
                basePos: [1.45, -2.38, 0.0],
                shoulderZ: 0.76,
                lenUpper: 1.12,
                lenFore: 1.02,
                toolLen: 0.36,
                parkTarget: [1.45, -1.95, 1.38],
                targetPos: [1.45, -1.95, 1.38],
                toolDir: [0, 1, -0.25],
                enabled: true,
                speedMult: 1.0,
                cycleTime: 0.6,
                toolSpinRad: 0.0,
                toolPower: 0.0,
                statusText: "Seam Welding",
                joints: [[1.45, -2.38, 0.76], [1.45, -2.1, 1.6], [1.1, -1.5, 1.1], [0.95, -1.25, 0.72]],
            },
            {
                id: "r4",
                code: "R4",
                title: "Refuel Arm",
                role: "Liquid-Cooled 800V Refuel",
                equipment: "Automated Coupling Nozzle",
                type: "pedestal",
                accent: [0.18, 0.88, 0.62], // Emerald Energy
                basePos: [-1.52, 2.38, 0.0],
                shoulderZ: 0.76,
                lenUpper: 1.10,
                lenFore: 0.98,
                toolLen: 0.34,
                parkTarget: [-1.52, 1.95, 1.32],
                targetPos: [-1.52, 1.95, 1.32],
                toolDir: [0, -1, -0.15],
                enabled: true,
                speedMult: 1.0,
                cycleTime: 0.4,
                toolSpinRad: 0.0,
                toolPower: 0.0,
                statusText: "Docking Nozzle",
                joints: [[-1.52, 2.38, 0.76], [-1.52, 2.1, 1.6], [-1.45, 1.5, 1.2], [-1.36, 1.24, 0.95]],
            },
            {
                id: "r5",
                code: "R5",
                title: "Paint Gantry",
                role: "Overhead HVLP Body Coating",
                equipment: "Twin-Fan Spray Atomizer",
                type: "gantry",
                accent: [0.94, 0.34, 0.44], // Dynamic Paint Hue
                basePos: [0.0, 0.0, 2.72],
                parkTarget: [-2.1, 0.0, 2.15],
                targetPos: [-2.1, 0.0, 2.15],
                toolDir: [0, 0, -1],
                enabled: true,
                speedMult: 1.0,
                cycleTime: 0.0,
                toolSpinRad: 0.0,
                toolPower: 0.0,
                statusText: "Spraying Coat",
                joints: [[0, 0, 2.72], [0, 0, 2.35], [0, 0, 2.02], [0, 0, 1.84]],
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
        if (id === "r5")
        {
            this.paintSweepX = -2.6;
        }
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

        // Keep wrist outside vehicle hull before IK
        const safeWrist = [...wristTarget];
        pushPointOutsideBox(safeWrist, VehicleSafetyBox, 0.16);

        const dx = safeWrist[0] - bx;
        const dy = safeWrist[1] - by;
        const dz = safeWrist[2] - sz;
        const horiz = Math.hypot(dx, dy);
        const reach = clamp(Math.hypot(horiz, dz), 0.35, robot.lenUpper + robot.lenFore - 0.04);

        const ux = horiz > 1e-4 ? dx / horiz : 0.0;
        const uy = horiz > 1e-4 ? dy / horiz : 1.0;

        // Law of cosines in the vertical plane of (horiz, dz)
        const L1 = robot.lenUpper;
        const L2 = robot.lenFore;
        const baseAngle = Math.atan2(dz, horiz);
        const cosAlpha = clamp((L1 * L1 + reach * reach - L2 * L2) / (2 * L1 * reach), -0.99, 0.99);
        const alpha = Math.acos(cosAlpha);
        const shoulderAngle = baseAngle + elbowUpBias * alpha;

        const elHoriz = Math.cos(shoulderAngle) * L1;
        const elZ = sz + Math.sin(shoulderAngle) * L1;
        const elbowJoint = [bx + ux * elHoriz, by + uy * elHoriz, elZ];
        pushPointOutsideBox(elbowJoint, VehicleSafetyBox, 0.16);

        const tipSafe = [...toolTipTarget];
        pushPointOutsideBox(tipSafe, VehicleSafetyBox, 0.085);

        robot.joints = [baseJoint, elbowJoint, safeWrist, tipSafe];
    }

    _solveGantryIk(robot, nozzlePos, aimDir)
    {
        const gx = clamp(nozzlePos[0], -2.35, 2.35);
        const gy = clamp(nozzlePos[1], -1.35, 1.35);
        const gz = clamp(nozzlePos[2], 1.62, 2.38);

        const bridge = [gx, 0.0, 2.72];
        const carriage = [gx, gy, 2.68];
        const wrist = [gx, gy, gz];
        const dir = norm3(aimDir);
        const tip = [
            wrist[0] + dir[0] * 0.24,
            wrist[1] + dir[1] * 0.24,
            Math.max(1.56, wrist[2] + dir[2] * 0.24),
        ];
        robot.joints = [bridge, carriage, wrist, tip];
    }

    _updateRobotTrajectories(dt)
    {
        // R1: Front-Left Tyre Changer (FL Hub at [1.7274, 1.0475, 0.508])
        const r1 = this.getRobot("r1");
        if (r1.enabled)
        {
            r1.cycleTime = (r1.cycleTime + dt * r1.speedMult) % 9.0;
            const t = r1.cycleTime;
            if (t < 2.2)
            {
                // Approach & unbolt FL wheel
                const u = Math.min(1, t / 1.2);
                const tip = mix3([1.73, 1.75, 0.92], [1.73, 1.28, 0.52], u);
                const wrist = [tip[0], tip[1] + 0.34, tip[2] + 0.06];
                this._solvePedestalIk(r1, wrist, tip);
                r1.toolSpinRad += dt * 32.0;
                r1.toolPower = t > 0.8 ? 1.0 : 0.2;
                r1.statusText = "Unbolting FL";
                this.flWheelOffset = [0, 0, 0];
            }
            else if (t < 4.5)
            {
                // Extract old wheel smoothly away from axle
                const u = Math.sin(((t - 2.2) / 2.3) * Math.PI * 0.5);
                this.flWheelOffset = [0, u * 0.52, u * 0.06];
                const tip = [1.73, 1.28 + u * 0.52, 0.52 + u * 0.06];
                this._solvePedestalIk(r1, [tip[0], tip[1] + 0.34, tip[2] + 0.08], tip);
                r1.toolSpinRad += dt * 6.0;
                r1.toolPower = 0.4;
                r1.statusText = "Removing Old Tyre";
                if (t > 4.2) this.flTyreFresh01 = 1.0;
            }
            else if (t < 6.8)
            {
                // Seat fresh wheel back onto FL hub
                const u = 1.0 - Math.sin(((t - 4.5) / 2.3) * Math.PI * 0.5);
                this.flWheelOffset = [0, u * 0.52, u * 0.06];
                const tip = [1.73, 1.28 + u * 0.52, 0.52 + u * 0.06];
                this._solvePedestalIk(r1, [tip[0], tip[1] + 0.34, tip[2] + 0.08], tip);
                r1.toolPower = 0.5;
                r1.statusText = "Mounting New Tyre";
            }
            else
            {
                // Final torque tightening with drill sparks/LED
                this.flWheelOffset = [0, 0, 0];
                const lugAngle = ((t - 6.8) / 2.2) * Math.PI * 2;
                const tip = [1.73 + Math.cos(lugAngle) * 0.08, 1.26, 0.52 + Math.sin(lugAngle) * 0.08];
                this._solvePedestalIk(r1, [tip[0], tip[1] + 0.34, tip[2] + 0.04], tip);
                r1.toolSpinRad += dt * 40.0;
                r1.toolPower = 1.0;
                r1.statusText = "Torquing Lugs 140Nm";
            }
            r1.toolDir = [0, -1, 0];
        }
        else
        {
            this.flWheelOffset = [0, 0, 0];
            r1.toolPower = 0.0;
            this._solvePedestalIk(r1, [1.73, 2.08, 1.22], r1.parkTarget);
            r1.toolDir = [0, -1, 0];
        }

        // R2: Rear-Right Tyre Changer (RR Hub at [-1.6686, -1.0475, 0.508])
        const r2 = this.getRobot("r2");
        if (r2.enabled)
        {
            r2.cycleTime = (r2.cycleTime + dt * r2.speedMult) % 9.0;
            const t = r2.cycleTime;
            if (t < 2.2)
            {
                const u = Math.min(1, t / 1.2);
                const tip = mix3([-1.67, -1.75, 0.92], [-1.67, -1.28, 0.52], u);
                this._solvePedestalIk(r2, [tip[0], tip[1] - 0.34, tip[2] + 0.06], tip);
                r2.toolSpinRad += dt * 32.0;
                r2.toolPower = t > 0.8 ? 1.0 : 0.2;
                r2.statusText = "Unbolting RR";
                this.rrWheelOffset = [0, 0, 0];
            }
            else if (t < 4.5)
            {
                const u = Math.sin(((t - 2.2) / 2.3) * Math.PI * 0.5);
                this.rrWheelOffset = [0, -u * 0.52, u * 0.06];
                const tip = [-1.67, -1.28 - u * 0.52, 0.52 + u * 0.06];
                this._solvePedestalIk(r2, [tip[0], tip[1] - 0.34, tip[2] + 0.08], tip);
                r2.toolPower = 0.4;
                r2.statusText = "Extracting RR Tyre";
                if (t > 4.2) this.rrTyreFresh01 = 1.0;
            }
            else if (t < 6.8)
            {
                const u = 1.0 - Math.sin(((t - 4.5) / 2.3) * Math.PI * 0.5);
                this.rrWheelOffset = [0, -u * 0.52, u * 0.06];
                const tip = [-1.67, -1.28 - u * 0.52, 0.52 + u * 0.06];
                this._solvePedestalIk(r2, [tip[0], tip[1] - 0.34, tip[2] + 0.08], tip);
                r2.toolPower = 0.5;
                r2.statusText = "Seating RR Tyre";
            }
            else
            {
                this.rrWheelOffset = [0, 0, 0];
                const lugAngle = ((t - 6.8) / 2.2) * Math.PI * 2;
                const tip = [-1.67 + Math.cos(lugAngle) * 0.08, -1.26, 0.52 + Math.sin(lugAngle) * 0.08];
                this._solvePedestalIk(r2, [tip[0], tip[1] - 0.34, tip[2] + 0.04], tip);
                r2.toolSpinRad += dt * 40.0;
                r2.toolPower = 1.0;
                r2.statusText = "Torquing Lugs 140Nm";
            }
            r2.toolDir = [0, 1, 0];
        }
        else
        {
            this.rrWheelOffset = [0, 0, 0];
            r2.toolPower = 0.0;
            this._solvePedestalIk(r2, [-1.67, -2.08, 1.22], r2.parkTarget);
            r2.toolDir = [0, 1, 0];
        }

        // R3: Arc Welding Repair Robot (Front-Right Rocker / Fender Seam)
        const r3 = this.getRobot("r3");
        if (r3.enabled)
        {
            r3.cycleTime = (r3.cycleTime + dt * r3.speedMult) % 6.0;
            const u = 0.5 + 0.5 * Math.sin(r3.cycleTime * Math.PI * 0.65);
            const tip = [0.45 + u * 0.85, -1.20, 0.58 + Math.sin(u * Math.PI) * 0.14];
            const wrist = [tip[0] + 0.06, tip[1] - 0.34, tip[2] + 0.18];
            this._solvePedestalIk(r3, wrist, tip);
            r3.toolDir = norm3([tip[0] - wrist[0], tip[1] - wrist[1], tip[2] - wrist[2]]);
            r3.toolPower = 0.7 + 0.3 * Math.sin(this.elapsedSec * 28.0);
            r3.statusText = "Arc Welding Sill";
            this.repairPct = Math.min(100, this.repairPct + dt * 4.5);
            if (this.repairPct >= 100 && this.autoSequence) this.repairPct = 20.0;

            // Emit hot arc welding sparks
            if (Math.random() < 0.75)
            {
                this.particles.push({
                    pos: [tip[0], tip[1] + 0.05, tip[2]],
                    vel: [(Math.random() - 0.5) * 1.6, -0.4 - Math.random() * 1.4, 0.4 + Math.random() * 1.4],
                    col: [0.45, 0.85, 1.0],
                    life: 0.0,
                    maxLife: 0.32 + Math.random() * 0.25,
                    size: 0.026,
                });
            }
        }
        else
        {
            r3.toolPower = 0.0;
            this._solvePedestalIk(r3, [1.45, -2.10, 1.44], r3.parkTarget);
            r3.toolDir = [0, 1, -0.2];
        }

        // R4: High-Speed Refuel / 800V Coupling Arm (Rear-Left Charge/Fuel Port)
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
                r4.toolPower = 0.2;
                r4.statusText = "Aligning Port";
            }
            else if (r4.cycleTime < 6.5)
            {
                tip = dockTip;
                r4.toolPower = 1.0;
                this.fuelPct = Math.min(100, this.fuelPct + dt * 8.5);
                if (this.fuelPct >= 99.5 && this.autoSequence) this.fuelPct = 25.0;
                r4.statusText = `Refueling ${Math.round(this.fuelPct)}%`;
                if (Math.random() < 0.38)
                {
                    this.particles.push({
                        pos: [tip[0], tip[1] + 0.14, tip[2]],
                        vel: [(Math.random() - 0.5) * 0.15, -0.65, (Math.random() - 0.5) * 0.15],
                        col: [0.18, 0.92, 0.68],
                        life: 0.0,
                        maxLife: 0.36,
                        size: 0.024,
                    });
                }
            }
            else
            {
                tip = mix3(dockTip, hoverTip, (r4.cycleTime - 6.5) / 1.5);
                r4.toolPower = 0.15;
                r4.statusText = "Purging Coupling";
            }
            const wrist = [tip[0] - 0.08, tip[1] + 0.34, tip[2] + 0.10];
            this._solvePedestalIk(r4, wrist, tip);
            r4.toolDir = norm3([tip[0] - wrist[0], tip[1] - wrist[1], tip[2] - wrist[2]]);
        }
        else
        {
            r4.toolPower = 0.0;
            this._solvePedestalIk(r4, [-1.52, 2.08, 1.38], r4.parkTarget);
            r4.toolDir = [0, -1, -0.15];
        }

        // R5: Overhead Gantry HVLP Spray-Paint Robot (Strictly Z >= 1.62m above chassis)
        const r5 = this.getRobot("r5");
        if (r5.enabled)
        {
            r5.cycleTime += dt * r5.speedMult;
            const sweepPhase = (r5.cycleTime * 0.45) % 4.8;
            const px = -2.2 + (sweepPhase / 4.8) * 4.4;
            const py = Math.sin(r5.cycleTime * 3.1) * 0.92;
            const pz = 1.88 + Math.cos(py * 1.2) * 0.12;
            const aim = norm3([0.0, -py * 0.35, -1.0]);
            this._solveGantryIk(r5, [px, py, pz], aim);
            r5.toolDir = aim;
            r5.toolPower = 1.0;
            r5.statusText = `Painting ${PaintFinishSwatches[this.paintIndex].label}`;
            this.paintSweepX = px + 0.35;

            // Emit spray paint atomized mist cone
            for (let s = 0; s < 2; s++)
            {
                const tip = r5.joints[3];
                this.particles.push({
                    pos: [tip[0], tip[1], tip[2] - 0.04],
                    vel: [
                        aim[0] * 1.8 + (Math.random() - 0.5) * 0.55,
                        aim[1] * 1.8 + (Math.random() - 0.5) * 0.55,
                        aim[2] * 2.1,
                    ],
                    col: [...this.targetPaintRgb],
                    life: 0.0,
                    maxLife: 0.42,
                    size: 0.048,
                });
            }
        }
        else
        {
            r5.toolPower = 0.0;
            this._solveGantryIk(r5, r5.parkTarget, [0, 0, -1]);
            r5.toolDir = [0, 0, -1];
        }
    }

    _enforceInterRobotSafety()
    {
        let minClr = 2.0;
        let collisions = 0;

        // 1. Check all joints & link midpoints against VehicleSafetyBox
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

        // 2. Pairwise separation between different robots' wrists/tips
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
                if (sep < 0.25)
                {
                    // Push wrist links cleanly apart along separation vector
                    const dx = c[0] - a[0], dy = c[1] - a[1], dz = c[2] - a[2];
                    const l = Math.hypot(dx, dy, dz) || 1.0;
                    const push = (0.30 - sep) * 0.5;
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

        // Update particles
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
        if (this.particles.length > 260)
        {
            this.particles.splice(0, this.particles.length - 260);
        }
    }
}
