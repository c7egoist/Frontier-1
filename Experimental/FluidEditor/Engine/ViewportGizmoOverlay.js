//============================================================================================================================================
//                                                     VIEWPORTGIZMOOVERLAY.JS
//============================================================================================================================================
// Interactive 3D Transform & Effector Gizmos for Fluid Studio:
//   - Full XYZ axis arrows (X red, Y green, Z blue) + XY/XZ/YZ planar handles + center free-move handle
//   - Works for Fluids (Fluid Domain, Emitters, Forces, Colliders), Particles (Origins, Arc/Beam Electrode B,
//     Ferrofluid Magnet, Particle Force Fields), and Effectors (Effector A & Effector B with 3D shape wireframes)
//   - Renders on a dedicated transparent 2D canvas layered cleanly over both the WebGL Fluid & WebGPU Particle canvases

import { Vec3 } from './OrbitCamera.js';
import { emitterTransform } from './ForceGeneratorCatalog.js';
import { keyedNode } from './KeyTracks.js';

const AXIS_DEFS = [
    { id: 'x', dir: [1, 0, 0], color: '#ff5c6c', glow: 'rgba(255,92,108,0.45)', label: 'X' },
    { id: 'y', dir: [0, 1, 0], color: '#3ec46d', glow: 'rgba(62,196,109,0.45)', label: 'Y' },
    { id: 'z', dir: [0, 0, 1], color: '#4da6ff', glow: 'rgba(77,166,255,0.45)', label: 'Z' },
];

const PLANE_DEFS = [
    { id: 'xy', a: [1, 0, 0], b: [0, 1, 0], normal: [0, 0, 1], color: '#4da6ff', fill: 'rgba(77,166,255,0.22)', fillHover: 'rgba(77,166,255,0.48)' },
    { id: 'xz', a: [1, 0, 0], b: [0, 0, 1], normal: [0, 1, 0], color: '#3ec46d', fill: 'rgba(62,196,109,0.22)', fillHover: 'rgba(62,196,109,0.48)' },
    { id: 'yz', a: [0, 1, 0], b: [0, 0, 1], normal: [1, 0, 0], color: '#ff5c6c', fill: 'rgba(255,92,108,0.22)', fillHover: 'rgba(255,92,108,0.48)' },
];

function distToSegment(px, py, ax, ay, bx, by)
{
    const vx = bx - ax, vy = by - ay;
    const lenSq = vx * vx + vy * vy;
    if (lenSq < 1e-6) return Math.hypot(px - ax, py - ay);
    const t = Math.max(0, Math.min(1, ((px - ax) * vx + (py - ay) * vy) / lenSq));
    return Math.hypot(px - (ax + t * vx), py - (ay + t * vy));
}

