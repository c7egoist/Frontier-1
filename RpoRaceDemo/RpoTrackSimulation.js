/*============================================================================================================================================
                                                  RPOTRACKSIMULATION.JS
============================================================================================================================================*/
// OASIS Sector 99 — Skyway Gauntlet (Ready Player One inspired urban mechanical race level)
// 1620m curved elevated megastructure highway with:
//   1. Swinging Wrecking-Ball Demolition Cranes
//   2. Hydraulic Drawbridge + Airborne Sky-Jump Ramp over Broken Overpass Gap
//   3. Plasma Laser-Grid Guillotine Gates + Autonomous Armored Haulers
//   4. Towering Articulated Steel Mecha-Titan Boss straddling the Final Straight

export const TrackLengthM = 1620.0;
export const TrackHalfWidthM = 10.8;

function clamp(v, lo, hi) { return v < lo ? lo : (v > hi ? hi : v); }
function smoothstep01(t) { const x = clamp(t, 0, 1); return x * x * (3 - 2 * x); }

// Smooth S-curve elevated highway centerline Y(x) & yaw angle
export function getTrackCenterY(x)
{
    return Math.sin(x * 0.0052) * 26.0 + Math.sin(x * 0.0135) * 9.5;
}

export function getTrackSlopeDyDx(x)
{
    return 0.0052 * 26.0 * Math.cos(x * 0.0052) + 0.0135 * 9.5 * Math.cos(x * 0.0135);
}

export function getTrackYaw(x)
{
    return Math.atan(getTrackSlopeDyDx(x));
}

// Road deck surface height Z(x, lateralY): includes broken overpass gap [650..692] + Sky-Jump ramp [618..650] + Drawbridge [650..692]
export function getTrackSurfaceZ(x, lateralOffset, elapsedSec)
{
    // Broken Overpass Chasm from X=650m to X=692m (42m gap!)
    if (x >= 618.0 && x < 650.0 && lateralOffset < 0.8)
    {
        // Right lane (lateralOffset < 0.8) has the Hyper-Boost Sky-Jump Launch Ramp!
        const u = (x - 618.0) / 32.0;
        return u * u * 5.8; // Ramps up to +5.8m launch lip!
    }
    if (x >= 650.0 && x <= 692.0)
    {
        if (lateralOffset >= 0.8)
        {
            // Left lane has the Hydraulic Drawbridge (rises & lowers rhythmically!)
            const cycle = 0.5 + 0.5 * Math.sin(elapsedSec * 1.45);
            if (cycle > 0.34) return 0.15; // Drawbridge locked flat & safe!
            return -14.0; // Bridge retracted — chasm open!
        }
        return -18.0; // Right lane is pure open 42m chasm (must jump from ramp!)
    }
    return 0.0;
}

export class RpoTrackSimulation
{
    constructor()
    {
        this.resetRun();
    }

