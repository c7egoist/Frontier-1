import * as THREE from 'three';

/* ---------------------------------------------------------------
   Procedural fish anatomy.
   Body: superelliptic cross-sections lofted along a profile curve.
   Fins: parametric ray fans (caudal), swept membranes (dorsal/anal),
         paired pelvic fans, pectoral fans built around their root.
----------------------------------------------------------------*/

/** Smooth piecewise-cubic interpolation of [t, value] keyframes. */
export function profile(keys) {
  const xs = keys.map((k) => k[0]);
  const ys = keys.map((k) => k[1]);
  const n = xs.length;
  return (t) => {
    t = Math.max(0, Math.min(1, t));
    let i = 0;
    while (i < n - 2 && t > xs[i + 1]) i++;
    const x0 = xs[i];
    const x1 = xs[i + 1];
    const y0 = ys[i];
    const y1 = ys[i + 1];
    const dx = x1 - x0 || 1e-6;
    const u = (t - x0) / dx;
    const im = Math.max(0, i - 1);
    const ip = Math.min(n - 1, i + 2);
    const m0 = ((y1 - ys[im]) / Math.max(1e-6, x1 - xs[im])) * dx;
    const m1 = ((ys[ip] - y0) / Math.max(1e-6, xs[ip] - x0)) * dx;
    const u2 = u * u;
    const u3 = u2 * u;
    return (
      (2 * u3 - 3 * u2 + 1) * y0 +
      (u3 - 2 * u2 + u) * m0 +
      (-2 * u3 + 3 * u2) * y1 +
      (u3 - u2) * m1
    );
  };
}

const se = (c, n) => Math.sign(c) * Math.pow(Math.abs(c), 2 / n);

export function bodyTopY(shape, t) {
  const hh = profile(shape.h)(t) * shape.L;
  const spine = shape.spine || 0;
  return spine * Math.sin(Math.PI * t) * shape.L + hh;
}
export function bodyBottomY(shape, t) {
  const hh = profile(shape.h)(t) * shape.L;
  const spine = shape.spine || 0;
  return spine * Math.sin(Math.PI * t) * shape.L - hh;
}
export function bodyHalfW(shape, t) {
  return profile(shape.w)(t) * shape.L;
}
export function bodyZ(shape, t) {
  return shape.L * (0.5 - t);
}

/* ------------------------------ body ------------------------------ */
export function buildBody(shape) {
  const { L, superN, spine } = shape;
  const hFn = profile(shape.h);
  const wFn = profile(shape.w);
  const SEG = 112;
  const RAD = 64;
  const vCount = (SEG + 1) * (RAD + 1);
  const pos = new Float32Array(vCount * 3);
  const uv = new Float32Array(vCount * 2);

  for (let i = 0; i <= SEG; i++) {
    const t = i / SEG;
    const hh = hFn(t) * L;
    const hw = wFn(t) * L;
    const z = L * (0.5 - t);
    const yC = spine ? Math.sin(Math.PI * t) * spine * L : 0;
    for (let j = 0; j <= RAD; j++) {
      const a = (j / RAD) * Math.PI * 2; // 0 = belly seam
      const k = i * (RAD + 1) + j;
      pos[k * 3] = hw * se(Math.sin(a), superN);
      pos[k * 3 + 1] = yC - hh * se(Math.cos(a), superN);
      pos[k * 3 + 2] = z;
      uv[k * 2] = t;
      uv[k * 2 + 1] = (1 - Math.cos(a)) * 0.5; // belly 0 → back .5 → belly 1
    }
  }
  const idx = [];
  for (let i = 0; i < SEG; i++) {
    for (let j = 0; j < RAD; j++) {
      const a = i * (RAD + 1) + j;
      const b = a + RAD + 1;
      idx.push(a, b, a + 1, b, b + 1, a + 1);
    }
  }
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  g.setAttribute('uv', new THREE.BufferAttribute(uv, 2));
  g.setIndex(idx);
  g.computeVertexNormals();
  return g;
}

/* ------------------------- fin helpers ---------------------------- */

function pushGrid(verts, uvs, indices, rows) {
  // rows: array of arrays of [x,y,z] with equal length
  const base = verts.length / 3;
  const cols = rows[0].length;
  for (let r = 0; r < rows.length; r++) {
    for (let c = 0; c < cols; c++) {
      const p = rows[r][c];
      verts.push(p[0], p[1], p[2]);
      uvs.push(c / (cols - 1), rows.length > 1 ? r / (rows.length - 1) : 0);
    }
  }
  for (let r = 0; r < rows.length - 1; r++) {
    for (let c = 0; c < cols - 1; c++) {
      const a = base + r * cols + c;
      const b = a + cols;
      indices.push(a, b, a + 1, b, b + 1, a + 1);
    }
  }
}

