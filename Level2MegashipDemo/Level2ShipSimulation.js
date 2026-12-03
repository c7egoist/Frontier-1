/*============================================================================================================================================
                                               LEVEL2SHIPSIMULATION.JS
============================================================================================================================================*/
// Realistic Orbital-to-Earth Descent & Structural Collapse Physics:
//   - Continuous Altitude Trajectory (140km LEO -> 85km Plasma Entry -> 40deg Asymmetric Roll -> 90deg Plunge -> 2km Breakup)
//   - True World-Space Gravity Vector (gLocal = R^T * [0, 0, -g_eff]) driving Cargo Slides, Pendulum Girders & Debris Slipstream
//   - Causal Asteroid Impacts (Space), Decompression Air-Pressure Venting, Proximity Airlocks, Detaching/Re-attaching Modules & 6 AI Racers

import {
    ShipSpec,
    AirlockStations,
    DetachableSections,
    BreachedBays,
} from "./Level2ShipGeometry.js";

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function lerp(a, b, t) { return a + (b - a) * t; }
function smoothstep(e0, e1, x) { const t = clamp((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }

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
        this.regime = "atmosphere"; // "space" | "atmosphere"
        this.regimeOverride = null; // null = physical altitude-driven transition, or "space" / "atmosphere"
        this.rollPreset = "auto";   // "auto" (physical fall trajectory) | "0" | "40" | "90"
        this.timeSec = 0.0;

        // Physical Orbital Descent Trajectory State
        this.altitudeKm = 108.0;     // Starts just above Karman line -> falls naturally into Re-entry!
        this.fallRateKmS = 1.15;     // Descent speed scaled for dramatic ~85s cinematic fall
        this.mach = 16.5;
        this.atmoDensity = 0.0;      // 0 (vacuum) -> 1 (sea-level dense air)
        this.plasmaHeat = 0.0;       // 0..1 peak aerodynamic heating around 75..30 km
        this.effectiveG = 0.05;      // 0.05g micro-gravity in Space -> 9.81 m/s^2 in Earth Atmosphere
        this.earthApproachOffsetZ = 0.0;

        // Rigid-body rotational dynamics (radians, rad/s)
        this.shipRollRad = 0.0;
        this.shipPitchRad = 0.0;
        this.shipRollVel = 0.0;
        this.shipPitchVel = 0.0;
        this.shipMatrix = new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);

        this.slotTransforms = new Float32Array(48 * 16);
        this.sectionStates = [];
        for (let s = 0; s < ShipSpec.sectionCount; s++)
        {
            this.sectionStates.push({
                dx: 0, dy: 0, dz: 0,
                vy: 0, vz: 0,
                rx: 0, ry: 0, rz: 0,
                detached: false,
                tetherPhase: 0.0,
            });
        }
        this.manualDetachHold = false;

        this.airlocks = AirlockStations.map(a => ({
            id: a.id,
            x: a.x,
            openAmt: 0.0,
            active: false,
        }));

        this.racers = this._createRacers();
        this.cargoPods = this._createCargoPods();
        this.swingGirders = [
            { x: -242.0, y: -4.0, z: 16.5, angle: 0.0, angVel: 0.0, len: 10.2 },
            { x: -58.0,  y:  5.0, z: 16.5, angle: 0.0, angVel: 0.0, len: 10.2 },
            { x:  112.0, y: -3.5, z: 16.5, angle: 0.0, angVel: 0.0, len: 10.2 },
            { x:  304.0, y:  4.5, z: 16.5, angle: 0.0, angVel: 0.0, len: 10.2 },
        ];

        this.asteroids = this._createAsteroids();
        this.debris = this._createDebris();
        this.explosions = [];
        this.nextStressExplosionSec = 1.4;
        this._milestone40Fired = false;
        this._milestone90Fired = false;

        // Unreal-Style WASD Camera
        this.camPos = [-285.0, -76.0, 32.0];
        this.camYaw = 0.46;
        this.camPitch = -0.14;
        this.camMoveSpeed = 38.0;
        this.followRacerIdx = -1;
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
                homeY: st.y,
                x: st.x,
                y: st.y,
                z: 0.0,
                vx: 0.0,
                vy: 0.0,
                vz: 0.0,
                rx: 0.0,
                ry: 0.0,
                rz: (idx % 2 === 0 ? 0.05 : -0.07),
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
                x: targetBay.holeX + ((i % 5) - 2) * 42.0,
                y: (i % 2 === 0 ? 185.0 : -185.0) + (i % 3) * 35.0,
                z: 28.0 + (i % 4) * 14.0,
                vx: ((i % 3) - 1) * 10.0,
                vy: (i % 2 === 0 ? -52.0 : 52.0),
                vz: -6.0 - (i % 3) * 4.0,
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
                z: 3.5 + (i % 6) * 2.2,
                vx: 0.0,
                vy: 0.0,
                vz: 0.0,
                scale: 0.55 + (i % 3) * 0.35,
                rx: i * 0.6, ry: i * 0.9, rz: i * 0.4,
            });
        }
        return list;
    }

    restartDescent(startInSpace = true)
    {
        this.altitudeKm = startInSpace ? 132.0 : 86.0;
        this.regimeOverride = null;
        this.rollPreset = "auto";
        this.shipRollRad = 0.0;
        this.shipPitchRad = 0.0;
        this.shipRollVel = 0.0;
        this.shipPitchVel = 0.0;
        this._milestone40Fired = false;
        this._milestone90Fired = false;
        for (const pod of this.cargoPods)
        {
            pod.x = pod.homeX; pod.y = pod.homeY; pod.z = 0.0;
            pod.vx = pod.vy = pod.vz = 0.0;
            pod.rx = pod.ry = 0.0;
        }
    }

    setRegime(regime)
    {
        if (regime !== "space" && regime !== "atmosphere") return;
        this.regimeOverride = regime;
        this.regime = regime;
        if (regime === "space")
        {
            this.altitudeKm = Math.max(this.altitudeKm, 118.0);
        }
        else
        {
            this.altitudeKm = Math.min(this.altitudeKm, 78.0);
        }
        this.spawnExplosion(-228.0, 14.0, 5.5, 9.5);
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
            this.camPos = [-6.0, 0.0, 4.2];
            this.camYaw = 0.16;
            this.camPitch = -0.02;
        }
        else if (name === "breach")
        {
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
            this.followRacerIdx = -1;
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

        // 1) Real Orbital-to-Atmosphere Gravity Descent Trajectory (140km -> 2km)
        if (this.regimeOverride === "space")
        {
            this.altitudeKm = clamp(this.altitudeKm - 0.12 * dt, 98.0, 140.0);
        }
        else
        {
            // Accelerating gravity fall through upper mesosphere -> dense troposphere
            const accelFactor = 0.75 + 1.35 * smoothstep(95.0, 15.0, this.altitudeKm);
            this.altitudeKm -= this.fallRateKmS * accelFactor * dt;
            if (this.altitudeKm < 2.0)
            {
                // Seamless loop back to upper re-entry (112km) after hitting low cloud deck
                this.restartDescent(true);
            }
        }

        // Physical Regime & Aerodynamic Properties derived directly from Altitude!
        if (this.regimeOverride === null)
        {
            this.regime = this.altitudeKm >= 90.0 ? "space" : "atmosphere";
        }
        else
        {
            this.regime = this.regimeOverride;
        }

        this.atmoDensity = this.regime === "space" ? 0.0 : smoothstep(90.0, 8.0, this.altitudeKm);
        // Plasma heating peaks sharply between 75 km and 32 km at hypersonic Mach
        this.plasmaHeat = this.regime === "space"
            ? 0.0
            : smoothstep(88.0, 62.0, this.altitudeKm) * (1.0 - smoothstep(38.0, 14.0, this.altitudeKm));
        this.mach = this.regime === "space"
            ? 22.0
            : lerp(21.5, 3.2, smoothstep(88.0, 8.0, this.altitudeKm));
        // Effective local gravity: 0.45 m/s^2 micro-G in Space, ramping realistically up to 9.81 m/s^2 as atmospheric lift/drag arrests orbital freefall!
        this.effectiveG = this.regime === "space"
            ? 0.45
            : lerp(1.5, 9.81, smoothstep(88.0, 22.0, this.altitudeKm));

        // Earth physically rises toward the ship as altitude drops!
        this.earthApproachOffsetZ = (135.0 - this.altitudeKm) * 1.12;

        // 2) Deterministic Aerodynamic Roll & Nose-Down Plunge Dynamics (NO random swinging!)
        let targetRoll = 0.0;
        let targetPitch = 0.0;
        if (this.rollPreset === "0")
        {
            targetRoll = 0.0;
            targetPitch = this.regime === "atmosphere" ? -0.06 : 0.0;
        }
        else if (this.rollPreset === "40")
        {
            targetRoll = 40.0 * Math.PI / 180.0;
            targetPitch = -0.18;
        }
        else if (this.rollPreset === "90")
        {
            targetRoll = 90.0 * Math.PI / 180.0;
            targetPitch = -0.42;
        }
        else
        {
            // Causal Altitude-Driven Collapse Attitude:
            //   140..88 km (Orbit): 0 deg
            //   88..45 km (Asymmetric hull drag banks ship): smooth torque -> 40 deg roll, -16 deg pitch
            //   45..2 km (Thrusters fail, stall & plunge): rolls steadily to 90 deg knife-edge, -38 deg nose-down dive!
            const bank40 = smoothstep(88.0, 58.0, this.altitudeKm);
            const plunge90 = smoothstep(48.0, 20.0, this.altitudeKm);
            targetRoll = bank40 * (40.0 * Math.PI / 180.0) + plunge90 * (50.0 * Math.PI / 180.0);
            targetPitch = -(bank40 * 0.26 + plunge90 * 0.42);

            if (bank40 > 0.5 && !this._milestone40Fired)
            {
                this._milestone40Fired = true;
                this.spawnExplosion(-220.0, 14.0, 6.0, 11.0);
            }
            if (plunge90 > 0.4 && !this._milestone90Fired)
            {
                this._milestone90Fired = true;
                this.spawnExplosion(-10.0, -8.0, 8.0, 13.5);
            }
        }

        // Second-order damped spring rigid-body rotational inertia (smooth physical torque!)
        const stiffness = 1.65;
        const damping = 2.15;
        const buffet = this.atmoDensity * Math.sin(this.timeSec * 8.5) * 0.035;
        this.shipRollVel  += ((targetRoll  - this.shipRollRad)  * stiffness - this.shipRollVel  * damping + buffet) * dt;
        this.shipPitchVel += ((targetPitch - this.shipPitchRad) * stiffness - this.shipPitchVel * damping) * dt;
        this.shipRollRad  += this.shipRollVel * dt;
        this.shipPitchRad += this.shipPitchVel * dt;

        this.shipMatrix = buildSectionLocalMatrix(0.0, 0.0, 0.0, this.shipRollRad, this.shipPitchRad, 0.0, 0.0);

        // True World-Space Gravity [0, 0, -effectiveG] transformed into Ship Local Coordinates!
        const m = this.shipMatrix;
        const gLocalX = -m[2]  * this.effectiveG;
        const gLocalY = -m[6]  * this.effectiveG;
        const gLocalZ = -m[10] * this.effectiveG;

        // 3) Articulated Ship Sections (Aerodynamic Shudder + Detaching & Magnetic Re-attaching Modules 3 & 6)
        for (let s = 0; s < ShipSpec.sectionCount; s++)
        {
            const st = this.sectionStates[s];
            const pivotX = ShipSpec.xMin + (s + 0.5) * ShipSpec.sectionLength;

            if (DetachableSections.includes(s))
            {
                // Detaches under peak dynamic pressure (55..25km) or manual trigger, then emergency magnetic winches pull it back!
                const autoDetachWindow = this.regime === "atmosphere" && this.altitudeKm < 58.0 && this.altitudeKm > 24.0;
                const shouldDetach = this.manualDetachHold || autoDetachWindow;
                const prevDet = st.detached;
                st.detached = shouldDetach;
                if (st.detached && !prevDet)
                {
                    this.spawnExplosion(pivotX - 42.0, 0.0, 5.0, 10.5);
                }

                if (shouldDetach)
                {
                    // Real downward gravity pulls detached module along gLocal until magnetic tethers catch it at ~10m!
                    const targetY = clamp(gLocalY * 0.95, -9.5, 9.5);
                    const targetZ = clamp(gLocalZ * 0.65 - 2.5, -8.5, 4.0);
                    st.dy = lerp(st.dy, targetY, dt * 1.4);
                    st.dz = lerp(st.dz, targetZ, dt * 1.4);
                    st.rx = lerp(st.rx, Math.sign(targetY || 1) * 0.14, dt * 1.4);
                    st.ry = lerp(st.ry, 0.07, dt * 1.4);
                }
                else
                {
                    // Magnetic tether winches pull module cleanly back into alignment
                    st.dy = lerp(st.dy, 0.0, dt * 2.2);
                    st.dz = lerp(st.dz, 0.0, dt * 2.2);
                    st.rx = lerp(st.rx, 0.0, dt * 2.2);
                    st.ry = lerp(st.ry, 0.0, dt * 2.2);
                }
            }
            else
            {
                // Proportional aerodynamic buffet vibration scaling with dynamic pressure
                const vib = 0.004 + this.atmoDensity * 0.022;
                st.dx = 0.0;
                st.dy = Math.sin(this.timeSec * 4.5 + s) * (0.04 + this.atmoDensity * 0.28);
                st.dz = Math.cos(this.timeSec * 3.8 + s * 1.3) * (0.04 + this.atmoDensity * 0.22);
                st.rx = Math.sin(this.timeSec * 2.4 + s) * vib;
                st.ry = Math.cos(this.timeSec * 2.1 + s) * vib * 0.6;
                st.rz = 0.0;
            }

            const localM = buildSectionLocalMatrix(st.dx, st.dy, st.dz, st.rx, st.ry, st.rz, pivotX);
            const worldM = mat4Mul(this.shipMatrix, localM);
            this.slotTransforms.set(worldM, s * 16);
        }

        // 4) Proximity Airlocks (open automatically when racers OR camera approach, seal shut after leaving)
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
            al.openAmt = lerp(al.openAmt, near ? 1.0 : 0.0, dt * 4.5);
        }

        // 5) Real Damped Pendulum Physics for Swinging Overhead Girders (points toward true Earth gravity gLocal!)
        const targetPendulumAngle = Math.atan2(gLocalY, Math.max(0.5, -gLocalZ));
        for (const g of this.swingGirders)
        {
            const omega2 = Math.max(0.6, this.effectiveG / g.len);
            const torque = -omega2 * Math.sin(g.angle - targetPendulumAngle) + this.atmoDensity * Math.sin(this.timeSec * 3.7 + g.x) * 0.35;
            g.angVel += (torque - g.angVel * 0.55) * dt;
            g.angle  += g.angVel * dt;
        }

        // 6) Real Gravity / Vacuum Physics for Cargo Pods
        for (const pod of this.cargoPods)
        {
            const breach = BreachedBays.find(b => b.section === pod.bay);
            if (this.regime === "space" && breach)
            {
                // Vacuum decompression suction toward hull hole + micro-G float
                const dxB = breach.holeX - pod.x;
                const dyB = breach.holeY - pod.y;
                const dzB = breach.holeZ - pod.z;
                const distB = Math.max(2.0, Math.hypot(dxB, dyB, dzB));
                pod.vx += (dxB / distB) * 4.5 * dt;
                pod.vy += (dyB / distB) * 5.8 * dt;
                pod.vz += (dzB / distB) * 2.4 * dt;
                pod.x += pod.vx * dt;
                pod.y += pod.vy * dt;
                pod.z += pod.vz * dt;
                pod.rx += 0.32 * dt;
                pod.ry += 0.22 * dt;
                if (distB < 5.5 || Math.abs(pod.y) > 26.0)
                {
                    pod.x = pod.homeX; pod.y = pod.homeY; pod.z = 0.0;
                    pod.vx = pod.vy = pod.vz = 0.0;
                    pod.rx = pod.ry = 0.0;
                }
            }
            else
            {
                // True 3D gravity acceleration projected onto tilted cargo deck + bulkhead wall collisions!
                pod.vx += gLocalX * 0.35 * dt;
                pod.vy += gLocalY * dt;
                pod.vz += gLocalZ * dt;
                // Deck friction when resting on floor or side wall
                pod.vx *= (1.0 - 1.4 * dt);
                pod.vy *= (1.0 - 0.55 * dt);

                pod.x += pod.vx * dt;
                pod.y += pod.vy * dt;
                pod.z += pod.vz * dt;

                // Keep cargo inside bay bounds with inelastic wall/floor bounce
                if (pod.z < 0.0)  { pod.z = 0.0;  if (pod.vz < 0) pod.vz *= -0.25; }
                if (pod.z > 13.5) { pod.z = 13.5; if (pod.vz > 0) pod.vz *= -0.25; }
                if (pod.y > 16.5) { pod.y = 16.5; if (pod.vy > 0) pod.vy *= -0.35; }
                if (pod.y < -16.5){ pod.y = -16.5;if (pod.vy < 0) pod.vy *= -0.35; }
                pod.x = clamp(pod.x, pod.homeX - 24.0, pod.homeX + 24.0);
                // Tilt crate gently toward local gravity direction when airborne
                pod.rx = lerp(pod.rx, clamp(gLocalY * 0.04, -0.35, 0.35), dt * 3.0);
                pod.ry = lerp(pod.ry, 0.0, dt * 3.0);
            }
        }

        // 7) Space Asteroids (impact hull in Space) & Gravity/Slipstream Debris Shards
        for (const ast of this.asteroids)
        {
            ast.x += ast.vx * dt;
            ast.y += ast.vy * dt;
            ast.z += ast.vz * dt;
            ast.rx += 0.8 * dt;
            ast.ry += 0.6 * dt;

            if (this.regime === "space")
            {
                const loc = this._worldToLocal(ast.x, ast.y, ast.z);
                if (Math.abs(loc[0]) < 440.0 && Math.abs(loc[1]) < 24.0 && loc[2] > -4.0 && loc[2] < 20.0)
                {
                    this.spawnExplosion(loc[0], loc[1], loc[2], 12.5);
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

        for (const deb of this.debris)
        {
            if (this.regime === "space")
            {
                // Inertial micro-gravity drift toward breach or along corridor
                deb.vx = lerp(deb.vx, ((deb.id % 3) - 1) * 4.5, dt * 0.8);
                deb.vy = lerp(deb.vy, ((deb.id % 4) - 1.5) * 3.0, dt * 0.8);
                deb.vz = lerp(deb.vz, Math.sin(this.timeSec + deb.id) * 1.2, dt * 0.8);
            }
            else
            {
                // Real world gravity + aerodynamic slipstream drag pulling debris aft & toward Earth!
                deb.vx += (gLocalX - 18.0 * this.atmoDensity) * dt * 0.45;
                deb.vy += gLocalY * dt * 0.65;
                deb.vz += gLocalZ * dt * 0.65;
                deb.vx = clamp(deb.vx, -28.0, 12.0);
                deb.vy = clamp(deb.vy, -18.0, 18.0);
                deb.vz = clamp(deb.vz, -18.0, 18.0);
            }
            deb.x += deb.vx * dt;
            deb.y += deb.vy * dt;
            deb.z += deb.vz * dt;
            deb.rx += 1.5 * dt;
            deb.ry += 1.2 * dt;

            if (deb.x < -440.0 || deb.x > 440.0 || Math.abs(deb.y) > 17.5 || deb.z < 0.0 || deb.z > 14.0)
            {
                deb.x = -320.0 + ((deb.id * 47 + Math.floor(this.timeSec * 10)) % 640);
                deb.y = ((deb.id % 5) - 2) * 5.0;
                deb.z = 8.5;
                deb.vx = deb.vy = deb.vz = 0.0;
            }
        }

        // 8) Causal Structural Stress Explosions (proportional to peak plasma heating & dynamic pressure)
        this.nextStressExplosionSec -= dt;
        if (this.nextStressExplosionSec <= 0.0)
        {
            this.nextStressExplosionSec = this.regime === "atmosphere"
                ? lerp(2.2, 0.75, Math.max(this.plasmaHeat, this.atmoDensity))
                : 3.6;
            // Concentrate structural explosions at stressed spine joints & breached bays
            const jointXs = [-232, -184, -92, -2, 92, 182, 276, 322];
            const jx = jointXs[Math.floor((this.timeSec * 3.7) % jointXs.length)];
            const jy = (Math.sin(this.timeSec * 5.1) * 11.0);
            this.spawnExplosion(jx, jy, 4.5 + Math.abs(Math.cos(this.timeSec)) * 5.0, 10.5 + this.plasmaHeat * 4.0);
        }
        for (let i = this.explosions.length - 1; i >= 0; i--)
        {
            const ex = this.explosions[i];
            ex.age += dt;
            // Fireball plumes trail aft under aerodynamic slipstream in atmosphere!
            if (this.regime === "atmosphere") ex.x -= 14.0 * this.atmoDensity * dt;
            if (ex.age >= ex.life) this.explosions.splice(i, 1);
        }

        // 9) 6 Simulated AI Players Racing from Stern (-445m) to Bow (+445m)
        for (const r of this.racers)
        {
            const prevX = r.x;
            r.x += r.speed * dt;
            if (r.x > 448.0) { r.x = -448.0; r.z = 0.0; r.vz = 0.0; }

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
            if (this.regime === "space")
            {
                for (const b of BreachedBays)
                {
                    if (r.x > b.xMin && r.x < b.xMax) desiredY += Math.sign(b.holeY) * 1.8;
                }
            }
            desiredY = clamp(desiredY, -9.2, 9.2);
            const prevY = r.y;
            r.y = lerp(r.y, desiredY, dt * 3.4);
            r.yaw = lerp(r.yaw, clamp((r.y - prevY) / Math.max(0.1, r.x - prevX), -0.45, 0.45), dt * 6.0);

            const inFloorGap = (r.x > 316.0 && r.x < 342.0);
            if (inFloorGap && r.z <= 0.05) r.vz = this.regime === "space" ? 6.5 : 8.5;
            if (r.z > 0.0 || r.vz > 0.0)
            {
                const grav = this.regime === "space" ? 4.5 : Math.max(6.0, this.effectiveG * 1.4);
                r.vz -= grav * dt;
                r.z += r.vz * dt;
                if (r.z <= 0.0) { r.z = 0.0; r.vz = 0.0; }
            }
        }

        // 10) Update Unreal WASD Camera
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

        // 1) Earth Globe physically approaches as Altitude drops!
        const earthScale = 1.0 + (this.earthApproachOffsetZ / 1600.0);
        byMesh.earth.push(buildTransformMatrix(0, 0, this.earthApproachOffsetZ, this.timeSec * 0.008, 0, 0, earthScale, earthScale, earthScale));

        const placeInSection = (lx, ly, lz, yaw, pitch, roll, sx = 1, sy = 1, sz = 1) => {
            const secIdx = clamp(Math.floor((lx - ShipSpec.xMin) / ShipSpec.sectionLength), 0, 9);
            const slotOff = secIdx * 16;
            const secWorldM = this.slotTransforms.subarray(slotOff, slotOff + 16);
            const localM = buildTransformMatrix(lx, ly, lz, yaw, pitch, roll, sx, sy, sz);
            return mat4Mul(secWorldM, localM);
        };

        // 2) Proximity Airlock Blast Leaves
        for (const al of this.airlocks)
        {
            const slide = 0.2 + al.openAmt * 6.8;
            byMesh.airlockLeaf.push(placeInSection(al.x,  slide, 0.0, 0.0, 0.0, 0.0));
            byMesh.airlockLeaf.push(placeInSection(al.x, -slide, 0.0, Math.PI, 0.0, 0.0));
        }

        // 3) 6 Simulated AI Racers
        for (const r of this.racers)
        {
            byMesh[r.meshKey].push(placeInSection(r.x, r.y, r.z, r.yaw, 0.0, 0.0));
        }

        // 4) Sliding / Gravity-Driven Cargo Pods
        for (const pod of this.cargoPods)
        {
            byMesh[pod.meshKey].push(placeInSection(pod.x, pod.y, pod.z, pod.rz, pod.ry, pod.rx));
        }

        // 5) Real Pendulum Swinging Girders
        for (const g of this.swingGirders)
        {
            byMesh.swingGirder.push(placeInSection(g.x, g.y, g.z, 0.0, 0.0, g.angle));
        }

        // 6) Space Asteroids & Vacuum Air-Pressure Vents
        if (this.regime === "space")
        {
            for (const ast of this.asteroids)
            {
                byMesh.asteroid.push(buildTransformMatrix(ast.x, ast.y, ast.z, ast.rz, ast.ry, ast.rx, ast.scale, ast.scale, ast.scale));
            }
            for (const b of BreachedBays)
            {
                const yaw = b.holeY > 0 ? 0.0 : Math.PI;
                const pulse = 0.85 + Math.sin(this.timeSec * 9.0 + b.section) * 0.20;
                byMesh.airVent.push(placeInSection(b.holeX, b.holeY, b.holeZ, yaw, 0.0, 0.0, 1.0, pulse, 1.0));
            }
        }

        // 7) Tumbling Debris & Explosions
        for (const deb of this.debris)
        {
            byMesh.debris.push(placeInSection(deb.x, deb.y, deb.z, deb.rz, deb.ry, deb.rx, deb.scale, deb.scale * 0.6, deb.scale * 0.25));
        }
        for (const ex of this.explosions)
        {
            const t = ex.age / ex.life;
            const sc = Math.max(0.2, Math.sin(t * Math.PI) * ex.maxRadius);
            byMesh.explosion.push(placeInSection(ex.x, ex.y, ex.z, ex.age * 3.0, ex.age * 2.1, 0.0, sc, sc, sc));
        }

        return byMesh;
    }
}
