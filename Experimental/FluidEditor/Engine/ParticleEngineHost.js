//============================================================================================================================================
//                                                        PARTICLEENGINEHOST.JS
//============================================================================================================================================
// Hosts the latest ParticleEditor Final WebGPU engine (`ParticleCore/engine.js`, `shaders.js`, `presets.js`,
// `ForceFieldCatalogue.js`, `ObjectSurfaceSampler.js`, `FireworkPatterns.js`, `sceneGeometry.js`) plus its full
// `SoftwarePreviewEngine.js` fallback inside Fluid Studio's viewport.
//
// Compositing architecture:
//   - Overlay canvas (`#particle-canvas`) sits directly over Fluid Studio's WebGL2 canvas (`#fluid-canvas`).
//   - In WebGPU mode, each active frame blits `#fluid-canvas` into the WebGPU colour attachment via `backdropPipe`
//     before running ParticleEditor Final's unmodified compute, ribbon, particle, cube, mesh, arc, and lens passes.
//   - In non-WebGPU environments, `SoftwarePreviewEngine` renders on a transparent 2D overlay canvas above `#fluid-canvas`.
//   - When no particle systems or wind arrows are active, `#particle-canvas` is hidden so pure Fluid scenes have zero overhead.

import { PE, createParticleEnvironment, ParticleTemplateById } from './ParticleCatalog.js';
import { SoftwarePreviewEngine } from './ParticleCore/SoftwarePreviewEngine.js';
import { SampleObjectAnchors } from './ParticleCore/ObjectSurfaceSampler.js';
import { BuildFireworkSnapBuffer } from './ParticleCore/FireworkPatterns.js';
import { constructParticleSceneGeometry } from './ParticleCore/sceneGeometry.js';
import { nodeWeight } from './ForceGeneratorCatalog.js';
import { Vec3 } from './OrbitCamera.js';

const PRECIP_IDS = ['rain', 'hail', 'snow', 'sandstorm', 'pollen', 'ash', 'aurora-borealis'];
const DOMAIN_DEFAULT = { Minimum: [-6, 0, -6], Size: [12, 8, 12], Dimensions: [24, 12, 24] };

const isArcMode = (m) => m === 0 || m === 1 || m === 2 || m === 3;

function isRibbonParams(p)
{
    if (!p || p.transition) return false;
    return (p.curlMode || 0) === 3 || (p.trailMode || 0) > 0 || (p.webMode || 0) > 0 || (p.dynMode || 0) > 0
        || (p.mudSplashMode || 0) > 0 || (p.beadsMode || 0) > 0 || (p.seedHeadMode || 0) > 0
        || (p.jellyMode || 0) > 0 || (p.flareMode || 0) > 0 || (p.fireworkMode || 0) > 0;
}

function isPreseedEffect(presetId, p)
{
    if (!p) return false;
    return PRECIP_IDS.includes(presetId)
        || (p.curlMode || 0) > 0 || (p.webMode || 0) > 0 || (p.dynMode || 0) > 0 || (p.gridMode || 0) > 0
        || (p.ferroMode || 0) > 0 || (p.crackMode || 0) > 0 || (p.mudSplashMode || 0) > 0
        || (p.beadsMode || 0) > 0 || (p.seedHeadMode || 0) > 0 || (p.jellyMode || 0) > 0
        || (p.flareMode || 0) > 0 || (p.fireworkMode || 0) > 0 || !!p.blackHole;
}

function seedBurstCountFor(presetId, p)
{
    if (!p) return 0;
    if (isArcMode(p.arcMode)) return p.arcMode >= 2 ? 36 : (p.arcMode === 1 ? 24 : 52);
    if (p.transition) return Math.max(1, p.burstCount || p.capacity || 384);
    if (p.shape === 15 || p.shape === 16 || p.shape === 17) return Math.max(1, p.burstCount || (p.shape === 17 ? 6 : 1));
    if (p.kind === 6) return Math.min(p.capacity || 64, 36);
    if ((p.fireworkMode || 0) > 0) return Math.max(120, p.capacity || 1200);
    if ((p.flareMode || 0) > 0) return Math.max(120, p.capacity || 480);
    if ((p.crackMode || 0) > 0) return Math.max(48, p.capacity || 180);
    if ((p.ferroMode || 0) > 0) return Math.max(128, p.capacity || 640);
    if ((p.beadsMode || 0) > 0) return Math.max(48, p.capacity || 220);
    if ((p.seedHeadMode || 0) > 0) return Math.max(120, p.capacity || 460);
    if ((p.jellyMode || 0) > 0) return Math.max(120, p.capacity || 440);
    if ((p.mudSplashMode || 0) > 0) return Math.min(p.capacity || 220, 72);
    if ((p.gridMode || 0) > 0) return Math.max(64, p.capacity || 576);
    if ((p.webMode || 0) > 0) return Math.max(64, p.capacity || 320);
    if ((p.dynMode || 0) > 0) return Math.max(64, p.capacity || 64);
    if (p.blackHole) return Math.min(p.capacity || 2000, Math.round((p.capacity || 2000) * 0.45));
    if ((p.curlMode || 0) > 0) return Math.min(p.capacity || 4000, Math.round((p.capacity || 4000) * 0.45));
    if (PRECIP_IDS.includes(presetId)) return Math.min(240, Math.round((p.capacity || 1000) * 0.14));
    // Celebratory bursts (e.g. confetti cannon) pop immediately upon spawning!
    if ((p.burstCount || 0) > 0 && p.burstAtOrigin) return Math.min(p.capacity || 600, p.burstCount);
    if ((p.rate || 0) <= 0 && (p.burstEvery || 0) <= 0 && (p.burstCount || 0) > 0) return Math.min(p.capacity || 200, p.burstCount);
    return 0;
}