/** Caudal fin: rays fanning from the peduncle, r(theta) gives fork shape. */
function caudalRows(shape, fins) {
  const { L } = shape;
  const c = fins.caudal;
  const NT = 46;
  const NS = 9;
  const zEnd = bodyZ(shape, 1);
  const yEnd = bodyTopY(shape, 1) * 0.5 + bodyBottomY(shape, 1) * 0.5;
  const P = [0, yEnd, zEnd + 0.06 * L];
  const rows = [];
  for (let i = 0; i <= NT; i++) {
    const th = -c.theta + (2 * c.theta * i) / NT;
    const rMax = L * c.len * (1 - c.fork * Math.pow(1 - Math.abs(th) / c.theta, 1.7));
    const row = [];
    for (let s = 0; s <= NS; s++) {
      const f = s / NS;
      const r = rMax * f;
      row.push([
        P[0],
        P[1] + Math.sin(th) * r,
        P[2] - Math.cos(th) * r,
      ]);
    }
    rows.push(row);
  }
  return rows;
}

/** Swept membrane along the back (dorsal) or belly (anal). */
function membraneRows(shape, spec, dir) {
  // dir: +1 dorsal (grows up), -1 anal (grows down)
  const { L } = shape;
  const N_T = 44;
  const N_S = 8;
  const hFn = profile(spec.h);
  const rows = [];
  for (let i = 0; i <= N_T; i++) {
    const u = i / N_T;
    const t = spec.t0 + (spec.t1 - spec.t0) * u;
    const z = bodyZ(shape, t);
    const rootY =
      dir > 0
        ? bodyTopY(shape, t) - 0.035 * L
        : bodyBottomY(shape, t) + 0.035 * L;
    let finH = hFn(u) * spec.scale * L;
    finH *= 1 + 0.028 * Math.sin(u * 46); // ray-tip scallop
    const row = [];
    for (let s = 0; s <= N_S; s++) {
      const f = s / N_S;
      const y = rootY + dir * finH * f;
      const zz = z - finH * f * 0.16; // sweep back
      row.push([0, y, zz]);
    }
    rows.push(row);
  }
  return rows;
}

/** Paired pelvic fan(s) hanging under the belly. */
function pelvicRows(shape, fins, side) {
  const { L } = shape;
  const p = fins.pelvic;
  const t = p.t;
  const hw = bodyHalfW(shape, t) * 0.42 * side;
  const rootY = bodyBottomY(shape, t) + 0.02 * L;
  const rootZ = bodyZ(shape, t);
  const NT = 14;
  const NS = 7;
  const len = p.len * L;
  const tilt = p.drop * 0.32; // how far back the streamer leans
  const rows = [];
  for (let i = 0; i <= NT; i++) {
    const th = -p.width + (2 * p.width * i) / NT;
    const row = [];
    for (let s = 0; s <= NS; s++) {
      const f = s / NS;
      const r = len * f;
      // mostly downward, leaning back, slight lateral spread
      row.push([
        hw + Math.sin(th) * r * 0.5 * side,
        rootY - Math.cos(th * 0.6) * r,
        rootZ - tilt * r - Math.abs(Math.sin(th)) * r * 0.15,
      ]);
    }
    rows.push(row);
  }
  return rows;
}

/** Pectoral fan built around its own origin (root at 0,0,0). */
export function buildPectoral(shape, fins) {
  const { L } = shape;
  const p = fins.pectoral;
  const NT = 22;
  const NS = 6;
  const len = p.len * L;
  const rows = [];
  const droop = p.sweep * 0.45;
  for (let i = 0; i <= NT; i++) {
    const th = -p.width + (2 * p.width * i) / NT;
    const row = [];
    for (let s = 0; s <= NS; s++) {
      const f = s / NS;
      const r = len * f;
      row.push([
        0,
        -Math.sin(droop) * r + Math.sin(th) * r * 0.9,
        -Math.cos(droop) * r * Math.cos(th * 0.8),
      ]);
    }
    rows.push(row);
  }
  const verts = [];
  const uvs = [];
  const idx = [];
  pushGrid(verts, uvs, idx, rows);
  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(verts, 3));
  g.setAttribute('uv', new THREE.Float32BufferAttribute(uvs, 2));
  g.setIndex(idx);
  g.computeVertexNormals();
  return g;
}

