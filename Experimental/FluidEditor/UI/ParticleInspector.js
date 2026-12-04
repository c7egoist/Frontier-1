//============================================================================================================================================
//                                                        PARTICLEINSPECTOR.JS
//============================================================================================================================================
// Complete ParticleEditor Final Inspector for all 102 presets across 15 categories:
//   - Fireworks Spectacle (10 shapes + live editable Sky Text + mortar rack)
//   - IR Countermeasure Flares
//   - 3D Object Placer & Effector Grid (17 surfaces + custom .obj/.stl/.json mesh import + Effectors A/B)
//   - Cloth, Rigging & Flora (9 architectures, curve segments, debug, variants)
//   - Hanging Bead Curtains, Wind Chimes & Doorway Drapes
//   - Dandelion Seed Heads & Blossom Boughs
//   - Soft-Body Jelly & Elastic Slime Tendrils
//   - Real-Time Particle Spiderwebs (Orb-Weave & Draped Cobweb)
//   - Bokeh Stream Ribbons & Object Surface Pour (object shape, pulse axis/speed/width, bokeh head style)
//   - Dielectric / Tesla / Plasma Cage / Lightning Web Arcs & Coherent Laser Beams
//   - Energy Shield Barriers (6 silhouettes + 7 stackable pattern bits)
//   - Rosensweig Ferrofluid Spikes (manual/orbit magnet pole)
//   - Voronoi Ground & Glacial Ice Fractures (Fracture at Center + ball impact)
//   - Puddle Waves & Rally Car Mud Splashes
//   - Interactive 3D Ball & Impacts (Throw, Drop, Clear, Radius, Throw Speed, Tear Speed)
//   - Full 20-shape appearance selector + Colour Ramp editor (By, Interp, Wrap, Repeat, Phase, Palettes, Stops)
//   - Wind Field + all 17 ForceFieldCatalogue bounded forces (add, toggle, strength, radius) + Lightning

import {
    PE, ParticleTemplates, ParticleTemplateById, ParticleCategories, ParticleColorByModes, ParticleColorPalettes,
    OBJECT_SURFACES, OBJECT_STYLES, OBJECT_SAMPLE_MODES, GetCustomMeshEntry,
    FIREWORK_SHAPES, linearToHex, hexToLinear,
} from '../Engine/ParticleCatalog.js';
import { renderParticleThumbnail } from './PreviewThumbnails.js';

