/*==========================================================================================================================================
                                                      CANYONPROFILE.JS — Rock Studio 3.0
==========================================================================================================================================*/
// Realistic canyon cross-sections + graded path centrelines (pure math, no DOM).
//
// A real canyon is NOT a smooth bowl. Rim-to-floor it reads, in order:
//   plateau rim → caprock cliff (vertical) → debris slope (talus, ~35°) →
//   bench (hard strata ledge) → cliff → bench → … alternating cliff/bench
//   strata down to a narrow floor with a wash/river channel.
// `terracedCanyonOffset()` encodes exactly that profile: a flat floor, a
// convex talus apron, then a wall made of quantised strata steps (ledges)
// whose hardness alternates cliff → bench, rejoining the rim smoothly.
// `slotCanyonOffset()` is the narrow variant: near-vertical walls, tiny
// floor, fine strata banding (Antelope-style).
//
// All offsets are RELATIVE to the rim height (0 at the rim, −depth at the
// floor centre), so callers can drop them onto any heightfield:
//   targetY = rimY + terracedCanyonOffset({ dist, halfWidth, depth, ... })

export const Clamp3 = (V, Lo, Hi) => (V < Lo ? Lo : V > Hi ? Hi : V);
export const Mix3 = (A, B, T) => A + (B - A) * T;
export const Smoothstep3 = (E0, E1, X) => {
  const Span = E1 - E0;
  const T = Clamp3((X - E0) / (Math.abs(Span) < 1e-9 ? 1e-9 : Span), 0, 1);
  return T * T * (3 - 2 * T);
};

// Deterministic hash noise in [0,1) — same spirit as the landform tools.
export function Hash3(X, Z, Seed = 0) {
  const S = Math.sin(X * 12.9898 + Z * 78.233 + Seed * 37.719) * 43758.5453;
  return S - Math.floor(S);
}

/** Quantised terrace value: smooth ramp snapped toward `Steps` ledges. */
export function TerraceQuantize(T, Steps, Crispness = 0.72) {
  const TC = Clamp3(T, 0, 1);
  if (Steps <= 1) return TC;
  const Q = Math.floor(TC * Steps) / Steps;
  const Edge = Math.min(1, Math.abs(TC * Steps - Math.round(TC * Steps)) * 2.0);
  const SoftQ = Mix3(Q, Q + 1 / Steps, Smoothstep3(0.82, 1.0, TC * Steps - Math.floor(TC * Steps)));
  return Mix3(TC, SoftQ, Crispness * (0.35 + 0.65 * Edge));
}

/**
 * Terraced canyon wall offset (≤ 0) at horizontal distance `dist` from the
 * canyon centreline. `halfWidth` = rim half-width [m] (dist = halfWidth ⇒ rim).
 */
export function terracedCanyonOffset({
  dist, halfWidth, depth,
  floorHalfFrac = 0.16,      // flat floor half-width as a fraction of halfWidth
  strataSteps = 6,           // cliff/bench ledges up the wall
  cliffCrispness = 0.74,     // 0 = smooth bowl, 1 = hard strata steps
  talusFrac = 0.16,          // talus apron width (fraction of wall run)
  talusH = 0.16,             // talus apron height (fraction of depth)
  seed = 0,
} = {}) {
  const HW = Math.max(4, halfWidth || 120);
  const D = Math.max(1, depth || 60);
  const u = Math.max(0, dist) / HW;                    // 0 centre → 1 rim
  if (u >= 1.18) return 0;
  const floorU = Clamp3(floorHalfFrac, 0.01, 0.6);
  if (u <= floorU) return -D;                          // flat canyon floor / wash
  // --- Talus apron: convex debris slope rising off the floor -----------------
  const talusTopU = floorU + Clamp3(talusFrac, 0.02, 0.5);
  if (u <= talusTopU) {
    const t = (u - floorU) / Math.max(1e-6, talusTopU - floorU); // 0 floor → 1 talus top
    const lift = Math.pow(t, 1.65) * talusH * D;                 // concave debris cone
    const jitter = (Hash3(Math.floor(u * 40), seed, seed) - 0.5) * 0.012 * D * t;
    return -D + lift + jitter;
  }
  // --- Terraced strata wall: talus top → rim ---------------------------------
  const t = Clamp3((u - talusTopU) / Math.max(1e-6, 1.0 - talusTopU), 0, 1);
  const terraced = TerraceQuantize(Math.pow(t, 1.12), strataSteps, cliffCrispness);
  const wallH = D * (1 - talusH);                                 // remaining wall above talus
  let off = -D + talusH * D + terraced * wallH;
  // Rim shoulder: ease back to exactly 0 so the plateau is untouched.
  off *= 1 - Smoothstep3(1.0, 1.18, u) * 1.0;
  if (u > 1.0) off = Mix3(off, 0, Smoothstep3(1.0, 1.18, u));
  return Clamp3(off, -D, 0);
}

/** Slot canyon: hairline floor, near-vertical faceted walls, fine banding. */
export function slotCanyonOffset({
  dist, halfWidth, depth,
  strataSteps = 11, cliffCrispness = 0.55, seed = 0,
} = {}) {
  const HW = Math.max(3, halfWidth || 26);
  const D = Math.max(1, depth || 45);
  const u = Math.max(0, dist) / HW;
  if (u >= 1.35) return 0;
  const floorU = 0.045;
  if (u <= floorU) return -D;
  const t = Clamp3((u - floorU) / (1.0 - floorU), 0, 1);
  // Walls go almost straight up for the lower 70%, then flare at the lip.
  const wallT = Math.pow(t, 0.42);
  const terraced = TerraceQuantize(wallT, strataSteps, cliffCrispness);
  let off = -D * (1 - terraced);
  off = Mix3(off, 0, Smoothstep3(1.0, 1.35, u));
  return Clamp3(off, -D, 0);
}

