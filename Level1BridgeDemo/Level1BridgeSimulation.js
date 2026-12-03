/*============================================================================================================================================
                                               LEVEL1BRIDGESIMULATION.JS
============================================================================================================================================*/
// Real-Time Seismic Sway/Buckle/Snap Physics, Traffic Weaving, Kamikaze Dive Runs, Faulted Bay Collapse & Camera Rig.

import {
    BridgeSpec,
    FaultedBaySlotSet,
    evalDeckElevationZ,
    evalDeckSlopeDx,
    evalBayIndexAtX,
} from "./Level1BridgeGeometry.js";

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function lerp(a, b, t) { return a + (b - a) * t; }

// Column-major 4x4 matrix builder pivoting around (px, py, pz)
function writePivotTransform(outFloatArray, slotIdx, px, py, pz, tx, ty, tz, rx, ry, rz)
{
    const cx = Math.cos(rx), sx = Math.sin(rx);
    const cy = Math.cos(ry), sy = Math.sin(ry);
    const cz = Math.cos(rz), sz = Math.sin(rz);

    // R = Rz * Ry * Rx
    const m00 = cz * cy;
    const m10 = sz * cy;
    const m20 = -sy;

    const m01 = cz * sy * sx - sz * cx;
    const m11 = sz * sy * sx + cz * cx;
    const m21 = cy * sx;

    const m02 = cz * sy * cx + sz * sx;
    const m12 = sz * sy * cx - cz * sx;
    const m22 = cy * cx;

    const ox = px + tx - (m00 * px + m01 * py + m02 * pz);
    const oy = py + ty - (m10 * px + m11 * py + m12 * pz);
    const oz = pz + tz - (m20 * px + m21 * py + m22 * pz);

    const o = slotIdx * 16;
    outFloatArray[o +  0] = m00; outFloatArray[o +  1] = m10; outFloatArray[o +  2] = m20; outFloatArray[o +  3] = 0.0;
    outFloatArray[o +  4] = m01; outFloatArray[o +  5] = m11; outFloatArray[o +  6] = m21; outFloatArray[o +  7] = 0.0;
    outFloatArray[o +  8] = m02; outFloatArray[o +  9] = m12; outFloatArray[o + 10] = m22; outFloatArray[o + 11] = 0.0;
    outFloatArray[o + 12] = ox;  outFloatArray[o + 13] = oy;  outFloatArray[o + 14] = oz;  outFloatArray[o + 15] = 1.0;
}

export function buildEntityMatrix(x, y, z, yaw, pitch, roll, scale = 1.0)
{
    const out = new Float32Array(16);
    const cx = Math.cos(roll), sx = Math.sin(roll);
    const cy = Math.cos(pitch), sy = Math.sin(pitch);
    const cz = Math.cos(yaw), sz = Math.sin(yaw);

    out[0]  = (cz * cy) * scale;
    out[1]  = (sz * cy) * scale;
    out[2]  = (-sy) * scale;
    out[3]  = 0.0;

    out[4]  = (cz * sy * sx - sz * cx) * scale;
    out[5]  = (sz * sy * sx + cz * cx) * scale;
    out[6]  = (cy * sx) * scale;
    out[7]  = 0.0;

    out[8]  = (cz * sy * cx + sz * sx) * scale;
    out[9]  = (sz * sy * cx - cz * sx) * scale;
    out[10] = (cy * cx) * scale;
    out[11] = 0.0;

    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0;
    return out;
}

export class Level1BridgeSimulation
{
    constructor()
    {
        this.mode = "traffic"; // "traffic" | "seismic" | "kamikaze" | "abandoned"
        this.timeSec = 0.0;
        this.modeElapsedSec = 0.0;

        // 48 mat4x4 bay transforms (slot 0 = identity static, slots 1..32 = deck bays, 33..34 = towers)
        this.bayTransforms = new Float32Array(48 * 16);
        this.bayStates = [];
        for (let i = 0; i < 48; i++)
        {
            this._resetSlotIdentity(i);
            this.bayStates.push({
                dx: 0, dy: 0, dz: 0,
                rx: 0, ry: 0, rz: 0,
                vz: 0, vrx: 0, vry: 0,
                fallen: false,
                fallDelay: -1.0,
            });
        }

        // Seismic shock state
        this.quakeIntensity = 0.0;
        this.bridgeSnapped = false;
        this.faultsDropped = false;

        // Traffic vehicles (36 cars/SUVs/semis across 6 lanes)
        this.vehicles = this._createInitialVehicles();

        // Kamikaze planes + AA tracer streaks
        this.planes = this._createInitialPlanes();
        this.tracers = [];

        // Cargo ship cruising under main span
        this.shipY = -280.0;

        // Camera state (hero view framing the full 1,280m bridge & towers)
        this.camPreset = "hero";
        this.camTarget = [0.0, 0.0, 46.0];
        this.camYaw = -0.68;
        this.camPitch = 0.24;
        this.camDist = 360.0;
        this.camPos = [0, 0, 120];
        this._syncOrbitCamera();
    }