/** WebGPU right-handed perspective matrix (clip Z in [0, 1]), matching ParticleEditor Final's ConstructPerspective. */
function perspectiveWebGpu(fovY, aspect, near, far)
{
    const f = 1 / Math.tan(fovY * 0.5);
    const out = new Float32Array(16);
    out[0] = f / Math.max(aspect, 1e-4);
    out[5] = f;
    out[10] = far / (near - far);
    out[11] = -1;
    out[14] = (far * near) / (near - far);
    return out;
}

/** Right-handed lookAt matrix matching ParticleEditor Final's ConstructLookAt. */
function lookAtRH(eye, target, up)
{
    const f = Vec3.normalize(Vec3.sub(target, eye));
    const s = Vec3.normalize(Vec3.cross(f, up));
    const u = Vec3.cross(s, f);
    return Float32Array.of(
        s[0], u[0], -f[0], 0,
        s[1], u[1], -f[1], 0,
        s[2], u[2], -f[2], 0,
        -Vec3.dot(s, eye), -Vec3.dot(u, eye), Vec3.dot(f, eye), 1,
    );
}

function mulMat4(a, b)
{
    const out = new Float32Array(16);
    for (let c = 0; c < 4; c += 1)
        for (let r = 0; r < 4; r += 1)
        {
            let s = 0;
            for (let k = 0; k < 4; k += 1) s += a[k * 4 + r] * b[c * 4 + k];
            out[c * 4 + r] = s;
        }
    return out;
}

/** Maps a Fluid Studio force generator into a ForceFieldCatalogue source entry so particles feel Fluid forces too. */
function fluidForceToCatalogueSource(f, time, floorY)
{
    if (!f || !f.Enabled) return null;
    const weight = nodeWeight(f, time);
    if (weight <= 0.001) return null;
    const strength = (f.Strength || 0) * weight;
    if (Math.abs(strength) < 1e-4) return null;

    const pos = f.Position || [0, 0, 0];
    const centre = [pos[0], pos[1] - floorY, pos[2]];
    const dir = Vec3.normalize(f.Direction || [0, 1, 0]);
    const radius = Math.max(0.5, f.Radius || 4.0);
    const bearing = ((Math.atan2(dir[0], dir[2]) * 180 / Math.PI) + 360) % 360;

    const typeMap = {
        DirectionalWind: 'WindGenerator',
        WindShear: 'WindGenerator',
        FlowStream: 'Jet',
        DirectionalBurst: 'Puff',
        PointAttractor: 'Attractor',
        PointRepulsor: 'Repulsor',
        AxisAttractor: 'Attractor',
        Orbit: 'Orbit',
        Containment: 'Attractor',
        MagneticDipole: 'Magnetic',
        VortexColumn: 'Tornado',
        VortexRing: 'Tornado',
        Spin: 'Tornado',
        CurlNoiseTurbulence: 'WindGenerator',
        BrownianJitter: 'WindGenerator',
        RadialBurst: 'Blast',
        ShockwaveShell: 'Blast',
        Implosion: 'Attractor',
        DragBaffle: 'Drag',
        ThermalUpdraft: 'Thermal',
    };
    const catType = typeMap[f.Type];
    if (!catType) return null;

    const base = (PE.Forces && PE.Forces.ConstructSource)
        ? PE.Forces.ConstructSource(catType, { Token: `fluid_${f.Id}`, Name: f.Name || catType })
        : {};
    return {
        ...base,
        Token: `fluid_${f.Id}`,
        Type: catType,
        Name: f.Name || catType,
        Enabled: true,
        Strength: f.Type === 'Implosion' ? Math.abs(strength) : strength,
        Radius: radius,
        Centre: centre,
        Reach: (catType === 'Tornado' || catType === 'WindGenerator') ? 'Column' : 'Sphere',
        Height: Math.max(4.5, radius * 1.6),
        Bearing: bearing,
        Falloff: 'Smooth',
        Activation: 'Always',
        Swirl: f.Swirl ?? base.Swirl ?? 0.5,
        Inflow: f.Inflow ?? base.Inflow ?? 0.2,
        Acts: [],
    };
}

export class ParticleEngineHost
{
    constructor(fluidCanvas)
    {
        this.fluidCanvas = fluidCanvas || null;
        this.hostElement = fluidCanvas ? fluidCanvas.parentElement : null;
        this.canvas = null;
        this.engine = null;
        this.isFallback = false;
        this.adapterName = 'Initialising…';
        this.ready = false;
        this.records = new Map(); // node.Id -> runtime record
        this.nextNumber = 1;
        this.time = 0;
        this.step = 0;
        this.pendingDelta = 0;
        this.floorY = 0;
        this.lastCamera = { eye: [4.5, 4.0, 9.5], target: [0, 1.4, 0] };
        this.ball = {
            Active: false,
            Pos: [0, 1.8, 0],
            Vel: [0, 0, 0],
            Radius: 0.42,
            Bounce: 0.68,
            Gravity: 9.81,
            ThrowSpeed: 10.5,
            Impulse: 1.0,
        };
        this.statistics = { systems: 0, particles: 0, alive: 0, adapter: 'Initialising…', fallback: false, ready: false };
        this.onReady = null;

        if (this.hostElement && typeof document !== 'undefined')
        {
            this.canvas = this.createOverlayCanvas();
            this.bootEngine();
        }
    }

    createOverlayCanvas()
    {
        const canvas = document.createElement('canvas');
        canvas.id = 'particle-canvas';
        canvas.className = 'particle-overlay-canvas';
        canvas.style.display = 'none';
        if (this.hostElement) this.hostElement.appendChild(canvas);
        return canvas;
    }