export const CANYON_PROFILE_PRESETS = {
  grand:    { profile: 'terraced', floorHalfFrac: 0.16, strataSteps: 6, cliffCrispness: 0.74, talusFrac: 0.16, talusH: 0.16 },
  redrock:  { profile: 'terraced', floorHalfFrac: 0.22, strataSteps: 5, cliffCrispness: 0.62, talusFrac: 0.20, talusH: 0.20 },
  box:      { profile: 'terraced', floorHalfFrac: 0.30, strataSteps: 4, cliffCrispness: 0.85, talusFrac: 0.10, talusH: 0.10 },
  badlands: { profile: 'terraced', floorHalfFrac: 0.34, strataSteps: 8, cliffCrispness: 0.45, talusFrac: 0.26, talusH: 0.24 },
  slot:     { profile: 'slot',     floorHalfFrac: 0.05, strataSteps: 11, cliffCrispness: 0.55, talusFrac: 0.03, talusH: 0.04 },
};

export function canyonOffsetForProfile(profileName, opts) {
  const P = CANYON_PROFILE_PRESETS[profileName] || CANYON_PROFILE_PRESETS.grand;
  const merged = { ...P, ...opts };
  return merged.profile === 'slot' ? slotCanyonOffset(merged) : terracedCanyonOffset(merged);
}

/*--------------------------------------------------------------------------------------------------
 * Graded centrelines — shared by canyons (floor grade), roads and animal trails.
 *------------------------------------------------------------------------------------------------*/

/** Catmull-Rom resample of [[x,z,y?],…] at roughly `stepM` spacing. */
export function resamplePolyline3D(Points, StepM = 4) {
  if (!Points || Points.length < 2) return (Points || []).map(p => p.slice());
  const Dense = [];
  const P = (i) => Points[Clamp3(i, 0, Points.length - 1)];
  for (let i = 0; i < Points.length - 1; i++) {
    const p0 = P(i - 1), p1 = P(i), p2 = P(i + 1), p3 = P(i + 2);
    const segLen = Math.hypot(p2[0] - p1[0], p2[1] - p1[1]);
    const n = Math.max(2, Math.ceil(segLen / Math.max(0.5, StepM)));
    for (let s = 0; s < n; s++) {
      const t = s / n, t2 = t * t, t3 = t2 * t;
      const cr = (a, b, c, d) => 0.5 * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (-a + 3 * b - 3 * c + d) * t3);
      Dense.push([cr(p0[0], p1[0], p2[0], p3[0]), cr(p0[1], p1[1], p2[1], p3[1]),
        Number.isFinite(p1[2]) || Number.isFinite(p2[2]) ? cr(p0[2] || 0, p1[2] || 0, p2[2] || 0, p3[2] || 0) : undefined]);
    }
  }
  Dense.push(Points[Points.length - 1].slice());
  return Dense;
}

/** Push elevations so |Δy| ≤ maxGrade·Δxz everywhere (forward+backward passes). */
export function gradeLimitPoints(Points, MaxGrade = 0.25, Iterations = 3) {
  if (!Points || Points.length < 2) return (Points || []).map(p => p.slice());
  const Out = Points.map(p => [p[0], p[1], Number.isFinite(p[2]) ? p[2] : 0]);
  for (let k = 0; k < Iterations; k++) {
    for (let i = 1; i < Out.length; i++) {
      const d = Math.hypot(Out[i][0] - Out[i - 1][0], Out[i][1] - Out[i - 1][1]);
      const maxDy = MaxGrade * d;
      const dy = Out[i][2] - Out[i - 1][2];
      if (dy > maxDy) Out[i][2] = Out[i - 1][2] + maxDy;
      else if (dy < -maxDy) Out[i][2] = Out[i - 1][2] - maxDy;
    }
    for (let i = Out.length - 2; i >= 0; i--) {
      const d = Math.hypot(Out[i + 1][0] - Out[i][0], Out[i + 1][1] - Out[i][1]);
      const maxDy = MaxGrade * d;
      const dy = Out[i + 1][2] - Out[i][2];
      if (dy > maxDy) Out[i][2] = Out[i + 1][2] - maxDy;
      else if (dy < -maxDy) Out[i][2] = Out[i + 1][2] + maxDy;
    }
  }
  // Anchor ends: re-run forward from the first point so endpoints stay honest.
  return Out;
}

export function polylineLength3D(Points) {
  let L = 0;
  for (let i = 1; i < Points.length; i++) L += Math.hypot(Points[i][0] - Points[i - 1][0], Points[i][1] - Points[i - 1][1]);
  return L;
}

export function maxGradeOf(Points) {
  let G = 0;
  for (let i = 1; i < Points.length; i++) {
    const d = Math.hypot(Points[i][0] - Points[i - 1][0], Points[i][1] - Points[i - 1][1]);
    if (d > 0.01 && Number.isFinite(Points[i][2])) G = Math.max(G, Math.abs(Points[i][2] - Points[i - 1][2]) / d);
  }
  return G;
}
