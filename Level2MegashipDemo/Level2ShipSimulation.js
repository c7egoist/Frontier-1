/*============================================================================================================================================
                                               LEVEL2SHIPSIMULATION.JS
============================================================================================================================================*/
// Collapsing Megaship Simulation: Space (Air-Pressure Breaches, Low-G, Asteroids) vs Earth Re-entry (40/90-deg Roll, Gravity Collapse),
// Detaching/Re-attaching Modules, Proximity Airlocks, Swinging Girders, Sliding Cargo, Explosions & 6 Simulated Racers.

import {
    ShipSpec,
    AirlockStations,
    DetachableSections,
    BreachedBays,
} from "./Level2ShipGeometry.js";

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function lerp(a, b, t) { return a + (b - a) * t; }

function mat4Mul(a, b)
{
    const out = new Float32Array(16);
    for (let c = 0; c < 4; c++)
    {
        for (let r = 0; r < 4; r++)
        {
            out[c * 4 + r] =
                a[0 * 4 + r] * b[c * 4 + 0] +
                a[1 * 4 + r] * b[c * 4 + 1] +
                a[2 * 4 + r] * b[c * 4 + 2] +
                a[3 * 4 + r] * b[c * 4 + 3];
        }
    }
    return out;
}

export function buildTransformMatrix(x, y, z, yaw, pitch, roll, sx = 1.0, sy = 1.0, sz = 1.0)
{
    const out = new Float32Array(16);
    const cx = Math.cos(roll), sxr = Math.sin(roll);
    const cy = Math.cos(pitch), syr = Math.sin(pitch);
    const cz = Math.cos(yaw), szr = Math.sin(yaw);

    out[0]  = (cz * cy) * sx;
    out[1]  = (szr * cy) * sx;
    out[2]  = (-syr) * sx;
    out[3]  = 0.0;

    out[4]  = (cz * syr * sxr - szr * cx) * sy;
    out[5]  = (szr * syr * sxr + cz * cx) * sy;
    out[6]  = (cy * sxr) * sy;
    out[7]  = 0.0;

    out[8]  = (cz * syr * cx + szr * sxr) * sz;
    out[9]  = (szr * syr * cx - cz * sxr) * sz;
    out[10] = (cy * cx) * sz;
    out[11] = 0.0;

    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0;
    return out;
}

function buildSectionLocalMatrix(tx, ty, tz, rx, ry, rz, pivotX)
{
    // Pivot around (pivotX, 0, 5.5) so detached/tilted modules rotate cleanly about spine center
    const px = pivotX, py = 0.0, pz = 5.5;
    const m = buildTransformMatrix(0, 0, 0, rz, ry, rx, 1, 1, 1);
    m[12] = px + tx - (m[0] * px + m[4] * py + m[8]  * pz);
    m[13] = py + ty - (m[1] * px + m[5] * py + m[9]  * pz);
    m[14] = pz + tz - (m[2] * px + m[6] * py + m[10] * pz);
    return m;
}

export class Level2ShipSimulation
{
    constructor()
    {
        this.regime = "atmosphere"; // "atmosphere" | "space"
        this.rollPreset = "auto";   // "0" | "40" | "90" | "auto"
        this.timeSec = 0.0;

        this.shipRollRad = 0.0;
        this.shipPitchRad = 0.0;
        this.shipMatrix = new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);

        this.slotTransforms = new Float32Array(48 * 16);
        this.sectionStates = [];
        for (let s = 0; s < ShipSpec.sectionCount; s++)
        {
            this.sectionStates.push({
                dx: 0, dy: 0, dz: 0,
                rx: 0, ry: 0, rz: 0,
                detached: false,
                detachTimer: 0.0,
            });
        }
        this.manualDetachHold = false;

        // Proximity Airlocks
        this.airlocks = AirlockStations.map(a => ({
            id: a.id,
            x: a.x,
            openAmt: 0.0,
            active: false,
        }));

        // 6 Simulated AI Players racing across the Megaship (-450 -> +450)
        this.racers = this._createRacers();

        // Cargo pods sliding/floating inside cargo bays (Sections 2, 4, 6)
        this.cargoPods = this._createCargoPods();