    async bootEngine()
    {
        try
        {
            const gpuEngine = new PE.Engine(this.canvas);
            gpuEngine.onLost = (info) => console.warn('[ParticleEngineHost] WebGPU device lost:', info);
            const info = await gpuEngine.init();
            this.engine = gpuEngine;
            this.isFallback = false;
            this.adapterName = info.adapter || 'WebGPU';
            this.ready = true;
            this.statistics.adapter = this.adapterName;
            this.statistics.fallback = false;
            this.statistics.ready = true;
        }
        catch (err)
        {
            console.warn('[ParticleEngineHost] WebGPU unavailable, using ParticleEditor Final SoftwarePreviewEngine:', err && err.message ? err.message : err);
            if (this.canvas && this.canvas.parentElement) this.canvas.parentElement.removeChild(this.canvas);
            this.canvas = this.createOverlayCanvas();
            const fallback = new SoftwarePreviewEngine(this.canvas);
            const info = await fallback.init();
            this.engine = fallback;
            this.isFallback = true;
            this.adapterName = info.adapter || 'Software 2D Preview';
            this.ready = true;
            this.statistics.adapter = this.adapterName;
            this.statistics.fallback = true;
            this.statistics.ready = true;
        }
        if (this.onReady) this.onReady();
    }

    /** Computes Fluid Studio's floor Y so Particle Studio's y=0 sits flush on the Fluid floor. */
    computeFloorY(solver)
    {
        if (!solver || !solver.domainHalfExtent) return 0;
        return solver.sparse ? 0 : (solver.domainCentre[1] - solver.domainHalfExtent[1]);
    }

    ensureEnvironment(scene)
    {
        if (!scene) return createParticleEnvironment();
        if (!scene.ParticleEnvironment) scene.ParticleEnvironment = createParticleEnvironment();
        return scene.ParticleEnvironment;
    }

    /** Applies a preset's WindLink (if any) to the scene's ParticleEnvironment forces. */
    applyWindLink(scene, templateId)
    {
        const tpl = ParticleTemplateById[templateId];
        if (!tpl || !tpl.WindLink) return;
        const env = this.ensureEnvironment(scene);
        if (!Array.isArray(env.Forces)) return;
        const link = tpl.WindLink;
        const idx = typeof link.idx === 'number' ? link.idx : 0;
        const src = env.Forces[idx];
        if (!src) return;
        const ch = link.ch || {};
        if (ch.radius !== undefined) src.Radius = Math.max(0.8, Math.min(6.0, ch.radius));
        if (ch.strength !== undefined) src.Strength = ch.strength * (src.Type === 'Tornado' ? 2.2 : 1.5);
        if (ch.bearing !== undefined && 'Bearing' in src) src.Bearing = ((ch.bearing % 360) + 360) % 360;
        if (link.local && tpl.Defaults && Array.isArray(tpl.Defaults.origin) && Array.isArray(src.Centre))
        {
            src.Centre[0] = tpl.Defaults.origin[0];
            src.Centre[2] = tpl.Defaults.origin[2];
        }
        src.Enabled = true;
    }

    /** Ensures a GPU/software runtime record matches `node.Params` (rebuilding when cap, kind, or isRibbon changes). */
    ensureRecord(node)
    {
        if (!this.ready || !this.engine || !node || !node.Params) return null;
        const p = node.Params;
        const wantedCap = Math.max(64, Math.floor(p.capacity || 64));
        const wantedKind = p.kind ?? 0;
        const wantedRibbon = isRibbonParams(p);
        let rec = this.records.get(node.Id);
        if (rec && (rec.cap !== wantedCap || rec.kind !== wantedKind || rec.isRibbon !== wantedRibbon))
        {
            this.engine.destroySystem(rec.gpu);
            this.records.delete(node.Id);
            rec = null;
        }
        if (!rec)
        {
            const gpu = this.engine.createSystem(p);
            const presetId = node.Template || 'sparks';
            const preseed = isPreseedEffect(presetId, p);
            const seedBurst = seedBurstCountFor(presetId, p);
            const arc = isArcMode(p.arcMode);
            const hasImmediateBurst = !!(p.transition || (p.shape >= 15 && p.burstEvery > 0) || (p.burstCount > 0 && p.burstAtOrigin));
            const arcInterval = Math.max(0.14, p.arcInterval ?? (p.arcMode >= 2 ? 0.32 : (p.arcMode === 1 ? 0.55 : 1.40)));
            rec = {
                Token: node.Id,
                Number: this.nextNumber++,
                PresetId: presetId,
                Name: node.Name,
                P: p,
                Gpu: gpu,
                gpu,
                cap: gpu.cap,
                kind: wantedKind,
                isRibbon: wantedRibbon,
                Accumulated: 0,
                PendingBurst: seedBurst,
                PreseedCurtain: preseed,
                ArcStrikeAt: arc ? this.time : -99,
                ArcSeed: Math.floor(Math.random() * 0x7fffffff) + 1,
                ArcNextLoopAt: this.time + arcInterval,
                CrackHit: null,
                OverrideOrigin: null,
                NeedFill: true,
                Head: 0,
                BurstTimer: hasImmediateBurst ? (p.burstEvery || undefined) : undefined,
                _fwSnapCache: null,
            };
            this.records.set(node.Id, rec);
        }
        else
        {
            rec.P = p;
            rec.PresetId = node.Template || rec.PresetId;
            rec.Name = node.Name;
        }
        return rec;
    }

    /** Removes records whose nodes no longer exist in `scene.Particles`. */
    prune(scene)
    {
        const keep = new Set(((scene && scene.Particles) || []).map((n) => n.Id));
        for (const [id, rec] of this.records)
        {
            if (!keep.has(id))
            {
                if (this.engine && rec.gpu) this.engine.destroySystem(rec.gpu);
                this.records.delete(id);
            }
        }
    }

    /** Resets a single particle system (destroys & recreates its buffers). */
    reset(nodeId)
    {
        const rec = this.records.get(nodeId);
        if (!rec) return;
        if (this.engine && rec.gpu) this.engine.destroySystem(rec.gpu);
        this.records.delete(nodeId);
    }