    resetRun()
    {
        this.elapsedSec = 0.0;
        this.raceTimerSec = 0.0;
        this.raceState = "running"; // "running" | "finished" | "wrecked"
        this.cameraMode = "chase";  // "chase" | "hood"
        this.alertText = "SECTOR 1 // WRECKING CRANES";

        const y0 = getTrackCenterY(18.0);
        const yaw0 = getTrackYaw(18.0);
        this.player = {
            x: 18.0,
            y: y0,
            z: 0.0,
            vx: 28.0,
            vz: 0.0,
            yaw: yaw0,
            pitch: 0.0,
            roll: 0.0,
            steerAngle: 0.0,
            wheelSpin: 0.0,
            nitro: 100.0,
            boosting: false,
            shield: 100.0,
            coins: 0,
            airborne: false,
            hitCooldown: 0.0,
        };

        this.rivals = [
            {
                id: "rival_gold",
                name: "PARZIVAL-GT",
                rgb: [0.88, 0.66, 0.22],
                x: 24.0,
                lateral: -4.2,
                speed: 58.0,
                wheelSpin: 0.0,
                yaw: yaw0,
                y: y0 - 4.2,
                z: 0.0,
            },
            {
                id: "rival_blue",
                name: "ART3MIS-EV",
                rgb: [0.16, 0.54, 0.96],
                x: 20.0,
                lateral: 4.2,
                speed: 55.5,
                wheelSpin: 0.0,
                yaw: yaw0,
                y: y0 + 4.2,
                z: 0.0,
            },
        ];

        // 1. Swinging Wrecking-Ball Demolition Cranes (Sector 1 & Sector 2 entry)
        this.cranes = [
            { x: 195.0, pivotZ: 17.5, cableLen: 14.8, freq: 1.65, phase: 0.2, ballRadius: 2.35 },
            { x: 315.0, pivotZ: 17.5, cableLen: 14.8, freq: 1.85, phase: 2.1, ballRadius: 2.35 },
            { x: 445.0, pivotZ: 17.5, cableLen: 14.8, freq: 2.05, phase: 4.0, ballRadius: 2.45 },
        ];

        // 2. Plasma Laser-Grid Guillotine Gates + Autonomous Armored Haulers (Sector 3)
        this.laserGates = [
            { x: 830.0,  freq: 1.9, phase: 0.0 },
            { x: 960.0,  freq: 2.1, phase: 1.8 },
            { x: 1110.0, freq: 2.3, phase: 3.4 },
        ];
        this.haulers = [
            { x: 895.0,  baseLat: -4.8, amp: 4.5, freq: 1.15, phase: 0.0, len: 7.5, width: 2.8 },
            { x: 1035.0, baseLat:  4.5, amp: 4.5, freq: 1.30, phase: 2.2, len: 7.5, width: 2.8 },
            { x: 1175.0, baseLat:  0.0, amp: 6.4, freq: 1.45, phase: 1.1, len: 8.2, width: 3.0 },
        ];

        // 3. Boss Finale: Towering Steel Mecha-Titan straddling Final Straight [1280..1540]
        this.titanSlams = [
            { x: 1320.0, period: 3.2, phase: 0.0 },
            { x: 1435.0, period: 2.8, phase: 1.5 },
            { x: 1535.0, period: 2.5, phase: 0.7 },
        ];

        // Collectible Golden OASIS Coins along racing lines & mid-air jump arc!
        this.coins = [];
        for (let cx = 90.0; cx < 1580.0; cx += 42.0)
        {
            const lat = Math.sin(cx * 0.019) * 5.8;
            let cz = 1.15;
            if (cx >= 618.0 && cx <= 692.0)
            {
                // High airborne coins over the 42m chasm!
                const u = (cx - 618.0) / 74.0;
                cz = 2.0 + Math.sin(u * Math.PI) * 7.5;
            }
            this.coins.push({
                x: cx,
                y: getTrackCenterY(cx) + (cx >= 618.0 && cx <= 692.0 ? -4.5 : lat),
                z: cz,
                taken: false,
            });
        }

        this.particles = [];
        this.keys = { throttle: false, brake: false, left: false, right: false, boost: false, drift: false };
    }

    getCraneBallPos(crane)
    {
        const cy = getTrackCenterY(crane.x);
        const angle = Math.sin(this.elapsedSec * crane.freq + crane.phase) * 0.78;
        return [
            crane.x,
            cy + Math.sin(angle) * crane.cableLen,
            crane.pivotZ - Math.cos(angle) * crane.cableLen,
        ];
    }

    getLaserSweeperPos(gate)
    {
        const cy = getTrackCenterY(gate.x);
        // Sweeping horizontal laser cutter carriage sliding across [-9m..+9m]
        const lat = Math.sin(this.elapsedSec * gate.freq + gate.phase) * 7.6;
        return [gate.x, cy + lat, 1.4];
    }

    getHaulerPos(h)
    {
        const cy = getTrackCenterY(h.x);
        const lat = h.baseLat + Math.sin(this.elapsedSec * h.freq + h.phase) * h.amp;
        return [h.x, cy + lat, 1.25];
    }