    _resetSlotIdentity(slot)
    {
        const o = slot * 16;
        for (let k = 0; k < 16; k++) this.bayTransforms[o + k] = (k % 5 === 0) ? 1.0 : 0.0;
    }

    _createInitialVehicles()
    {
        const list = [];
        const keys = ["sedanRed", "sedanBlue", "sedanSilver", "suvGold", "suvGreen", "semiWhite"];
        // Eastbound lanes (dir = +1): y = -2.4, -5.6, -8.8
        // Westbound lanes (dir = -1): y = +2.4, +5.6, +8.8
        const lanes = [
            { y: -2.4, dir:  1, speed: 30.0 },
            { y: -5.6, dir:  1, speed: 25.0 },
            { y: -8.8, dir:  1, speed: 20.0 },
            { y:  2.4, dir: -1, speed: 29.0 },
            { y:  5.6, dir: -1, speed: 24.0 },
            { y:  8.8, dir: -1, speed: 19.5 },
        ];

        let id = 0;
        for (let l = 0; l < lanes.length; l++)
        {
            const lane = lanes[l];
            for (let k = 0; k < 6; k++)
            {
                const x = -560.0 + k * 190.0 + (l * 31.0);
                const meshKey = (l === 2 || l === 5) && (k % 2 === 0) ? "semiWhite" : keys[(id + k) % (keys.length - 1)];
                list.push({
                    id: id++,
                    meshKey,
                    x,
                    baseY: lane.y,
                    y: lane.y,
                    dir: lane.dir,
                    baseSpeed: lane.speed + (k % 3) * 1.8,
                    swervePhase: (id * 1.37),
                    swerveAmp: 0.0,
                    braking: false,
                    yawOffset: 0.0,
                });
            }
        }
        return list;
    }

    _createInitialPlanes()
    {
        const planes = [];
        for (let i = 0; i < 6; i++)
        {
            planes.push({
                id: i,
                phase: i * (Math.PI * 2.0 / 6.0),
                diveSpeed: 0.34 + (i % 3) * 0.06,
                targetX: -180.0 + i * 72.0,
                lateralSweep: (i % 2 === 0 ? 1 : -1) * (40.0 + i * 16.0),
                pos: [0, 0, 120],
                yaw: 0,
                pitch: 0,
                roll: 0,
            });
        }
        return planes;
    }

    setMode(newMode)
    {
        this.mode = newMode;
        this.modeElapsedSec = 0.0;
        this.bridgeSnapped = false;
        this.faultsDropped = false;
        this.quakeIntensity = newMode === "seismic" ? 1.0 : (newMode === "kamikaze" ? 0.35 : 0.0);

        for (let i = 0; i < 48; i++)
        {
            this._resetSlotIdentity(i);
            const st = this.bayStates[i];
            st.dx = st.dy = st.dz = 0.0;
            st.rx = st.ry = st.rz = 0.0;
            st.vz = st.vrx = st.vry = 0.0;
            st.fallen = false;
            st.fallDelay = -1.0;

            // In Abandoned mode, faulted weak sections already show visible structural sag & tilt!
            if (newMode === "abandoned" && FaultedBaySlotSet.has(i))
            {
                st.dz = -0.85;
                st.rx = (i % 2 === 0 ? 1 : -1) * 0.045;
                st.ry = (i % 2 === 0 ? -1 : 1) * 0.025;
            }
        }

        this.vehicles = this._createInitialVehicles();
        if (newMode === "abandoned")
        {
            // Keep 4 stationary derelict cars stranded on the overgrown deck
            this.vehicles = this.vehicles.slice(0, 4);
            const spots = [-190, -45, 78, 225];
            this.vehicles.forEach((v, idx) => {
                v.x = spots[idx];
                v.baseY = (idx % 2 === 0 ? -4.2 : 5.1);
                v.y = v.baseY;
                v.yawOffset = (idx % 2 === 0 ? 0.24 : -0.31);
                v.baseSpeed = 0.0;
            });
        }
    }