function pointInQuad(px, py, pts)
{
    if (!pts || pts.length !== 4) return false;
    let pos = 0, neg = 0;
    for (let i = 0; i < 4; i++)
    {
        const a = pts[i], b = pts[(i + 1) & 3];
        const cross = (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
        if (cross >= 0) pos++;
        if (cross <= 0) neg++;
    }
    return pos === 4 || neg === 4;
}

function closestPointOnRayToAxis(ray, origin, axisDir)
{
    // Closest point on line (origin + s * axisDir) to ray (ray.origin + t * ray.direction)
    const u = axisDir;
    const v = ray.direction;
    const w0 = Vec3.sub(origin, ray.origin);
    const a = Vec3.dot(u, u);
    const b = Vec3.dot(u, v);
    const c = Vec3.dot(v, v);
    const d = Vec3.dot(u, w0);
    const e = Vec3.dot(v, w0);
    const denom = a * c - b * b;
    if (Math.abs(denom) < 1e-6) return null;
    const s = (b * e - c * d) / denom;
    return s;
}

function intersectRayPlane(ray, planePoint, planeNormal)
{
    const denom = Vec3.dot(ray.direction, planeNormal);
    if (Math.abs(denom) < 1e-6) return null;
    const t = Vec3.dot(Vec3.sub(planePoint, ray.origin), planeNormal) / denom;
    if (t < 0.01) return null;
    return Vec3.add(ray.origin, Vec3.scale(ray.direction, t));
}

function drawPill(ctx, text, x, y, accent = '#e8f5ef', bg = 'rgba(11, 16, 22, 0.86)')
{
    ctx.save();
    ctx.font = '600 10px "DM Sans", system-ui, sans-serif';
    const w = ctx.measureText(text).width + 12;
    const h = 17;
    const rx = Math.round(x - w * 0.5);
    const ry = Math.round(y - h);
    ctx.fillStyle = bg;
    ctx.strokeStyle = accent;
    ctx.lineWidth = 1;
    ctx.beginPath();
    if (ctx.roundRect) ctx.roundRect(rx, ry, w, h, 4);
    else ctx.rect(rx, ry, w, h);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = accent;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(text, rx + w * 0.5, ry + h * 0.5 + 0.5);
    ctx.restore();
}

export class ViewportGizmoOverlay
{
    constructor(baseCanvas)
    {
        this.baseCanvas = baseCanvas;
        this.canvas = null;
        this.ctx = null;
        this.enabled = true;
        this.hoverHandle = null;      // 'x' | 'y' | 'z' | 'xy' | 'xz' | 'yz' | 'center' | null
        this.hoverTarget = null;      // target descriptor under cursor
        this.activeTarget = null;     // explicit sub-target (effector, magnet, electrode, particleForce)
        this.drag = null;             // active drag state
        this.lastDrawData = null;     // cached screen geometry for hit-testing
        this.mountCanvas();
    }

    mountCanvas()
    {
        if (typeof document === 'undefined' || !this.baseCanvas || !this.baseCanvas.parentElement) return;
        const host = this.baseCanvas.parentElement;
        if (!host || typeof host.appendChild !== 'function') return;
        const overlay = document.createElement('canvas');
        overlay.id = 'pz-gizmo-canvas';
        overlay.style.cssText = 'position:absolute;inset:0;width:100%;height:100%;pointer-events:none;z-index:4;';
        host.appendChild(overlay);
        this.canvas = overlay;
        this.ctx = overlay.getContext ? overlay.getContext('2d') : null;
    }

    dispose()
    {
        if (this.canvas && this.canvas.parentElement) this.canvas.parentElement.removeChild(this.canvas);
        this.canvas = null;
        this.ctx = null;
    }

    /** Computes the world-space position of any gizmo target descriptor. */
    worldPosOf(target, app)
    {
        if (!target || !app || !app.scene) return null;
        const scene = app.scene;
        const floorY = app.particles ? app.particles.computeFloorY(app.solver) : 0;
        const t = app.solver ? app.solver.time : 0;

        if (target.kind === 'domain')
        {
            const c = app.solver ? app.solver.domainCentre : [0, 0, 0];
            return [c[0], c[1], c[2]];
        }
        if (target.kind === 'node')
        {
            const node = app.findNode(target.nodeId);
            if (!node) return null;
            if (node.Kind === 'Particles' && node.Params && Array.isArray(node.Params.origin))
            {
                return [node.Params.origin[0], node.Params.origin[1] + floorY, node.Params.origin[2]];
            }
            const keyed = keyedNode(node, t);
            if (node.Kind === 'Emitter') return [...emitterTransform(keyed, t).Position];
            if (Array.isArray(keyed.Position)) return [...keyed.Position];
            return Array.isArray(node.Position) ? [...node.Position] : null;
        }
        if (target.kind === 'effector')
        {
            const node = app.findNode(target.nodeId);
            if (!node || !node.Params) return null;
            const p = node.Params[target.which];
            if (!Array.isArray(p)) return null;
            return [p[0], p[1] + floorY, p[2]];
        }
        if (target.kind === 'magnet')
        {
            const node = app.findNode(target.nodeId);
            if (!node || !node.Params) return null;
            const o = node.Params.origin || [0, 0, 0];
            const p = Array.isArray(node.Params.effPos) ? node.Params.effPos : [o[0] + 0.8, o[1] + 0.65, o[2]];
            return [p[0], p[1] + floorY, p[2]];
        }
        if (target.kind === 'electrodeB')
        {
            const node = app.findNode(target.nodeId);
            if (!node || !node.Params || !Array.isArray(node.Params.targetPos)) return null;
            const p = node.Params.targetPos;
            return [p[0], p[1] + floorY, p[2]];
        }
        if (target.kind === 'particleForce')
        {
            const env = app.particleEnvironment ? app.particleEnvironment() : null;
            const src = env && Array.isArray(env.Forces) ? env.Forces[target.index] : null;
            if (!src || !Array.isArray(src.Position)) return null;
            return [src.Position[0], src.Position[1] + floorY, src.Position[2]];
        }
        return null;
    }

    /** Writes a new world-space position back into the Fluid / Particle / Effector target. */
    applyWorldPos(target, worldPos, app)
    {
        if (!target || !worldPos || !app || !app.scene) return;
        const floorY = app.particles ? app.particles.computeFloorY(app.solver) : 0;
        const r2 = (v) => Math.round(v * 100) / 100;
        const wx = r2(worldPos[0]), wy = r2(worldPos[1]), wz = r2(worldPos[2]);

        if (target.kind === 'domain')
        {
            app.moveFluidDomain([wx, wy, wz]);
            return;
        }
        if (target.kind === 'node')
        {
            const node = app.findNode(target.nodeId);
            if (!node) return;
            if (node.Kind === 'Particles')
            {
                app.placeNode(node, [wx, Math.max(0, r2(wy - floorY)), wz]);
            }
            else
            {
                app.placeNode(node, [wx, wy, wz]);
            }
            app.notify();
            return;
        }
        if (target.kind === 'effector')
        {
            const node = app.findNode(target.nodeId);
            if (!node || !node.Params) return;
            const localPos = [wx, r2(wy - floorY), wz];
            app.updateParticleParam(node.Id, target.which, localPos);
            return;
        }
        if (target.kind === 'magnet')
        {
            const node = app.findNode(target.nodeId);
            if (!node || !node.Params) return;
            if (!node.Params.ferroMagnetFree) node.Params.ferroMagnetFree = true;
            app.updateParticleParam(node.Id, 'effPos', [wx, Math.max(0.05, r2(wy - floorY)), wz]);
            return;
        }
        if (target.kind === 'electrodeB')
        {
            const node = app.findNode(target.nodeId);
            if (!node || !node.Params) return;
            app.updateParticleParam(node.Id, 'targetPos', [wx, Math.max(0.05, r2(wy - floorY)), wz]);
            return;
        }
        if (target.kind === 'particleForce')
        {
            app.updateParticleForce(target.index, 'Position', [wx, Math.max(0, r2(wy - floorY)), wz]);
        }
    }

    /** Collects all interactive handles visible in the viewport (Effectors, Magnets, Targets, Particles, Fluids). */
    collectTargets(app)
    {
        const targets = [];
        if (!app || !app.scene) return targets;
        const scene = app.scene;

        // 1. Effectors A/B, Ferrofluid Magnets & Arc/Beam Target Electrodes (highest pick priority!)
        for (const node of (scene.Particles || []))
        {
            if (!node.Visible || !node.Enabled || !node.Params) continue;
            const p = node.Params;
            const origin = p.origin || [0, 0, 0];
            if ((p.gridMode || 0) > 0 && ((p.gridEffector || 0) === 5 || p.effBlend))
            {
                if (!Array.isArray(p.effPos)) p.effPos = [origin[0] + 0.5, origin[1] + 0.35, origin[2] + 0.35];
                const sizeA = Number(p.effSize ?? 1.15);
                if (sizeA > 0.01)
                {
                    targets.push({
                        key: `effA:${node.Id}`,
                        kind: 'effector',
                        nodeId: node.Id,
                        which: 'effPos',
                        label: 'EFF A',
                        color: '#3ec46d',
                        size: Math.max(0.35, sizeA),
                        shape: p.effShape || 0,
                    });
                }
                const sizeB = Number(p.effSize2 ?? 0);
                if (sizeB > 0.01)
                {
                    if (!Array.isArray(p.effPos2)) p.effPos2 = [origin[0] - 0.85, origin[1] + 0.35, origin[2] + 0.45];
                    targets.push({
                        key: `effB:${node.Id}`,
                        kind: 'effector',
                        nodeId: node.Id,
                        which: 'effPos2',
                        label: 'EFF B',
                        color: '#f5b041',
                        size: sizeB,
                        shape: p.effShape2 || 0,
                    });
                }
            }
            if ((p.ferroMode || 0) > 0)
            {
                if (!Array.isArray(p.effPos)) p.effPos = [origin[0] + 0.8, origin[1] + 0.65, origin[2]];
                targets.push({
                    key: `mag:${node.Id}`,
                    kind: 'magnet',
                    nodeId: node.Id,
                    label: p.ferroMagnetFree ? 'MAGNET' : 'MAGNET (DRAG)',
                    color: '#ff70a6',
                    size: 0.35,
                    shape: 0,
                });
            }
            if (((p.arcMode === 0 || p.arcMode === 1) || (p.beamMode || 0) > 0) && Array.isArray(p.targetPos))
            {
                targets.push({
                    key: `elecB:${node.Id}`,
                    kind: 'electrodeB',
                    nodeId: node.Id,
                    label: (p.beamMode || 0) > 0 ? 'BEAM TARGET' : 'ELECTRODE B',
                    color: '#6ecbff',
                    size: Math.max(0.2, p.targetRadius || 0.35),
                    shape: 0,
                });
            }
        }

        // 2. Active Particle Studio Bounded Force Fields
        const env = app.particleEnvironment ? app.particleEnvironment() : null;
        if (env && Array.isArray(env.Forces))
        {
            env.Forces.forEach((src, index) =>
            {
                const on = src.Enabled !== undefined ? !!src.Enabled : !!src.enabled;
                if (on && Array.isArray(src.Position))
                {
                    targets.push({
                        key: `pforce:${index}`,
                        kind: 'particleForce',
                        index,
                        label: src.Name || src.Type || `Force ${index + 1}`,
                        color: '#c792ea',
                        size: Math.max(0.35, Number(src.Radius || 1.2)),
                        shape: 0,
                    });
                }
            });
        }

        // 3. Particle Systems
        for (const node of (scene.Particles || []))
        {
            if (!node.Visible) continue;
            targets.push({
                key: `node:${node.Id}`,
                kind: 'node',
                nodeId: node.Id,
                label: node.Name || 'Particles',
                color: '#5ecbff',
            });
        }

        // 4. Fluid Emitters, Fluid Forces, Colliders
        for (const emitter of (scene.Emitters || []))
        {
            if (!emitter.Visible) continue;
            targets.push({ key: `node:${emitter.Id}`, kind: 'node', nodeId: emitter.Id, label: emitter.Name || 'Fluid Emitter', color: '#ff9b54' });
        }
        for (const force of (scene.Forces || []))
        {
            if (!force.Visible) continue;
            targets.push({ key: `node:${force.Id}`, kind: 'node', nodeId: force.Id, label: force.Name || 'Fluid Force', color: '#82d89f' });
        }
        for (const collider of (scene.Colliders || []))
        {
            if (!collider.Visible) continue;
            targets.push({ key: `node:${collider.Id}`, kind: 'node', nodeId: collider.Id, label: collider.Name || 'Collider', color: '#c4cdd9' });
        }

        // 5. Fluid Domain itself (moves the whole fluid simulation!)
        if (scene.Domain)
        {
            targets.push({ key: 'domain', kind: 'domain', nodeId: 'domain', label: 'FLUID DOMAIN', color: '#ffd166' });
        }

        return targets;
    }

    /** Resolves which target currently owns the active 3D XYZ Transform Gizmo. */
    resolvePrimaryTarget(app, targets)
    {
        if (!app || !app.scene) return null;
        // If user explicitly clicked an Effector / Magnet / Electrode B / Particle Force, keep gizmo on it if still present
        if (this.activeTarget)
        {
            const found = targets.find((t) => t.key === this.activeTarget.key);
            if (found) return found;
            this.activeTarget = null;
        }
        const sel = app.selection;
        if (!sel || sel === 'domain') return targets.find((t) => t.kind === 'domain') || null;
        const nodeTarget = targets.find((t) => t.kind === 'node' && t.nodeId === sel);
        if (nodeTarget) return nodeTarget;
        return null;
    }

    /** Focuses the gizmo directly on an Effector, Magnet, Electrode, or Node (callable from Inspector buttons!). */
    focusTarget(targetKey)
    {
        this.enabled = true;
        this.activeTarget = targetKey ? { key: targetKey } : null;
    }

    clearSubTarget()
    {
        this.activeTarget = null;
    }

    /** Computes world-space axis arm length so the gizmo stays a consistent comfortable screen size (~86 px). */
    computeGizmoScale(origin, camera)
    {
        const camPos = camera.position || [0, 3, 9];
        const dist = Math.max(0.8, Vec3.length(Vec3.sub(origin, camPos)));
        return Math.max(0.28, Math.min(3.5, dist * 0.14));
    }

    /** Draws an effector's 3D wireframe silhouette (Sphere / Box / Torus / Disc / Cone). */
    drawEffectorWireframe(ctx, vp, camera, pos, size, shape, color, isPrimary)
    {
        const proj = (pt) => camera.project(vp, pt);
        const r = Math.max(0.15, size);
        ctx.save();
        ctx.strokeStyle = color;
        ctx.globalAlpha = isPrimary ? 0.88 : 0.45;
        ctx.lineWidth = isPrimary ? 1.5 : 1.0;

        const drawLoop = (pts) =>
        {
            ctx.beginPath();
            let started = false;
            for (const p3 of pts)
            {
                const s = proj(p3);
                if (!s) { started = false; continue; }
                if (!started) { ctx.moveTo(s[0], s[1]); started = true; }
                else ctx.lineTo(s[0], s[1]);
            }
            ctx.stroke();
        };

        const circlePts = (u, v, rad, yOff = 0, segs = 28) =>
        {
            const arr = [];
            for (let i = 0; i <= segs; i++)
            {
                const a = (i / segs) * Math.PI * 2;
                const c = Math.cos(a) * rad, s = Math.sin(a) * rad;
                arr.push([pos[0] + u[0] * c + v[0] * s, pos[1] + yOff + u[1] * c + v[1] * s, pos[2] + u[2] * c + v[2] * s]);
            }
            return arr;
        };

        if (shape === 1) // Box
        {
            const h = r * 0.8;
            const c = [
                [pos[0] - h, pos[1] - h, pos[2] - h], [pos[0] + h, pos[1] - h, pos[2] - h],
                [pos[0] + h, pos[1] + h, pos[2] - h], [pos[0] - h, pos[1] + h, pos[2] - h],
                [pos[0] - h, pos[1] - h, pos[2] + h], [pos[0] + h, pos[1] - h, pos[2] + h],
                [pos[0] + h, pos[1] + h, pos[2] + h], [pos[0] - h, pos[1] + h, pos[2] + h],
            ];
            drawLoop([c[0], c[1], c[2], c[3], c[0]]);
            drawLoop([c[4], c[5], c[6], c[7], c[4]]);
            for (let i = 0; i < 4; i++) drawLoop([c[i], c[i + 4]]);
        }
        else if (shape === 2) // Torus
        {
            drawLoop(circlePts([1, 0, 0], [0, 0, 1], r * 1.15));
            drawLoop(circlePts([1, 0, 0], [0, 0, 1], r * 0.65));
            drawLoop(circlePts([1, 0, 0], [0, 1, 0], r * 0.25, 0, 16).map((p) => [p[0] + r * 0.9, p[1], p[2]]));
        }
        else if (shape === 3) // Disc
        {
            drawLoop(circlePts([1, 0, 0], [0, 0, 1], r));
            drawLoop(circlePts([1, 0, 0], [0, 0, 1], r * 0.55));
        }
        else if (shape === 4) // Cone
        {
            const apex = [pos[0], pos[1] + r, pos[2]];
            drawLoop(circlePts([1, 0, 0], [0, 0, 1], r * 0.85, -r * 0.5));
            for (let i = 0; i < 4; i++)
            {
                const a = (i / 4) * Math.PI * 2;
                drawLoop([apex, [pos[0] + Math.cos(a) * r * 0.85, pos[1] - r * 0.5, pos[2] + Math.sin(a) * r * 0.85]]);
            }
        }
        else // Sphere (3 orthogonal great circles)
        {
            drawLoop(circlePts([1, 0, 0], [0, 0, 1], r));
            drawLoop(circlePts([1, 0, 0], [0, 1, 0], r));
            drawLoop(circlePts([0, 1, 0], [0, 0, 1], r));
        }
        ctx.restore();
    }

    /** Renders the 3D gizmos + effector wireframes onto the transparent overlay canvas every frame. */
    render(app, matrices)
    {
        if (!this.canvas || !this.ctx || !app || !app.scene || !matrices) return;
        const rect = this.baseCanvas.getBoundingClientRect ? this.baseCanvas.getBoundingClientRect() : { width: this.baseCanvas.width, height: this.baseCanvas.height };
        const dpr = Math.min((typeof window !== 'undefined' && window.devicePixelRatio) || 1, 2);
        const cssW = Math.max(1, Math.round(rect.width || this.baseCanvas.clientWidth || this.baseCanvas.width || 800));
        const cssH = Math.max(1, Math.round(rect.height || this.baseCanvas.clientHeight || this.baseCanvas.height || 600));
        const bw = Math.max(1, Math.round(cssW * dpr));
        const bh = Math.max(1, Math.round(cssH * dpr));
        if (this.canvas.width !== bw || this.canvas.height !== bh)
        {
            this.canvas.width = bw;
            this.canvas.height = bh;
        }
        const ctx = this.ctx;
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, cssW, cssH);

        if (!this.enabled)
        {
            this.lastDrawData = null;
            return;
        }

        const vp = matrices.viewProjection;
        const camera = app.camera;
        const targets = this.collectTargets(app);
        const primary = this.resolvePrimaryTarget(app, targets);
        const projectedMarkers = [];

        // 1. Draw Effector wireframes & lightweight pickable badges for all Effectors / Magnets / Targets / Nodes
        for (const target of targets)
        {
            const pos = this.worldPosOf(target, app);
            if (!pos) continue;
            const sc = camera.project(vp, pos);
            const isPrimary = primary && target.key === primary.key;
            if (target.kind === 'effector' || target.kind === 'magnet' || target.kind === 'electrodeB' || target.kind === 'particleForce')
            {
                this.drawEffectorWireframe(ctx, vp, camera, pos, target.size || 0.4, target.shape || 0, target.color, isPrimary);
            }
            if (!sc || sc[2] < -1 || sc[2] > 1) continue;
            projectedMarkers.push({ target, pos, sc, isPrimary });

            if (!isPrimary)
            {
                const isSubSpecial = target.kind === 'effector' || target.kind === 'magnet' || target.kind === 'electrodeB' || target.kind === 'particleForce';
                const isHover = this.hoverTarget && this.hoverTarget.key === target.key;
                if (isSubSpecial || isHover || (target.kind === 'node' && app.scene.Visualizers?.ForceGizmos?.Visible))
                {
                    ctx.save();
                    ctx.beginPath();
                    ctx.arc(sc[0], sc[1], isSubSpecial ? 6 : 4.5, 0, Math.PI * 2);
                    ctx.fillStyle = isHover ? '#ffffff' : target.color;
                    ctx.globalAlpha = isHover ? 0.98 : 0.85;
                    ctx.fill();
                    ctx.lineWidth = 1.5;
                    ctx.strokeStyle = 'rgba(10,14,18,0.9)';
                    ctx.stroke();
                    ctx.restore();
                    if (isSubSpecial || isHover)
                    {
                        drawPill(ctx, target.label, sc[0], sc[1] - 10, isHover ? '#ffffff' : target.color);
                    }
                }
            }
        }

        // 2. Draw full 3D XYZ Transform Gizmo on the primary selected Fluid / Particle / Effector target
        let primaryGizmo = null;
        if (primary)
        {
            const origin = this.worldPosOf(primary, app);
            const centerSc = origin ? camera.project(vp, origin) : null;
            if (origin && centerSc && centerSc[2] >= -1 && centerSc[2] <= 1)
            {
                const arm = this.computeGizmoScale(origin, camera);
                const planeA = arm * 0.28;
                const planeB = arm * 0.56;

                // Planar handles (XY, XZ, YZ)
                const planes = [];
                for (const pl of PLANE_DEFS)
                {
                    const corners3 = [
                        Vec3.add(origin, Vec3.add(Vec3.scale(pl.a, planeA), Vec3.scale(pl.b, planeA))),
                        Vec3.add(origin, Vec3.add(Vec3.scale(pl.a, planeB), Vec3.scale(pl.b, planeA))),
                        Vec3.add(origin, Vec3.add(Vec3.scale(pl.a, planeB), Vec3.scale(pl.b, planeB))),
                        Vec3.add(origin, Vec3.add(Vec3.scale(pl.a, planeA), Vec3.scale(pl.b, planeB))),
                    ];
                    const corners2 = corners3.map((c) => camera.project(vp, c));
                    if (corners2.some((c) => !c)) continue;
                    const active = (this.drag && this.drag.handle === pl.id) || (!this.drag && this.hoverHandle === pl.id);
                    ctx.save();
                    ctx.beginPath();
                    ctx.moveTo(corners2[0][0], corners2[0][1]);
                    for (let i = 1; i < 4; i++) ctx.lineTo(corners2[i][0], corners2[i][1]);
                    ctx.closePath();
                    ctx.fillStyle = active ? pl.fillHover : pl.fill;
                    ctx.strokeStyle = active ? '#ffffff' : pl.color;
                    ctx.lineWidth = active ? 1.8 : 1.1;
                    ctx.fill();
                    ctx.stroke();
                    ctx.restore();
                    planes.push({ id: pl.id, def: pl, pts: corners2 });
                }

                // XYZ Axis arrows (drawn back-to-front by screen depth)
                const axes = [];
                for (const ax of AXIS_DEFS)
                {
                    const tip3 = Vec3.add(origin, Vec3.scale(ax.dir, arm));
                    const tipSc = camera.project(vp, tip3);
                    if (!tipSc) continue;
                    axes.push({ id: ax.id, def: ax, tip3, tipSc, depth: tipSc[2] });
                }
                axes.sort((a, b) => b.depth - a.depth);

                for (const ax of axes)
                {
                    const active = (this.drag && this.drag.handle === ax.id) || (!this.drag && this.hoverHandle === ax.id);
                    const dx = ax.tipSc[0] - centerSc[0];
                    const dy = ax.tipSc[1] - centerSc[1];
                    const len = Math.hypot(dx, dy);
                    if (len < 3) continue;
                    const ux = dx / len, uy = dy / len;
                    const px = -uy, py = ux;

                    ctx.save();
                    // Subtle glow under active axis
                    if (active)
                    {
                        ctx.strokeStyle = ax.def.glow;
                        ctx.lineWidth = 7;
                        ctx.lineCap = 'round';
                        ctx.beginPath();
                        ctx.moveTo(centerSc[0], centerSc[1]);
                        ctx.lineTo(ax.tipSc[0], ax.tipSc[1]);
                        ctx.stroke();
                    }
                    // Shaft
                    ctx.strokeStyle = active ? '#ffffff' : ax.def.color;
                    ctx.lineWidth = active ? 3.2 : 2.3;
                    ctx.lineCap = 'round';
                    ctx.beginPath();
                    ctx.moveTo(centerSc[0], centerSc[1]);
                    ctx.lineTo(ax.tipSc[0], ax.tipSc[1]);
                    ctx.stroke();

                    // Arrowhead cone
                    const headLen = active ? 13 : 11;
                    const headHalfW = active ? 5.5 : 4.5;
                    const bx = ax.tipSc[0] - ux * headLen;
                    const by = ax.tipSc[1] - uy * headLen;
                    ctx.fillStyle = active ? '#ffffff' : ax.def.color;
                    ctx.beginPath();
                    ctx.moveTo(ax.tipSc[0] + ux * 2, ax.tipSc[1] + uy * 2);
                    ctx.lineTo(bx + px * headHalfW, by + py * headHalfW);
                    ctx.lineTo(bx - px * headHalfW, by - py * headHalfW);
                    ctx.closePath();
                    ctx.fill();

                    // Axis letter
                    ctx.font = '700 10px "DM Sans", system-ui, sans-serif';
                    ctx.fillStyle = active ? '#ffffff' : ax.def.color;
                    ctx.textAlign = 'center';
                    ctx.textBaseline = 'middle';
                    ctx.fillText(ax.def.label, ax.tipSc[0] + ux * 11, ax.tipSc[1] + uy * 11);
                    ctx.restore();
                }

                // Center free-move ring
                const centerActive = (this.drag && this.drag.handle === 'center') || (!this.drag && this.hoverHandle === 'center');
                ctx.save();
                ctx.beginPath();
                ctx.arc(centerSc[0], centerSc[1], centerActive ? 10.5 : 8.5, 0, Math.PI * 2);
                ctx.fillStyle = centerActive ? 'rgba(255,255,255,0.28)' : 'rgba(15,20,26,0.65)';
                ctx.fill();
                ctx.lineWidth = centerActive ? 2.4 : 1.8;
                ctx.strokeStyle = centerActive ? '#ffffff' : (primary.color || '#ffffff');
                ctx.stroke();
                ctx.beginPath();
                ctx.arc(centerSc[0], centerSc[1], 3, 0, Math.PI * 2);
                ctx.fillStyle = centerActive ? '#ffffff' : (primary.color || '#ffffff');
                ctx.fill();
                ctx.restore();

                // Active target pill + live XYZ coordinates when dragging
                const badgeText = this.drag
                    ? `${primary.label}  [${origin[0].toFixed(2)}, ${origin[1].toFixed(2)}, ${origin[2].toFixed(2)}]`
                    : `${primary.label} · MOVE`;
                drawPill(ctx, badgeText, centerSc[0], centerSc[1] - 18, primary.color || '#ffffff');

                primaryGizmo = { target: primary, origin, centerSc, arm, axes, planes };
            }
        }

        this.lastDrawData = { primaryGizmo, markers: projectedMarkers };
    }

    /** Hit-tests active gizmo handles first (axes, planes, center), then any pickable effector/node badge. */
    hitTest(x, y)
    {
        if (!this.enabled || !this.lastDrawData) return null;
        const { primaryGizmo, markers } = this.lastDrawData;

        if (primaryGizmo)
        {
            const { centerSc, axes, planes, target, origin } = primaryGizmo;
            // 1. Center ring
            if (Math.hypot(x - centerSc[0], y - centerSc[1]) <= 12)
            {
                return { kind: 'handle', handle: 'center', target, origin };
            }
            // 2. Axis arrows (X / Y / Z)
            let bestAxis = null, bestAxisDist = 13;
            for (const ax of axes)
            {
                const d = distToSegment(x, y, centerSc[0], centerSc[1], ax.tipSc[0], ax.tipSc[1]);
                if (d < bestAxisDist) { bestAxisDist = d; bestAxis = ax; }
            }
            if (bestAxis)
            {
                return { kind: 'handle', handle: bestAxis.id, axisDef: bestAxis.def, target, origin };
            }
            // 3. Planar squares (XY / XZ / YZ)
            for (const pl of planes)
            {
                if (pointInQuad(x, y, pl.pts))
                {
                    return { kind: 'handle', handle: pl.id, planeDef: pl.def, target, origin };
                }
            }
        }

        // 4. Direct click on any Effector / Magnet / Electrode B / Particle Force / Particle / Fluid node badge
        let bestMarker = null, bestDist = 20;
        for (const m of (markers || []))
        {
            const d = Math.hypot(x - m.sc[0], y - m.sc[1]);
            // Prioritize Effectors/Magnets/Targets slightly over generic nodes
            const bonus = (m.target.kind === 'effector' || m.target.kind === 'magnet' || m.target.kind === 'electrodeB' || m.target.kind === 'particleForce') ? 4 : 0;
            if (d < bestDist + bonus)
            {
                bestDist = d - bonus;
                bestMarker = m;
            }
        }
        if (bestMarker)
        {
            return { kind: 'target', target: bestMarker.target, origin: bestMarker.pos };
        }
        return null;
    }

    /** Begins a gizmo drag on pointerdown; returns true if the gizmo consumed the event. */
    onPointerDown(x, y, app, matrices)
    {
        if (!this.enabled || !matrices) return false;
        const hit = this.hitTest(x, y);
        if (!hit) return false;

        if (hit.kind === 'target')
        {
            // Select this Fluid / Particle / Effector target and immediately allow free dragging!
            if (hit.target.kind === 'node')
            {
                this.activeTarget = null;
                app.select(hit.target.nodeId);
            }
            else if (hit.target.kind === 'domain')
            {
                this.activeTarget = null;
                app.select('domain');
            }
            else
            {
                this.activeTarget = hit.target;
                if (hit.target.nodeId) app.select(hit.target.nodeId);
                else app.notify();
            }
            const ray = app.camera.rayFromScreen(matrices.inverseViewProjection, x, y);
            const normal = Vec3.scale(app.camera.forward, -1);
            const startHit = intersectRayPlane(ray, hit.origin, normal) || hit.origin;
            this.drag = {
                handle: 'center',
                target: hit.target,
                startOrigin: [...hit.origin],
                planeNormal: normal,
                startHit,
            };
            return true;
        }

        // Handle drag: X/Y/Z axis, XY/XZ/YZ plane, or center camera-plane
        const ray = app.camera.rayFromScreen(matrices.inverseViewProjection, x, y);
        if (hit.handle === 'x' || hit.handle === 'y' || hit.handle === 'z')
        {
            const startS = closestPointOnRayToAxis(ray, hit.origin, hit.axisDef.dir);
            if (startS === null) return false;
            this.drag = {
                handle: hit.handle,
                axisDir: hit.axisDef.dir,
                target: hit.target,
                startOrigin: [...hit.origin],
                startS,
            };
            return true;
        }

        const planeNormal = (hit.planeDef && hit.planeDef.normal) ? hit.planeDef.normal : Vec3.scale(app.camera.forward, -1);
        const startHit = intersectRayPlane(ray, hit.origin, planeNormal) || hit.origin;
        this.drag = {
            handle: hit.handle,
            target: hit.target,
            startOrigin: [...hit.origin],
            planeNormal,
            startHit,
        };
        return true;
    }

    /** Updates hover feedback or advances an active gizmo drag; returns true when dragging. */
    onPointerMove(x, y, shiftKey, app, matrices)
    {
        if (!this.enabled || !matrices) return false;
        if (!this.drag)
        {
            const hit = this.hitTest(x, y);
            this.hoverHandle = hit && hit.kind === 'handle' ? hit.handle : null;
            this.hoverTarget = hit ? hit.target : null;
            return false;
        }

        const d = this.drag;
        const ray = app.camera.rayFromScreen(matrices.inverseViewProjection, x, y);
        let nextPos = null;

        if (d.handle === 'x' || d.handle === 'y' || d.handle === 'z')
        {
            const s = closestPointOnRayToAxis(ray, d.startOrigin, d.axisDir);
            if (s !== null)
            {
                const delta = Math.max(-25, Math.min(25, s - d.startS));
                nextPos = Vec3.add(d.startOrigin, Vec3.scale(d.axisDir, delta));
            }
        }
        else
        {
            const normal = (d.handle === 'center' && shiftKey) ? [0, 1, 0] : d.planeNormal;
            const curHit = intersectRayPlane(ray, d.startOrigin, normal);
            if (curHit)
            {
                const offset = Vec3.sub(curHit, d.startHit);
                nextPos = Vec3.add(d.startOrigin, offset);
            }
        }

        if (nextPos)
        {
            const clamped = nextPos.map((v) => Math.max(-25, Math.min(25, v)));
            this.applyWorldPos(d.target, clamped, app);
        }
        return true;
    }

    onPointerUp()
    {
        if (!this.drag) return false;
        this.drag = null;
        return true;
    }

    cursorHint()
    {
        if (this.drag) return 'grabbing';
        if (this.hoverHandle) return 'pointer';
        if (this.hoverTarget) return 'grab';
        return null;
    }
}