        // Swinging overhead girders
        this.swingGirders = [
            { x: -242.0, y: -4.0, z: 16.5, phase: 0.2, angle: 0.0 },
            { x: -58.0,  y:  5.0, z: 16.5, phase: 1.7, angle: 0.0 },
            { x:  112.0, y: -3.5, z: 16.5, phase: 2.9, angle: 0.0 },
            { x:  304.0, y:  4.5, z: 16.5, phase: 4.1, angle: 0.0 },
        ];

        // Space Asteroids & Debris
        this.asteroids = this._createAsteroids();
        this.debris = this._createDebris();
        this.explosions = [];
        this.nextAutoExplosionSec = 1.2;

        // Unreal-Style WASD Camera
        this.camPos = [-285.0, -52.0, 26.0];
        this.camYaw = 0.48;
        this.camPitch = -0.14;
        this.camMoveSpeed = 38.0;
        this.followRacerIdx = -1; // -1 = full free-roam Unreal WASD
    }

    _createRacers()
    {
        const meshes = ["racerCyan", "racerRed", "racerGold", "racerLime", "racerCyan", "racerRed"];
        const list = [];
        for (let i = 0; i < 6; i++)
        {
            list.push({
                id: i,
                meshKey: meshes[i],
                x: -435.0 + i * 115.0,
                y: -6.5 + (i % 4) * 4.2,
                z: 0.0,
                vz: 0.0,
                speed: 36.0 + (i % 3) * 4.5,
                yaw: 0.0,
                targetY: -6.5 + (i % 4) * 4.2,
            });
        }
        return list;
    }

    _createCargoPods()
    {
        const pods = [];
        const stations = [
            { x: -245, y: -11, bay: 2, mesh: "cargoOrange" },
            { x: -212, y:  9,  bay: 2, mesh: "cargoBlue" },
            { x: -72,  y: -12, bay: 4, mesh: "cargoBlue" },
            { x: -34,  y:  10, bay: 4, mesh: "cargoOrange" },
            { x:  105, y: -10, bay: 6, mesh: "cargoOrange" },
            { x:  142, y:  11, bay: 6, mesh: "cargoBlue" },
            { x:  296, y: -8,  bay: 8, mesh: "cargoOrange" },
        ];
        stations.forEach((st, idx) => {
            pods.push({
                id: idx,
                meshKey: st.mesh,
                bay: st.bay,
                homeX: st.x,
                x: st.x,
                y: st.y,
                z: 0.0,
                vx: 0.0,
                vy: 0.0,
                vz: 0.0,
                rx: 0.0,
                ry: 0.0,
                rz: (idx % 2 === 0 ? 0.08 : -0.11),
            });
        });
        return pods;
    }

    _createAsteroids()
    {
        const list = [];
        for (let i = 0; i < 14; i++)
        {
            const targetBay = i % 2 === 0 ? BreachedBays[0] : BreachedBays[1];
            list.push({
                id: i,
                x: targetBay.holeX + ((i % 5) - 2) * 38.0,
                y: (i % 2 === 0 ? 180.0 : -180.0) + (i % 3) * 40.0,
                z: 28.0 + (i % 4) * 14.0,
                vx: ((i % 3) - 1) * 12.0,
                vy: (i % 2 === 0 ? -52.0 : 52.0),
                vz: -8.0 - (i % 3) * 4.0,
                scale: 2.4 + (i % 4) * 1.4,
                rx: i * 0.5, ry: i * 0.3, rz: i * 0.7,
            });
        }
        return list;
    }

    _createDebris()
    {
        const list = [];
        for (let i = 0; i < 24; i++)
        {
            list.push({
                id: i,
                x: -360.0 + (i / 24) * 720.0,
                y: ((i % 5) - 2) * 8.0,
                z: 4.0 + (i % 6) * 2.5,
                vx: ((i % 3) - 1) * 6.0,
                vy: ((i % 4) - 1.5) * 4.0,
                vz: ((i % 2) - 0.5) * 3.0,
                scale: 0.55 + (i % 3) * 0.35,
                rx: i * 0.6, ry: i * 0.9, rz: i * 0.4,
            });
        }
        return list;
    }

    setRegime(regime)
    {
        if (regime !== "space" && regime !== "atmosphere") return;
        this.regime = regime;
        this.spawnExplosion(-228.0, 12.0, 5.5, 9.5);
    }

    setRollPreset(preset)
    {
        this.rollPreset = preset;
    }

    triggerSectionDetach()
    {
        this.manualDetachHold = !this.manualDetachHold;
        for (const s of DetachableSections)
        {
            const pivotX = ShipSpec.xMin + (s + 0.5) * ShipSpec.sectionLength;
            this.spawnExplosion(pivotX - 42.0, 0.0, 6.0, 10.5);
        }
    }

    spawnExplosion(localX, localY, localZ, maxRadius = 11.0)
    {
        this.explosions.push({
            x: localX,
            y: localY,
            z: localZ,
            age: 0.0,
            life: 1.15,
            maxRadius,
        });
        if (this.explosions.length > 18) this.explosions.shift();
    }

    setCameraBookmark(name)
    {
        this.followRacerIdx = -1;
        if (name === "exterior")
        {
            this.camPos = [-285.0, -76.0, 32.0];
            this.camYaw = 0.46;
            this.camPitch = -0.14;
        }
        else if (name === "tunnel")
        {
            // Inside Panoramic Observation Tunnel C looking forward + through glass at Earth!
            this.camPos = [-6.0, 0.0, 4.2];
            this.camYaw = 0.16;
            this.camPitch = -0.02;
        }
        else if (name === "breach")
        {
            // Inside Breached Cargo Bay Alpha overlooking hole, air vents, asteroids & cargo!
            this.camPos = [-258.0, -9.0, 6.2];
            this.camYaw = 0.48;
            this.camPitch = -0.04;
        }
        else if (name === "airlock")
        {
            this.camPos = [-22.0, -3.5, 4.0];
            this.camYaw = 0.06;
            this.camPitch = -0.02;
        }
        else if (name === "chase")
        {
            this.followRacerIdx = 0;
        }
    }

    getCameraBasis()
    {
        const cy = Math.cos(this.camYaw), sy = Math.sin(this.camYaw);
        const cp = Math.cos(this.camPitch), sp = Math.sin(this.camPitch);
        const fwd = [cp * cy, cp * sy, sp];
        const right = [sy, -cy, 0.0];
        const up = [
            right[1] * fwd[2] - right[2] * fwd[1],
            right[2] * fwd[0] - right[0] * fwd[2],
            right[0] * fwd[1] - right[1] * fwd[0],
        ];
        return { fwd, right, up };
    }

    getCameraTarget()
    {
        const { fwd } = this.getCameraBasis();
        return [this.camPos[0] + fwd[0] * 40.0, this.camPos[1] + fwd[1] * 40.0, this.camPos[2] + fwd[2] * 40.0];
    }

    applyUnrealMove(dt, moveInput)
    {
        if (this.followRacerIdx >= 0 && (Math.abs(moveInput.fwd) > 0 || Math.abs(moveInput.right) > 0 || Math.abs(moveInput.up) > 0))
        {
            this.followRacerIdx = -1; // Any WASD press smoothly detaches from racer chase into Unreal free-fly!
        }
        const { fwd, right } = this.getCameraBasis();
        const spd = this.camMoveSpeed * (moveInput.boost ? 2.8 : 1.0) * dt;
        this.camPos[0] += (fwd[0] * moveInput.fwd + right[0] * moveInput.right) * spd;
        this.camPos[1] += (fwd[1] * moveInput.fwd + right[1] * moveInput.right) * spd;
        this.camPos[2] += (fwd[2] * moveInput.fwd + right[2] * moveInput.right + moveInput.up) * spd;
    }

    _localToWorld(lx, ly, lz)
    {
        const m = this.shipMatrix;
        return [
            m[0] * lx + m[4] * ly + m[8]  * lz + m[12],
            m[1] * lx + m[5] * ly + m[9]  * lz + m[13],
            m[2] * lx + m[6] * ly + m[10] * lz + m[14],
        ];
    }

    _worldToLocal(wx, wy, wz)
    {
        const dx = wx - this.shipMatrix[12];
        const dy = wy - this.shipMatrix[13];
        const dz = wz - this.shipMatrix[14];
        const m = this.shipMatrix;
        return [
            m[0] * dx + m[1] * dy + m[2]  * dz,
            m[4] * dx + m[5] * dy + m[6]  * dz,
            m[8] * dx + m[9] * dy + m[10] * dz,
        ];
    }

    step(dtSec, moveInput = { fwd: 0, right: 0, up: 0, boost: false })
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.timeSec += dt;

        // 1) Global Megaship Attitude: Turns smoothly between 0 deg, 40 deg, and 90 deg!
        let targetRoll = 0.0;
        let targetPitch = 0.0;
        if (this.rollPreset === "40")
        {
            targetRoll = 40.0 * Math.PI / 180.0;
            targetPitch = this.regime === "atmosphere" ? -0.14 : -0.05;
        }
        else if (this.rollPreset === "90")
        {
            targetRoll = 90.0 * Math.PI / 180.0;
            targetPitch = this.regime === "atmosphere" ? -0.22 : -0.08;
        }
        else if (this.rollPreset === "auto")
        {
            const cyc = (this.timeSec * 0.14) % 3.0;
            if (cyc < 1.0) targetRoll = 0.0;
            else if (cyc < 2.0) targetRoll = 40.0 * Math.PI / 180.0;
            else targetRoll = 90.0 * Math.PI / 180.0;
            targetPitch = this.regime === "atmosphere"
                ? (-0.18 + Math.sin(this.timeSec * 0.4) * 0.12)
                : (Math.sin(this.timeSec * 0.3) * 0.08);
        }

        const buffetRoll = this.regime === "atmosphere" ? Math.sin(this.timeSec * 6.5) * 0.015 : 0.0;
        this.shipRollRad  = lerp(this.shipRollRad, targetRoll, dt * 1.45) + buffetRoll;
        this.shipPitchRad = lerp(this.shipPitchRad, targetPitch, dt * 1.45);
        this.shipMatrix = buildSectionLocalMatrix(0.0, 0.0, 0.0, this.shipRollRad, this.shipPitchRad, 0.0, 0.0);

        // 2) Articulated Ship Sections: Collapse Shudder + Detaching & Re-attaching Modules (3 & 6)
        for (let s = 0; s < ShipSpec.sectionCount; s++)
        {
            const st = this.sectionStates[s];
            const pivotX = ShipSpec.xMin + (s + 0.5) * ShipSpec.sectionLength;

            if (DetachableSections.includes(s))
            {
                const cycle = ((this.timeSec + s * 4.5) % 14.0);
                const shouldDetach = this.manualDetachHold || (cycle > 4.0 && cycle < 9.5);
                const amt = shouldDetach ? 1.0 : 0.0;
                const prevDet = st.detached;
                st.detached = shouldDetach;
                if (st.detached && !prevDet)
                {
                    this.spawnExplosion(pivotX - 42.0, 0.0, 5.0, 9.5);
                }
                const dirSgn = s === 3 ? 1.0 : -1.0;
                st.dy = lerp(st.dy, dirSgn * 7.5 * amt, dt * 1.6);
                st.dz = lerp(st.dz, -4.5 * amt, dt * 1.6);
                st.rx = lerp(st.rx, dirSgn * 0.14 * amt, dt * 1.6);
                st.ry = lerp(st.ry, 0.05 * amt, dt * 1.6);
            }
            else
            {
                const vib = this.regime === "atmosphere" ? 0.022 : 0.008;
                st.dx = 0.0;
                st.dy = Math.sin(this.timeSec * 3.1 + s) * (this.regime === "atmosphere" ? 0.35 : 0.10);
                st.dz = Math.cos(this.timeSec * 2.4 + s * 1.3) * (this.regime === "atmosphere" ? 0.25 : 0.08);
                st.rx = Math.sin(this.timeSec * 1.8 + s) * vib;
                st.ry = Math.cos(this.timeSec * 1.5 + s) * vib * 0.6;
                st.rz = 0.0;
            }

            const localM = buildSectionLocalMatrix(st.dx, st.dy, st.dz, st.rx, st.ry, st.rz, pivotX);
            const worldM = mat4Mul(this.shipMatrix, localM);
            this.slotTransforms.set(worldM, s * 16);
        }

        // 3) Proximity Airlocks (open when simulated racers OR camera approach, close when they leave!)
        const camLocal = this._worldToLocal(this.camPos[0], this.camPos[1], this.camPos[2]);
        for (const al of this.airlocks)
        {
            let near = Math.abs(camLocal[0] - al.x) < 36.0 && Math.abs(camLocal[1]) < 24.0;
            if (!near)
            {
                for (const r of this.racers)
                {
                    if (Math.abs(r.x - al.x) < 34.0) { near = true; break; }
                }
            }
            al.active = near;
            al.openAmt = lerp(al.openAmt, near ? 1.0 : 0.0, dt * 4.2);
        }

        // 4) Swinging Overhead Girders (pendulum responds to 40/90-deg ship roll!)
        for (const g of this.swingGirders)
        {
            const gravLean = Math.sin(this.shipRollRad) * 0.85;
            const swing = Math.sin(this.timeSec * 2.2 + g.phase) * (this.regime === "atmosphere" ? 0.48 : 0.22);
            g.angle = gravLean + swing;
        }

        // 5) Cargo Pods (Slide laterally under 40/90-deg gravity in Atmosphere, or float/suck toward Hull Breaches in Space!)
        for (const pod of this.cargoPods)
        {
            const breach = BreachedBays.find(b => b.section === pod.bay);
            if (this.regime === "space" && breach)
            {
                // Air-pressure vacuum suction toward breach opening + low-G float
                const dxB = breach.holeX - pod.x;
                const dyB = breach.holeY - pod.y;
                const dzB = breach.holeZ - pod.z;
                const distB = Math.max(2.0, Math.hypot(dxB, dyB, dzB));
                pod.vx += (dxB / distB) * 4.2 * dt;
                pod.vy += (dyB / distB) * 5.2 * dt;
                pod.vz += (dzB / distB) * 2.4 * dt;
                pod.x += pod.vx * dt;
                pod.y += pod.vy * dt;
                pod.z += pod.vz * dt;
                pod.rx += 0.35 * dt;
                pod.ry += 0.25 * dt;
                if (distB < 5.5 || Math.abs(pod.y) > 26.0)
                {
                    pod.x = pod.homeX;
                    pod.y = (pod.id % 2 === 0 ? -11.0 : 10.0);
                    pod.z = 0.0;
                    pod.vx = pod.vy = pod.vz = 0.0;
                    pod.rx = pod.ry = 0.0;
                }
            }
            else
            {
                // Gravity sliding across tilted deck when ship turns 40/90 deg!
                const gravLat = Math.sin(this.shipRollRad) * 14.0;
                pod.vy = lerp(pod.vy, gravLat, dt * 1.4);
                pod.y += pod.vy * dt;
                pod.z = lerp(pod.z, 0.0, dt * 4.0);
                pod.rx = lerp(pod.rx, 0.0, dt * 3.0);
                pod.ry = lerp(pod.ry, 0.0, dt * 3.0);
                if (pod.y > 16.5)  { pod.y = 16.5; pod.vy *= -0.45; }
                if (pod.y < -16.5) { pod.y = -16.5; pod.vy *= -0.45; }
                pod.x = lerp(pod.x, pod.homeX, dt * 0.5);
            }
        }

        // 6) Space Asteroids & Debris Impacts (active in Space; dormant far off in Atmosphere)
        for (const ast of this.asteroids)
        {
            ast.x += ast.vx * dt;
            ast.y += ast.vy * dt;
            ast.z += ast.vz * dt;
            ast.rx += 0.8 * dt;
            ast.ry += 0.6 * dt;

            // Check collision with Megaship hull in Space mode -> trigger impact explosion!
            if (this.regime === "space")
            {
                const loc = this._worldToLocal(ast.x, ast.y, ast.z);
                if (Math.abs(loc[0]) < 440.0 && Math.abs(loc[1]) < 24.0 && loc[2] > -4.0 && loc[2] < 20.0)
                {
                    this.spawnExplosion(loc[0], loc[1], loc[2], 12.0);
                    ast.y = ast.vy < 0 ? 220.0 : -220.0;
                    ast.z = 35.0 + (ast.id % 4) * 14.0;
                }
            }
            if (Math.abs(ast.y) > 280.0 || ast.z < -60.0)
            {
                ast.y = ast.vy < 0 ? 220.0 : -220.0;
                ast.z = 30.0 + (ast.id % 5) * 12.0;
            }
        }

        // Floating / swirling interior debris chunks
        for (const deb of this.debris)
        {
            if (this.regime === "space")
            {
                deb.x += deb.vx * dt;
                deb.y += deb.vy * dt;
                deb.z += Math.sin(this.timeSec * 1.4 + deb.id) * 1.5 * dt;
            }
            else
            {
                deb.x += (deb.vx - 8.0) * dt;
                deb.y += Math.sin(this.shipRollRad) * 6.0 * dt;
                deb.z -= 4.5 * dt;
                if (deb.z < 0.2) deb.z = 11.0;
            }
            deb.rx += 1.4 * dt;
            deb.ry += 1.1 * dt;
            if (deb.x > 440.0) deb.x = -440.0;
            if (deb.x < -440.0) deb.x = 440.0;
            if (Math.abs(deb.y) > 15.0) deb.vy *= -1.0;
        }

        // 7) Periodic Structural & Re-entry Explosions
        this.nextAutoExplosionSec -= dt;
        if (this.nextAutoExplosionSec <= 0.0)
        {
            this.nextAutoExplosionSec = this.regime === "atmosphere" ? 0.95 : 2.1;
            const exX = -350.0 + ((this.timeSec * 137.5) % 700.0);
            const exY = ((Math.sin(this.timeSec * 7.3)) * 12.0);
            const exZ = 2.0 + Math.abs(Math.cos(this.timeSec * 4.1)) * 9.0;
            this.spawnExplosion(exX, exY, exZ, this.regime === "atmosphere" ? 11.5 : 8.5);
        }
        for (let i = this.explosions.length - 1; i >= 0; i--)
        {
            this.explosions[i].age += dt;
            if (this.explosions[i].age >= this.explosions[i].life) this.explosions.splice(i, 1);
        }

        // 8) 6 Simulated AI Players Racing from Stern (-445m) to Bow (+445m) & Weaving Around Hazards!
        for (const r of this.racers)
        {
            const prevX = r.x;
            r.x += r.speed * dt;
            if (r.x > 448.0)
            {
                r.x = -448.0;
                r.z = 0.0;
                r.vz = 0.0;
            }

            // Determine lane avoidance around sliding cargo pods & narrow airlock doors (y within +/-5.2m at airlocks!)
            let desiredY = r.targetY;
            for (const al of this.airlocks)
            {
                if (Math.abs(al.x - r.x) < 28.0) desiredY = clamp(desiredY, -4.2, 4.2);
            }
            for (const pod of this.cargoPods)
            {
                if (pod.x > r.x - 6.0 && pod.x < r.x + 36.0 && Math.abs(pod.y - desiredY) < 3.6)
                {
                    desiredY = pod.y > 0 ? pod.y - 4.5 : pod.y + 4.5;
                }
            }
            // Space breach decompression pull on racer!
            if (this.regime === "space")
            {
                for (const b of BreachedBays)
                {
                    if (r.x > b.xMin && r.x < b.xMax)
                    {
                        desiredY += Math.sign(b.holeY) * 1.8;
                    }
                }
            }
            desiredY = clamp(desiredY, -9.2, 9.2);
            const prevY = r.y;
            r.y = lerp(r.y, desiredY, dt * 3.4);
            r.yaw = lerp(r.yaw, clamp((r.y - prevY) / Math.max(0.1, r.x - prevX), -0.45, 0.45), dt * 6.0);

            // Jump across Section 8 floor gap or detached section gaps!
            const inFloorGap = (r.x > 316.0 && r.x < 342.0);
            if (inFloorGap && r.z <= 0.05)
            {
                r.vz = this.regime === "space" ? 6.5 : 8.5;
            }
            if (r.z > 0.0 || r.vz > 0.0)
            {
                const grav = this.regime === "space" ? 4.5 : 15.5;
                r.vz -= grav * dt;
                r.z += r.vz * dt;
                if (r.z <= 0.0) { r.z = 0.0; r.vz = 0.0; }
            }
        }

        // 9) Update Unreal WASD Camera (or follow lead racer if Chase bookmark active)
        if (this.followRacerIdx >= 0 && this.racers[this.followRacerIdx])
        {
            const lead = this.racers[this.followRacerIdx];
            const secIdx = clamp(Math.floor((lead.x - ShipSpec.xMin) / ShipSpec.sectionLength), 0, 9);
            const st = this.sectionStates[secIdx];
            const wPos = this._localToWorld(lead.x - 13.5, lead.y + st.dy, lead.z + 4.4 + st.dz);
            const wFwd = this._localToWorld(lead.x + 28.0, lead.y + st.dy, lead.z + 2.0 + st.dz);
            this.camPos[0] = lerp(this.camPos[0], wPos[0], dt * 5.0);
            this.camPos[1] = lerp(this.camPos[1], wPos[1], dt * 5.0);
            this.camPos[2] = lerp(this.camPos[2], wPos[2], dt * 5.0);
            const dx = wFwd[0] - this.camPos[0], dy = wFwd[1] - this.camPos[1], dz = wFwd[2] - this.camPos[2];
            this.camYaw = Math.atan2(dy, dx);
            this.camPitch = Math.atan2(dz, Math.max(0.01, Math.hypot(dx, dy)));
        }
        else
        {
            this.applyUnrealMove(dt, moveInput);
        }
    }

    collectDynamicInstances()
    {
        const byMesh = {
            earth: [],
            airlockLeaf: [],
            racerCyan: [],
            racerRed: [],
            racerGold: [],
            racerLime: [],
            cargoOrange: [],
            cargoBlue: [],
            swingGirder: [],
            asteroid: [],
            debris: [],
            explosion: [],
            airVent: [],
        };

        // 1) Curved Earth Globe below the Megaship (World Space!)
        byMesh.earth.push(buildTransformMatrix(0, 0, 0, this.timeSec * 0.008, 0, 0, 1, 1, 1));

        // Helper: place local Megaship-interior object under Section + Global Ship transform
        const placeInSection = (lx, ly, lz, yaw, pitch, roll, sx = 1, sy = 1, sz = 1) => {
            const secIdx = clamp(Math.floor((lx - ShipSpec.xMin) / ShipSpec.sectionLength), 0, 9);
            const slotOff = secIdx * 16;
            const secWorldM = this.slotTransforms.subarray(slotOff, slotOff + 16);
            const localM = buildTransformMatrix(lx, ly, lz, yaw, pitch, roll, sx, sy, sz);
            return mat4Mul(secWorldM, localM);
        };

        // 2) Proximity Airlock Blast Leaves (5 stations * 2 leaves)
        for (const al of this.airlocks)
        {
            const slide = 0.2 + al.openAmt * 6.8;
            // Right leaf (+Y) & Left leaf (-Y rotated 180 deg around Z)
            byMesh.airlockLeaf.push(placeInSection(al.x,  slide, 0.0, 0.0, 0.0, 0.0));
            byMesh.airlockLeaf.push(placeInSection(al.x, -slide, 0.0, Math.PI, 0.0, 0.0));
        }

        // 3) 6 Simulated AI Racers
        for (const r of this.racers)
        {
            byMesh[r.meshKey].push(placeInSection(r.x, r.y, r.z, r.yaw, 0.0, 0.0));
        }

        // 4) Sliding / Floating Cargo Pods
        for (const pod of this.cargoPods)
        {
            byMesh[pod.meshKey].push(placeInSection(pod.x, pod.y, pod.z, pod.rz, pod.ry, pod.rx));
        }

        // 5) Swinging Girders
        for (const g of this.swingGirders)
        {
            byMesh.swingGirder.push(placeInSection(g.x, g.y, g.z, 0.0, 0.0, g.angle));
        }

        // 6) Space Asteroids (World Space, visible outside windows & impacting cargo bays in Space!)
        if (this.regime === "space")
        {
            for (const ast of this.asteroids)
            {
                byMesh.asteroid.push(buildTransformMatrix(ast.x, ast.y, ast.z, ast.rz, ast.ry, ast.rx, ast.scale, ast.scale, ast.scale));
            }
            // Pressurized Air-Venting Streams shooting out through hull breaches into vacuum!
            for (const b of BreachedBays)
            {
                const yaw = b.holeY > 0 ? 0.0 : Math.PI;
                const pulse = 0.85 + Math.sin(this.timeSec * 9.0 + b.section) * 0.20;
                byMesh.airVent.push(placeInSection(b.holeX, b.holeY, b.holeZ, yaw, 0.0, 0.0, 1.0, pulse, 1.0));
            }
        }

        // 7) Tumbling Hull Debris Shards
        for (const deb of this.debris)
        {
            byMesh.debris.push(placeInSection(deb.x, deb.y, deb.z, deb.rz, deb.ry, deb.rx, deb.scale, deb.scale * 0.6, deb.scale * 0.25));
        }

        // 8) Expanding Fireball Explosions
        for (const ex of this.explosions)
        {
            const t = ex.age / ex.life;
            const sc = Math.max(0.2, Math.sin(t * Math.PI) * ex.maxRadius);
            byMesh.explosion.push(placeInSection(ex.x, ex.y, ex.z, ex.age * 3.0, ex.age * 2.1, 0.0, sc, sc, sc));
        }

        return byMesh;
    }
}