    triggerSeismicSnap()
    {
        if (this.mode !== "seismic") this.setMode("seismic");
        this.quakeIntensity = 1.25;
        this.bridgeSnapped = !this.bridgeSnapped;
        const snapSlots = [15, 16, 17, 18];
        for (let idx = 0; idx < snapSlots.length; idx++)
        {
            const slot = snapSlots[idx];
            const st = this.bayStates[slot];
            if (this.bridgeSnapped)
            {
                st.fallen = true;
                st.fallDelay = idx * 0.22;
                st.vz = -2.0;
                st.vrx = (idx % 2 === 0 ? 1 : -1) * 0.28;
                st.vry = (idx < 2 ? 0.24 : -0.24);
            }
            else
            {
                st.fallen = false;
                st.fallDelay = -1.0;
                st.dz = 0; st.rx = 0; st.ry = 0; st.vz = 0;
            }
        }
    }

    triggerAbandonedFaultCollapse()
    {
        if (this.mode !== "abandoned") this.setMode("abandoned");
        this.faultsDropped = !this.faultsDropped;
        const list = [16, 17, 13, 6, 25];
        for (let idx = 0; idx < list.length; idx++)
        {
            const slot = list[idx];
            const st = this.bayStates[slot];
            if (this.faultsDropped)
            {
                st.fallen = true;
                st.fallDelay = idx * 0.38;
                st.vz = -1.4;
                st.vrx = (idx % 2 === 0 ? 1 : -1) * 0.35;
                st.vry = (idx % 2 === 0 ? -0.18 : 0.22);
            }
            else
            {
                st.fallen = false;
                st.fallDelay = -1.0;
                st.dz = -0.85;
                st.rx = (slot % 2 === 0 ? 1 : -1) * 0.045;
                st.ry = (slot % 2 === 0 ? -1 : 1) * 0.025;
                st.vz = 0;
            }
        }
    }

    setCameraPreset(preset)
    {
        this.camPreset = preset;
        if (preset === "hero")
        {
            this.camTarget = [0.0, 0.0, 48.0];
            this.camYaw = -0.68;
            this.camPitch = 0.24;
            this.camDist = 360.0;
        }
        else if (preset === "driver")
        {
            this.camTarget = [-110.0, -4.0, 44.0];
            this.camYaw = 0.03;
            this.camPitch = 0.08;
            this.camDist = 18.0;
        }
        else if (preset === "tower")
        {
            this.camTarget = [-260.0, 0.0, 108.0];
            this.camYaw = -0.78;
            this.camPitch = 0.22;
            this.camDist = 145.0;
        }
        else if (preset === "underdeck")
        {
            this.camTarget = [0.0, 0.0, 34.0];
            this.camYaw = -0.38;
            this.camPitch = -0.05;
            this.camDist = 92.0;
        }
        else if (preset === "tunnel")
        {
            this.camTarget = [-460.0, 0.0, 13.0];
            this.camYaw = -0.34;
            this.camPitch = 0.14;
            this.camDist = 72.0;
        }
        this._syncOrbitCamera();
    }

    _syncOrbitCamera()
    {
        const cp = Math.cos(this.camPitch);
        const sp = Math.sin(this.camPitch);
        const cy = Math.cos(this.camYaw);
        const sy = Math.sin(this.camYaw);
        this.camPos = [
            this.camTarget[0] - this.camDist * cp * cy,
            this.camTarget[1] - this.camDist * cp * sy,
            Math.max(2.5, this.camTarget[2] + this.camDist * sp),
        ];
    }

    step(dtSec)
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.timeSec += dt;
        this.modeElapsedSec += dt;