    /** Resets all particle systems and resets the internal simulation clock. */
    resetAll()
    {
        for (const rec of this.records.values())
        {
            if (this.engine && rec.gpu) this.engine.destroySystem(rec.gpu);
        }
        this.records.clear();
        this.time = 0;
        this.step = 0;
        this.pendingDelta = 0;
    }

    triggerArcStrike(rec, atTime = this.time)
    {
        if (!rec || !isArcMode(rec.P.arcMode)) return;
        rec.ArcStrikeAt = atTime;
        rec.ArcSeed = Math.floor(Math.random() * 0x7fffffff) + 1;
        const burstCount = rec.P.arcMode >= 2 ? 36 : (rec.P.arcMode === 1 ? 24 : 52);
        rec.PendingBurst = Math.min(rec.cap, (rec.PendingBurst || 0) + burstCount);
        const strikePoint = rec.P.arcMode >= 2 ? rec.P.origin : (rec.P.targetPos || rec.P.origin);
        for (const other of this.records.values())
        {
            if (other !== rec && other.P.visible !== false && (other.PresetId === 'strikeSparks' || other.P.strikeCoupled))
            {
                other.OverrideOrigin = [...strikePoint];
                other.PendingBurst = Math.min(other.cap, (other.PendingBurst || 0) + 50);
            }
        }
        const interval = Math.max(0.14, rec.P.arcInterval ?? (rec.P.arcMode >= 2 ? 0.32 : (rec.P.arcMode === 1 ? 0.55 : 1.40)));
        rec.ArcNextLoopAt = atTime + interval * (0.82 + 0.36 * Math.random());
    }

    /** Fires a one-shot burst (or replays a transition / fires an arc) on one particle node. */
    burst(nodeId, countOverride = null)
    {
        const rec = this.records.get(nodeId);
        if (!rec) return;
        const p = rec.P;
        if (isArcMode(p.arcMode))
        {
            this.triggerArcStrike(rec, this.time);
            return;
        }
        if ((p.crackMode || 0) > 0)
        {
            this.triggerCrack(nodeId);
            return;
        }
        if (p.transition || (p.webMode || 0) > 0 || (p.dynMode || 0) > 0 || (p.gridMode || 0) > 0 || (p.ferroMode || 0) > 0 || (p.beadsMode || 0) > 0 || (p.seedHeadMode || 0) > 0 || (p.jellyMode || 0) > 0)
        {
            this.reset(nodeId);
            return;
        }
        const count = countOverride ?? (p.burstCount > 0 ? p.burstCount : Math.min(rec.cap, Math.max(160, Math.round(rec.cap * 0.4))));
        rec.PendingBurst = Math.min(rec.cap, (rec.PendingBurst || 0) + count);
    }

    /** Triggers a Voronoi ground/ice fracture impact at the center (or custom XZ) of a crack effect. */
    triggerCrack(nodeId, x = null, z = null)
    {
        const rec = this.records.get(nodeId);
        if (!rec || !rec.P) return false;
        const org = rec.P.origin || [0, 0, 0];
        rec.CrackHit = { x: x ?? org[0], z: z ?? org[2], t: this.time };
        return true;
    }

    /** Clears cached firework snap buffer so shape/text edits regenerate on the very next frame. */
    invalidateFireworkCache(nodeId)
    {
        const rec = this.records.get(nodeId);
        if (rec) rec._fwSnapCache = null;
    }

    /** Launches the interactive 3D physics ball from the viewport camera toward `targetPos` (particle space). */
    throwBallAt(scene, targetPos = null, speed = null, loft = 1.6)
    {
        const env = this.ensureEnvironment(scene);
        const B = this.ball;
        const aim = Array.isArray(targetPos) ? targetPos : [0, 1.5, 0];
        const eye = (this.lastCamera && this.lastCamera.eye) || [4.5, 4.0, 9.5];
        const toTgt = Vec3.sub(aim, eye);
        const dist = Math.hypot(toTgt[0], toTgt[1], toTgt[2]) || 1;
        const dir = [toTgt[0] / dist, toTgt[1] / dist, toTgt[2] / dist];
        const spd = speed ?? B.ThrowSpeed ?? 10.5;
        B.Pos = [eye[0] + dir[0] * 1.4, Math.max(B.Radius + 0.25, eye[1] + dir[1] * 1.4), eye[2] + dir[2] * 1.4];
        const flightT = Math.max(0.12, (dist - 1.4) / Math.max(2.0, spd));
        B.Vel = [
            dir[0] * spd,
            dir[1] * spd + 0.5 * B.Gravity * flightT * 0.48 + loft * 0.25,
            dir[2] * spd,
        ];
        B.Active = true;
        env.BallActive = true;
        return B;
    }

    /** Drops the interactive 3D physics ball directly above `targetPos` (particle space). */
    dropBallAt(scene, targetPos = null)
    {
        const env = this.ensureEnvironment(scene);
        const B = this.ball;
        const aim = Array.isArray(targetPos) ? targetPos : [0, 0.5, 0];
        B.Pos = [aim[0], aim[1] + 3.2, aim[2]];
        B.Vel = [0, -5.5, 0];
        B.Active = true;
        env.BallActive = true;
        return B;
    }

    /** Deactivates the interactive 3D ball. */
    clearBall(scene)
    {
        const env = this.ensureEnvironment(scene);
        this.ball.Active = false;
        env.BallActive = false;
    }