/* --------------------- merged swimming fins ----------------------- */
export function buildFins(shape, fins, opts = {}) {
  const verts = [];
  const uvs = [];
  const idx = [];
  const rowGroups = [];

  rowGroups.push(caudalRows(shape, fins));
  rowGroups.push(membraneRows(shape, fins.dorsal, +1));
  rowGroups.push(membraneRows(shape, fins.anal, -1));
  rowGroups.push(pelvicRows(shape, fins, +1));
  rowGroups.push(pelvicRows(shape, fins, -1));

  // record index ranges so vertex-color passes stay local to each fin
  let cursor = 0;
  const ranges = [];
  for (const rows of rowGroups) {
    const count = rows.length * rows[0].length;
    ranges.push([cursor, cursor + count]);
    cursor += count;
    pushGrid(verts, uvs, idx, rows); // uv: u = col (root→edge), v = row (along fin)
  }

  const g = new THREE.BufferGeometry();
  g.setAttribute('position', new THREE.Float32BufferAttribute(verts, 3));
  g.setAttribute('uv', new THREE.Float32BufferAttribute(uvs, 2));
  g.setIndex(idx);
  g.computeVertexNormals();

  if (opts.vertexFins) {
    const n = verts.length / 3;
    const colors = new Float32Array(n * 3);
    const tint = new THREE.Color(opts.tint || '#e8863a');
    const rootC = new THREE.Color('#f6ead9');
    const edgeC = rootC.clone().lerp(tint, 0.72);
    const tmp = new THREE.Color();
    const colCounts = rowGroups.map((rows) => rows[0].length);
    ranges.forEach(([r0, r1], gi) => {
      const cols = colCounts[gi];
      const rowCount = (r1 - r0) / cols;
      for (let r = 0; r < rowCount; r++) {
        for (let c = 0; c < cols; c++) {
          const s = c / (cols - 1);
          const v = rowCount > 1 ? r / (rowCount - 1) : 0;
          tmp.copy(rootC).lerp(edgeC, Math.pow(s, 0.8));
          const stripe = 0.9 + 0.1 * Math.sin(v * Math.PI * 2 * 13);
          const edgeDark = 1 - 0.18 * Math.pow(Math.max(0, s - 0.75) / 0.25, 2);
          const k = (r0 + r * cols + c) * 3;
          colors[k] = tmp.r * stripe * edgeDark;
          colors[k + 1] = tmp.g * stripe * edgeDark;
          colors[k + 2] = tmp.b * stripe * edgeDark;
        }
      }
    });
    g.setAttribute('color', new THREE.BufferAttribute(colors, 3));
  }

  return g;
}

/* ---------------------------- koi barbels -------------------------- */
export function buildBarbels(shape) {
  const { L } = shape;
  const geos = [];
  for (const side of [-1, 1]) {
    const g = new THREE.CylinderGeometry(0.0022 * L, 0.006 * L, 0.13 * L, 6, 1, true);
    g.translate(0, -0.065 * L, 0);
    geos.push({ geo: g, side });
  }
  return geos;
}

/* ---------------------------- eye ---------------------------------- */
export function eyeAnchor(shape, eye) {
  const t = eye.u;
  const a = eye.a;
  const hh = profile(shape.h)(t) * shape.L;
  const hw = profile(shape.w)(t) * shape.L;
  const yC = (shape.spine || 0) * Math.sin(Math.PI * t) * shape.L;
  const x = hw * se(Math.sin(a), shape.superN);
  const y = yC - hh * se(Math.cos(a), shape.superN);
  const z = bodyZ(shape, t);
  // outward direction ≈ away from spine centre
  const out = new THREE.Vector3(x, y - yC, 0);
  if (out.lengthSq() < 1e-8) out.set(Math.sign(x) || 1, 0, 0);
  out.normalize();
  const r = eye.r * shape.L;
  const center = new THREE.Vector3(x, y, z).addScaledVector(out, r * 0.16);
  return { center, out, r };
}

export function buildEye(iris, r) {
  const group = new THREE.Group();
  const sclera = new THREE.Mesh(
    new THREE.SphereGeometry(r, 20, 16),
    new THREE.MeshPhysicalMaterial({
      color: iris,
      roughness: 0.18,
      metalness: 0.1,
      clearcoat: 1,
      clearcoatRoughness: 0.06,
    })
  );
  const pupil = new THREE.Mesh(
    new THREE.SphereGeometry(r * 0.58, 16, 12),
    new THREE.MeshPhysicalMaterial({
      color: 0x05070a,
      roughness: 0.05,
      metalness: 0.2,
      clearcoat: 1,
      clearcoatRoughness: 0.02,
    })
  );
  pupil.position.z = r * 0.52; // local +z faces outward after orientation
  group.add(sclera, pupil);
  return group;
}