        // 1) Structural Bay Dynamics (Seismic Sway / Buckle / Snap / Faulted Collapse)
        for (let b = 0; b < BridgeSpec.bayCount; b++)
        {
            const slot = b + 1;
            const st = this.bayStates[slot];
            const xCenter = -BridgeSpec.anchorageX + (b + 0.5) * BridgeSpec.bayLength;
            const zCenter = evalDeckElevationZ(xCenter);

            // Span factor: 0 near anchorages/towers, 1 at center of main span & side spans
            const distTower = Math.min(Math.abs(xCenter - BridgeSpec.towerX), Math.abs(xCenter + BridgeSpec.towerX));
            const distAnc = Math.min(Math.abs(xCenter - BridgeSpec.anchorageX), Math.abs(xCenter + BridgeSpec.anchorageX));
            const flexEnv = clamp(Math.min(distTower / 65.0, distAnc / 45.0), 0.12, 1.0);

            if (st.fallen)
            {
                if (st.fallDelay > 0.0)
                {
                    st.fallDelay -= dt;
                }
                else if (st.dz > -zCenter - 16.0)
                {
                    st.vz -= 19.6 * dt;
                    st.dz += st.vz * dt;
                    st.rx += st.vrx * dt;
                    st.ry += st.vry * dt;
                }
            }
            else if (this.mode === "seismic")
            {
                const q = this.quakeIntensity;
                const phase = this.timeSec * 3.1 - xCenter * 0.018;
                const sWave = Math.sin(phase);
                const buckleWave = Math.sin(this.timeSec * 4.4 + xCenter * 0.032);
                st.dy = sWave * 3.6 * flexEnv * q;
                st.dz = buckleWave * 1.45 * flexEnv * q;
                st.rx = Math.cos(phase) * 0.095 * flexEnv * q;
                st.ry = Math.cos(this.timeSec * 4.4 + xCenter * 0.032) * 0.035 * flexEnv * q;
                st.rz = Math.cos(phase) * 0.018 * flexEnv * q;
            }
            else if (this.mode === "kamikaze")
            {
                const blast = Math.sin(this.timeSec * 2.2 - xCenter * 0.014) * 0.35;
                st.dy = blast * 1.1 * flexEnv;
                st.dz = Math.sin(this.timeSec * 3.5 + xCenter * 0.02) * 0.28 * flexEnv;
                st.rx = Math.cos(this.timeSec * 2.2) * 0.02 * flexEnv;
                st.ry = 0.0;
                st.rz = 0.0;
            }
            else if (this.mode === "abandoned")
            {
                // Keep static fault sag if faulted, gentle wind micro-sway otherwise
                if (!FaultedBaySlotSet.has(slot))
                {
                    st.dy = Math.sin(this.timeSec * 0.7 + xCenter * 0.01) * 0.12 * flexEnv;
                    st.dz = 0.0;
                    st.rx = 0.0;
                    st.ry = 0.0;
                }
            }
            else
            {
                // Subtle realistic live aerodynamic wind sway on active 520m main span
                st.dy = Math.sin(this.timeSec * 0.9 - xCenter * 0.01) * 0.18 * flexEnv;
                st.dz = 0.0;
                st.rx = 0.0;
                st.ry = 0.0;
                st.rz = 0.0;
            }

            writePivotTransform(
                this.bayTransforms, slot,
                xCenter, 0.0, zCenter,
                st.dx, st.dy, st.dz,
                st.rx, st.ry, st.rz
            );
        }

        // Subtle tower top sway during seismic shock
        for (const [idx, tx] of [[33, -BridgeSpec.towerX], [34, BridgeSpec.towerX]])
        {
            const swayY = this.mode === "seismic" ? Math.sin(this.timeSec * 2.6 + idx) * 0.018 * this.quakeIntensity : 0.0;
            const swayX = this.mode === "seismic" ? Math.cos(this.timeSec * 2.1 + idx) * 0.012 * this.quakeIntensity : 0.0;
            writePivotTransform(this.bayTransforms, idx, tx, 0.0, 12.0, 0, 0, 0, swayY, swayX, 0);
        }

        // 2) Update Vehicles on Articulated Deck
        for (const v of this.vehicles)
        {
            if (this.mode === "abandoned") continue;

            // Check if a fallen bay gap lies ahead in seismic snap mode
            let blockedByGap = false;
            if (this.bridgeSnapped)
            {
                const aheadX = v.x + v.dir * 24.0;
                const aheadBay = evalBayIndexAtX(aheadX);
                if (aheadBay > 0 && this.bayStates[aheadBay].fallen)
                {
                    blockedByGap = true;
                }
            }

            const curBay = evalBayIndexAtX(v.x);
            const curState = curBay > 0 ? this.bayStates[curBay] : null;
            if (curState && curState.fallen && curState.dz < -3.0)
            {
                // Respawn on approach if caught in collapsed gap
                v.x = v.dir > 0 ? -610.0 : 610.0;
            }

            const speedMult = blockedByGap ? 0.0 : (this.mode === "seismic" ? 0.72 : 1.0);
            v.x += v.dir * v.baseSpeed * speedMult * dt;
            if (v.x > 625.0) v.x = -625.0;
            if (v.x < -625.0) v.x = 625.0;

            // Seismic swerve left & right across lanes!
            if (this.mode === "seismic" && !blockedByGap)
            {
                const targetSwerve = Math.sin(this.timeSec * 3.8 + v.swervePhase) * 2.1 * this.quakeIntensity;
                v.swerveAmp = lerp(v.swerveAmp, targetSwerve, dt * 4.0);
                v.y = clamp(v.baseY + v.swerveAmp, -BridgeSpec.deckHalfWidth + 1.2, BridgeSpec.deckHalfWidth - 1.2);
                v.yawOffset = Math.cos(this.timeSec * 3.8 + v.swervePhase) * 0.16 * this.quakeIntensity;
                v.braking = Math.abs(v.swerveAmp) > 1.2;
            }
            else
            {
                v.swerveAmp = lerp(v.swerveAmp, 0.0, dt * 4.0);
                v.y = v.baseY + v.swerveAmp;
                v.yawOffset = lerp(v.yawOffset, 0.0, dt * 5.0);
                v.braking = blockedByGap;
            }
        }