    /** Advances 3D ball physics with floor bounce, arena bounds, ground fracture impact, and energy shield deflection. */
    stepBallPhysics(dt, activeRecords)
    {
        const B = this.ball;
        if (!B.Active || dt <= 0) return;
        const keep = Math.exp(-0.14 * dt);
        B.Vel[0] *= keep;
        B.Vel[1] = B.Vel[1] * keep - B.Gravity * dt;
        B.Vel[2] *= keep;
        B.Pos[0] += B.Vel[0] * dt;
        B.Pos[1] += B.Vel[1] * dt;
        B.Pos[2] += B.Vel[2] * dt;
        if (B.Pos[1] < B.Radius)
        {
            B.Pos[1] = B.Radius;
            if (Math.abs(B.Vel[1]) > 0.35) B.Vel[1] = Math.abs(B.Vel[1]) * B.Bounce;
            else B.Vel[1] = 0;
            B.Vel[0] *= 0.92;
            B.Vel[2] *= 0.92;
        }
        const arena = 7.4;
        if (Math.abs(B.Pos[0]) > arena) { B.Pos[0] = Math.max(-arena, Math.min(arena, B.Pos[0])); B.Vel[0] = -B.Vel[0] * 0.72; }
        if (Math.abs(B.Pos[2]) > arena) { B.Pos[2] = Math.max(-arena, Math.min(arena, B.Pos[2])); B.Vel[2] = -B.Vel[2] * 0.72; }

        for (const E of activeRecords)
        {
            const P = E.P;
            if (!P || P.visible === false) continue;
            if ((P.crackMode || 0) > 0)
            {
                const O = P.origin || [0, 0, 0];
                const ex = Math.max(1.2, (Array.isArray(P.boxHalf) ? P.boxHalf[0] : 3.4) || 3.4);
                const ez = Math.max(1.2, (Array.isArray(P.boxHalf) ? P.boxHalf[2] : 3.4) || 3.4);
                if (B.Pos[1] <= B.Radius + 0.16 && Math.abs(B.Pos[0] - O[0]) <= ex * 1.05 && Math.abs(B.Pos[2] - O[2]) <= ez * 1.05 && B.Vel[1] <= 0.15)
                {
                    const freshHit = !E.CrackHit || (this.time - E.CrackHit.t) > 0.24 || Math.hypot(B.Pos[0] - E.CrackHit.x, B.Pos[2] - E.CrackHit.z) > 0.45;
                    if (freshHit)
                    {
                        E.CrackHit = { x: B.Pos[0], z: B.Pos[2], t: this.time };
                        B.Vel[1] = Math.max(B.Vel[1], 3.2);
                    }
                }
            }
            if ((P.shape ?? 3) !== 16) continue;
            const O = P.origin || [0, 1.5, 0];
            const sForm = Math.round(P.shieldForm ?? 0);
            const shR = (P.sizeStart || 3.1) * (P.sizeScale || 1) * 0.5;
            const dx = B.Pos[0] - O[0], dy = B.Pos[1] - O[1], dz = B.Pos[2] - O[2];
            if (sForm === 0)
            {
                const dist = Math.hypot(dx, dy, dz) || 1e-4;
                const minD = shR + B.Radius;
                if (dist < minD)
                {
                    const nx = dx / dist, ny = dy / dist, nz = dz / dist;
                    B.Pos[0] = O[0] + nx * minD; B.Pos[1] = O[1] + ny * minD; B.Pos[2] = O[2] + nz * minD;
                    const vn = B.Vel[0] * nx + B.Vel[1] * ny + B.Vel[2] * nz;
                    if (vn < 0)
                    {
                        const rest = 1 + Math.max(0.45, B.Bounce);
                        B.Vel[0] -= rest * vn * nx; B.Vel[1] -= rest * vn * ny; B.Vel[2] -= rest * vn * nz;
                    }
                }
            }
            else
            {
                const [nx, ny, nz] = Vec3.normalize(P.dir || [0, 0, 1]);
                const dn = dx * nx + dy * ny + dz * nz;
                const tx = dx - dn * nx, ty = dy - dn * ny, tz = dz - dn * nz;
                if (Math.abs(dn) < B.Radius + 0.10 && Math.hypot(tx, ty, tz) <= shR * 1.02)
                {
                    const sign = dn >= 0 ? 1 : -1;
                    const push = (B.Radius + 0.10) - Math.abs(dn);
                    B.Pos[0] += nx * sign * push; B.Pos[1] += ny * sign * push; B.Pos[2] += nz * sign * push;
                    const vn = B.Vel[0] * nx + B.Vel[1] * ny + B.Vel[2] * nz;
                    if (vn * sign < 0)
                    {
                        const rest = 1 + Math.max(0.45, B.Bounce);
                        B.Vel[0] -= rest * vn * nx; B.Vel[1] -= rest * vn * ny; B.Vel[2] -= rest * vn * nz;
                    }
                }
            }
        }
    }

    /** Alias used by FluidStudioApp.burstParticles. */
    burstNode(node)
    {
        if (!node || !node.Params) return;
        const rec = this.ensureRecord(node);
        if (rec) this.burst(node.Id);
    }

    /** Fires all dielectric/Tesla/plasma arcs and couples strikeSparks in the scene. */
    strikeLightning(origin = null)
    {
        let fired = 0;
        for (const rec of this.records.values())
        {
            if (isArcMode(rec.P.arcMode))
            {
                this.triggerArcStrike(rec, this.time);
                fired += 1;
            }
            else if (rec.PresetId === 'strikeSparks' || rec.P.strikeCoupled)
            {
                if (Array.isArray(origin)) rec.OverrideOrigin = [...origin];
                rec.PendingBurst = Math.min(rec.cap, (rec.PendingBurst || 0) + 120);
                fired += 1;
            }
        }
        return fired;
    }

    /** Returns live statistics for one particle node (alive count, species, capacity, energy). */
    statsFor(nodeId)
    {
        const rec = this.records.get(nodeId);
        if (!rec || !rec.gpu) return null;
        const st = rec.gpu.stats_ || {};
        return {
            alive: st.alive || 0,
            A: st.A || 0,
            B: st.B || 0,
            C: st.C || 0,
            energy: st.energy || 0,
            cap: rec.cap,
            readbackMs: rec.gpu.readbackMs || 0,
        };
    }