export function buildParticleInspectorPages({
    app, cloud, helpers,
})
{
    const {
        element, statPair, statusTile, vector, choice, slider, colour, card, entryActions, timingCard, paletteControl, formatCells,
    } = helpers;

    const template = ParticleTemplateById[cloud.Template] || ParticleTemplates[0];
    const params = cloud.Params || template.Defaults || {};
    const stats = app.particleStats ? app.particleStats(cloud.Id) : { alive: 0, capacity: params.capacity || 0, backend: 'WebGPU' };
    const isMolecular = params.kind === 3 || params.kind === 4;
    const isChemicals = params.kind === 4;
    const isSwarm = params.kind === 6;
    const isTransition = params.kind === 5 && !!params.transition;
    const isWeb = (params.webMode || 0) > 0;
    const isCurl = (params.curlMode || 0) > 0 || (params.trailMode || 0) > 0;
    const isFirework = (params.fireworkMode || 0) > 0;
    const isFlare = (params.flareMode || 0) > 0;
    const isDyn = (params.dynMode || 0) > 0;
    const isMud = (params.mudSplashMode || 0) > 0;
    const isBeads = (params.beadsMode || 0) > 0;
    const isSeedHead = (params.seedHeadMode || 0) > 0;
    const isJelly = (params.jellyMode || 0) > 0;
    const isGrid = (params.gridMode || 0) > 0;
    const isFerro = (params.ferroMode || 0) > 0;
    const isCrack = (params.crackMode || 0) > 0;
    const isArc = params.arcMode === 0 || params.arcMode === 1 || params.arcMode === 2 || params.arcMode === 3;
    const isBeam = (params.beamMode || 0) > 0;
    const isShield = (params.shape ?? 0) === 16;
    const supportsBall = isDyn || isWeb || isGrid || isFerro || isCrack || isBeads || isSeedHead || isJelly || isShield || isSwarm || isMud || isFirework || isFlare || (isArc && (params.arcMode | 0) >= 2);

    const setParam = (path, value, structural = false) => app.updateParticleParam(cloud.Id, path, value, structural);

    const shapeLabels = {
        0: 'Streak', 1: 'Sphere', 2: 'Leaf / Confetti', 3: 'Soft Glow', 4: 'Chip Cube',
        5: 'Coin', 6: 'Bubble', 7: 'Snowflake', 8: 'Hailstone', 9: 'Bokeh Glow Bead',
        10: 'Shockwave Ring', 11: 'EMP Pulse Dome', 12: 'Hologram Glyph / Scanline',
        13: 'Winged Boid', 14: 'Liquid Droplet', 15: 'Radar Sweep / Sonar',
        16: 'Energy Shield Dome', 17: 'Aurora Curtain', 18: '3D Glass Shard', 19: 'Volumetric Mist',
    };
    const shapeKeys = Object.keys(shapeLabels).map(Number);
    const emitShapeLabels = { 0: 'Point', 1: 'Sphere', 2: 'Disc', 3: 'Box', 4: 'Cube Surface', 5: 'Shell', 6: 'Face', 7: 'Perimeter' };
    const waveLabels = { corner: 'Corner Wave', melt: 'Melt (Bottom-Up)', glitch: 'Glitch Bands' };
    const afterLabels = { none: 'None', butterfly: 'Butterflies' };
    const flightLabels = { 0: 'Burst / Fall', 1: 'Rebuild', 2: 'Coin Stack' };
    const colorByLabels = Object.fromEntries(ParticleColorByModes.map((m) => [m.id, m.label || m.id]));
    const colorByKeys = ParticleColorByModes.map((m) => m.id);
    const fireworkShapeKeys = FIREWORK_SHAPES.map((s) => s.id);
    const fireworkShapeLabels = Object.fromEntries(FIREWORK_SHAPES.map((s) => [s.id, s.label]));
    const objectSurfaceKeys = OBJECT_SURFACES.map((s) => s.id);
    const objectSurfaceLabels = Object.fromEntries(OBJECT_SURFACES.map((s) => [s.id, s.label]));
    const objectStyleKeys = OBJECT_STYLES.map(([, val]) => val);
    const objectStyleLabels = Object.fromEntries(OBJECT_STYLES.map(([lbl, val]) => [val, lbl]));
    const objectSampleKeys = OBJECT_SAMPLE_MODES.map(([, val]) => val);
    const objectSampleLabels = Object.fromEntries(OBJECT_SAMPLE_MODES.map(([lbl, val]) => [val, lbl]));

    const buildBallCard = () =>
    {
        const ball = app.particleBall ? app.particleBall() : { Active: false, Radius: 0.42, ThrowSpeed: 10.5 };
        const ballActions = element('div', 'status-grid');
        ballActions.appendChild(statusTile('Throw Ball (T)', 'LAUNCH', 'sparks', !!ball.Active, () => app.throwParticleBall(params.origin || [0, 1.5, 0])));
        ballActions.appendChild(statusTile('Drop Above', 'DROP', 'down', false, () => app.dropParticleBall(params.origin || [0, 0.5, 0])));
        ballActions.appendChild(statusTile('Clear Ball', ball.Active ? 'HIDE' : 'OFF', 'close', false, () => app.clearParticleBall()));
        const controls = [
            ballActions,
            slider(ball, 'Radius', 'Ball Radius', 0.15, 1.2, 0.02, 'm', 2, (v) => app.updateParticleBall('Radius', v)),
            slider(ball, 'ThrowSpeed', 'Throw Velocity', 3.0, 22.0, 0.25, 'm/s', 1, (v) => app.updateParticleBall('ThrowSpeed', v)),
        ];
        if (isWeb || isDyn)
        {
            controls.push(slider(params, 'dynTearThresh', 'Impact Tear Speed', 0, 18, 0.2, 'm/s', 1, (v) => setParam('dynTearThresh', v)));
        }
        return card('Interactive 3D Ball & Impacts', ball.Active ? 'ACTIVE' : 'PRESS T', controls, 'COLLIDER BALL');
    };

    return [
        {
            label: 'Effect',
            build: (target) =>
            {
                const primaryMetric = `${formatCells(stats.alive || 0)} / ${formatCells(stats.capacity || params.capacity || 0)}`;
                const rightLabel = isChemicals ? 'Species A / B / C' : 'Engine';
                const rightVal = isChemicals && stats.species
                    ? `${stats.species[0]} / ${stats.species[1]} / ${stats.species[2]}`
                    : (stats.backend || 'WebGPU');
                target.appendChild(statPair('Alive / Cap', primaryMetric, 'blue', rightLabel, rightVal, isChemicals ? 'green' : ''));

                const actions = element('div', 'status-grid');
                actions.appendChild(statusTile('Enabled', cloud.Enabled ? 'ON' : 'OFF', 'power', cloud.Enabled, () => app.updateNode(cloud.Id, 'Enabled', !cloud.Enabled)));
                actions.appendChild(statusTile(isArc ? 'Spark Arc' : (isCrack ? 'Fracture' : 'Burst'), isArc ? 'FIRE' : (isCrack ? 'CRACK' : 'FIRE'), 'sparks', false, () => app.burstParticles(cloud.Id)));
                actions.appendChild(statusTile('Reset', 'CLEAR', 'reset', false, () => app.resetParticles(cloud.Id)));
                actions.appendChild(statusTile('Throw Ball', 'KEY T', 'bolt', false, () => app.throwParticleBall(params.origin || [0, 1.5, 0])));
                target.appendChild(actions);

                // Fireworks Spectacle & Sky Text
                if (isFirework)
                {
                    const fwControls = [
                        choice(params, 'fireworkShape', 'Firework Pattern', fireworkShapeKeys, fireworkShapeLabels, (v) => setParam('fireworkShape', Number(v))),
                    ];
                    const textWrap = element('div', 'control');
                    textWrap.appendChild(element('div', 'control-head', '<span>Sky-Writing Text <span class="unit">Sky Text / Finale</span></span>'));
                    const textInput = document.createElement('input');
                    textInput.type = 'text';
                    textInput.maxLength = 28;
                    textInput.value = String(params.fireworkText || '2026');
                    textInput.placeholder = 'e.g. 2026, HAPPY NEW YEAR, BOOM';
                    textInput.style.cssText = 'width:100%;box-sizing:border-box;padding:6px 8px;border-radius:6px;border:1px solid var(--border);background:var(--surface-1);color:var(--text-1);font-size:12px;margin-bottom:6px;';
                    textInput.addEventListener('change', () =>
                    {
                        setParam('fireworkText', textInput.value || '2026');
                        if ((params.fireworkShape | 0) !== 1 && (params.fireworkShape | 0) !== 9) setParam('fireworkShape', 1);
                    });
                    textWrap.appendChild(textInput);
                    const chipRow = element('div', 'choice-row');
                    for (const word of ['2026', 'HAPPY NEW YEAR', 'BOOM', 'LOVE', 'ARENA'])
                    {
                        const chip = element('button', params.fireworkText === word ? 'active' : '', word);
                        chip.addEventListener('click', () =>
                        {
                            setParam('fireworkText', word);
                            if ((params.fireworkShape | 0) !== 1 && (params.fireworkShape | 0) !== 9) setParam('fireworkShape', 1);
                        });
                        chipRow.appendChild(chip);
                    }
                    textWrap.appendChild(chipRow);
                    fwControls.push(
                        textWrap,
                        slider(params, 'fireworkScale', 'Burst Pattern Scale', 1.2, 4.6, 0.05, 'm', 2, (v) => setParam('fireworkScale', v)),
                        slider(params, 'burstEvery', 'Shell Launch Interval', 2.2, 6.0, 0.1, 's', 1, (v) => setParam('burstEvery', v)),
                        slider(params, 'gravity', 'Willow Star Droop', 0.1, 1.2, 0.02, 'g', 2, (v) => setParam('gravity', v)),
                        statusTile('5-Tube Mortar Rack', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                    );
                    target.appendChild(card('Fireworks Spectacle & Sky Text', fireworkShapeLabels[params.fireworkShape || 0] || 'Grand Bouquet', fwControls, 'PYROTECHNICS'));
                }

                // Military IR Decoy Flares
                if (isFlare)
                {
                    target.appendChild(card('IR Countermeasure Flare V-Salvo', 'Magnesium Flares', [
                        slider(params, 'burstEvery', 'Salvo Duration', 1.2, 5.0, 0.1, 's', 1, (v) => setParam('burstEvery', v)),
                        slider(params, 'gravity', 'Flare Drop Gravity', 0.2, 1.4, 0.02, 'g', 2, (v) => setParam('gravity', v)),
                        slider(params, 'drag', 'Aerodynamic Drag', 0.4, 3.0, 0.05, '/s', 2, (v) => setParam('drag', v)),
                        slider(params, 'buoyancy', 'Smoke Plume Rise', 0, 1.2, 0.05, 'm/s', 2, (v) => setParam('buoyancy', v)),
                        statusTile('Twin-Pod Mount', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                    ], 'FLARE SALVO'));
                }

                // 3D Object Placer & Effector Grid
                if (isGrid)
                {
                    const curSurf = Math.max(0, Math.min(16, Math.round(params.gridSurface ?? 0)));
                    const gridShapeLabels = {
                        0: 'Halftone Circles', 1: '3D Uniform Boxes', 2: '3D Height Cubes',
                        3: 'Flat Square Tiles', 4: 'Triangles', 5: 'Hexagons', 6: 'Mixed (Dots + Cubes)',
                    };
                    const effDriverLabels = {
                        0: 'Fluid Simplex Wave', 1: 'Orbiting Dual Effectors', 2: 'Animated Curl Islands',
                        3: 'Expanding Pulse Ring', 4: 'Ball & ForceFields Only', 5: 'Placeable Effectors A/B',
                    };
                    const effShapeLabels = { 0: 'Sphere', 1: 'Box', 2: 'Torus', 3: 'Disc', 4: 'Cone' };
                    const customEntry = GetCustomMeshEntry(params.customMeshId);

                    const importTile = statusTile(
                        customEntry ? `Mesh: ${customEntry.name}` : 'Import 3D Mesh',
                        '.OBJ / .STL',
                        'cube',
                        Boolean(customEntry),
                        () =>
                        {
                            const inp = document.createElement('input');
                            inp.type = 'file';
                            inp.accept = '.obj,.stl,.json,.facet';
                            inp.addEventListener('change', async () =>
                            {
                                const file = inp.files && inp.files[0];
                                if (!file) return;
                                const buf = await file.arrayBuffer();
                                app.importParticleCustomMesh(cloud.Id, file.name, buf);
                            });
                            inp.click();
                        },
                    );

                    const gridControls = [
                        choice(params, 'gridSurface', 'Placed 3D Object / Surface', objectSurfaceKeys, objectSurfaceLabels, (v) => setParam('gridSurface', Number(v))),
                        importTile,
                    ];
                    if (curSurf >= 6)
                    {
                        if (!Array.isArray(params.objRot)) params.objRot = [0, 0, 0];
                        gridControls.push(
                            slider(params, 'radius', 'Object Scale Radius', 0.4, 5.0, 0.05, 'm', 2, (v) => setParam('radius', v)),
                            vector(params, 'objRot', 'Object Rotation (°)', 2, false, (v) => setParam('objRot', v)),
                            choice(params, 'objStyle', 'Backing Material', objectStyleKeys, objectStyleLabels, (v) => setParam('objStyle', Number(v))),
                            choice(params, 'objSampleMode', 'Anchor Distribution', objectSampleKeys, objectSampleLabels, (v) => setParam('objSampleMode', Number(v))),
                        );
                    }
                    gridControls.push(
                        choice(params, 'gridShape', 'Cell Shape', [0, 1, 2, 3, 4, 5, 6], gridShapeLabels, (v) => setParam('gridShape', Number(v))),
                        choice(params, 'gridEffector', 'Effector Driver', [0, 1, 2, 3, 4, 5], effDriverLabels, (v) =>
                        {
                            const mode = Number(v);
                            if (mode === 5)
                            {
                                const o = params.origin || [0, 0.5, 0];
                                if ((params.effSize ?? 0) < 0.2) setParam('effSize', 1.15);
                                const ep = Array.isArray(params.effPos) ? params.effPos : null;
                                if (!ep || Math.hypot(ep[0] - o[0], ep[1] - o[1], ep[2] - o[2]) > 2.5)
                                {
                                    setParam('effPos', [o[0] + 0.35, o[1] + 0.35, o[2] + 0.35]);
                                }
                            }
                            setParam('gridEffector', mode);
                            if (mode === 5 && app.focusGizmo) app.focusGizmo(`effA:${cloud.Id}`);
                        }),
                    );
                    if (curSurf <= 1 || curSurf === 4)
                    {
                        gridControls.push(slider(params, 'gridCols', 'Grid Columns', 4, 64, 1, '', 0, (v) => setParam('gridCols', Math.round(v))));
                        if (curSurf <= 1) gridControls.push(slider(params, 'gridRows', 'Grid Rows', 4, 64, 1, '', 0, (v) => setParam('gridRows', Math.round(v))));
                    }
                    gridControls.push(
                        slider(params, 'curlFreq', 'Wave Frequency', 0.2, 3.5, 0.05, '1/m', 2, (v) => setParam('curlFreq', v)),
                        slider(params, 'curlAmp', 'Motion Speed', 0, 2.5, 0.05, '×', 2, (v) => setParam('curlAmp', v)),
                        slider(params, 'gridMinScale', 'Inactive Scale', 0, 0.9, 0.02, '×', 2, (v) => setParam('gridMinScale', v)),
                        slider(params, 'gridMaxHeight', 'Active Extrusion', 0.05, 2.8, 0.02, 'm', 2, (v) => setParam('gridMaxHeight', v)),
                        slider(params, 'gridContrast', 'Mask Contrast', 0.5, 3.5, 0.05, '', 2, (v) => setParam('gridContrast', v)),
                        statusTile('Backing Object', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                        statusTile('Billboard Dots', (params.gridBillboard || 0) > 0 ? 'ON' : 'OFF', 'target', (params.gridBillboard || 0) > 0, () => setParam('gridBillboard', (params.gridBillboard || 0) > 0 ? 0 : 1)),
                        statusTile('Effectors A/B', ((params.gridEffector || 0) === 5 || params.effBlend) ? 'ON' : 'OFF', 'vortex', (params.gridEffector || 0) === 5 || !!params.effBlend, () =>
                        {
                            const next = !((params.gridEffector || 0) === 5 || params.effBlend);
                            if (next)
                            {
                                const o = params.origin || [0, 0.5, 0];
                                if ((params.effSize ?? 0) < 0.2) setParam('effSize', 1.15);
                                const ep = Array.isArray(params.effPos) ? params.effPos : null;
                                if (!ep || Math.hypot(ep[0] - o[0], ep[1] - o[1], ep[2] - o[2]) > 2.5)
                                {
                                    setParam('effPos', [o[0] + 0.35, o[1] + 0.35, o[2] + 0.35]);
                                }
                                setParam('effBlend', true);
                                if (app.focusGizmo) app.focusGizmo(`effA:${cloud.Id}`);
                            }
                            else
                            {
                                if ((params.gridEffector || 0) === 5) setParam('gridEffector', 0);
                                setParam('effBlend', false);
                                if (app.focusGizmo) app.focusGizmo(null);
                            }
                        }),
                    );
                    const effGizmoRow = element('div', 'status-grid');
                    effGizmoRow.appendChild(statusTile('Gizmo: EFF A', 'MOVE 3D', 'target', false, () =>
                    {
                        const o = params.origin || [0, 0.5, 0];
                        if (!params.effBlend && (params.gridEffector || 0) !== 5) setParam('effBlend', true);
                        if ((params.effSize ?? 0) < 0.2) setParam('effSize', 1.15);
                        const ep = Array.isArray(params.effPos) ? params.effPos : null;
                        if (!ep || Math.hypot(ep[0] - o[0], ep[1] - o[1], ep[2] - o[2]) > 2.5)
                        {
                            setParam('effPos', [o[0] + 0.35, o[1] + 0.35, o[2] + 0.35]);
                        }
                        if (app.focusGizmo) app.focusGizmo(`effA:${cloud.Id}`);
                    }));
                    effGizmoRow.appendChild(statusTile('Gizmo: EFF B', 'MOVE 3D', 'target', false, () =>
                    {
                        const o = params.origin || [0, 0.5, 0];
                        if (!params.effBlend && (params.gridEffector || 0) !== 5) setParam('effBlend', true);
                        if ((params.effSize2 ?? 0) < 0.2) setParam('effSize2', 1.0);
                        const ep2 = Array.isArray(params.effPos2) ? params.effPos2 : null;
                        if (!ep2 || Math.hypot(ep2[0] - o[0], ep2[1] - o[1], ep2[2] - o[2]) > 3.0)
                        {
                            setParam('effPos2', [o[0] - 0.85, o[1] + 0.35, o[2] + 0.45]);
                        }
                        if (app.focusGizmo) app.focusGizmo(`effB:${cloud.Id}`);
                    }));
                    effGizmoRow.appendChild(statusTile('Gizmo: Object', 'MOVE 3D', 'cube', false, () =>
                    {
                        if (app.focusGizmo) app.focusGizmo(null);
                    }));
                    gridControls.push(effGizmoRow);
                    if ((params.gridEffector || 0) === 5 || params.effBlend)
                    {
                        if (!Array.isArray(params.effPos)) params.effPos = [0, 1.5, 0];
                        if (!Array.isArray(params.effPos2)) params.effPos2 = [2.5, 1.5, 0];
                        gridControls.push(
                            vector(params, 'effPos', 'Effector A Position (m)', 0.05, false, (v) => setParam('effPos', v)),
                            choice(params, 'effShape', 'Effector A Shape', [0, 1, 2, 3, 4], effShapeLabels, (v) => setParam('effShape', Number(v))),
                            slider(params, 'effSize', 'Effector A Radius', 0, 4.0, 0.05, 'm', 2, (v) => setParam('effSize', v)),
                            vector(params, 'effPos2', 'Effector B Position (m)', 0.05, false, (v) => setParam('effPos2', v)),
                            choice(params, 'effShape2', 'Effector B Shape', [0, 1, 2, 3, 4], effShapeLabels, (v) => setParam('effShape2', Number(v))),
                            slider(params, 'effSize2', 'Effector B Radius (0=Off)', 0, 4.0, 0.05, 'm', 2, (v) => setParam('effSize2', v)),
                        );
                    }
                    target.appendChild(card('3D Object Placer & Effector Grid', objectSurfaceLabels[curSurf] || 'Matrix', gridControls, 'MOTION & GRIDS'));
                }

                // Cloth, Rigging & Flora
                if (isDyn)
                {
                    const dynLabels = {
                        1: 'Cables & Chains', 2: 'Hanging Vines & Ivy', 3: 'Cloth Flag / Sail',
                        4: 'Grass & Wheat', 5: 'Reeds & Cattails', 6: 'Broad Ferns',
                        7: 'Canopy Tree', 8: 'Giant Kelp Forest', 9: 'Sea Anemone Tentacles',
                    };
                    const dynControls = [
                        choice(params, 'dynMode', 'Dynamic Architecture', [1, 2, 3, 4, 5, 6, 7, 8, 9], dynLabels, (v) => setParam('dynMode', Number(v), true)),
                    ];
                    if (params.dynMode === 1 || params.dynMode === 3 || params.dynMode === 4)
                    {
                        const subLabels = params.dynMode === 1
                            ? { 0: 'Braided Steel Cables', 1: 'Metallic Iron Chains' }
                            : params.dynMode === 3
                                ? { 0: 'Striped Banner Flag', 1: 'Pinned Ship Sail' }
                                : { 0: 'Emerald Grass Meadow', 1: 'Golden Plumed Wheat' };
                        dynControls.push(choice(params, 'dynSub', 'Style Variant', [0, 1], subLabels, (v) => setParam('dynSub', Number(v))));
                    }
                    dynControls.push(slider(params, 'dynRows', params.dynMode === 3 ? 'Cloth Strips' : 'Strands / Stalks', 4, 48, 1, '', 0, (v) => setParam('dynRows', Math.round(v))));
                    if (params.dynMode !== 3)
                    {
                        dynControls.push(
                            slider(params, 'dynSegs', 'Curve Segments', 2, 32, 1, 'segs', 0, (v) => setParam('dynSegs', Math.round(v))),
                            statusTile('Curve Debug', params.dynCurveDebug ? 'ON' : 'OFF', 'eye', !!params.dynCurveDebug, () => setParam('dynCurveDebug', !params.dynCurveDebug)),
                        );
                    }
                    if (params.dynMode === 9)
                    {
                        dynControls.push(slider(params, 'dynAnemThick', 'Tentacle Thickness', 0.2, 3.0, 0.05, '×', 2, (v) => setParam('dynAnemThick', v)));
                    }
                    dynControls.push(
                        slider(params, 'dynHeight', 'Span / Height', 0.4, 5.5, 0.05, 'm', 2, (v) => setParam('dynHeight', v)),
                        slider(params, 'dynSag', 'Gravity Catenary Sag', 0, 1.4, 0.02, 'm', 2, (v) => setParam('dynSag', v)),
                        slider(params, 'dynStiff', 'Elastic Stiffness', 0.2, 3.0, 0.05, '×', 2, (v) => setParam('dynStiff', v)),
                        slider(params, 'dynWaveSpeed', 'Wave / Flutter Speed', 0.2, 6.0, 0.05, 'Hz', 2, (v) => setParam('dynWaveSpeed', v)),
                        slider(params, 'dynTearThresh', 'Tear Speed (0=Tough)', 0, 18.0, 0.2, 'm/s', 1, (v) => setParam('dynTearThresh', v)),
                    );
                    target.appendChild(card('Cloth, Rigging & Flora', dynLabels[params.dynMode] || 'Dynamics', dynControls, 'CLOTH & FLORA'));
                }

                // Puddle & Rally Car Mud Splashes
                if (isMud)
                {
                    const mudLabels = { 1: 'Rain Puddle Ripples', 2: 'Rally Car Mud Splashes', 3: 'Heavy Mud Splatter' };
                    const mudControls = [
                        choice(params, 'mudSplashMode', 'Splash Mode', [1, 2, 3], mudLabels, (v) => setParam('mudSplashMode', Number(v), true)),
                    ];
                    if (params.mudSplashMode === 2)
                    {
                        mudControls.push(
                            slider(params, 'carSpeed', 'Rally Car Speed', 0.4, 7.5, 0.1, 'rad/s', 2, (v) => setParam('carSpeed', v)),
                            slider(params, 'carTrackRadius', 'Figure-8 Track Radius', 1.2, 5.5, 0.1, 'm', 2, (v) => setParam('carTrackRadius', v)),
                        );
                    }
                    mudControls.push(
                        slider(params, 'radius', 'Puddle Pool Radius', 0.6, 5.0, 0.05, 'm', 2, (v) => setParam('radius', v)),
                        statusTile(params.mudSplashMode === 2 ? '3D Car & Puddle' : 'Puddle Disc', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                    );
                    target.appendChild(card('Puddle Waves & Mud Splashes', mudLabels[params.mudSplashMode] || 'Splash', mudControls, 'FLUID SPLASH'));
                }

                // Rosensweig Ferrofluid Spikes
                if (isFerro)
                {
                    const ferroLabels = { 1: 'Petri Dish Spikes', 2: 'Floating Magnetic Orb' };
                    const spikeHeightHolder = { y: Array.isArray(params.boxHalf) ? (params.boxHalf[1] ?? 1.05) : (Number(params.boxHalf) || 1.05) };
                    const ferroControls = [
                        choice(params, 'ferroMode', 'Ferrofluid Vessel', [1, 2], ferroLabels, (v) => setParam('ferroMode', Number(v), true)),
                        slider(params, 'ferroSpikes', 'Magnetic Spike Count', 32, Math.max(560, params.capacity || 640), 8, '', 0, (v) => setParam('ferroSpikes', Math.round(v))),
                        slider(params, 'ferroMagnetSpeed', 'Magnet Orbit Speed', 0.2, 5.0, 0.05, 'rad/s', 2, (v) => setParam('ferroMagnetSpeed', v)),
                        slider(params, 'radius', 'Vessel Radius', 0.8, 4.0, 0.05, 'm', 2, (v) => setParam('radius', v)),
                        slider(spikeHeightHolder, 'y', 'Max Spike Height', 0.2, 1.8, 0.02, 'm', 2, (v) =>
                        {
                            const next = Array.isArray(params.boxHalf) ? [...params.boxHalf] : [2.0, v, 2.0];
                            next[1] = v;
                            setParam('boxHalf', next);
                        }),
                        statusTile('Manual Magnet Pole', params.ferroMagnetFree ? 'MANUAL' : 'ORBIT', 'target', !!params.ferroMagnetFree, () =>
                        {
                            const next = !params.ferroMagnetFree;
                            if (next && !Array.isArray(params.effPos)) setParam('effPos', [(params.origin?.[0] || 0) + 0.8, (params.origin?.[1] || 0) + 0.65, params.origin?.[2] || 0]);
                            setParam('ferroMagnetFree', next);
                            if (next && app.focusGizmo) app.focusGizmo(`mag:${cloud.Id}`);
                        }),
                        statusTile('Dish & Magnet', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                    ];
                    if (params.ferroMagnetFree)
                    {
                        if (!Array.isArray(params.effPos)) params.effPos = [0.8, 0.65, 0];
                        ferroControls.push(vector(params, 'effPos', 'Magnet Pole XYZ (m)', 0.05, false, (v) => setParam('effPos', v)));
                    }
                    target.appendChild(card('Rosensweig Ferrofluid Spikes', ferroLabels[params.ferroMode] || 'Ferrofluid', ferroControls, 'FERROFLUID'));
                }

                // Voronoi Ground & Glacial Ice Fracture
                if (isCrack)
                {
                    const crackLabels = { 1: 'Glacial Ice Sheet', 2: 'Tectonic Magma Crust' };
                    target.appendChild(card('Voronoi Ground & Ice Fracture', crackLabels[params.crackMode] || 'Fracture', [
                        choice(params, 'crackMode', 'Crust Material', [1, 2], crackLabels, (v) => setParam('crackMode', Number(v), true)),
                        statusTile('Fracture at Center', 'SHATTER', 'bolt', false, () => app.fractureParticleGround(cloud.Id)),
                        slider(params, 'crackSpeed', 'Propagation Speed', 0.3, 4.0, 0.05, '×', 2, (v) => setParam('crackSpeed', v)),
                        slider(params, 'crackDepth', 'Slab Heave & Tilt', 0.05, 1.2, 0.02, 'm', 2, (v) => setParam('crackDepth', v)),
                        statusTile('Abyssal Underlayer', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                    ], 'FRACTURE'));
                }

                // Hanging Curtains & Wind Chimes
                if (isBeads)
                {
                    const beadsLabels = { 1: 'Crystal Bead Curtain', 2: 'Bamboo & Brass Chimes', 3: 'Velvet Doorway Drapes' };
                    target.appendChild(card('Hanging Curtains & Wind Chimes', beadsLabels[params.beadsMode] || 'Hanging', [
                        choice(params, 'beadsMode', 'Structure Style', [1, 2, 3], beadsLabels, (v) => setParam('beadsMode', Number(v), true)),
                        slider(params, 'dynRows', params.beadsMode === 2 ? 'Chime Tubes' : 'Hanging Strands', 6, 42, 1, '', 0, (v) => setParam('dynRows', Math.round(v))),
                        slider(params, 'dynHeight', 'Drop Span', 0.85, 5.2, 0.05, 'm', 2, (v) => setParam('dynHeight', v)),
                        slider(params, 'dynStiff', 'Restoring Stiffness', 0.25, 3.0, 0.05, '×', 2, (v) => setParam('dynStiff', v)),
                        slider(params, 'dynWaveSpeed', 'Sway Resonance', 0.35, 5.5, 0.05, 'Hz', 2, (v) => setParam('dynWaveSpeed', v)),
                        statusTile('Frame / Ring', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)),
                    ], 'CLOTH & RIGGING'));
                }

                // Dandelion Seed Heads & Blossoms
                if (isSeedHead)
                {
                    const seedLabels = { 1: 'Dandelion Puff Seeds', 2: 'Spring Blossom Boughs' };
                    target.appendChild(card('Seed Heads & Blossom Detachment', seedLabels[params.seedHeadMode] || 'Flora', [
                        choice(params, 'seedHeadMode', 'Botanical Assembly', [1, 2], seedLabels, (v) => setParam('seedHeadMode', Number(v), true)),
                        slider(params, 'dynRows', params.seedHeadMode === 1 ? 'Meadow Stalks' : 'Orchard Boughs', 2, 18, 1, '', 0, (v) => setParam('dynRows', Math.round(v))),
                        slider(params, 'dynHeight', 'Stalk / Canopy Height', 0.85, 4.2, 0.05, 'm', 2, (v) => setParam('dynHeight', v)),
                        slider(params, 'radius', 'Head / Cluster Radius', 0.22, 1.4, 0.02, 'm', 2, (v) => setParam('radius', v)),
                        slider(params, 'dynTearThresh', 'Detachment Wind Threshold', 0.4, 12.0, 0.1, 'm/s', 1, (v) => setParam('dynTearThresh', v)),
                        slider(params, 'dynWaveSpeed', 'Stalk Sway Frequency', 0.3, 4.5, 0.05, 'Hz', 2, (v) => setParam('dynWaveSpeed', v)),
                    ], 'FOLIAGE & FLORA'));
                }

                // Soft-Body Jelly & Slime Tendrils
                if (isJelly)
                {
                    const jellyLabels = { 1: 'Soft-Body Jelly Cube', 2: 'Elastic Slime Cluster' };
                    target.appendChild(card('Soft-Body Jelly & Slime Tendrils', jellyLabels[params.jellyMode] || 'Soft Body', [
                        choice(params, 'jellyMode', 'Morphology', [1, 2], jellyLabels, (v) => setParam('jellyMode', Number(v), true)),
                        slider(params, 'radius', 'Body Core Radius', 0.4, 2.6, 0.05, 'm', 2, (v) => setParam('radius', v)),
                        slider(params, 'bounce', 'Bounce & Squash Height', 0.2, 0.95, 0.02, '×', 2, (v) => setParam('bounce', v)),
                        slider(params, 'dynWaveSpeed', 'Gelatin Wobble Freq', 1.0, 9.5, 0.1, 'Hz', 1, (v) => setParam('dynWaveSpeed', v)),
                        slider(params, 'dynTearThresh', 'Sticky Tendril Reach', 1.0, 10.0, 0.1, 'm', 1, (v) => setParam('dynTearThresh', v)),
                    ], 'SOFT BODY'));
                }

                // Real-Time Particle Spiderwebs
                if (isWeb)
                {
                    const webLabels = { 1: 'Orb-Weave Spiderweb', 2: 'Draped Corner Cobweb' };
                    target.appendChild(card('Real-Time Particle Spiderweb', webLabels[params.webMode] || 'Spiderweb', [
                        choice(params, 'webMode', 'Web Architecture', [1, 2], webLabels, (v) => setParam('webMode', Number(v), true)),
                        slider(params, 'webSpokes', 'Radial Spokes', 6, 36, 1, '', 0, (v) => setParam('webSpokes', Math.round(v))),
                        slider(params, 'webRings', 'Spiral Rings', 4, 28, 1, '', 0, (v) => setParam('webRings', Math.round(v))),
                        slider(params, 'webSpinRate', 'Weave Spin Speed', 0, 4, 0.05, '×', 2, (v) => setParam('webSpinRate', v)),
                        slider(params, 'webSag', 'Silk Gravity Sag', 0, 0.8, 0.02, '', 2, (v) => setParam('webSag', v)),
                        slider(params, 'webDew', 'Dewdrop Shimmer', 0, 2, 0.05, '', 2, (v) => setParam('webDew', v)),
                        slider(params, 'dynTearThresh', 'Silk Tear Threshold', 0, 18, 0.2, 'm/s', 1, (v) => setParam('dynTearThresh', v)),
                    ], 'SILK & CURL'));
                }

                // Electric Arc, Plasma Cage & Storm Web
                if (isArc)
                {
                    const arcModeLabels = {
                        0: 'Dielectric Spark Lightning', 1: 'Static Corona Filaments',
                        2: 'Plasma Cage Web (Ball Capture)', 3: 'Dynamic Lightning Web Mesh',
                    };
                    if (!Array.isArray(params.targetPos)) params.targetPos = [(params.origin?.[0] || 0) + 4, params.origin?.[1] || 1.5, params.origin?.[2] || 0];
                    const arcControls = [
                        choice(params, 'arcMode', 'Arc Discharge Mode', [0, 1, 2, 3], arcModeLabels, (v) => { setParam('arcMode', Number(v)); app.burstParticles(cloud.Id); }),
                        statusTile('Trigger Instant Spark', 'FIRE ARC', 'bolt', false, () => app.burstParticles(cloud.Id)),
                        statusTile('Auto-Repeat Loop', params.arcLoop ? 'ON' : 'OFF', 'power', !!params.arcLoop, () => setParam('arcLoop', !params.arcLoop)),
                    ];
                    if (params.arcLoop)
                    {
                        arcControls.push(slider(params, 'arcInterval', 'Repeat Interval', 0.14, 5.0, 0.04, 's', 2, (v) => setParam('arcInterval', v)));
                    }
                    arcControls.push(slider(params, 'arcHold', 'Discharge Fade', 0.08, 0.9, 0.02, 's', 2, (v) => setParam('arcHold', v)));
                    if ((params.arcMode | 0) <= 1)
                    {
                        arcControls.push(
                            statusTile('Move Electrode B', 'GIZMO', 'target', false, () => { if (app.focusGizmo) app.focusGizmo(`elecB:${cloud.Id}`); }),
                            vector(params, 'targetPos', 'Electrode B Position (m)', 0.1, false, (v) => setParam('targetPos', v)),
                            slider(params, 'targetRadius', 'Electrode B Radius', 0.08, 4.0, 0.02, 'm', 2, (v) => setParam('targetRadius', v)),
                            slider(params, 'arcBow', 'Thermal Arch Lift', -1.5, 2.5, 0.02, 'm', 2, (v) => setParam('arcBow', v)),
                        );
                    }
                    arcControls.push(
                        slider(params, 'arcCount', 'Simultaneous Bolts', 1, 10, 1, '', 0, (v) => setParam('arcCount', Math.round(v))),
                        slider(params, 'arcJitter', 'Dielectric Jaggedness', 0.08, 1.4, 0.02, '', 2, (v) => setParam('arcJitter', v)),
                        statusTile((params.arcMode | 0) >= 2 ? 'Plasma Nodes' : '3D Electrodes', params.showElectrodes !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showElectrodes !== false, () => setParam('showElectrodes', params.showElectrodes === false)),
                    );
                    target.appendChild(card('Electric Arc, Plasma Cage & Storm Web', arcModeLabels[params.arcMode] || 'Arc', arcControls, 'ELECTRODES'));
                }

                // Coherent Plasma / Laser Beam
                if (isBeam)
                {
                    if (!Array.isArray(params.targetPos)) params.targetPos = [(params.origin?.[0] || 0) + 4.8, (params.origin?.[1] || 1.5) - 0.8, params.origin?.[2] || 0];
                    target.appendChild(card('Coherent Plasma / Laser Beam', 'Directed Energy', [
                        statusTile('Move Beam Target', 'GIZMO', 'target', false, () => { if (app.focusGizmo) app.focusGizmo(`elecB:${cloud.Id}`); }),
                        vector(params, 'targetPos', 'Target Impact XYZ (m)', 0.1, false, (v) => setParam('targetPos', v)),
                        slider(params, 'targetRadius', 'Target Ring Radius', 0.08, 2.0, 0.02, 'm', 2, (v) => setParam('targetRadius', v)),
                        slider(params, 'beamWidth', 'Beam Core Radius', 0.01, 0.25, 0.004, 'm', 3, (v) => setParam('beamWidth', v)),
                        slider(params, 'beamPulse', 'Wave Pulse Speed', 0.5, 20.0, 0.25, 'Hz', 2, (v) => setParam('beamPulse', v)),
                        statusTile('Muzzle & Target Rings', params.showElectrodes !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showElectrodes !== false, () => setParam('showElectrodes', params.showElectrodes === false)),
                    ], 'BEAM'));
                }

                // Energy Shield Barrier & Stackable Pattern Layers
                if (isShield)
                {
                    const shieldFormLabels = {
                        0: 'Sphere Dome', 1: 'Circle Disc', 2: 'Triangle Aegis',
                        3: 'Square Pane', 4: 'Hexagon Wall', 5: 'Diamond Barrier',
                    };
                    const shieldControls = [
                        choice(params, 'shieldForm', 'Barrier Silhouette', [0, 1, 2, 3, 4, 5], shieldFormLabels, (v) => setParam('shieldForm', Number(v))),
                    ];
                    if ((params.shieldForm ?? 0) >= 1 && Array.isArray(params.dir))
                    {
                        shieldControls.push(vector(params, 'dir', 'Barrier Facing Normal', 0.05, false, (v) => setParam('dir', v)));
                    }
                    const maskGrid = element('div', 'status-grid');
                    for (const [label, bit] of [
                        ['Hexagons', 1], ['Circles', 2], ['Triangles', 4], ['Squares', 8],
                        ['Diamonds', 16], ['Voronoi', 32], ['Stars', 64],
                    ])
                    {
                        const active = (((params.shieldMask ?? 1) & bit) !== 0);
                        maskGrid.appendChild(statusTile(label, active ? 'ON' : 'OFF', 'cube', active, () =>
                        {
                            let next = params.shieldMask ?? 1;
                            next = active ? (next & ~bit) : (next | bit);
                            setParam('shieldMask', next === 0 ? bit : next);
                        }));
                    }
                    shieldControls.push(
                        maskGrid,
                        slider(params, 'curlFreq', 'Lattice Density', 0.5, 5.0, 0.05, '×', 2, (v) => setParam('curlFreq', v)),
                        slider(params, 'shieldSpin', 'Pattern Spin Speed', -2.0, 2.0, 0.05, 'rad/s', 2, (v) => setParam('shieldSpin', v)),
                        slider(params, 'curlRate', 'Impact Ripple Cadence', 0.05, 2.0, 0.05, 'Hz', 2, (v) => setParam('curlRate', v)),
                    );
                    target.appendChild(card('Energy Shield Barrier & Patterns', shieldFormLabels[params.shieldForm || 0] || 'Dome', shieldControls, 'SHIELDS & TECH'));
                }

                // Bokeh Ribbons & Curl Manifold
                if (isCurl)
                {
                    const curlModeLabels = { 0: 'Off (Ballistic)', 1: 'Planar Wave Field', 2: 'Spherical Plasma Shell', 3: 'Bokeh Stream Ribbons' };
                    const curlControls = [
                        choice(params, 'curlMode', 'Manifold Mode', [0, 1, 2, 3], curlModeLabels, (v) => setParam('curlMode', Number(v), true)),
                        slider(params, 'curlFreq', 'Curl Frequency', 0.1, 3.0, 0.02, '1/m', 2, (v) => setParam('curlFreq', v)),
                        slider(params, 'curlAmp', 'Curl Advection Speed', 0.1, 8.0, 0.05, 'm/s', 2, (v) => setParam('curlAmp', v)),
                        slider(params, 'curlRate', 'Temporal Evolution', 0, 1.5, 0.02, 'Hz', 2, (v) => setParam('curlRate', v)),
                        slider(params, 'streakThin', 'Ribbon Thinness', 0.1, 2.0, 0.02, '×', 2, (v) => setParam('streakThin', v)),
                    ];
                    if ((params.curlMode || 0) === 2)
                    {
                        curlControls.push(slider(params, 'shellRadius', 'Sphere Shell Radius', 0.4, 5.0, 0.05, 'm', 2, (v) => setParam('shellRadius', v)));
                    }
                    if ((params.curlMode || 0) === 3)
                    {
                        const pulseLabels = { 0: 'Off (Free Eddies)', 1: 'Continuous Surface Pour', 2: 'Pour + Pulse Wave' };
                        const objShapeLabels = { 1: '3D Sphere (Pour Over Ball)', 2: 'Cylinder Column', 0: 'Box / Slab' };
                        const axisLabels = { 1: 'Top → Bottom (Pour)', 0: 'Left → Right (X)', 2: 'Back → Front (Z)' };
                        const headLabels = { 0: 'Mixed (Per Particle)', 1: 'Sharp Core', 2: 'Creamy Disc', 3: 'Rim Ring' };
                        curlControls.push(choice(params, 'pulseMode', 'Object Surface Pour', [0, 1, 2], pulseLabels, (v) => setParam('pulseMode', Number(v))));
                        if ((params.pulseMode || 0) > 0)
                        {
                            curlControls.push(
                                choice(params, 'objectShape', 'Object Shape', [1, 2, 0], objShapeLabels, (v) => setParam('objectShape', Number(v))),
                                choice(params, 'pulseAxis', 'Pour Axis', [1, 0, 2], axisLabels, (v) => setParam('pulseAxis', Number(v))),
                            );
                            if ((params.pulseMode || 0) === 2)
                            {
                                curlControls.push(
                                    slider(params, 'pulseSpeed', 'Pulse Speed', 0.08, 1.5, 0.02, 'Hz', 2, (v) => setParam('pulseSpeed', v)),
                                    slider(params, 'pulseWidth', 'Wave Band Width', 0.08, 0.65, 0.02, '', 2, (v) => setParam('pulseWidth', v)),
                                );
                            }
                            curlControls.push(statusTile('Inner 3D Object', params.showObject !== false ? 'SHOWN' : 'HIDDEN', 'eye', params.showObject !== false, () => setParam('showObject', params.showObject === false)));
                        }
                        curlControls.push(
                            choice(params, 'headStyle', 'Bokeh Head Style', [0, 1, 2, 3], headLabels, (v) => setParam('headStyle', Number(v))),
                            slider(params, 'headScale', 'Bokeh Head Size', 0.1, 3.0, 0.05, '×', 2, (v) => setParam('headScale', v)),
                        );
                    }
                    target.appendChild(card('Bokeh Ribbons & Curl Manifold', curlModeLabels[params.curlMode || 0] || 'Ribbon Trail', curlControls, 'RIBBON TRAILS'));
                }

                // Interactive 3D Ball card on ball-reactive effects
                if (supportsBall)
                {
                    target.appendChild(buildBallCard());
                }

                // Origin & Emitter Card
                const originControls = [
                    vector(cloud, 'Position', 'Origin (m)', 0.1, false, (val) => app.updateNode(cloud.Id, 'Position', val)),
                    choice(params, 'emitShape', 'Emit Shape', [0, 1, 2, 3, 4], emitShapeLabels, (v) => setParam('emitShape', Number(v), true)),
                ];
                if (params.emitShape === 1 || params.emitShape === 2)
                {
                    originControls.push(slider(params, 'radius', 'Emit Radius', 0.02, 8, 0.02, 'm', 2, (v) => setParam('radius', v)));
                }
                if ((params.emitShape === 3 || params.emitShape === 4 || isMolecular) && Array.isArray(params.boxHalf))
                {
                    originControls.push(vector(params, 'boxHalf', isMolecular ? 'Box Half-Extents (m)' : 'Emit Box (m)', 0.05, false, (v) => setParam('boxHalf', v, isMolecular)));
                }
                originControls.push(slider(params, 'capacity', 'Capacity', 64, 50000, 64, '', 0, (v) => setParam('capacity', Math.round(v), true)));
                if (!isMolecular && !isTransition && !isSwarm)
                {
                    originControls.push(slider(params, 'rate', 'Emit Rate', 0, 12000, 10, '/s', 0, (v) => setParam('rate', v)));
                }
                if ((params.burstEvery || 0) > 0 || (params.burstCount || 0) > 0)
                {
                    originControls.push(
                        slider(params, 'burstEvery', 'Burst Interval (0=Off)', 0, 12, 0.1, 's', 2, (v) => setParam('burstEvery', v)),
                        slider(params, 'burstCount', 'Burst Count', 0, 10000, 20, '', 0, (v) => setParam('burstCount', Math.round(v))),
                        statusTile('Burst at Origin', params.burstAtOrigin ? 'ORIGIN' : 'SKY', 'target', !!params.burstAtOrigin, () => setParam('burstAtOrigin', !params.burstAtOrigin)),
                    );
                }
                target.appendChild(card('Emitter & Origin', template.Category, originControls, 'PARTICLE STUDIO / SOURCE'));

                // Appearance & Full Colour Ramp Card
                const colHolder = {
                    colA: linearToHex(params.colA || [1, 1, 1]),
                    colB: linearToHex(params.colB || [0.5, 0.5, 0.5]),
                    colC: linearToHex(params.colC || [0.8, 0.3, 1.0]),
                    paletteIdx: -1,
                };
                const paletteLabels = Object.fromEntries([[-1, 'Keep Current'], ...ParticleColorPalettes.map((pal, idx) => [idx, pal.label || pal.id])]);
                const lookControls = [
                    choice(params, 'shape', 'Particle Shape', shapeKeys, shapeLabels, (v) => setParam('shape', Number(v))),
                    choice(params, 'blend', 'Blend Mode', ['add', 'alpha'], { add: 'Additive', alpha: 'Alpha' }, (v) => setParam('blend', v)),
                    slider(params, 'sizeStart', 'Size Start', 0.005, 12.0, 0.005, 'm', 3, (v) => setParam('sizeStart', v)),
                    slider(params, 'sizeEnd', 'Size End', 0.002, 16.0, 0.005, 'm', 3, (v) => setParam('sizeEnd', v)),
                    slider(params, 'sizeScale', 'Size Scale', 0.1, 4, 0.05, '×', 2, (v) => setParam('sizeScale', v)),
                    slider(params, 'lifeMin', 'Life Min', 0.05, 30, 0.05, 's', 2, (v) => setParam('lifeMin', v)),
                    slider(params, 'lifeMax', 'Life Max', 0.1, 40, 0.05, 's', 2, (v) => setParam('lifeMax', v)),
                ];
                if (params.shape === 2)
                {
                    lookControls.push(choice(params, 'leafMode', 'Leaf / Paper Style', [0, 1], { 0: 'Botanical Leaf', 1: 'Paper / Confetti Sheet' }, (v) => setParam('leafMode', Number(v))));
                }
                else if (params.shape === 10)
                {
                    lookControls.push(choice(params, 'leafMode', 'Shockwave Style', [0, 1], { 0: 'Supersonic Mach Ring', 1: 'Ground Dust Ring' }, (v) => setParam('leafMode', Number(v))));
                }
                else if (params.shape === 12)
                {
                    lookControls.push(
                        choice(params, 'leafMode', 'Hologram Mode', [0, 1], { 0: 'Matrix Glyphs + Scanlines', 1: 'Scanline Slices Only' }, (v) => setParam('leafMode', Number(v))),
                        slider(params, 'glitchRate', 'Glitch Tick Rate', 2, 40, 1, 'Hz', 0, (v) => setParam('glitchRate', Math.round(v))),
                    );
                }
                else if (params.shape === 15)
                {
                    lookControls.push(
                        choice(params, 'leafMode', 'Radar / Sonar Style', [0, 1], { 0: 'Tactical Radar Sweep', 1: 'Acoustic Sonar Ping' }, (v) => setParam('leafMode', Number(v))),
                        slider(params, 'curlRate', 'Sweep Speed', 0.2, 6.0, 0.05, 'rad/s', 2, (v) => setParam('curlRate', v)),
                    );
                }
                else if (params.shape === 17)
                {
                    lookControls.push(
                        slider(params, 'curlRate', 'Aurora Drift', 0.05, 1.5, 0.02, 'Hz', 2, (v) => setParam('curlRate', v)),
                        slider(params, 'curlFreq', 'Ray Wave Freq', 0.3, 2.5, 0.05, '×', 2, (v) => setParam('curlFreq', v)),
                    );
                }
                lookControls.push(
                    statusTile('Ribbon Trails', (params.trailMode || 0) > 0 ? 'ON' : 'OFF', 'sparks', (params.trailMode || 0) > 0, () => setParam('trailMode', (params.trailMode || 0) > 0 ? 0 : 1, true)),
                    choice(params, 'colorBy', 'Colour By', colorByKeys, colorByLabels, (v) => setParam('colorBy', v)),
                    choice(params, 'colorInterp', 'Ramp Interp', ['linear', 'stepped', 'smooth'], { linear: 'Linear', stepped: 'Stepped', smooth: 'Smooth' }, (v) => setParam('colorInterp', v)),
                    choice(params, 'colorWrap', 'Ramp Wrap', ['clamp', 'repeat', 'mirror'], { clamp: 'Clamp', repeat: 'Repeat', mirror: 'Mirror' }, (v) => setParam('colorWrap', v)),
                    slider(params, 'colorRepeat', 'Ramp Repeat', 0.25, 6.0, 0.05, '×', 2, (v) => setParam('colorRepeat', v)),
                    slider(params, 'colorPhase', 'Ramp Phase', 0, 1.0, 0.01, '', 2, (v) => setParam('colorPhase', v)),
                    choice(colHolder, 'paletteIdx', 'Apply Palette', [-1, ...ParticleColorPalettes.map((_, i) => i)], paletteLabels, (v) =>
                    {
                        const pal = ParticleColorPalettes[Number(v)];
                        if (pal && Array.isArray(pal.colors)) setParam('colorStops', pal.colors.slice());
                    }),
                );
                if (Array.isArray(params.colorStops) && params.colorStops.length > 0 && paletteControl)
                {
                    const hexStops = params.colorStops.map((s) => (typeof s === 'string' ? s : (Array.isArray(s?.color) ? linearToHex(s.color) : '#ffffff')));
                    lookControls.push(paletteControl({ Palette: hexStops }, (nextHexes) => setParam('colorStops', nextHexes)));
                }
                lookControls.push(
                    colour(colHolder, 'colA', isChemicals ? 'Species A Colour' : 'Colour Start', (hex) => setParam('colA', [...hexToLinear(hex), params.colA ? params.colA[3] ?? 1 : 1])),
                    colour(colHolder, 'colB', isChemicals ? 'Species B Colour' : 'Colour End', (hex) => setParam('colB', [...hexToLinear(hex), params.colB ? params.colB[3] ?? 0 : 0])),
                );
                if (isChemicals || params.colC)
                {
                    lookControls.push(colour(colHolder, 'colC', isChemicals ? 'Species C (Product)' : 'Accent Colour', (hex) => setParam('colC', [...hexToLinear(hex), params.colC ? params.colC[3] ?? 1 : 1])));
                }
                target.appendChild(card('Appearance & Colour Ramp', params.blend === 'add' ? 'Additive' : 'Alpha', lookControls, 'BILLBOARD / SHADER'));

                // Motion & Physics Card
                if (!isMolecular)
                {
                    const motionControls = [
                        ...(Array.isArray(params.dir) ? [vector(params, 'dir', 'Emit Direction', 0.05, false, (v) => setParam('dir', v))] : []),
                        slider(params, 'spread', 'Cone Spread', 0, 3.15, 0.02, 'rad', 2, (v) => setParam('spread', v)),
                        slider(params, 'speedMin', 'Speed Min', 0, 30, 0.1, 'm/s', 2, (v) => setParam('speedMin', v)),
                        slider(params, 'speedMax', 'Speed Max', 0, 40, 0.1, 'm/s', 2, (v) => setParam('speedMax', v)),
                        slider(params, 'gravity', 'Gravity', -25, 10, 0.1, 'm/s²', 2, (v) => setParam('gravity', v)),
                        slider(params, 'buoyancy', 'Buoyancy', -5, 12, 0.1, 'm/s²', 2, (v) => setParam('buoyancy', v)),
                        slider(params, 'drag', 'Drag', 0, 8, 0.05, '', 2, (v) => setParam('drag', v)),
                        slider(params, 'windCoupling', 'Wind Coupling', 0, 5, 0.05, '×', 2, (v) => setParam('windCoupling', v)),
                        slider(params, 'bounce', 'Floor Bounce', 0, 1, 0.02, '', 2, (v) => setParam('bounce', v)),
                        slider(params, 'flutter', 'Flutter / Tumble', 0, 6, 0.05, '', 2, (v) => setParam('flutter', v)),
                    ];
                    target.appendChild(card('Motion & Forces', 'GPU Compute', motionControls, 'SIMULATION'));
                }

                // Transition
                if (isTransition)
                {
                    const tr = params.transition;
                    target.appendChild(card('Cube / Mesh Transition', tr.wave, [
                        choice(tr, 'wave', 'Dissolve Wave', ['corner', 'melt', 'glitch'], waveLabels, (v) => setParam('transition.wave', v, true)),
                        choice(tr, 'flight', 'Flight Mode', [0, 1, 2], flightLabels, (v) => setParam('transition.flight', Number(v), true)),
                        choice(tr, 'after', 'After Transform', ['none', 'butterfly'], afterLabels, (v) => setParam('transition.after', v, true)),
                        slider(tr, 'holdBase', 'Hold Base', 0.1, 6, 0.1, 's', 2, (v) => setParam('transition.holdBase', v, true)),
                        slider(tr, 'holdSpread', 'Wave Duration', 0.2, 8, 0.1, 's', 2, (v) => setParam('transition.holdSpread', v, true)),
                        slider(tr, 'burstShare', 'Burst Share', 0, 1, 0.05, '', 2, (v) => setParam('transition.burstShare', v, true)),
                        slider(tr, 'fragment', 'Floor Fragment', 0, 1, 0.05, '', 2, (v) => setParam('transition.fragment', v)),
                    ], 'TRANSITION'));
                }

                // Magnetic Dipole
                if (params.magneticField)
                {
                    const mf = params.magneticField;
                    target.appendChild(card('Magnetic Dipole Field', 'Lorentz Force', [
                        slider(mf, 'strength', 'Dipole Strength', 0, 25, 0.2, '', 1, (v) => setParam('magneticField.strength', v)),
                        slider(mf, 'guide', 'Field-Line Guide', 0, 15, 0.2, '', 1, (v) => setParam('magneticField.guide', v)),
                        slider(mf, 'radius', 'Field Radius', 0.5, 10, 0.2, 'm', 1, (v) => setParam('magneticField.radius', v)),
                    ], 'ELECTROMAGNETISM'));
                }

                // Black Hole & Attractor
                if (params.blackHole)
                {
                    const bh = params.blackHole;
                    const bhControls = [
                        slider(bh, 'radius', 'Event Horizon', 0.1, 3, 0.05, 'm', 2, (v) => setParam('blackHole.radius', v)),
                        slider(bh, 'lens', 'Einstein Lensing', 0, 1, 0.02, '', 2, (v) => setParam('blackHole.lens', v)),
                    ];
                    if (params.attractor)
                    {
                        bhControls.push(slider(params.attractor, 'strength', 'Gravity Pull', 0, 40, 0.5, '', 1, (v) => setParam('attractor.strength', v)));
                        bhControls.push(slider(params.attractor, 'swirl', 'Accretion Swirl', 0, 20, 0.2, '', 1, (v) => setParam('attractor.swirl', v)));
                    }
                    target.appendChild(card('Black Hole & Gravitational Lensing', 'Screen-Space', bhControls, 'RELATIVITY'));
                }
                else if (params.attractor)
                {
                    target.appendChild(card('Particle Attractor Well', 'Gravity Well', [
                        slider(params.attractor, 'strength', 'Pull Strength', 0, 40, 0.5, '', 1, (v) => setParam('attractor.strength', v)),
                        slider(params.attractor, 'swirl', 'Orbital Swirl', 0, 20, 0.2, '', 1, (v) => setParam('attractor.swirl', v)),
                    ], 'ATTRACTOR'));
                }

                // Heat Shimmer
                if (params.heatShimmer)
                {
                    const hs = params.heatShimmer;
                    target.appendChild(card('Heat Shimmer Distortion', 'Screen-Space', [
                        slider(hs, 'radius', 'Radius', 0.2, 6, 0.1, 'm', 2, (v) => setParam('heatShimmer.radius', v)),
                        slider(hs, 'strength', 'Refraction', 0, 0.08, 0.002, '', 3, (v) => setParam('heatShimmer.strength', v)),
                        slider(hs, 'freq', 'Ripple Freq', 1, 30, 0.5, '', 1, (v) => setParam('heatShimmer.freq', v)),
                        slider(hs, 'rate', 'Rise Speed', 0.5, 20, 0.5, '', 1, (v) => setParam('heatShimmer.rate', v)),
                    ], 'REFRACTION'));
                }

                // Molecular LJ / Reactive Chemicals
                if (isMolecular)
                {
                    const molControls = [
                        slider(params, 'temperature', 'Temperature (kT)', 0.05, 5, 0.05, '', 2, (v) => setParam('temperature', v)),
                        slider(params, 'epsilon', 'LJ Well Depth (ε)', 0.05, 4, 0.05, '', 2, (v) => setParam('epsilon', v)),
                        slider(params, 'sigma', 'LJ Diameter (σ)', 0.04, 0.6, 0.01, 'm', 2, (v) => setParam('sigma', v)),
                        slider(params, 'damping', 'Thermostat Damping', 0, 6, 0.05, '', 2, (v) => setParam('damping', v)),
                    ];
                    if (isChemicals)
                    {
                        molControls.push(slider(params, 'reactRate', 'A+B→C Rate', 0, 15, 0.1, '', 2, (v) => setParam('reactRate', v)));
                        molControls.push(slider(params, 'dissociation', 'C→A+B Rate', 0, 5, 0.05, '', 2, (v) => setParam('dissociation', v)));
                        molControls.push(slider(params, 'reactRadius', 'Reaction Radius', 0.04, 0.8, 0.01, 'm', 2, (v) => setParam('reactRadius', v)));
                    }
                    target.appendChild(card(isChemicals ? 'Reactive Chemistry (A + B ⇄ C)' : 'Lennard-Jones Molecular Gas', 'GPU O(N²)', molControls, 'MOLECULAR DYNAMICS'));
                }

                // Swarm / Boids
                if (isSwarm)
                {
                    target.appendChild(card('Flocking Swarm (Boids)', 'Murmuration', [
                        slider(params, 'swarmRadius', 'Swarm Radius', 0.5, 12, 0.1, 'm', 1, (v) => setParam('swarmRadius', v)),
                        slider(params, 'boidsCohere', 'Cohesion', 0, 4, 0.05, '', 2, (v) => setParam('boidsCohere', v)),
                        slider(params, 'boidsAlign', 'Alignment', 0, 4, 0.05, '', 2, (v) => setParam('boidsAlign', v)),
                        slider(params, 'boidsSeparate', 'Separation', 0, 6, 0.05, '', 2, (v) => setParam('boidsSeparate', v)),
                        slider(params, 'boidsSpeed', 'Cruise Speed', 0.5, 10, 0.1, 'm/s', 2, (v) => setParam('boidsSpeed', v)),
                        slider(params, 'pulseHz', 'Pulse Frequency', 0, 6, 0.1, 'Hz', 2, (v) => setParam('pulseHz', v)),
                        slider(params, 'pulseDepth', 'Pulse Depth', 0, 1, 0.02, '', 2, (v) => setParam('pulseDepth', v)),
                    ], 'SWARM'));
                }

                target.appendChild(entryActions(cloud));
            },
        },
        {
            label: 'Wind & FX',
            build: (target) =>
            {
                const env = app.particleEnvironment ? app.particleEnvironment() : {};
                const windControls = [
                    slider(env, 'WindScale', 'Wind Scale', 0, 4, 0.05, '×', 2, (v) => app.updateParticleEnvironment('WindScale', v)),
                    slider(env, 'Turbulence', 'Turbulence', 0, 4, 0.05, '', 2, (v) => app.updateParticleEnvironment('Turbulence', v)),
                    slider(env, 'Swirl', 'Ambient Swirl', 0, 4, 0.05, '', 2, (v) => app.updateParticleEnvironment('Swirl', v)),
                    statusTile('Wind Arrows', env.ShowWindArrows ? 'SHOWN' : 'HIDDEN', 'eye', !!env.ShowWindArrows, () => app.updateParticleEnvironment('ShowWindArrows', !env.ShowWindArrows)),
                    statusTile('Ground Grid', env.ShowFloor ? 'SHOWN' : 'HIDDEN', 'grid', !!env.ShowFloor, () => app.updateParticleEnvironment('ShowFloor', !env.ShowFloor)),
                ];
                target.appendChild(card('Particle Wind Field', 'Shared GPU Field', windControls, 'ENVIRONMENT'));

                // Interactive 3D Ball always accessible in Wind & FX tab
                target.appendChild(buildBallCard());

                // ForceFieldCatalogue Forces (add any of 17 bounded types, toggle, adjust strength & radius)
                const forceControls = [];
                const catTypes = (PE.Forces && PE.Forces.Types) ? PE.Forces.Types : [];
                if (catTypes.length > 0)
                {
                    const addHolder = { nextType: '' };
                    const typeLabels = Object.fromEntries([['', '+ Add Force Field…'], ...catTypes.map((t) => [t.Id, `${t.Name} (${t.Contribution})`])]);
                    forceControls.push(choice(addHolder, 'nextType', 'Add Bounded Force', ['', ...catTypes.map((t) => t.Id)], typeLabels, (v) =>
                    {
                        if (v) app.addParticleForce(v);
                    }));
                }
                if (Array.isArray(env.Forces) && env.Forces.length > 0)
                {
                    env.Forces.forEach((f, idx) =>
                    {
                        const isOn = f.Enabled !== undefined ? !!f.Enabled : !!f.enabled;
                        const label = f.Name || f.label || f.Type || f.type || `Force ${idx + 1}`;
                        const keyEnabled = f.Enabled !== undefined ? 'Enabled' : 'enabled';
                        const keyStrength = f.Strength !== undefined ? 'Strength' : 'strength';
                        forceControls.push(statusTile(label, isOn ? 'ACTIVE' : 'OFF', 'vortex', isOn, () => app.updateParticleForce(idx, keyEnabled, !isOn)));
                        if (isOn)
                        {
                            forceControls.push(statusTile(`Move ${label}`, 'GIZMO', 'target', false, () => { if (app.focusGizmo) app.focusGizmo(`pforce:${idx}`); }));
                            forceControls.push(slider(f, keyStrength, `${label} Strength`, -20, 25, 0.2, '', 1, (v) => app.updateParticleForce(idx, keyStrength, v)));
                            if (typeof f.Radius === 'number')
                            {
                                forceControls.push(slider(f, 'Radius', `${label} Radius`, 0.5, 10, 0.1, 'm', 1, (v) => app.updateParticleForce(idx, 'Radius', v)));
                            }
                        }
                    });
                }
                const activeCount = (env.Forces || []).filter((f) => (f.Enabled !== undefined ? f.Enabled : f.enabled)).length;
                target.appendChild(card('Particle Studio Force Fields', `${activeCount} active`, forceControls, 'FORCE FIELDS'));

                const lgt = env.Lightning || {};
                const lightningControls = [
                    statusTile('Strike Lightning Now', 'FIRE BOLT', 'bolt', false, () => app.strikeLightning(cloud.Position)),
                    statusTile('Auto Strikes', lgt.auto ? 'ON' : 'OFF', 'power', !!lgt.auto, () => app.updateParticleEnvironment('Lightning.auto', !lgt.auto)),
                    slider(lgt, 'intervalMin', 'Interval Min', 0.2, 12, 0.1, 's', 1, (v) => app.updateParticleEnvironment('Lightning.intervalMin', v)),
                    slider(lgt, 'intervalMax', 'Interval Max', 0.4, 20, 0.1, 's', 1, (v) => app.updateParticleEnvironment('Lightning.intervalMax', v)),
                    slider(lgt, 'dispAmp', 'Bolt Jaggedness', 0.2, 4, 0.05, '', 2, (v) => app.updateParticleEnvironment('Lightning.dispAmp', v)),
                    slider(lgt, 'branchChance', 'Branch Chance', 0, 0.6, 0.02, '', 2, (v) => app.updateParticleEnvironment('Lightning.branchChance', v)),
                    statusTile('Web Arcs', lgt.web ? 'ON' : 'OFF', 'bolt', !!lgt.web, () => app.updateParticleEnvironment('Lightning.web', !lgt.web)),
                ];
                target.appendChild(card('Procedural Lightning', lgt.auto ? 'Auto' : 'Manual', lightningControls, 'ATMOSPHERIC'));
            },
        },
        {
            label: 'Presets',
            build: (target) =>
            {
                const previewBox = element('div', 'pz-schematic-box');
                previewBox.appendChild(renderParticleThumbnail(template, 290, 128));
                previewBox.appendChild(element('div', 'pz-schematic-caption', `<span>${template.Name}</span><span>${template.Category}</span>`));
                target.appendChild(card('Active Preset', template.Category, [
                    previewBox,
                    element('p', 'note', template.Summary),
                ], 'PARTICLE STUDIO / PRESET'));

                for (const category of ParticleCategories)
                {
                    const rail = element('div', 'pz-catalogue-rail');
                    for (const candidate of ParticleTemplates.filter((entry) => entry.Category === category))
                    {
                        const item = element('button', 'pz-catalogue-item' + (candidate.Id === cloud.Template ? ' active' : ''));
                        item.appendChild(renderParticleThumbnail(candidate, 80, 80));
                        item.appendChild(element('b', '', candidate.Name));
                        item.title = candidate.Summary;
                        item.addEventListener('click', () =>
                        {
                            app.replaceParticleTemplate(cloud.Id, candidate.Id);
                        });
                        rail.appendChild(item);
                    }
                    target.appendChild(card(category, `${rail.children.length} presets`, [rail], 'PARTICLE EDITOR FINAL'));
                }
            },
        },
        {
            label: 'Timing',
            build: (target) =>
            {
                target.appendChild(timingCard(cloud));
                target.appendChild(entryActions(cloud));
            },
        },
    ];
}