        // 3) Update Kamikaze Dive Planes when in Kamikaze Siege mode
        if (this.mode === "kamikaze")
        {
            for (const p of this.planes)
            {
                const t = this.timeSec * p.diveSpeed + p.phase;
                const loopU = t % (Math.PI * 2.0);
                const x = p.targetX + Math.cos(loopU) * 240.0;
                const y = Math.sin(loopU * 2.0) * p.lateralSweep;
                // Swooping dive down toward deck height (+52m) then pull-up to +210m
                const z = 54.0 + Math.pow(0.5 - 0.5 * Math.cos(loopU), 0.75) * 165.0;

                const dtNext = 0.04;
                const u2 = loopU + dtNext * p.diveSpeed;
                const nx = p.targetX + Math.cos(u2) * 240.0;
                const ny = Math.sin(u2 * 2.0) * p.lateralSweep;
                const nz = 54.0 + Math.pow(0.5 - 0.5 * Math.cos(u2), 0.75) * 165.0;

                const vx = nx - x, vy = ny - y, vz = nz - z;
                p.pos = [x, y, z];
                p.yaw = Math.atan2(vy, vx);
                p.pitch = Math.atan2(-vz, Math.hypot(vx, vy));
                p.roll = Math.sin(loopU * 2.0) * 0.55;
            }
        }

        // 4) Update Cargo Ship cruising cleanly under main span
        this.shipY += 6.5 * dt;
        if (this.shipY > 380.0) this.shipY = -380.0;

        // 5) Driver Cam follow
        if (this.camPreset === "driver")
        {
            const lead = this.vehicles[0];
            if (lead)
            {
                const z = evalDeckElevationZ(lead.x);
                this.camTarget = [lead.x + lead.dir * 24.0, lead.y, z + 3.2];
                this.camPos = [lead.x - lead.dir * 12.5, lead.y * 0.9, z + 4.4];
            }
        }
        else
        {
            this._syncOrbitCamera();
        }
    }

    collectDynamicInstances()
    {
        const byMesh = {
            sedanRed: [],
            sedanBlue: [],
            sedanSilver: [],
            suvGold: [],
            suvGreen: [],
            semiWhite: [],
            planes: [],
            ship: [],
        };

        for (const v of this.vehicles)
        {
            const baySlot = evalBayIndexAtX(v.x);
            const st = baySlot > 0 ? this.bayStates[baySlot] : null;
            const baseZ = evalDeckElevationZ(v.x);
            const slope = evalDeckSlopeDx(v.x);
            const bayDz = st ? st.dz : 0.0;
            const bayDy = st ? st.dy : 0.0;
            const bayRx = st ? st.rx : 0.0;
            const bayRy = st ? st.ry : 0.0;

            const yaw = (v.dir > 0 ? 0.0 : Math.PI) + v.yawOffset;
            const pitch = (v.dir > 0 ? -slope : slope) + bayRy * v.dir;
            const roll = bayRx * v.dir;
            const localY = v.y + bayDy;
            const localZ = baseZ + bayDz + Math.sin(bayRx) * v.y;

            byMesh[v.meshKey].push(buildEntityMatrix(v.x, localY, localZ, yaw, pitch, roll, 1.0));
        }

        if (this.mode === "kamikaze")
        {
            for (const p of this.planes)
            {
                byMesh.planes.push(buildEntityMatrix(p.pos[0], p.pos[1], p.pos[2], p.yaw, p.pitch, p.roll, 1.45));
            }
        }

        // Cargo ship always cruises under the 520m main span
        const shipPitch = Math.sin(this.timeSec * 0.7) * 0.015;
        const shipRoll = Math.cos(this.timeSec * 0.9) * 0.02;
        byMesh.ship.push(buildEntityMatrix(36.0, this.shipY, 0.0, 0.0, shipPitch, shipRoll, 1.0));

        return byMesh;
    }
}