    /** Accumulates simulation delta from FluidStudioApp's fixed-timestep loop. */
    update(scene, dt)
    {
        this.prune(scene);
        if (dt > 0) this.pendingDelta += dt;
    }

    /** Builds the unified ForceFieldCatalogue scene combining ambient Wind, ParticleEnvironment sources & Fluid forces. */
    buildFieldScene(scene, time, floorY)
    {
        const env = this.ensureEnvironment(scene);
        const sources = [];
        for (const src of (env.Forces || []))
        {
            if (src && (src.Enabled !== undefined ? src.Enabled : src.enabled)) sources.push(src);
        }
        for (const f of ((scene && scene.Forces) || []))
        {
            const mapped = fluidForceToCatalogueSource(f, time, floorY);
            if (mapped) sources.push(mapped);
        }
        const defaults = (PE.Forces && PE.Forces.ConstructDefaultField) ? PE.Forces.ConstructDefaultField() : {};
        const windScale = env.WindScale ?? 1.0;
        const windCfg = {
            ...(defaults.Wind || {}),
            Enabled: windScale > 0.01,
            Speed: Math.max(0, 2.2 * windScale),
            Turbulence: Math.max(0, env.Turbulence ?? 0.35),
        };
        const fieldCfg = {
            ...(defaults.Field || {}),
            Enabled: true,
            IncludeTurbulence: (env.Turbulence ?? 0.35) > 0.01,
        };
        return {
            Domain: DOMAIN_DEFAULT,
            Wind: windCfg,
            Field: fieldCfg,
            Sources: sources,
            Visualization: { Solo: null },
        };
    }

    /** Packs black-hole Einstein ring lensing and heat-shimmer screen-space refraction. */
    packLens(activeEffects, vp, eye, fovY, aspect)
    {
        const out = new Float32Array(32);
        let holes = 0;
        let shimmers = 0;
        const scale = 0.5 / Math.tan((fovY || (Math.PI / 4)) * 0.5);
        const project = (origin) =>
        {
            const clip = [0, 1, 2, 3].map((r) => vp[r] * origin[0] + vp[4 + r] * origin[1] + vp[8 + r] * origin[2] + vp[12 + r]);
            if (clip[3] <= 0.01) return null;
            const dist = Math.hypot(origin[0] - eye[0], origin[1] - eye[1], origin[2] - eye[2]);
            return { u: (clip[0] / clip[3]) * 0.5 + 0.5, v: 0.5 - (clip[1] / clip[3]) * 0.5, k: scale / Math.max(dist, 0.01) };
        };
        for (const rec of activeEffects)
        {
            const hole = rec.P.blackHole;
            if (!hole || holes >= 2) continue;
            const pt = project(rec.P.origin);
            if (!pt) continue;
            const horizon = hole.horizon ?? hole.radius ?? 0.55;
            const einstein = hole.einstein ?? hole.lens ?? 0.7;
            out.set([pt.u, pt.v, horizon * einstein * pt.k, horizon * pt.k], holes * 4);
            holes += 1;
        }
        for (const rec of activeEffects)
        {
            const sh = rec.P.heatShimmer;
            if (!sh || shimmers >= 2) continue;
            const pt = project(rec.P.origin);
            if (!pt) continue;
            out.set([pt.u, pt.v, (sh.radius ?? 1.5) * pt.k, sh.strength ?? 0.016], 12 + shimmers * 8);
            out.set([this.time * (sh.rate ?? 1.5), sh.freq ?? 14, 0, 0], 16 + shimmers * 8);
            shimmers += 1;
        }
        out[8] = holes;
        out[9] = aspect;
        out[10] = 0.35;
        out[11] = shimmers;
        return { count: holes + shimmers, packed: out };
    }