    getTitanClawState(slam)
    {
        // Alternates slamming Left Lane (+4.8m) and Right Lane (-4.8m) with glowing ground warning!
        const cy = getTrackCenterY(slam.x);
        const cyc = ((this.elapsedSec + slam.phase) % slam.period) / slam.period;
        const slamLeft = Math.floor((this.elapsedSec + slam.phase) / slam.period) % 2 === 0;
        const laneY = slamLeft ? 4.8 : -4.8;
        // 0..0.55 = raised warning telegraph, 0.55..0.75 = slam down!, 0.75..1.0 = retract up
        let clawZ = 10.5;
        let activeHit = false;
        if (cyc >= 0.55 && cyc < 0.78)
        {
            const d = smoothstep01((cyc - 0.55) / 0.08);
            clawZ = 10.5 * (1 - d) + 1.45 * d;
            if (d > 0.7) activeHit = true;
        }
        else if (cyc >= 0.78)
        {
            const u = smoothstep01((cyc - 0.78) / 0.22);
            clawZ = 1.45 * (1 - u) + 10.5 * u;
        }
        return {
            x: slam.x,
            y: cy + laneY,
            z: clawZ,
            warningAlpha: cyc < 0.78 ? (0.4 + 0.6 * Math.sin(this.elapsedSec * 16.0)) : 0.0,
            activeHit,
        };
    }

    getPlayerRank()
    {
        let rank = 1;
        for (const rv of this.rivals) if (rv.x > this.player.x) rank++;
        return rank;
    }

    step(dtSec)
    {
        const dt = Math.min(0.05, Math.max(0.001, dtSec));
        this.elapsedSec += dt;

        // Update AI Rivals along the curved highway avoiding gaps
        for (const rv of this.rivals)
        {
            const targetLat = (rv.x > 610.0 && rv.x < 710.0) ? -4.5 : Math.sin(this.elapsedSec * 0.6 + (rv.id === "rival_gold" ? 0.0 : 2.1)) * 5.2;
            rv.lateral += (targetLat - rv.lateral) * Math.min(1.0, dt * 2.2);
            if (this.raceState === "running") rv.x += rv.speed * dt;
            if (rv.x > TrackLengthM + 20.0) rv.x = TrackLengthM + 20.0;
            const cy = getTrackCenterY(rv.x);
            rv.y = cy + rv.lateral;
            rv.yaw = getTrackYaw(rv.x);
            rv.wheelSpin += rv.speed * dt * 2.1;

            // Jump AI gracefully over the 42m chasm
            if (rv.x >= 650.0 && rv.x <= 692.0)
            {
                const u = (rv.x - 650.0) / 42.0;
                rv.z = 5.8 * (1 - u) + Math.sin(u * Math.PI) * 5.5;
            }
            else if (rv.x >= 618.0 && rv.x < 650.0)
            {
                const u = (rv.x - 618.0) / 32.0;
                rv.z = u * u * 5.8;
            }
            else
            {
                rv.z = 0.0;
            }
        }

        if (this.raceState === "running")
        {
            this._stepPlayerPhysics(dt);
        }

        // Update particles (Nitro flame, coin sparkles, hazard sparks)
        for (let i = this.particles.length - 1; i >= 0; i--)
        {
            const pt = this.particles[i];
            pt.life += dt;
            if (pt.life >= pt.maxLife) { this.particles.splice(i, 1); continue; }
            pt.pos[0] += pt.vel[0] * dt;
            pt.pos[1] += pt.vel[1] * dt;
            pt.pos[2] += pt.vel[2] * dt;
        }
        if (this.particles.length > 320) this.particles.splice(0, this.particles.length - 320);
    }

