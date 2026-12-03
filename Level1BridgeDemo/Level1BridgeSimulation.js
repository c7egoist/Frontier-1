/*============================================================================================================================================
                                               LEVEL1BRIDGESIMULATION.JS
============================================================================================================================================*/
// Double-Deck Traffic, Player Deck Toggle (Top/Bottom), Random Construction Dome Zones, Seismic Sway/Snap & Kamikaze Siege.

import {
    BridgeSpec,
    BridgeTransferRamps,
    FaultedBaySlotSet,
    evalDeckElevationZ,
    evalBottomDeckElevationZ,
    evalDeckSlopeDx,
    evalBayIndexAtX,
    evalTransferRampPoint,
} from "./Level1BridgeGeometry.js";

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
function lerp(a, b, t) { return a + (b - a) * t; }

function mulberry32(seed)
{
    let t = seed >>> 0;
    return function () {
        t += 0x6D2B79F5;
        let r = Math.imul(t ^ (t >>> 15), 1 | t);
        r ^= r + Math.imul(r ^ (r >>> 7), 61 | r);
        return ((r ^ (r >>> 14)) >>> 0) / 4294967296;
    };
}

function writePivotTransform(outFloatArray, slotIdx, px, py, pz, tx, ty, tz, rx, ry, rz)
{
    const cx = Math.cos(rx), sx = Math.sin(rx);
    const cy = Math.cos(ry), sy = Math.sin(ry);
    const cz = Math.cos(rz), sz = Math.sin(rz);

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

        this.quakeIntensity = 0.0;
        this.bridgeSnapped = false;
        this.faultsDropped = false;

        // Player Deck Toggle ("top" | "bottom") & Interactive Test Car
        this.playerDeck = "top";
        this.playerInput = { throttle: 0, brake: 0, steer: 0 };
        this.playerCar = {
            x: -320.0,
            y: -5.6,
            speed: 34.0,
            yawOffset: 0.0,
            zBlend: 0.0, // smooth visual transition when toggling Top <-> Bottom deck
            activeRamp: null,
            rampU: 0.0,
            rampZ: evalDeckElevationZ(-320.0),
            rampPitch: 0.0,
        };

        // Random Construction Work Zones (both Top & Bottom Decks)
        this.constructionSeed = 104729;
        this.constructionZones = this.generateConstructionZones(this.constructionSeed);

        // Multi-Deck Traffic (36 Top Deck + 20 Bottom Deck = 56 vehicles)
        this.vehicles = this._createInitialVehicles();

        // Kamikaze planes
        this.planes = this._createInitialPlanes();

        // Cargo ship cruising under main span
        this.shipY = -280.0;

        // Camera state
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

    generateConstructionZones(seed = Date.now())
    {
        this.constructionSeed = seed >>> 0;
        const rng = mulberry32(this.constructionSeed);
        const zones = [];

        // Top Deck outer lanes (keeps inner +/-2.675m ramp lane clear!) & Bottom Deck outer lanes outside ramp spans
        const topLanes = [
            { y: -9.5, dir:  1, escapeY: -6.6 },
            { y: -6.6, dir:  1, escapeY: -9.5 },
            { y:  9.5, dir: -1, escapeY:  6.6 },
            { y:  6.6, dir: -1, escapeY:  9.5 },
        ];
        const botLanes = [
            { y: -6.9, dir:  1, escapeY: -2.675 },
            { y:  6.9, dir: -1, escapeY:  2.675 },
        ];

        const topSlots = [-350, -45, 290];
        for (let i = 0; i < 3; i++)
        {
            const base = topSlots[i] + (rng() - 0.5) * 55.0;
            const lane = topLanes[Math.floor(rng() * topLanes.length)];
            zones.push({
                id: `cz-top-${i}`,
                deck: "top",
                xCenter: base,
                yCenter: lane.y,
                escapeY: lane.escapeY,
                dir: lane.dir,
                halfLen: 15.0,
            });
        }
        const botSlots = [-320, 315];
        for (let i = 0; i < 2; i++)
        {
            const base = botSlots[i] + (rng() - 0.5) * 55.0;
            const lane = botLanes[Math.floor(rng() * botLanes.length)];
            zones.push({
                id: `cz-bot-${i}`,
                deck: "bottom",
                xCenter: base,
                yCenter: lane.y,
                escapeY: lane.escapeY,
                dir: lane.dir,
                halfLen: 14.0,
            });
        }
        return zones;
    }

    rerollConstructionZones()
    {
        this.constructionZones = this.generateConstructionZones(this.constructionSeed + 7919);
        return this.constructionZones.length;
    }

    _createInitialVehicles()
    {
        const list = [];
        const keys = ["sedanRed", "sedanBlue", "sedanSilver", "suvGold", "suvGreen", "semiWhite"];
        const topLanes = [
            { deck: "top", y: -2.675, dir:  1, speed: 32.0, adjY: -6.6 },
            { deck: "top", y: -6.6,   dir:  1, speed: 26.5, adjY: -9.5 },
            { deck: "top", y: -9.5,   dir:  1, speed: 21.5, adjY: -6.6 },
            { deck: "top", y:  2.675, dir: -1, speed: 31.0, adjY:  6.6 },
            { deck: "top", y:  6.6,   dir: -1, speed: 25.5, adjY:  9.5 },
            { deck: "top", y:  9.5,   dir: -1, speed: 21.0, adjY:  6.6 },
        ];
        const botLanes = [
            { deck: "bottom", y: -2.675, dir:  1, speed: 28.5, adjY: -6.9 },
            { deck: "bottom", y: -6.9,   dir:  1, speed: 22.5, adjY: -2.675 },
            { deck: "bottom", y:  2.675, dir: -1, speed: 28.0, adjY:  6.9 },
            { deck: "bottom", y:  6.9,   dir: -1, speed: 22.0, adjY:  2.675 },
        ];

        let id = 0;
        for (let l = 0; l < topLanes.length; l++)
        {
            const lane = topLanes[l];
            for (let k = 0; k < 6; k++)
            {
                const x = -560.0 + k * 195.0 + (l * 33.0);
                const meshKey = (l === 2 || l === 5) && (k % 2 === 0) ? "semiWhite" : keys[(id + k) % (keys.length - 1)];
                list.push({
                    id: id++,
                    deck: lane.deck,
                    meshKey,
                    x,
                    baseY: lane.y,
                    adjY: lane.adjY,
                    y: lane.y,
                    dir: lane.dir,
                    baseSpeed: lane.speed + (k % 3) * 1.6,
                    swervePhase: id * 1.37,
                    swerveAmp: 0.0,
                    avoidOffset: 0.0,
                    braking: false,
                    yawOffset: 0.0,
                });
            }
        }
        for (let l = 0; l < botLanes.length; l++)
        {
            const lane = botLanes[l];
            for (let k = 0; k < 5; k++)
            {
                const x = -540.0 + k * 230.0 + (l * 41.0);
                const meshKey = (l === 1 || l === 3) && (k % 2 === 0) ? "semiWhite" : keys[(id + k) % (keys.length - 1)];
                list.push({
                    id: id++,
                    deck: lane.deck,
                    meshKey,
                    x,
                    baseY: lane.y,
                    adjY: lane.adjY,
                    y: lane.y,
                    dir: lane.dir,
                    baseSpeed: lane.speed + (k % 3) * 1.5,
                    swervePhase: id * 1.41,
                    swerveAmp: 0.0,
                    avoidOffset: 0.0,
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
                yaw: 0, pitch: 0, roll: 0,
            });
        }
        return planes;
    }

    setPlayerDeck(deck)
    {
        if (deck !== "top" && deck !== "bottom") return;
        if (this.playerDeck === deck && !this.playerCar.activeRamp) return;
        this.playerCar.activeRamp = null;
        this.playerCar.rampU = 0.0;
        this.playerDeck = deck;
        this.playerCar.zBlend = deck === "bottom" ? BridgeSpec.bottomDeckDrop : -BridgeSpec.bottomDeckDrop;
        const limitY = (deck === "top" ? BridgeSpec.deckHalfWidth : BridgeSpec.bottomHalfWidth) - 1.4;
        this.playerCar.y = clamp(this.playerCar.y, -limitY, -1.5);
    }

    togglePlayerDeck()
    {
        this.setPlayerDeck(this.playerDeck === "top" ? "bottom" : "top");
        return this.playerDeck;
    }

    guidePlayerToNextRamp()
    {
        // Lines the player car up directly in the inline ramp lane (-2.675m) just ahead of the next transfer mouth
        const ramp = BridgeTransferRamps.find(r => r.dir === 1 && r.fromDeck === this.playerDeck);
        if (!ramp) return null;
        this.playerCar.activeRamp = null;
        this.playerCar.x = ramp.xStart - 14.0;
        this.playerCar.y = -2.675;
        this.playerCar.zBlend = 0.0;
        return ramp;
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
            this.vehicles = this.vehicles.slice(0, 6);
            const spots = [-190, -45, 78, 225, -110, 140];
            this.vehicles.forEach((v, idx) => {
                v.deck = idx < 4 ? "top" : "bottom";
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
            const z = this.playerDeck === "bottom"
                ? evalBottomDeckElevationZ(this.playerCar.x)
                : evalDeckElevationZ(this.playerCar.x);
            this.camTarget = [this.playerCar.x + 28.0, this.playerCar.y, z + 2.4];
            this.camPos = [this.playerCar.x - 10.5, this.playerCar.y, z + 3.6];
            return;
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

    _evalVehicleDeckZ(deck, x)
    {
        return deck === "bottom" ? evalBottomDeckElevationZ(x) : evalDeckElevationZ(x);
    }

    step(dtSec)
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.timeSec += dt;
        this.modeElapsedSec += dt;

        // 1) Structural Bay Dynamics
        for (let b = 0; b < BridgeSpec.bayCount; b++)
        {
            const slot = b + 1;
            const st = this.bayStates[slot];
            const xCenter = -BridgeSpec.anchorageX + (b + 0.5) * BridgeSpec.bayLength;
            const zCenter = evalDeckElevationZ(xCenter);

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
                if (!FaultedBaySlotSet.has(slot))
                {
                    st.dy = Math.sin(this.timeSec * 0.7 + xCenter * 0.01) * 0.12 * flexEnv;
                    st.dz = 0.0; st.rx = 0.0; st.ry = 0.0;
                }
            }
            else
            {
                st.dy = Math.sin(this.timeSec * 0.9 - xCenter * 0.01) * 0.18 * flexEnv;
                st.dz = 0.0; st.rx = 0.0; st.ry = 0.0; st.rz = 0.0;
            }

            writePivotTransform(
                this.bayTransforms, slot,
                xCenter, 0.0, zCenter,
                st.dx, st.dy, st.dz,
                st.rx, st.ry, st.rz
            );
        }

        for (const [idx, tx] of [[33, -BridgeSpec.towerX], [34, BridgeSpec.towerX]])
        {
            const swayY = this.mode === "seismic" ? Math.sin(this.timeSec * 2.6 + idx) * 0.018 * this.quakeIntensity : 0.0;
            const swayX = this.mode === "seismic" ? Math.cos(this.timeSec * 2.1 + idx) * 0.012 * this.quakeIntensity : 0.0;
            writePivotTransform(this.bayTransforms, idx, tx, 0.0, 12.0, 0, 0, 0, swayY, swayX, 0);
        }

        // 2) Player Test-Drive Car (runs on selected Top or Bottom Deck + Physical Transfer Slip Ramps!)
        const pc = this.playerCar;
        pc.zBlend = lerp(pc.zBlend, 0.0, dt * 8.0);
        if (this.mode !== "abandoned")
        {
            const targetSpd = this.playerInput.throttle > 0 ? 48.0 : (this.playerInput.brake > 0 ? 12.0 : 32.0);
            pc.speed = lerp(pc.speed, targetSpd, dt * 3.0);

            if (pc.activeRamp)
            {
                const ramp = pc.activeRamp;
                const rampSpan = Math.abs(ramp.xEnd - ramp.xStart);
                pc.rampU += (pc.speed / rampSpan) * dt;
                if (pc.rampU >= 1.0)
                {
                    const pEnd = evalTransferRampPoint(ramp, 1.0);
                    this.playerDeck = ramp.toDeck;
                    pc.x = pEnd.x;
                    pc.y = pEnd.y;
                    pc.rampZ = pEnd.z;
                    pc.rampPitch = 0.0;
                    pc.yawOffset = 0.0;
                    pc.activeRamp = null;
                    pc.rampU = 0.0;
                }
                else
                {
                    const p0 = evalTransferRampPoint(ramp, pc.rampU);
                    const p1 = evalTransferRampPoint(ramp, Math.min(1.0, pc.rampU + 0.02));
                    pc.x = p0.x;
                    pc.y = p0.y;
                    pc.rampZ = p0.z;
                    const dx = p1.x - p0.x, dy = p1.y - p0.y, dz = p1.z - p0.z;
                    pc.yawOffset = Math.atan2(dy, Math.max(0.001, dx));
                    pc.rampPitch = -Math.atan2(dz, Math.max(0.001, Math.hypot(dx, dy)));
                }
            }
            else
            {
                const prevX = pc.x;
                pc.x += pc.speed * dt;
                if (pc.x > 615.0) pc.x = -615.0;

                const halfLimit = (this.playerDeck === "top" ? BridgeSpec.deckHalfWidth : BridgeSpec.bottomHalfWidth) - 1.25;
                if (Math.abs(this.playerInput.steer) > 0.01)
                {
                    pc.y = clamp(pc.y + this.playerInput.steer * 10.5 * dt, -halfLimit, -1.4);
                    pc.yawOffset = lerp(pc.yawOffset, this.playerInput.steer * 0.22, dt * 8.0);
                }
                else
                {
                    // Gentle autopilot weave around construction zones when hands-off!
                    let desiredY = pc.y;
                    for (const cz of this.constructionZones)
                    {
                        if (cz.deck !== this.playerDeck) continue;
                        if (Math.abs(pc.x - cz.xCenter) < 42.0 && Math.abs(pc.y - cz.yCenter) < 2.2)
                        {
                            desiredY = cz.escapeY;
                        }
                    }
                    pc.y = lerp(pc.y, desiredY, dt * 3.5);
                    pc.yawOffset = lerp(pc.yawOffset, (desiredY - pc.y) * 0.08, dt * 6.0);
                }

                // Enter inline boolean-cutout ramp when driving in inner lane (-4.65 .. -0.70) past matching portal mouth!
                for (const ramp of BridgeTransferRamps)
                {
                    if (ramp.dir !== 1 || ramp.fromDeck !== this.playerDeck) continue;
                    if (prevX <= ramp.xStart && pc.x >= ramp.xStart && pc.y >= -4.75 && pc.y <= -0.70)
                    {
                        pc.activeRamp = ramp;
                        pc.rampU = 0.0;
                        const p0 = evalTransferRampPoint(ramp, 0.0);
                        pc.rampZ = p0.z;
                        pc.rampPitch = 0.0;
                        break;
                    }
                }
            }
        }

        // 3) Update All Multi-Deck Traffic Vehicles (with Construction Zone Lane-Merge Avoidance & Physical Ramp Transfers!)
        for (const v of this.vehicles)
        {
            if (this.mode === "abandoned") continue;

            if (v.activeRamp)
            {
                const ramp = v.activeRamp;
                const rampSpan = Math.abs(ramp.xEnd - ramp.xStart);
                v.rampU += (v.baseSpeed / rampSpan) * dt;
                if (v.rampU >= 1.0)
                {
                    const pEnd = evalTransferRampPoint(ramp, 1.0);
                    v.deck = ramp.toDeck;
                    v.x = pEnd.x;
                    v.baseY = ramp.ySign * 2.675;
                    v.adjY  = ramp.ySign * (v.deck === "top" ? 6.6 : 6.9);
                    v.y = pEnd.y;
                    v.activeRamp = null;
                    v.rampU = 0.0;
                    v.yawOffset = 0.0;
                    v.rampPitch = 0.0;
                }
                else
                {
                    const p0 = evalTransferRampPoint(ramp, v.rampU);
                    const p1 = evalTransferRampPoint(ramp, Math.min(1.0, v.rampU + 0.02));
                    v.x = p0.x;
                    v.y = p0.y;
                    v.rampZ = p0.z;
                    const dx = p1.x - p0.x, dy = p1.y - p0.y, dz = p1.z - p0.z;
                    const hDist = Math.max(0.001, Math.hypot(dx, dy));
                    const targetYaw = Math.atan2(dy, dx);
                    v.yawOffset = targetYaw - (v.dir > 0 ? 0.0 : Math.PI);
                    v.rampPitch = -Math.atan2(dz, hDist);
                }
                continue;
            }

            let blockedByGap = false;
            if (this.bridgeSnapped)
            {
                const aheadX = v.x + v.dir * 24.0;
                const aheadBay = evalBayIndexAtX(aheadX);
                if (aheadBay > 0 && this.bayStates[aheadBay].fallen) blockedByGap = true;
            }

            const curBay = evalBayIndexAtX(v.x);
            const curState = curBay > 0 ? this.bayStates[curBay] : null;
            if (curState && curState.fallen && curState.dz < -3.0)
            {
                v.x = v.dir > 0 ? -610.0 : 610.0;
            }

            // Detect construction zones OR non-matching ramp trenches ahead & merge smoothly into adjacent lane!
            let targetAvoid = 0.0;
            for (const cz of this.constructionZones)
            {
                if (cz.deck !== v.deck) continue;
                const dxAhead = (cz.xCenter - v.x) * v.dir;
                if (dxAhead > -22.0 && dxAhead < 55.0 && Math.abs(v.baseY - cz.yCenter) < 1.8)
                {
                    targetAvoid = cz.escapeY - v.baseY;
                    break;
                }
            }
            if (Math.abs(targetAvoid) < 0.01 && Math.abs(v.baseY) < 4.5)
            {
                // Inner-lane car approaching a ramp trench whose fromDeck is the OTHER deck -> merge around the trench!
                for (const ramp of BridgeTransferRamps)
                {
                    if (ramp.dir !== v.dir || Math.sign(v.baseY) !== ramp.ySign || ramp.fromDeck === v.deck) continue;
                    const xMinR = Math.min(ramp.xStart, ramp.xEnd);
                    const xMaxR = Math.max(ramp.xStart, ramp.xEnd);
                    const inOrNear = v.dir > 0 ? (v.x > xMinR - 42.0 && v.x < xMaxR + 8.0) : (v.x < xMaxR + 42.0 && v.x > xMinR - 8.0);
                    if (inOrNear)
                    {
                        targetAvoid = v.adjY - v.baseY;
                        break;
                    }
                }
            }
            v.avoidOffset = lerp(v.avoidOffset, targetAvoid, dt * 3.8);

            const speedMult = blockedByGap ? 0.0 : (this.mode === "seismic" ? 0.72 : (Math.abs(targetAvoid) > 0.2 ? 0.78 : 1.0));
            const prevVX = v.x;
            v.x += v.dir * v.baseSpeed * speedMult * dt;
            if (v.x > 625.0) v.x = -625.0;
            if (v.x < -625.0) v.x = 625.0;

            // Inner-lane cars merge onto matching inline transfer ramp smoothly!
            if (Math.abs(v.baseY) < 4.5 && !blockedByGap && Math.abs(targetAvoid) < 0.2)
            {
                for (const ramp of BridgeTransferRamps)
                {
                    if (ramp.dir !== v.dir || ramp.fromDeck !== v.deck || Math.sign(v.y) !== ramp.ySign) continue;
                    const crossed = v.dir > 0 ? (prevVX <= ramp.xStart && v.x >= ramp.xStart) : (prevVX >= ramp.xStart && v.x <= ramp.xStart);
                    if (crossed)
                    {
                        v.activeRamp = ramp;
                        v.rampU = 0.0;
                        v.rampZ = evalTransferRampPoint(ramp, 0.0).z;
                        v.rampPitch = 0.0;
                        break;
                    }
                }
            }

            const halfW = v.deck === "top" ? BridgeSpec.deckHalfWidth : BridgeSpec.bottomHalfWidth;
            if (this.mode === "seismic" && !blockedByGap)
            {
                const targetSwerve = Math.sin(this.timeSec * 3.8 + v.swervePhase) * 2.0 * this.quakeIntensity;
                v.swerveAmp = lerp(v.swerveAmp, targetSwerve, dt * 4.0);
                v.y = clamp(v.baseY + v.avoidOffset + v.swerveAmp, -halfW + 1.2, halfW - 1.2);
                v.yawOffset = Math.cos(this.timeSec * 3.8 + v.swervePhase) * 0.16 * this.quakeIntensity;
                v.braking = Math.abs(v.swerveAmp) > 1.2;
            }
            else
            {
                v.swerveAmp = lerp(v.swerveAmp, 0.0, dt * 4.0);
                v.y = clamp(v.baseY + v.avoidOffset + v.swerveAmp, -halfW + 1.1, halfW - 1.1);
                v.yawOffset = lerp(v.yawOffset, (targetAvoid - v.avoidOffset) * 0.08 * v.dir, dt * 5.0);
                v.braking = blockedByGap;
            }
        }

        // 4) Kamikaze Dive Planes
        if (this.mode === "kamikaze")
        {
            for (const p of this.planes)
            {
                const t = this.timeSec * p.diveSpeed + p.phase;
                const loopU = t % (Math.PI * 2.0);
                const x = p.targetX + Math.cos(loopU) * 240.0;
                const y = Math.sin(loopU * 2.0) * p.lateralSweep;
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

        // 5) Cargo Ship
        this.shipY += 6.5 * dt;
        if (this.shipY > 380.0) this.shipY = -380.0;

        // 6) Driver Camera (follows Player Car seamlessly across Top Deck, Bottom Deck & Transfer Slip Ramps!)
        if (this.camPreset === "driver")
        {
            const baySlot = evalBayIndexAtX(pc.x);
            const st = baySlot > 0 ? this.bayStates[baySlot] : null;
            const zBase = pc.activeRamp ? pc.rampZ : this._evalVehicleDeckZ(this.playerDeck, pc.x);
            const zDeck = zBase + pc.zBlend + (st ? st.dz : 0.0);
            const yDeck = pc.y + (st ? st.dy : 0.0);
            this.camTarget = [pc.x + 28.0, yDeck + Math.sin(pc.yawOffset) * 14.0, zDeck + 2.2 - Math.sin(pc.rampPitch) * 12.0];
            this.camPos = [pc.x - 10.5 * Math.cos(pc.yawOffset), yDeck - 10.5 * Math.sin(pc.yawOffset), zDeck + 3.5];
        }
        else
        {
            this._syncOrbitCamera();
        }
    }

    collectDynamicInstances()
    {
        const byMesh = {
            sedanPlayer: [],
            sedanRed: [],
            sedanBlue: [],
            sedanSilver: [],
            suvGold: [],
            suvGreen: [],
            semiWhite: [],
            coneOrange: [],
            workBarrier: [],
            arrowTrailer: [],
            workDome: [],
            planes: [],
            ship: [],
        };

        const placeOnDeck = (deck, x, y, yawOffset) => {
            const baySlot = evalBayIndexAtX(x);
            const st = baySlot > 0 ? this.bayStates[baySlot] : null;
            const baseZ = this._evalVehicleDeckZ(deck, x);
            const slope = evalDeckSlopeDx(x);
            const bayDz = st ? st.dz : 0.0;
            const bayDy = st ? st.dy : 0.0;
            const bayRx = st ? st.rx : 0.0;
            const bayRy = st ? st.ry : 0.0;
            return {
                x,
                y: y + bayDy,
                z: baseZ + bayDz + Math.sin(bayRx) * y,
                slope,
                bayRx,
                bayRy,
                yawOffset,
            };
        };

        // 1) Player Test Car
        {
            const pc = this.playerCar;
            if (pc.activeRamp)
            {
                const baySlot = evalBayIndexAtX(pc.x);
                const st = baySlot > 0 ? this.bayStates[baySlot] : null;
                byMesh.sedanPlayer.push(buildEntityMatrix(
                    pc.x,
                    pc.y + (st ? st.dy : 0.0),
                    pc.rampZ + (st ? st.dz : 0.0),
                    pc.yawOffset,
                    pc.rampPitch + (st ? st.bayRy || st.ry : 0.0),
                    st ? st.rx : 0.0,
                    1.0
                ));
            }
            else
            {
                const p = placeOnDeck(this.playerDeck, pc.x, pc.y, pc.yawOffset);
                byMesh.sedanPlayer.push(buildEntityMatrix(p.x, p.y, p.z + pc.zBlend, p.yawOffset, -p.slope + p.bayRy, p.bayRx, 1.0));
            }
        }

        // 2) Multi-Deck Traffic Vehicles
        for (const v of this.vehicles)
        {
            if (v.activeRamp)
            {
                const baySlot = evalBayIndexAtX(v.x);
                const st = baySlot > 0 ? this.bayStates[baySlot] : null;
                const yaw = (v.dir > 0 ? 0.0 : Math.PI) + v.yawOffset;
                const pitch = (v.dir > 0 ? v.rampPitch : -v.rampPitch) + (st ? st.ry * v.dir : 0.0);
                byMesh[v.meshKey].push(buildEntityMatrix(
                    v.x,
                    v.y + (st ? st.dy : 0.0),
                    v.rampZ + (st ? st.dz : 0.0),
                    yaw,
                    pitch,
                    st ? st.rx * v.dir : 0.0,
                    1.0
                ));
            }
            else
            {
                const p = placeOnDeck(v.deck, v.x, v.y, v.yawOffset);
                const yaw = (v.dir > 0 ? 0.0 : Math.PI) + p.yawOffset;
                const pitch = (v.dir > 0 ? -p.slope : p.slope) + p.bayRy * v.dir;
                const roll = p.bayRx * v.dir;
                byMesh[v.meshKey].push(buildEntityMatrix(p.x, p.y, p.z, yaw, pitch, roll, 1.0));
            }
        }

        // 3) Procedural Construction Dome Zones (Active, Seismic & Kamikaze modes)
        if (this.mode !== "abandoned")
        {
            for (const cz of this.constructionZones)
            {
                const baySlot = evalBayIndexAtX(cz.xCenter);
                if (baySlot > 0 && this.bayStates[baySlot].fallen) continue;

                // Central Ribbed Work Dome Shelter
                const pDome = placeOnDeck(cz.deck, cz.xCenter, cz.yCenter, 0.0);
                byMesh.workDome.push(buildEntityMatrix(pDome.x, pDome.y, pDome.z, 0.0, -pDome.slope + pDome.bayRy, pDome.bayRx, 1.0));

                // Upstream Glowing Amber Arrow-Board Warning Trailer
                const trlX = cz.xCenter - cz.dir * (cz.halfLen + 5.0);
                const pTrl = placeOnDeck(cz.deck, trlX, cz.yCenter, 0.0);
                byMesh.arrowTrailer.push(buildEntityMatrix(pTrl.x, pTrl.y, pTrl.z, cz.dir > 0 ? 0.0 : Math.PI, -pTrl.slope + pTrl.bayRy, pTrl.bayRx, 1.0));

                // 4 Orange/White Jersey Barriers along open-lane side of work zone
                const sideEdgeY = cz.yCenter + Math.sign(cz.escapeY - cz.yCenter) * 1.55;
                for (let b = -1.5; b <= 1.5; b += 1.0)
                {
                    const bx = cz.xCenter + b * 3.6;
                    const pBar = placeOnDeck(cz.deck, bx, sideEdgeY, 0.0);
                    byMesh.workBarrier.push(buildEntityMatrix(pBar.x, pBar.y, pBar.z, 0.0, -pBar.slope + pBar.bayRy, pBar.bayRx, 1.0));
                }

                // 6 Tapered Safety Cones leading traffic into the adjacent open lane
                for (let c = 0; c < 6; c++)
                {
                    const frac = c / 5;
                    const cx = trlX - cz.dir * (3.0 + frac * 18.0);
                    const cy = lerp(sideEdgeY, cz.yCenter - Math.sign(cz.escapeY - cz.yCenter) * 1.45, frac);
                    const pCone = placeOnDeck(cz.deck, cx, cy, 0.0);
                    byMesh.coneOrange.push(buildEntityMatrix(pCone.x, pCone.y, pCone.z, 0.0, -pCone.slope + pCone.bayRy, pCone.bayRx, 1.0));
                }
            }
        }

        // 4) Kamikaze Planes
        if (this.mode === "kamikaze")
        {
            for (const p of this.planes)
            {
                byMesh.planes.push(buildEntityMatrix(p.pos[0], p.pos[1], p.pos[2], p.yaw, p.pitch, p.roll, 1.45));
            }
        }

        // 5) Cargo Ship
        const shipPitch = Math.sin(this.timeSec * 0.7) * 0.015;
        const shipRoll = Math.cos(this.timeSec * 0.9) * 0.02;
        byMesh.ship.push(buildEntityMatrix(36.0, this.shipY, 0.0, 0.0, shipPitch, shipRoll, 1.0));

        return byMesh;
    }
}