    /**
     * Renders all active ParticleEditor Final systems onto `#particle-canvas`, composited cleanly over `#fluid-canvas`.
     * Called right after `VolumeRenderer.render(...)` every animation frame.
     */
    render(scene, camera, solver, playing = true, selectedId = null)
    {
        this.prune(scene);
        const env = this.ensureEnvironment(scene);
        const nodes = ((scene && scene.Particles) || []).filter((n) => n && n.Enabled && n.Visible !== false && n.Params);
        const hasAnything = nodes.length > 0 || env.ShowWindArrows;

        if (!this.canvas) return;
        if (!hasAnything || !this.ready || !this.engine)
        {
            this.canvas.style.display = 'none';
            this.statistics.systems = 0;
            this.statistics.particles = 0;
            this.statistics.alive = 0;
            this.pendingDelta = 0;
            return;
        }

        // Match overlay canvas backing-store resolution to #fluid-canvas pixel-for-pixel.
        const w = (this.fluidCanvas && this.fluidCanvas.width) || this.canvas.width || 800;
        const h = (this.fluidCanvas && this.fluidCanvas.height) || this.canvas.height || 600;
        if (this.canvas.width !== w || this.canvas.height !== h)
        {
            this.canvas.width = w;
            this.canvas.height = h;
            if (this.engine.resize) this.engine.resize(w, h);
        }
        this.canvas.style.display = 'block';

        const floorY = this.computeFloorY(solver);
        this.floorY = floorY;

        const dt = playing ? Math.min(0.05, this.pendingDelta > 0 ? this.pendingDelta : (1 / 60)) : 0;
        this.pendingDelta = 0;
        this.time += dt;
        this.step += 1;

        // Convert Fluid Studio's OrbitCamera into Particle Studio coordinates (floor aligned to y = 0, WebGPU Z in [0, 1]).
        const rawEye = camera.position || camera.eye || [0, 3, 9];
        const rawTarget = camera.target || [0, 0, 0];
        const eye = [rawEye[0], rawEye[1] - floorY, rawEye[2]];
        const target = [rawTarget[0], rawTarget[1] - floorY, rawTarget[2]];
        this.lastCamera = { eye, target };
        const aspect = w / Math.max(1, h);
        const fovY = camera.fovY || 0.7853981633974483;
        const view = lookAtRH(eye, target, [0, 1, 0]);
        const proj = perspectiveWebGpu(fovY, aspect, camera.near || 0.08, camera.far || 120.0);
        const vp = mulMat4(proj, view);
        const right = [view[0], view[4], view[8]];
        const up = [view[1], view[5], view[9]];

        // Build unified ForceFieldCatalogue scene + wind texture + packed force fields.
        const fieldScene = this.buildFieldScene(scene, this.time, floorY);
        const FC = PE.Forces;
        const preparedField = FC && FC.Prepare ? FC.Prepare(fieldScene, this.time) : null;

        // Ensure runtime records for all active particle nodes.
        const activeRecords = [];
        for (const node of nodes)
        {
            const rec = this.ensureRecord(node);
            if (rec) activeRecords.push(rec);
        }

        // Advance Interactive 3D Ball physics (gravity, bounce, fracture impact, shield reflection).
        this.ball.Active = Boolean(env.BallActive);
        if (playing && dt > 0) this.stepBallPhysics(dt, activeRecords);

        const packedFields = FC && FC.PackForceEntries
            ? FC.PackForceEntries(fieldScene, preparedField, activeRecords, null, null)
            : new Float32Array(260);
        const windTexData = (!this.isFallback && FC && FC.SampleWindTexData)
            ? FC.SampleWindTexData(fieldScene, preparedField, PE.WIND, env.WindScale ?? 1.0, null)
            : null;

        // Pack 240-byte (60 floats) Glob uniform identically to ParticleEditor Final.
        const global = new Float32Array(PE.GLOB_OFF.sizeFloats || 60);
        const Off = PE.GLOB_OFF;
        global.set(vp, Off.viewProj);
        global.set([right[0], right[1], right[2], 0], Off.camRight);
        global.set([up[0], up[1], up[2], 0], Off.camUp);
        global.set([eye[0], eye[1], eye[2], 1], Off.camPos);
        global.set([DOMAIN_DEFAULT.Minimum[0], DOMAIN_DEFAULT.Minimum[1], DOMAIN_DEFAULT.Minimum[2], 0], Off.windMin);
        global.set([DOMAIN_DEFAULT.Size[0], DOMAIN_DEFAULT.Size[1], DOMAIN_DEFAULT.Size[2], 0], Off.windSize);
        global.set([DOMAIN_DEFAULT.Dimensions[0], DOMAIN_DEFAULT.Dimensions[1], DOMAIN_DEFAULT.Dimensions[2], fieldScene.Sources.length], Off.windDim);
        global.set([this.time, dt, this.step, env.WindScale ?? 1.0], Off.timing);
        global.set([4.0, 0, 0, env.Turbulence ?? 0.35], Off.viz);
        global.set([env.Swirl ?? 0.0, 0.45, 0.22, 2], Off.swirl);
        const ball = this.ball;
        global.set(env.BallActive ? [ball.Pos[0], ball.Pos[1], ball.Pos[2], ball.Radius] : [0, 0, 0, -1], Off.ballPos);
        global.set(env.BallActive ? [ball.Vel[0], ball.Vel[1], ball.Vel[2], ball.Impulse] : [0, 0, 0, 0], Off.ballVel);

        const components = new Float32Array(PE.WIND.maxComps * 8);

        // Build per-system GPU / software jobs identically to ParticleEditor.js Advance().
        const jobs = [];
        let totalCap = 0;
        let totalAlive = 0;

        for (const rec of activeRecords)
        {
            const p = rec.P;
            const gpu = rec.gpu;
            totalCap += rec.cap;
            totalAlive += (gpu.stats_ && gpu.stats_.alive) || 0;

            const seedNow = rec.PendingBurst > 0 && (
                (p.dynMode || 0) > 0 || (p.webMode || 0) > 0 || (p.gridMode || 0) > 0
                || (p.ferroMode || 0) > 0 || (p.crackMode || 0) > 0 || (p.beadsMode || 0) > 0
                || (p.seedHeadMode || 0) > 0 || (p.jellyMode || 0) > 0 || (p.flareMode || 0) > 0
                || (p.fireworkMode || 0) > 0 || (p.burstCount > 0 && p.burstAtOrigin)
            );
            const simulate = (playing && dt > 0) || seedNow || (p.gridMode || 0) > 0;
            let release = 0;
            const stepDelta = dt > 0 ? dt : (seedNow ? 1 / 60 : 0);
            const head = rec.Head;
            let origin = Array.isArray(p.origin) ? p.origin : [0, 0.5, 0];

            if (simulate)
            {
                if (isArcMode(p.arcMode) && p.arcLoop)
                {
                    if (rec.ArcNextLoopAt === undefined || this.time >= rec.ArcNextLoopAt)
                    {
                        this.triggerArcStrike(rec, this.time);
                    }
                }
                if (p.burstEvery > 0 && !(p.flareMode > 0) && !(p.fireworkMode > 0))
                {
                    rec.BurstTimer = (rec.BurstTimer ?? 0) - stepDelta;
                    if (rec.BurstTimer <= 0)
                    {
                        rec.BurstTimer = p.burstEvery * (0.75 + 0.5 * Math.random());
                        rec.PendingBurst += (p.burstCount || 120);
                        rec.OverrideOrigin = p.burstAtOrigin
                            ? null
                            : [-3 + 6 * Math.random(), 3.5 + 2.5 * Math.random(), -3 + 6 * Math.random()];
                    }
                }
                if (rec.OverrideOrigin) { origin = rec.OverrideOrigin; rec.OverrideOrigin = null; }
                rec.Accumulated += (p.rate || 0) * stepDelta;
                release = Math.floor(rec.Accumulated);
                rec.Accumulated -= release;
                release = Math.min(gpu.cap, release + rec.PendingBurst);
                rec.PendingBurst = 0;
                rec.Head = (head + release) % gpu.cap;
            }

            const preseedCurtain = !!rec.PreseedCurtain;
            rec.PreseedCurtain = false;

            let fireworkShellIdx = 0;
            let fireworkBurstX = origin[0];
            let fireworkBurstZ = origin[2];
            let fireworkSnap = null;
            if ((p.fireworkMode || 0) > 0)
            {
                const cycle = Math.max(2.2, p.burstEvery || 3.1);
                fireworkShellIdx = Math.floor(this.time / cycle);
                const hx = Math.sin(fireworkShellIdx * 19.37 + 1.7) * 43758.5453;
                const hz = Math.sin(fireworkShellIdx * 31.13 + 4.3) * 43758.5453;
                const rx = (hx - Math.floor(hx)) - 0.5;
                const rz = (hz - Math.floor(hz)) - 0.5;
                const spreadX = (p.fireworkMode === 2 || (p.fireworkShape || 0) === 1 || (p.fireworkShape || 0) === 9) ? 1.8 : 4.2;
                const spreadZ = (p.fireworkMode === 2 || (p.fireworkShape || 0) === 1 || (p.fireworkShape || 0) === 9) ? 1.2 : 2.8;
                fireworkBurstX = origin[0] + rx * spreadX;
                fireworkBurstZ = origin[2] + rz * spreadZ;
                const fwKey = `fw:${p.fireworkShape ?? 0}:${String(p.fireworkText || '2026').trim().toUpperCase().slice(0, 28)}:${gpu.cap}:${fireworkShellIdx}`;
                if (!rec._fwSnapCache || rec._fwSnapCache.key !== fwKey)
                {
                    rec._fwSnapCache = BuildFireworkSnapBuffer(p.fireworkShape ?? 0, p.fireworkText || '2026', gpu.cap, fireworkShellIdx);
                }
                fireworkSnap = rec._fwSnapCache;
            }

            PE.fillSys(gpu.cpu, p, {
                origin,
                dt: stepDelta,
                time: this.time,
                frame: this.step,
                cap: gpu.cap,
                emitN: release,
                head,
                seed: (this.step * 7919 + rec.Number * 104729) >>> 0,
                preseedCurtain,
                crackHit: rec.CrackHit || null,
                fireworkShellIdx,
                fireworkBurstX,
                fireworkBurstZ,
            });

            const gShape = (p.gridMode || 0) > 0 ? Math.round(p.gridShape ?? 0) : -1;
            const gSurf = (p.gridMode || 0) > 0 ? Math.round(p.gridSurface ?? 0) : -1;
            const sampledAnchors = fireworkSnap || (gSurf >= 6 ? SampleObjectAnchors(p, gpu.cap) : null);
            const ramp = PE.packColorRamp ? PE.packColorRamp(p) : null;

            jobs.push({
                gpu,
                cpu: gpu.cpu,
                origin,
                simulate,
                emitN: release,
                preseedCurtain,
                kind: p.kind ?? 0,
                readStats: simulate && (seedNow || this.step % 3 === 0),
                draw: true,
                alpha: p.blend === 'alpha',
                cube: p.shape === 4 || p.shape === 18 || gShape === 1 || gShape === 2 || (p.crackMode || 0) > 0 || (p.ferroMode || 0) > 0,
                dualPrim: gShape === 6 || (p.crackMode || 0) > 0 || (p.ferroMode || 0) > 0 || (p.flareMode || 0) > 0 || (p.fireworkMode || 0) > 0,
                curveSegs: (p.dynMode || 0) > 0 ? Math.max(2, Math.min(32, Math.round(p.dynSegs ?? 16))) : 19,
                shatter: !!(p.transition && p.transition.fragment),
                fly: !!(p.transition && p.transition.after === 'butterfly'),
                rampData: ramp ? ramp.floats : null,
                rampCount: ramp ? ramp.count : 0,
                anchorSnapData: sampledAnchors ? sampledAnchors.snapBuffer : null,
                anchorSnapKey: sampledAnchors ? sampledAnchors.key : null,
            });
        }

        // Procedural 3D meshes, Tesla/plasma arcs, laser beams, rigging supports, fracture slabs, effector surfaces.
        const sceneState = {
            Time: this.time,
            Effects: activeRecords,
            Wind: { showDomain: false, windScale: env.WindScale ?? 1.0 },
            FieldScene: fieldScene,
            PreparedField: preparedField,
            Overlay: { Enabled: false, Streamlines: false },
            Probe: { Enabled: false, Position: [0, 1, 0] },
            ProbeEnabled: false,
            AnemometerDragging: false,
            AnemometerHover: false,
            AnemometerPlacing: false,
            ArcDragging: null,
            ArcHover: null,
            Ball: { ...this.ball, Active: Boolean(env.BallActive) },
        };
        const geo = constructParticleSceneGeometry(sceneState, selectedId, DOMAIN_DEFAULT);
        const lens = this.packLens(activeRecords, vp, eye, fovY, aspect);

        this.engine.render({
            glob: global,
            fields: packedFields,
            lensCount: lens.count,
            lens: lens.packed,
            comps: components,
            windTexData,
            fieldScene,
            preparedField,
            clear: [0.04, 0.045, 0.055],
            transparentClear: this.isFallback,
            backdropCanvas: this.isFallback ? null : this.fluidCanvas,
            floor: Boolean(env.ShowFloor),
            arrows: Boolean(env.ShowWindArrows),
            lines: geo.Lines,
            lineCount: geo.Lines.length / 7,
            meshes: geo.Meshes,
            meshCount: geo.Meshes.length / 10,
            arcSegs: geo.ArcSegs,
            arcFlashes: geo.ArcFlashes,
            jobs,
            probe: null,
        });

        this.statistics.systems = activeRecords.length;
        this.statistics.particles = totalAlive || totalCap;
        this.statistics.alive = totalAlive;
    }
}