    _stepPlayerPhysics(dt)
    {
        const p = this.player;
        this.raceTimerSec += dt;
        if (p.hitCooldown > 0.0) p.hitCooldown = Math.max(0.0, p.hitCooldown - dt);

        // Steering & Boost
        const wantsBoost = this.keys.boost && p.nitro > 2.0;
        p.boosting = wantsBoost;
        if (wantsBoost) p.nitro = Math.max(0.0, p.nitro - dt * 24.0);
        else p.nitro = Math.min(100.0, p.nitro + dt * 5.5);

        const maxFwd = wantsBoost ? 86.0 : 68.0; // ~245 km/h normal, ~310 km/h Nitro!
        const accel = wantsBoost ? 58.0 : 32.0;
        if (this.keys.throttle) p.vx += accel * dt;
        else if (this.keys.brake) p.vx -= 44.0 * dt;
        else p.vx -= Math.sign(p.vx) * 9.5 * dt; // Aerodynamic drag

        p.vx = clamp(p.vx, -18.0, maxFwd);

        const steerInput = (this.keys.left ? 1.0 : 0.0) - (this.keys.right ? 1.0 : 0.0);
        const turnRate = (this.keys.drift ? 1.65 : 1.15) * clamp(Math.abs(p.vx) / 22.0, 0.25, 1.0);
        p.steerAngle += (steerInput * 0.42 - p.steerAngle) * Math.min(1.0, dt * 10.0);
        p.yaw += steerInput * turnRate * dt * (p.vx >= 0 ? 1.0 : -1.0);

        // Keep heading generally aligned with highway curve so it's crisp & responsive
        const roadYaw = getTrackYaw(p.x);
        const yawDiff = p.yaw - roadYaw;
        if (Math.abs(yawDiff) > 0.92) p.yaw = roadYaw + Math.sign(yawDiff) * 0.92;

        p.x += Math.cos(p.yaw) * p.vx * dt;
        p.y += Math.sin(p.yaw) * p.vx * dt;
        p.x = Math.max(4.0, p.x);
        p.wheelSpin += p.vx * dt * 2.2;
        p.roll += (-steerInput * 0.075 * clamp(p.vx / 45.0, 0, 1) - p.roll) * Math.min(1.0, dt * 8.0);

        // Guardrails on elevated highway edges (unless in the 42m broken overpass gap!)
        const cy = getTrackCenterY(p.x);
        const lat = p.y - cy;
        if (Math.abs(lat) > TrackHalfWidthM - 1.25)
        {
            p.y = cy + Math.sign(lat) * (TrackHalfWidthM - 1.25);
            p.yaw = roadYaw + (roadYaw - p.yaw) * 0.25;
            p.vx *= 0.92;
        }

        // Vertical Jump / Ramp / Drawbridge Chasm Physics
        const groundZ = getTrackSurfaceZ(p.x, p.y - cy, this.elapsedSec);
        const wasOnRamp = (p.x >= 618.0 && p.x < 650.0 && (p.y - cy) < 0.8);
        if (!p.airborne && wasOnRamp && p.vx > 10.0)
        {
            // Ramp slope kick upward!
            p.vz = Math.max(p.vz, p.vx * 0.34);
        }

        p.vz -= 21.0 * dt; // Gravity
        p.z += p.vz * dt;
        if (p.z <= groundZ)
        {
            if (groundZ < -5.0)
            {
                // Fell into the open Skyway Chasm!
                this.raceState = "wrecked";
                this.alertText = "DROPPED BELOW SKYWAY DECK — PRESS R TO RETRY";
                return;
            }
            p.z = groundZ;
            p.vz = 0.0;
            p.airborne = false;
            p.pitch = wasOnRamp ? -0.28 : 0.0;
        }
        else
        {
            p.airborne = true;
            p.pitch = clamp(-p.vz * 0.018, -0.35, 0.35);
        }

        // Nitro Boost Exhaust Flame Particles
        if (wantsBoost)
        {
            for (let b = 0; b < 2; b++)
            {
                const side = b === 0 ? 0.52 : -0.52;
                this.particles.push({
                    pos: [
                        p.x - Math.cos(p.yaw) * 2.85 - Math.sin(p.yaw) * side,
                        p.y - Math.sin(p.yaw) * 2.85 + Math.cos(p.yaw) * side,
                        p.z + 0.42,
                    ],
                    vel: [
                        -Math.cos(p.yaw) * 18.0 + (Math.random() - 0.5) * 2.5,
                        -Math.sin(p.yaw) * 18.0 + (Math.random() - 0.5) * 2.5,
                        (Math.random() - 0.5) * 1.5,
                    ],
                    col: [0.18, 0.88, 1.0],
                    life: 0.0, maxLife: 0.22, size: 0.28,
                });
            }
        }

        // Collectible Golden Coins
        for (const c of this.coins)
        {
            if (c.taken) continue;
            if (Math.hypot(p.x - c.x, p.y - c.y, (p.z + 0.6) - c.z) < 3.1)
            {
                c.taken = true;
                p.coins++;
                p.nitro = Math.min(100.0, p.nitro + 18.0);
                for (let s = 0; s < 6; s++)
                {
                    this.particles.push({
                        pos: [c.x, c.y, c.z],
                        vel: [(Math.random() - 0.5) * 8, (Math.random() - 0.5) * 8, 2 + Math.random() * 5],
                        col: [1.0, 0.84, 0.20], life: 0.0, maxLife: 0.38, size: 0.24,
                    });
                }
            }
        }

        // Hazard Collisions & Sector Alerts
        if (p.x < 520.0) this.alertText = "SECTOR 1 // WRECKING-BALL CRANES";
        else if (p.x < 760.0) this.alertText = "SECTOR 2 // HYDRAULIC DRAWBRIDGE & SKY-JUMP";
        else if (p.x < 1250.0) this.alertText = "SECTOR 3 // PLASMA LASER GATES & HAULERS";
        else this.alertText = "FINAL SECTOR // MECHA-TITAN GAUNTLET";

        if (p.hitCooldown <= 0.0)
        {
            const applyHit = (msg) => {
                p.shield = Math.max(0.0, p.shield - 28.0);
                p.vx *= 0.42;
                p.hitCooldown = 1.1;
                this.alertText = msg;
                for (let k = 0; k < 12; k++)
                {
                    this.particles.push({
                        pos: [p.x, p.y, p.z + 0.7],
                        vel: [(Math.random() - 0.5) * 16, (Math.random() - 0.5) * 16, 4 + Math.random() * 8],
                        col: [1.0, 0.45, 0.14], life: 0.0, maxLife: 0.42, size: 0.28,
                    });
                }
                if (p.shield <= 0.0) this.raceState = "wrecked";
            };

            for (const cr of this.cranes)
            {
                const bp = this.getCraneBallPos(cr);
                if (Math.hypot(p.x - bp[0], p.y - bp[1], (p.z + 0.65) - bp[2]) < cr.ballRadius + 1.45)
                {
                    applyHit("IMPACTED BY WRECKING BALL!");
                    break;
                }
            }
            for (const lg of this.laserGates)
            {
                const lp = this.getLaserSweeperPos(lg);
                if (Math.abs(p.x - lp[0]) < 1.8 && Math.abs(p.y - lp[1]) < 2.2 && p.z < 3.5)
                {
                    applyHit("STRUCK PLASMA LASER CUTTER!");
                    break;
                }
            }
            for (const hl of this.haulers)
            {
                const hp = this.getHaulerPos(hl);
                if (Math.abs(p.x - hp[0]) < hl.len * 0.5 + 2.2 && Math.abs(p.y - hp[1]) < hl.width * 0.5 + 1.0 && p.z < 2.8)
                {
                    applyHit("COLLIDED WITH ARMORED HAULER!");
                    break;
                }
            }
            for (const sl of this.titanSlams)
            {
                const st = this.getTitanClawState(sl);
                if (st.activeHit && Math.abs(p.x - st.x) < 4.5 && Math.abs(p.y - st.y) < 3.8 && p.z < 4.0)
                {
                    applyHit("CRUSHED BY MECHA-TITAN CLAW!");
                    break;
                }
            }
        }

        if (p.x >= TrackLengthM)
        {
            this.raceState = "finished";
            this.alertText = `OASIS KEY CLAIMED — RANK #${this.getPlayerRank()} IN ${this.raceTimerSec.toFixed(2)}s!`;
        }
    }
}
