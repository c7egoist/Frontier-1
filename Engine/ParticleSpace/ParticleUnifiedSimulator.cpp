/*============================================================================================================================================
                                                     PARTICLEUNIFIEDSIMULATOR.CPP
============================================================================================================================================*/
// 🧩 Complete 1:1 C++20 deterministic simulator for all 102 ParticleEditor Final presets, Effectors A/B, Interactive 3D Ball, and ForceFields
// Reference: Experimental/FluidEditor/Engine/ParticleCore/{shaders.js, SoftwarePreviewEngine.js, ParticleEngineHost.js}

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/ParticleSpace/ParticleUnifiedSimulator.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Frontier::ParticleSpace
{
namespace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                 INTERNAL MATH HELPERS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr float kPi    = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;

[[nodiscard]] inline float ClampF(const float v, const float lo, const float hi) noexcept
{
    return std::min(hi, std::max(lo, v));
}

[[nodiscard]] inline float SmoothStepF(const float e0, const float e1, const float x) noexcept
{
    const float t = ClampF((x - e0) / std::max(1.0e-6f, e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

[[nodiscard]] inline uint32_t HashU32(uint32_t x) noexcept
{
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

[[nodiscard]] inline float NextRandom(uint32_t& seedWord) noexcept
{
    seedWord = HashU32(seedWord + 0x9e3779b9u);
    return static_cast<float>(seedWord & 0xffffffu) / 16777216.0f;
}

[[nodiscard]] inline std::array<float, 3> NormalizeVec3(
    const std::array<float, 3>& v,
    const std::array<float, 3>& fallback = { 0.0f, 1.0f, 0.0f }) noexcept
{
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len < 1.0e-5f)
    {
        return fallback;
    }
    return { v[0] / len, v[1] / len, v[2] / len };
}

[[nodiscard]] inline std::array<float, 3> CrossVec3(
    const std::array<float, 3>& a,
    const std::array<float, 3>& b) noexcept
{
    return {
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0]
    };
}

[[nodiscard]] inline float SimHash3(const int32_t ix, const int32_t iy, const int32_t iz) noexcept
{
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u +
                 static_cast<uint32_t>(iy) * 668265263u +
                 static_cast<uint32_t>(iz) * 2147483647u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return static_cast<float>(h) / 4294967296.0f;
}

[[nodiscard]] float EvaluateSimValueNoise(const float x, const float y, const float z) noexcept
{
    const int32_t ix = static_cast<int32_t>(std::floor(x));
    const int32_t iy = static_cast<int32_t>(std::floor(y));
    const int32_t iz = static_cast<int32_t>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float fz = z - static_cast<float>(iz);
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float uz = fz * fz * (3.0f - 2.0f * fz);

    const float c000 = SimHash3(ix,     iy,     iz);
    const float c100 = SimHash3(ix + 1, iy,     iz);
    const float c010 = SimHash3(ix,     iy + 1, iz);
    const float c110 = SimHash3(ix + 1, iy + 1, iz);
    const float c001 = SimHash3(ix,     iy,     iz + 1);
    const float c101 = SimHash3(ix + 1, iy,     iz + 1);
    const float c011 = SimHash3(ix,     iy + 1, iz + 1);
    const float c111 = SimHash3(ix + 1, iy + 1, iz + 1);

    const float x00 = c000 + (c100 - c000) * ux;
    const float x10 = c010 + (c110 - c010) * ux;
    const float x01 = c001 + (c101 - c001) * ux;
    const float x11 = c011 + (c111 - c011) * ux;
    const float y0  = x00 + (x10 - x00) * uy;
    const float y1  = x01 + (x11 - x01) * uy;
    return y0 + (y1 - y0) * uz;
}

[[nodiscard]] std::array<float, 3> EvaluateCurlField(
    const std::array<float, 3>& pos,
    const float freq,
    const float timeSec,
    const float rate) noexcept
{
    const float eps = 0.08f;
    const float sx = pos[0] * freq;
    const float sy = pos[1] * freq + timeSec * rate;
    const float sz = pos[2] * freq - timeSec * rate * 0.65f;

    const float dN1dy = (EvaluateSimValueNoise(sx, sy + eps, sz) - EvaluateSimValueNoise(sx, sy - eps, sz)) / (2.0f * eps);
    const float dN1dz = (EvaluateSimValueNoise(sx, sy, sz + eps) - EvaluateSimValueNoise(sx, sy, sz - eps)) / (2.0f * eps);
    const float dN2dx = (EvaluateSimValueNoise(sx + eps + 31.7f, sy, sz) - EvaluateSimValueNoise(sx - eps + 31.7f, sy, sz)) / (2.0f * eps);
    const float dN2dz = (EvaluateSimValueNoise(sx + 31.7f, sy, sz + eps) - EvaluateSimValueNoise(sx + 31.7f, sy, sz - eps)) / (2.0f * eps);
    const float dN3dx = (EvaluateSimValueNoise(sx + eps, sy + 17.3f, sz) - EvaluateSimValueNoise(sx - eps, sy + 17.3f, sz)) / (2.0f * eps);
    const float dN3dy = (EvaluateSimValueNoise(sx, sy + eps + 17.3f, sz) - EvaluateSimValueNoise(sx, sy - eps + 17.3f, sz)) / (2.0f * eps);

    return { dN3dy - dN2dz, dN1dz - dN3dx, dN2dx - dN1dy };
}

struct GridAnchorSample
{
    std::array<float, 3> PositionMeters { 0.0f, 0.0f, 0.0f };
    std::array<float, 3> Normal         { 0.0f, 1.0f, 0.0f };
    float                LocalY         = 0.0f;
};

/// Procedural 3D Object Placer & Mograph Grid anchor evaluator (surfaces 0..16; 1:1 evalGridAnchor in shaders.js).
[[nodiscard]] GridAnchorSample EvaluateGridAnchor(
    const uint32_t idx,
    const uint32_t capacity,
    const ParticleUnifiedParameters& p) noexcept
{
    const uint32_t cols = std::max(2u, p.GridCols);
    const uint32_t rows = std::max(2u, p.GridRows);
    const uint32_t surf = p.GridSurface;
    const float spanX   = std::max(0.4f, p.BoxHalfMeters[0] > 0.05f ? p.BoxHalfMeters[0] : p.RadiusMeters);
    const float spanY   = std::max(0.4f, p.BoxHalfMeters[1] > 0.05f ? p.BoxHalfMeters[1] : p.RadiusMeters);
    const float spanZ   = std::max(0.4f, p.BoxHalfMeters[2] > 0.05f ? p.BoxHalfMeters[2] : p.RadiusMeters);
    const float R       = std::max(0.45f, p.RadiusMeters > 0.25f ? p.RadiusMeters : spanX);

    const uint32_t c = idx % cols;
    const uint32_t r = (idx / cols) % rows;
    const float u = (static_cast<float>(c) + 0.5f) / static_cast<float>(cols);
    const float v = (static_cast<float>(r) + 0.5f) / static_cast<float>(rows);
    const float fi = static_cast<float>(idx);
    const float fn = static_cast<float>(std::max(1u, capacity));

    GridAnchorSample out {};
    std::array<float, 3> local { 0.0f, 0.0f, 0.0f };
    std::array<float, 3> norm  { 0.0f, 1.0f, 0.0f };

    switch (surf)
    {
    case 1u: // Sphere Fibonacci lattice
    {
        const float y = 1.0f - (2.0f * (fi + 0.5f) / fn);
        const float rad = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float phi = fi * 2.39996323f;
        norm  = { std::cos(phi) * rad, y, std::sin(phi) * rad };
        local = { norm[0] * R, norm[1] * R, norm[2] * R };
        break;
    }
    case 2u: // Torus
    {
        const float a = u * kTwoPi;
        const float b = v * kTwoPi;
        const float tube = R * 0.36f;
        const float ring = R + tube * std::cos(b);
        local = { std::cos(a) * ring, tube * std::sin(b), std::sin(a) * ring };
        norm  = NormalizeVec3({ std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b) });
        break;
    }
    case 3u: // Cylinder
    {
        const float a = u * kTwoPi;
        local = { std::cos(a) * R, (v * 2.0f - 1.0f) * spanY, std::sin(a) * R };
        norm  = { std::cos(a), 0.0f, std::sin(a) };
        break;
    }
    case 4u: // Box surface
    {
        const uint32_t face = idx % 6u;
        const float s = u * 2.0f - 1.0f;
        const float t = v * 2.0f - 1.0f;
        if (face == 0u)      { local = { spanX, t * spanY, s * spanZ }; norm = { 1.0f, 0.0f, 0.0f }; }
        else if (face == 1u) { local = { -spanX, t * spanY, s * spanZ }; norm = { -1.0f, 0.0f, 0.0f }; }
        else if (face == 2u) { local = { s * spanX, spanY, t * spanZ }; norm = { 0.0f, 1.0f, 0.0f }; }
        else if (face == 3u) { local = { s * spanX, -spanY, t * spanZ }; norm = { 0.0f, -1.0f, 0.0f }; }
        else if (face == 4u) { local = { s * spanX, t * spanY, spanZ }; norm = { 0.0f, 0.0f, 1.0f }; }
        else                 { local = { s * spanX, t * spanY, -spanZ }; norm = { 0.0f, 0.0f, -1.0f }; }
        break;
    }
    case 5u: // Helix spiral
    {
        const float frac = fi / fn;
        const float a = frac * kTwoPi * 5.0f;
        local = { std::cos(a) * R, (frac * 2.0f - 1.0f) * spanY, std::sin(a) * R };
        norm  = NormalizeVec3({ std::cos(a), 0.25f, std::sin(a) });
        break;
    }
    case 6u: // Cone
    {
        const float a = u * kTwoPi;
        const float rad = R * (1.0f - v);
        local = { std::cos(a) * rad, (v * 2.0f - 1.0f) * spanY, std::sin(a) * rad };
        norm  = NormalizeVec3({ std::cos(a), 0.45f, std::sin(a) });
        break;
    }
    case 7u: // Dome / hemisphere
    {
        const float theta = u * kTwoPi;
        const float phi   = v * (kPi * 0.5f);
        norm  = { std::cos(theta) * std::sin(phi), std::cos(phi), std::sin(theta) * std::sin(phi) };
        local = { norm[0] * R, norm[1] * R, norm[2] * R };
        break;
    }
    case 8u: // Double-wave ribbon surface
    {
        const float lx = (u * 2.0f - 1.0f) * spanX;
        const float lz = (v * 2.0f - 1.0f) * spanZ;
        const float ly = std::sin(lx * 1.4f) * std::cos(lz * 1.4f) * spanY * 0.45f;
        local = { lx, ly, lz };
        norm  = NormalizeVec3({ -std::cos(lx * 1.4f) * 0.4f, 1.0f, std::sin(lz * 1.4f) * 0.4f });
        break;
    }
    case 0u: // Flat XZ grid (default)
    default:
    {
        if (surf >= 9u)
        {
            // Sculptural / procedural solid surfaces (9..16: Teapot, Bust, Hand+Orb, Trefoil, Mobius, Custom Solid)
            const float y = 1.0f - (2.0f * (fi + 0.5f) / fn);
            const float rad = std::sqrt(std::max(0.0f, 1.0f - y * y));
            const float phi = fi * 2.39996323f;
            const float mod = 1.0f + 0.22f * std::sin(3.0f * phi) * std::cos(2.0f * y);
            norm  = NormalizeVec3({ std::cos(phi) * rad, y, std::sin(phi) * rad });
            local = { norm[0] * R * mod, norm[1] * R * mod, norm[2] * R * mod };
        }
        else
        {
            local = { (u * 2.0f - 1.0f) * spanX, 0.0f, (v * 2.0f - 1.0f) * spanZ };
            norm  = { 0.0f, 1.0f, 0.0f };
        }
        break;
    }
    }

    // Apply SolidRotationDeg around Y then X
    const float ry = p.SolidRotationDeg[1] * (kPi / 180.0f);
    const float rx = p.SolidRotationDeg[0] * (kPi / 180.0f);
    const float cy = std::cos(ry), sy = std::sin(ry);
    const float cx = std::cos(rx), sx = std::sin(rx);
    auto rot = [&](const std::array<float, 3>& vIn) noexcept -> std::array<float, 3>
    {
        const float x1 = vIn[0] * cy + vIn[2] * sy;
        const float z1 = -vIn[0] * sy + vIn[2] * cy;
        const float y2 = vIn[1] * cx - z1 * sx;
        const float z2 = vIn[1] * sx + z1 * cx;
        return { x1, y2, z2 };
    };
    const std::array<float, 3> rPos  = rot(local);
    const std::array<float, 3> rNorm = NormalizeVec3(rot(norm));

    out.PositionMeters = {
        p.OriginMeters[0] + rPos[0],
        p.OriginMeters[1] + rPos[1],
        p.OriginMeters[2] + rPos[2]
    };
    out.Normal = rNorm;
    out.LocalY = local[1];
    return out;
}

[[nodiscard]] bool QueryIsRibbonPreset(const ParticleUnifiedParameters& p) noexcept
{
    if (p.Transition.Enabled)
    {
        return false;
    }
    return p.CurlMode == 3u || p.TrailMode > 0u || p.WebMode > 0u || p.DynMode > 0u ||
           p.MudSplashMode > 0u || p.BeadsMode > 0u || p.SeedHeadMode > 0u ||
           p.JellyMode > 0u || p.FlareMode > 0u || p.FireworkMode > 0u;
}

[[nodiscard]] uint32_t ResolveInitialSeedCount(const ParticleUnifiedParameters& p) noexcept
{
    const uint32_t cap = std::max(1u, p.Capacity);
    if (p.ArcMode >= 0 && p.ArcMode <= 3) return std::min(cap, p.ArcMode >= 2 ? 36u : (p.ArcMode == 1 ? 24u : 52u));
    if (p.Transition.Enabled) return std::min(cap, std::max(1u, p.BurstCount > 0u ? p.BurstCount : cap));
    if (p.SpriteShape == 15u || p.SpriteShape == 16u || p.SpriteShape == 17u)
    {
        return std::min(cap, std::max(1u, p.BurstCount > 0u ? p.BurstCount : (p.SpriteShape == 17u ? 6u : 1u)));
    }
    if (p.Species == 6u) return std::min(cap, 36u);
    if (p.Species == 3u || p.Species == 4u) return cap;
    if (p.FireworkMode > 0u || p.FlareMode > 0u || p.CrackMode > 0u || p.FerroMode > 0u ||
        p.BeadsMode > 0u || p.SeedHeadMode > 0u || p.JellyMode > 0u || p.GridMode > 0u ||
        p.WebMode > 0u || p.DynMode > 0u)
    {
        return cap;
    }
    if (p.MudSplashMode > 0u) return std::min(cap, 72u);
    if (p.BlackHole.Enabled || p.CurlMode > 0u) return std::min(cap, std::max(1u, static_cast<uint32_t>(cap * 45u / 100u)));
    if (p.BurstCount > 0u && (p.BurstAtOrigin || (p.RatePerSecond <= 0.0f && p.BurstEverySec <= 0.0f)))
    {
        return std::min(cap, p.BurstCount);
    }
    return std::min(cap, std::max(16u, static_cast<uint32_t>(p.RatePerSecond * 0.25f)));
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                              LIFECYCLE & INITIALIZATION
//------------------------------------------------------------------------------------------------------------------------

void ParticleUnifiedSimulator::Initialize(const ParticleUnifiedParameters& parameters, const uint32_t seedBase)
{
    Parameters = parameters;
    const uint32_t cap = std::max(1u, Parameters.Capacity);
    Particles.assign(cap, ParticleRecord {});
    RibbonRing.assign(static_cast<size_t>(cap) * kUnifiedRibbonSegmentLimit, ParticleRibbonSample {});
    RibbonCounts.assign(cap, 0u);
    GridRestAnchors.assign(cap, { 0.0f, 0.0f, 0.0f });
    GridRestNormals.assign(cap, { 0.0f, 1.0f, 0.0f });
    Reset(seedBase);
}

void ParticleUnifiedSimulator::UpdateParameters(const ParticleUnifiedParameters& parameters)
{
    const uint32_t oldCap  = Parameters.Capacity;
    const uint32_t oldMode = ResolvePackedExecutionMode(Parameters);
    Parameters = parameters;
    const uint32_t newCap  = std::max(1u, Parameters.Capacity);
    const uint32_t newMode = ResolvePackedExecutionMode(Parameters);
    if (newCap != oldCap || newMode != oldMode || Particles.size() != newCap)
    {
        Initialize(Parameters, SeedBase);
    }
}

void ParticleUnifiedSimulator::Reset(const uint32_t seedBase)
{
    SeedBase            = seedBase;
    SimTimeSeconds      = 0.0f;
    ReleaseAccumulator  = 0.0f;
    BurstAccumulator    = 0.0f;
    StepIndex           = 0u;
    RingHead            = 0u;
    LastReleaseCount    = 0u;
    FireworkBurstIndex  = 0u;
    CrackHitActive      = false;
    CrackHitTimeSec     = -1.0f;
    BallShieldReflected = false;

    for (ParticleRecord& rec : Particles)
    {
        rec = ParticleRecord {};
        rec.PosAge[3]  = 1.0e9f;
        rec.VelLife[3] = 0.0f;
        // Bounded-lifecycle redo: park below the world with transparent colour so a freshly reset
        // (not-yet-seeded) slot can never render at the origin.
        rec.PosAge[0]  = 0.0f;
        rec.PosAge[1]  = -10000.0f;
        rec.PosAge[2]  = 0.0f;
        rec.Colour     = { 0.0f, 0.0f, 0.0f, 0.0f };
    }
    std::fill(RibbonCounts.begin(), RibbonCounts.end(), 0u);
    SeedInitialParticles();
}

void ParticleUnifiedSimulator::LaunchBall(
    const std::array<float, 3>& originMeters,
    const std::array<float, 3>& targetMeters,
    const float throwSpeedMps) noexcept
{
    const std::array<float, 3> dir = NormalizeVec3({
        targetMeters[0] - originMeters[0],
        (targetMeters[1] - originMeters[1]) + 0.35f,
        targetMeters[2] - originMeters[2]
    }, { 0.0f, 0.0f, -1.0f });

    Ball.Active          = true;
    Ball.PositionMeters  = originMeters;
    Ball.ThrowSpeedMps   = std::max(1.0f, throwSpeedMps);
    Ball.VelocityMps     = { dir[0] * Ball.ThrowSpeedMps, dir[1] * Ball.ThrowSpeedMps, dir[2] * Ball.ThrowSpeedMps };
    BallShieldReflected  = false;
}

//------------------------------------------------------------------------------------------------------------------------
//                                               SEEDING & SLOT EVALUATORS
//------------------------------------------------------------------------------------------------------------------------

void ParticleUnifiedSimulator::SeedInitialParticles()
{
    const uint32_t count = ResolveInitialSeedCount(Parameters);
    if (count > 0u)
    {
        ReleaseParticleBatch(count);
    }
}

void ParticleUnifiedSimulator::EvaluateGridSlot(const uint32_t idx, const float ageSeconds)
{
    const uint32_t cap = static_cast<uint32_t>(Particles.size());
    const GridAnchorSample anchor = EvaluateGridAnchor(idx, cap, Parameters);
    GridRestAnchors[idx] = anchor.PositionMeters;
    GridRestNormals[idx] = anchor.Normal;

    const float freq     = std::max(0.15f, Parameters.CurlFreq);
    const float speed    = std::max(0.0f, Parameters.CurlAmp);
    const float contrast = std::max(0.45f, Parameters.GridContrast);
    const uint32_t effMode = Parameters.GridEffector;

    const std::array<float, 3>& pos = anchor.PositionMeters;
    const std::array<float, 3>& org = Parameters.OriginMeters;
    const float extSpan = std::max({ Parameters.RadiusMeters, Parameters.BoxHalfMeters[0], 1.0f });
    const float dx = (pos[0] - org[0]) * freq;
    const float dy = (pos[1] - org[1]) * freq;
    const float dz = (pos[2] - org[2]) * freq;

    float w = 0.02f;
    if (effMode == 0u)
    {
        const float tShift = SimTimeSeconds * speed;
        const float warp   = EvaluateSimValueNoise(dx * 0.78f, dy * 0.78f - tShift * 0.35f, dz * 0.78f + tShift * 0.25f) * 2.4f;
        const float waveA  = 0.5f + 0.5f * std::sin(dx * 1.35f + dy * 1.55f - tShift * 1.55f + warp);
        const float blot   = EvaluateSimValueNoise(dx * 1.18f + tShift * 0.42f, dy * 1.18f - tShift * 0.28f, dz * 1.18f + 2.3f);
        w = ClampF(waveA * 0.62f + blot * 0.58f - 0.14f, 0.0f, 1.0f);
    }
    else if (effMode == 1u)
    {
        const float ph0 = SimTimeSeconds * speed * 1.35f;
        const float ph1 = SimTimeSeconds * speed * 1.05f + 2.4f;
        const float orbR = extSpan * 0.68f;
        const float e0x = org[0] + std::cos(ph0) * orbR;
        const float e0y = org[1] + std::sin(ph0 * 1.3f) * orbR * 0.55f;
        const float e0z = org[2] + std::sin(ph0) * orbR;
        const float e1x = org[0] + std::cos(ph1) * orbR * 0.85f;
        const float e1y = org[1] + std::cos(ph1 * 0.9f) * orbR * 0.5f;
        const float e1z = org[2] + std::sin(ph1 * 1.2f) * orbR * 0.85f;
        const float radEff = std::max(0.55f, 1.15f / std::max(0.35f, freq));
        const float d0 = std::sqrt((pos[0] - e0x) * (pos[0] - e0x) + (pos[1] - e0y) * (pos[1] - e0y) + (pos[2] - e0z) * (pos[2] - e0z));
        const float d1 = std::sqrt((pos[0] - e1x) * (pos[0] - e1x) + (pos[1] - e1y) * (pos[1] - e1y) + (pos[2] - e1z) * (pos[2] - e1z));
        w = std::max(1.0f - SmoothStepF(radEff * 0.18f, radEff, d0), 1.0f - SmoothStepF(radEff * 0.18f, radEff, d1));
    }
    else if (effMode == 2u)
    {
        const float tS = SimTimeSeconds * speed * 0.45f;
        const float n0 = EvaluateSimValueNoise(dx * 1.15f + tS, dy * 1.15f - tS * 0.7f, dz * 1.15f + tS * 0.5f);
        const float n1 = EvaluateSimValueNoise(dx * 2.25f - tS * 1.3f, dy * 2.25f + tS * 0.4f, dz * 2.25f - tS * 0.8f);
        w = ClampF((n0 * 0.68f + n1 * 0.32f - 0.26f) * 1.65f, 0.0f, 1.0f);
    }
    else if (effMode == 3u)
    {
        const float dist = std::sqrt((pos[0] - org[0]) * (pos[0] - org[0]) + (pos[1] - org[1]) * (pos[1] - org[1]) + (pos[2] - org[2]) * (pos[2] - org[2]));
        const float ph = dist * freq * 3.6f - SimTimeSeconds * speed * 3.2f;
        w = ClampF(std::pow(std::max(0.0f, 0.5f + 0.5f * std::sin(ph)), 1.4f), 0.0f, 1.0f);
    }

    // Placeable Effectors A/B (SDF weight + 3D physical displacement, 1:1 shaders.js & SoftwarePreviewEngine.js)
    std::array<float, 3> outPos = pos;
    const bool effectorsLive = (effMode == 5u) || Parameters.EffectorBlend || Parameters.EffectorA.Enabled || Parameters.EffectorB.Enabled;
    if (effectorsLive)
    {
        const SimulationSpace::ForceFields::EffectorDisplacementResult disp =
            SimulationSpace::ForceFields::EvaluateDualEffectorDisplacement(
                Parameters.EffectorA,
                Parameters.EffectorB,
                pos,
                anchor.Normal,
                Parameters.GridMaxHeightM);
        if (effMode == 5u)
        {
            w = disp.Weight;
        }
        else if (Parameters.EffectorBlend || disp.Weight > 0.001f)
        {
            w = (w * 0.35f) * (1.0f - disp.Weight) + disp.Weight;
        }
        outPos = disp.DisplacedMeters;
    }

    if (Ball.Active && Ball.RadiusMeters > 0.04f)
    {
        const float bR = Ball.RadiusMeters + 0.85f / std::max(0.4f, freq);
        const float bd = std::sqrt(
            (pos[0] - Ball.PositionMeters[0]) * (pos[0] - Ball.PositionMeters[0]) +
            (pos[1] - Ball.PositionMeters[1]) * (pos[1] - Ball.PositionMeters[1]) +
            (pos[2] - Ball.PositionMeters[2]) * (pos[2] - Ball.PositionMeters[2]));
        const float bBoost = 1.0f - SmoothStepF(Ball.RadiusMeters * 0.35f, bR, bd);
        w = std::max(w, bBoost);
    }

    w = std::pow(ClampF(w, 0.0f, 1.0f), contrast);

    const float cellW   = std::max(0.008f, Parameters.SizeStartMeters * Parameters.SizeScale);
    const float minFrac = ClampF(Parameters.GridMinScale, 0.0f, 0.95f);
    const float maxH    = std::max(0.02f, Parameters.GridMaxHeightM);
    float latSize       = cellW * (minFrac + (1.0f + maxH * 0.45f - minFrac) * w);
    float cubeH         = 0.0f;
    if (Parameters.GridShape == 2u)
    {
        latSize = cellW;
        cubeH   = cellW * minFrac + (maxH - cellW * minFrac) * w;
    }
    else if (Parameters.GridShape == 1u)
    {
        cubeH = latSize;
    }
    else if (Parameters.GridShape == 6u)
    {
        if (anchor.LocalY > 0.28f)
        {
            latSize = cellW * (std::max(0.25f, minFrac * 1.6f) + (1.15f - std::max(0.25f, minFrac * 1.6f)) * w);
            cubeH   = cellW * 0.25f + (maxH * 0.58f + cellW * 0.20f) * w;
        }
        else
        {
            latSize = cellW * (minFrac + (1.38f - minFrac) * w);
            cubeH   = 0.0f;
        }
    }

    std::array<float, 4> col = EvaluateParticleAttributeColour(
        Parameters, w, outPos, { 0.0f, 0.0f, 0.0f }, SimTimeSeconds, 1.0e9f, latSize, static_cast<float>(idx));
    col[3] *= 0.45f + 0.55f * SmoothStepF(0.0f, 0.22f, w);

    ParticleRecord& rec = Particles[idx];
    rec.PosAge    = { outPos[0], outPos[1], outPos[2], ageSeconds };
    rec.VelLife   = { 0.0f, 0.0f, 0.0f, 1.0e9f };
    rec.Colour    = col;
    rec.Metrics   = { latSize, static_cast<float>(Parameters.GridShape), w, static_cast<float>(idx) };
    rec.Auxiliary = { anchor.Normal[0], anchor.Normal[1], anchor.Normal[2], cubeH };
}

void ParticleUnifiedSimulator::EvaluateFerroSlot(const uint32_t idx, const float ageSeconds)
{
    const uint32_t cap = static_cast<uint32_t>(Particles.size());
    const float fi = static_cast<float>(idx);
    const float fn = static_cast<float>(std::max(1u, cap));
    const float R  = std::max(0.45f, Parameters.RadiusMeters);

    const float magAngle = SimTimeSeconds * Parameters.FerroMagnetSpeed;
    const std::array<float, 3> magnetPos = Parameters.FerroMagnetFree
        ? Parameters.EffectorA.CentreMeters
        : std::array<float, 3> {
            Parameters.OriginMeters[0] + std::cos(magAngle) * R * 0.62f,
            Parameters.OriginMeters[1] + 0.65f,
            Parameters.OriginMeters[2] + std::sin(magAngle) * R * 0.62f
        };

    const float rNorm = std::sqrt((fi + 0.5f) / fn);
    const float theta = fi * 2.39996323f;
    const float bx    = Parameters.OriginMeters[0] + std::cos(theta) * rNorm * R;
    const float bz    = Parameters.OriginMeters[2] + std::sin(theta) * rNorm * R;
    const float dMag  = std::hypot(bx - magnetPos[0], bz - magnetPos[2]);
    const float field = std::exp(-dMag * dMag / std::max(0.25f, R * R * 0.32f));
    const float wave  = 0.5f + 0.5f * std::cos(bx * 8.5f + magAngle) * std::cos(bz * 8.5f - magAngle);
    const float spikeH = field * (0.18f + 0.82f * std::pow(wave, 2.0f)) * std::max(0.35f, Parameters.BoxHalfMeters[1]);

    ParticleRecord& rec = Particles[idx];
    rec.PosAge    = { bx, Parameters.OriginMeters[1] + spikeH, bz, ageSeconds };
    rec.VelLife   = { 0.0f, 0.0f, 0.0f, 1.0e9f };
    rec.Colour    = EvaluateParticleAttributeColour(Parameters, ClampF(spikeH, 0.0f, 1.0f), { bx, Parameters.OriginMeters[1] + spikeH, bz }, { 0.0f, 0.0f, 0.0f }, SimTimeSeconds, 1.0e9f, Parameters.SizeStartMeters, fi);
    rec.Metrics   = { Parameters.SizeStartMeters * Parameters.SizeScale * (0.5f + field), 0.0f, field, fi };
    rec.Auxiliary = { 0.0f, 1.0f, 0.0f, spikeH };
}

void ParticleUnifiedSimulator::EvaluateCrackSlot(const uint32_t idx, const float ageSeconds)
{
    const uint32_t cap  = static_cast<uint32_t>(Particles.size());
    const uint32_t side = static_cast<uint32_t>(std::max(8, static_cast<int>(std::lround(std::sqrt(std::max(64.0, static_cast<double>(cap) * 0.72))))));
    const float u = (static_cast<float>(idx % side) + 0.5f) / static_cast<float>(side) * 2.0f - 1.0f;
    const float v = (static_cast<float>((idx / side) % side) + 0.5f) / static_cast<float>(side) * 2.0f - 1.0f;
    const float span = std::max(1.2f, Parameters.RadiusMeters);
    const float px = Parameters.OriginMeters[0] + u * span;
    const float pz = Parameters.OriginMeters[2] + v * span;
    const float hitX = CrackHitActive ? CrackHitX : Parameters.OriginMeters[0];
    const float hitZ = CrackHitActive ? CrackHitZ : Parameters.OriginMeters[2];
    const float dist = std::hypot(px - hitX, pz - hitZ);
    const float elapsed = CrackHitActive ? std::max(0.0f, SimTimeSeconds - CrackHitTimeSec) : SimTimeSeconds;
    const float front = elapsed * std::max(0.5f, Parameters.CrackSpeed);
    const float cracked = SmoothStepF(front + 0.25f, front - 0.15f, dist);
    const float heave = cracked * Parameters.CrackDepth * std::exp(-dist * 0.45f);

    ParticleRecord& rec = Particles[idx];
    rec.PosAge    = { px, Parameters.OriginMeters[1] + heave, pz, ageSeconds };
    rec.VelLife   = { 0.0f, 0.0f, 0.0f, 1.0e9f };
    rec.Colour    = EvaluateParticleAttributeColour(Parameters, cracked, { px, Parameters.OriginMeters[1] + heave, pz }, { 0.0f, 0.0f, 0.0f }, elapsed, 1.0e9f, Parameters.SizeStartMeters, static_cast<float>(idx));
    rec.Metrics   = { Parameters.SizeStartMeters * Parameters.SizeScale, cracked, heave, static_cast<float>(idx) };
    rec.Auxiliary = { 0.0f, 1.0f, 0.0f, cracked };
}

void ParticleUnifiedSimulator::EvaluateStrandOrWebSlot(const uint32_t idx, const uint32_t packedMode, const float ageSeconds)
{
    const uint32_t cap = static_cast<uint32_t>(Particles.size());
    const float frac = static_cast<float>(idx) / static_cast<float>(std::max(1u, cap));
    const float angle = frac * kTwoPi * (packedMode == 4u ? static_cast<float>(Parameters.WebSpokes) : 4.0f);
    const float R = std::max(0.45f, Parameters.RadiusMeters);
    const float sway = std::sin(SimTimeSeconds * Parameters.DynWaveSpeed + frac * 12.0f) * 0.14f;
    const float px = Parameters.OriginMeters[0] + std::cos(angle) * R * (0.2f + 0.8f * frac) + sway;
    const float py = Parameters.OriginMeters[1] + Parameters.DynHeightM * (1.0f - frac * Parameters.DynSag);
    const float pz = Parameters.OriginMeters[2] + std::sin(angle) * R * (0.2f + 0.8f * frac);

    ParticleRecord& rec = Particles[idx];
    rec.PosAge    = { px, py, pz, ageSeconds };
    rec.VelLife   = { sway, 0.0f, 0.0f, 1.0e9f };
    rec.Colour    = EvaluateParticleAttributeColour(Parameters, frac, { px, py, pz }, { sway, 0.0f, 0.0f }, SimTimeSeconds, 1.0e9f, Parameters.SizeStartMeters, static_cast<float>(idx));
    rec.Metrics   = { Parameters.SizeStartMeters * Parameters.SizeScale, angle, 0.0f, static_cast<float>(idx) };
    rec.Auxiliary = { 0.0f, 1.0f, 0.0f, 0.0f };
    RecordRibbonTrail(idx, { px, py, pz }, rec.Metrics[0] * 0.34f);
}

void ParticleUnifiedSimulator::EvaluateFireworkOrFlareSlot(const uint32_t idx, const uint32_t packedMode, const float dt)
{
    ParticleRecord& rec = Particles[idx];
    if (rec.PosAge[3] >= rec.VelLife[3] || rec.VelLife[3] <= 0.01f)
    {
        uint32_t st = HashU32(idx * 2654435761u + StepIndex * 40503u + SeedBase);
        const float r0 = NextRandom(st);
        const float r1 = NextRandom(st);
        const float r2 = NextRandom(st);
        const float scale = std::max(0.5f, Parameters.FireworkScale);
        std::array<float, 3> burstVel {};
        if (packedMode == 23u)
        {
            const float z = 2.0f * r0 - 1.0f;
            const float a = kTwoPi * r1;
            const float rr = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const float spd = scale * (1.4f + 0.9f * r2);
            burstVel = { rr * std::cos(a) * spd, z * spd + 1.2f, rr * std::sin(a) * spd };
            rec.PosAge = { Parameters.OriginMeters[0], Parameters.OriginMeters[1] + 2.4f, Parameters.OriginMeters[2], 0.0f };
        }
        else
        {
            const float a = kTwoPi * r0;
            const float spd = Parameters.SpeedMinMps + (Parameters.SpeedMaxMps - Parameters.SpeedMinMps) * r1;
            burstVel = { std::cos(a) * spd * 0.65f, spd * 0.45f, std::sin(a) * spd * 0.65f };
            rec.PosAge = { Parameters.OriginMeters[0], Parameters.OriginMeters[1] + 1.8f, Parameters.OriginMeters[2], 0.0f };
        }
        const float life = Parameters.LifeMinSec + (Parameters.LifeMaxSec - Parameters.LifeMinSec) * r2;
        rec.VelLife = { burstVel[0], burstVel[1], burstVel[2], std::max(0.35f, life) };
        rec.Metrics = { Parameters.SizeStartMeters * Parameters.SizeScale, 0.0f, 0.0f, static_cast<float>(idx) };
        RibbonCounts[idx] = 0u;
    }

    const float dragDecay = std::exp(-std::max(0.0f, Parameters.Drag) * dt);
    rec.VelLife[0] *= dragDecay;
    rec.VelLife[1] = (rec.VelLife[1] - 9.81f * Parameters.Gravity * dt) * dragDecay;
    rec.VelLife[2] *= dragDecay;
    rec.PosAge[0] += rec.VelLife[0] * dt;
    rec.PosAge[1] += rec.VelLife[1] * dt;
    rec.PosAge[2] += rec.VelLife[2] * dt;
    rec.PosAge[3] += dt;

    const float lifeFrac = ClampF(rec.PosAge[3] / std::max(0.05f, rec.VelLife[3]), 0.0f, 1.0f);
    rec.Colour = EvaluateParticleAttributeColour(Parameters, lifeFrac, { rec.PosAge[0], rec.PosAge[1], rec.PosAge[2] }, { rec.VelLife[0], rec.VelLife[1], rec.VelLife[2] }, rec.PosAge[3], rec.VelLife[3], rec.Metrics[0], rec.Metrics[3]);
    RecordRibbonTrail(idx, { rec.PosAge[0], rec.PosAge[1], rec.PosAge[2] }, rec.Metrics[0] * 0.34f);
}

void ParticleUnifiedSimulator::ParkParticle(const uint32_t idx)
{
    if (idx >= Particles.size())
    {
        return;
    }
    ParticleRecord& rec = Particles[idx];
    const float life = rec.VelLife[3];
    rec.PosAge  = { 0.0f, -10000.0f, 0.0f, life }; // age >= lifetime: the shared dead predicate
    rec.VelLife = { 0.0f, 0.0f, 0.0f, life };
    rec.Colour  = { 0.0f, 0.0f, 0.0f, 0.0f };
    rec.Metrics[0] = 0.0f;
    if (idx < RibbonCounts.size())
    {
        RibbonCounts[idx] = 0u;
    }
}

void ParticleUnifiedSimulator::ReleaseParticleBatch(const uint32_t count)
{
    const uint32_t cap = static_cast<uint32_t>(Particles.size());
    if (cap == 0u || count == 0u)
    {
        return;
    }
    const uint32_t packedMode = ResolvePackedExecutionMode(Parameters);
    const bool useSlotIdx = (packedMode >= 4u && packedMode != 16u);
    const std::array<float, 3> dirNorm = NormalizeVec3(Parameters.Direction);
    const std::array<float, 3> upRef = (std::abs(dirNorm[1]) > 0.95f)
        ? std::array<float, 3> { 1.0f, 0.0f, 0.0f }
        : std::array<float, 3> { 0.0f, 1.0f, 0.0f };
    const std::array<float, 3> basisT = NormalizeVec3(CrossVec3(upRef, dirNorm));
    const std::array<float, 3> basisB = CrossVec3(dirNorm, basisT);

    // Bounded-lifecycle redo (ring allocation): spawn ONLY into slots that are dead at batch time.
    // Previous code wrote (RingHead + i) % cap blindly: when rate*lifetime approached capacity it
    // silently overwrote LIVE smoke (visible popping, lost trails), while genuinely dead slots sat
    // parked-but-reused-later at arbitrary times. Now the ring window [RingHead, RingHead+count) is
    // scanned and only its dead slots receive new particles; live slots in the window are skipped.
    // RingHead still advances by the full window size, so the GPU mirror (ParticleUnifiedCompute.slang,
    // which spawns exactly the dead slots in the same window) stays in lock-step with this CPU path.
    // Slot-indexed modes (grids/strands/fireworks) keep their positional semantics unchanged.
    std::vector<uint32_t> spawnSlots;
    spawnSlots.reserve(useSlotIdx ? count : std::min(count, cap));
    if (useSlotIdx)
    {
        for (uint32_t i = 0u; i < count; ++i)
        {
            spawnSlots.push_back(i % cap);
        }
    }
    else
    {
        const uint32_t window = std::min(count, cap);
        for (uint32_t n = 0u; n < window; ++n)
        {
            const uint32_t candidate = (RingHead + n) % cap;
            const ParticleRecord& existing = Particles[candidate];
            const bool isDead = (existing.PosAge[3] >= existing.VelLife[3]) || (existing.VelLife[3] <= 0.01f);
            if (isDead)
            {
                spawnSlots.push_back(candidate);
            }
        }
    }

    for (const uint32_t idx : spawnSlots)
    {
        if (packedMode == 13u) { EvaluateGridSlot(idx, 0.0f); continue; }
        if (packedMode == 17u) { EvaluateFerroSlot(idx, 0.0f); continue; }
        if (packedMode == 18u) { EvaluateCrackSlot(idx, 0.0f); continue; }
        if (packedMode == 4u || packedMode == 5u || (packedMode >= 6u && packedMode <= 15u && packedMode != 13u) ||
            packedMode == 19u || packedMode == 20u || packedMode == 21u)
        {
            EvaluateStrandOrWebSlot(idx, packedMode, 0.0f);
            continue;
        }
        if (packedMode == 22u || packedMode == 23u)
        {
            Particles[idx].VelLife[3] = 0.0f;
            EvaluateFireworkOrFlareSlot(idx, packedMode, 0.016f);
            continue;
        }

        uint32_t st = HashU32(idx * 2654435761u + SeedBase * 40503u + 12345u);
        const float r0 = NextRandom(st);
        const float r1 = NextRandom(st);
        const float r2 = NextRandom(st);
        const float r3 = NextRandom(st);
        const float r4 = NextRandom(st);
        const float r5 = NextRandom(st);
        const float r6 = NextRandom(st);

        std::array<float, 3> pos = Parameters.OriginMeters;
        if (Parameters.ReleaseShape == 1u)
        {
            const float z = 2.0f * r0 - 1.0f;
            const float a = kTwoPi * r1;
            const float s = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const float rr = Parameters.RadiusMeters * std::cbrt(r2);
            pos[0] += s * std::cos(a) * rr;
            pos[1] += z * rr;
            pos[2] += s * std::sin(a) * rr;
        }
        else if (Parameters.ReleaseShape == 2u)
        {
            const float a = kTwoPi * r0;
            const float rr = Parameters.RadiusMeters * std::sqrt(r1);
            pos[0] += std::cos(a) * rr;
            pos[2] += std::sin(a) * rr;
        }
        else if (Parameters.ReleaseShape == 3u || Parameters.ReleaseShape == 4u)
        {
            pos[0] += (r0 * 2.0f - 1.0f) * Parameters.BoxHalfMeters[0];
            pos[1] += (r1 * 2.0f - 1.0f) * Parameters.BoxHalfMeters[1];
            pos[2] += (r2 * 2.0f - 1.0f) * Parameters.BoxHalfMeters[2];
        }

        std::array<float, 3> vel { 0.0f, 0.0f, 0.0f };
        float life = Parameters.LifeMinSec + (Parameters.LifeMaxSec - Parameters.LifeMinSec) * r3;
        float seedOrSpecies = static_cast<float>(idx);

        if (Parameters.Species == 3u || Parameters.Species == 4u)
        {
            life = 1.0e9f;
            const float vScale = std::sqrt(12.0f * std::max(0.05f, Parameters.Temperature));
            vel = { (r4 - 0.5f) * vScale, (r5 - 0.5f) * vScale, (r6 - 0.5f) * vScale };
            if (Parameters.Species == 4u)
            {
                seedOrSpecies = (r3 < Parameters.FractionA) ? 0.0f : 1.0f;
            }
        }
        else
        {
            const float cosT = 1.0f - r4 * (1.0f - std::cos(Parameters.SpreadRadians));
            const float sinT = std::sqrt(std::max(0.0f, 1.0f - cosT * cosT));
            const float phi  = kTwoPi * r5;
            const float spd  = Parameters.SpeedMinMps + (Parameters.SpeedMaxMps - Parameters.SpeedMinMps) * r6;
            const float lx   = sinT * std::cos(phi);
            const float ly   = sinT * std::sin(phi);
            const float lz   = cosT;
            vel = {
                (basisT[0] * lx + basisB[0] * ly + dirNorm[0] * lz) * spd,
                (basisT[1] * lx + basisB[1] * ly + dirNorm[1] * lz) * spd,
                (basisT[2] * lx + basisB[2] * ly + dirNorm[2] * lz) * spd
            };
        }

        const float initSize = Parameters.SizeStartMeters * Parameters.SizeScale;
        ParticleRecord& rec = Particles[idx];
        rec.PosAge    = { pos[0], pos[1], pos[2], 0.0f };
        rec.VelLife   = { vel[0], vel[1], vel[2], std::max(0.05f, life) };
        rec.Colour    = EvaluateParticleAttributeColour(Parameters, 0.0f, pos, vel, 0.0f, life, initSize, seedOrSpecies);
        rec.Metrics   = { initSize, r0 * kTwoPi, (r1 - 0.5f) * 4.0f, seedOrSpecies };
        rec.Auxiliary = { 0.0f, 0.0f, 0.0f, 0.0f };
        RibbonCounts[idx] = 0u;
        if (QueryIsRibbonPreset(Parameters))
        {
            RecordRibbonTrail(idx, pos, initSize * 0.34f * ClampF(Parameters.StreakThin, 0.25f, 3.0f));
        }
    }

    if (!useSlotIdx)
    {
        RingHead = (RingHead + count) % cap;
    }
    SeedBase += count + 1u;
    LastReleaseCount = count;
}

void ParticleUnifiedSimulator::RecordRibbonTrail(
    const uint32_t idx,
    const std::array<float, 3>& posMeters,
    const float widthMeters)
{
    const size_t base = static_cast<size_t>(idx) * kUnifiedRibbonSegmentLimit;
    const uint32_t currentCount = RibbonCounts[idx];
    const uint32_t nextCount = std::min(currentCount + 1u, kUnifiedRibbonSegmentLimit);
    for (uint32_t s = nextCount - 1u; s > 0u; --s)
    {
        RibbonRing[base + s] = RibbonRing[base + s - 1u];
    }
    RibbonRing[base] = { posMeters, widthMeters };
    RibbonCounts[idx] = nextCount;
}

void ParticleUnifiedSimulator::StepInteractiveBall(const float dt)
{
    if (!Ball.Active || dt <= 0.0f)
    {
        return;
    }
    Ball.VelocityMps[1] -= Ball.GravityMps2 * dt;
    Ball.PositionMeters[0] += Ball.VelocityMps[0] * dt;
    Ball.PositionMeters[1] += Ball.VelocityMps[1] * dt;
    Ball.PositionMeters[2] += Ball.VelocityMps[2] * dt;

    // Floor bounce + trigger Voronoi Ground Fracture impact
    if (Ball.PositionMeters[1] < Ball.RadiusMeters)
    {
        Ball.PositionMeters[1] = Ball.RadiusMeters;
        if (Ball.VelocityMps[1] < -0.8f && Parameters.CrackMode > 0u)
        {
            CrackHitActive  = true;
            CrackHitX       = Ball.PositionMeters[0];
            CrackHitZ       = Ball.PositionMeters[2];
            CrackHitTimeSec = SimTimeSeconds;
        }
        Ball.VelocityMps[1] = std::abs(Ball.VelocityMps[1]) * Ball.Bounce;
        Ball.VelocityMps[0] *= 0.96f;
        Ball.VelocityMps[2] *= 0.96f;
    }

    // Energy Shield elastic reflection (SpriteShape == 16)
    if (Parameters.SpriteShape == 16u)
    {
        const float shieldR = std::max(0.5f, Parameters.EnvelopeRadiusM);
        const float dx = Ball.PositionMeters[0] - Parameters.OriginMeters[0];
        const float dy = Ball.PositionMeters[1] - Parameters.OriginMeters[1];
        const float dz = Ball.PositionMeters[2] - Parameters.OriginMeters[2];
        const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float minSep = shieldR + Ball.RadiusMeters;
        if (dist > 1.0e-4f && dist < minSep)
        {
            const float nx = dx / dist;
            const float ny = dy / dist;
            const float nz = dz / dist;
            const float vn = Ball.VelocityMps[0] * nx + Ball.VelocityMps[1] * ny + Ball.VelocityMps[2] * nz;
            if (vn < 0.0f)
            {
                const float refl = -(1.0f + std::max(0.55f, Ball.Bounce)) * vn;
                Ball.VelocityMps[0] += nx * refl;
                Ball.VelocityMps[1] += ny * refl;
                Ball.VelocityMps[2] += nz * refl;
                Ball.PositionMeters[0] = Parameters.OriginMeters[0] + nx * minSep;
                Ball.PositionMeters[1] = Parameters.OriginMeters[1] + ny * minSep;
                Ball.PositionMeters[2] = Parameters.OriginMeters[2] + nz * minSep;
                BallShieldReflected = true;
            }
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                    SIMULATION STEP
//------------------------------------------------------------------------------------------------------------------------

void ParticleUnifiedSimulator::Step(
    const float deltaSeconds,
    const SimulationSpace::ForceFields::AmbientWindParameters& ambientWind,
    const std::span<const SimulationSpace::ForceFields::PreparedBoundedForce> boundedForces)
{
    const uint32_t cap = static_cast<uint32_t>(Particles.size());
    if (cap == 0u)
    {
        return;
    }

    const uint32_t packedMode = ResolvePackedExecutionMode(Parameters);
    const float dt = std::max(0.0f, std::min(deltaSeconds, 0.05f));

    // Critical parity fix from commit 2eb7604e: Mograph/Grid (packedMode == 13) evaluates LIVE even when paused (dt == 0)!
    if (packedMode == 13u)
    {
        SimTimeSeconds += dt;
        if (dt > 0.0f)
        {
            StepInteractiveBall(dt);
            ++StepIndex;
        }
        for (uint32_t idx = 0u; idx < cap; ++idx)
        {
            EvaluateGridSlot(idx, SimTimeSeconds);
        }
        return;
    }

    if (dt <= 0.0f)
    {
        return;
    }

    SimTimeSeconds += dt;
    ++StepIndex;
    StepInteractiveBall(dt);

    if (packedMode == 17u)
    {
        for (uint32_t idx = 0u; idx < cap; ++idx) EvaluateFerroSlot(idx, SimTimeSeconds);
        return;
    }
    if (packedMode == 18u)
    {
        for (uint32_t idx = 0u; idx < cap; ++idx) EvaluateCrackSlot(idx, SimTimeSeconds);
        return;
    }
    if (packedMode == 4u || packedMode == 5u || (packedMode >= 6u && packedMode <= 15u) ||
        packedMode == 19u || packedMode == 20u || packedMode == 21u)
    {
        for (uint32_t idx = 0u; idx < cap; ++idx) EvaluateStrandOrWebSlot(idx, packedMode, SimTimeSeconds);
        return;
    }
    if (packedMode == 22u || packedMode == 23u)
    {
        for (uint32_t idx = 0u; idx < cap; ++idx) EvaluateFireworkOrFlareSlot(idx, packedMode, dt);
        return;
    }

    // Continuous + periodic burst spawning for ballistic / curl / ribbon / boid / mud modes
    LastReleaseCount = 0u;
    if (Parameters.Species != 3u && Parameters.Species != 4u)
    {
        if (Parameters.RatePerSecond > 0.0f)
        {
            ReleaseAccumulator += Parameters.RatePerSecond * dt;
            const uint32_t spawnN = static_cast<uint32_t>(std::floor(ReleaseAccumulator));
            if (spawnN > 0u)
            {
                ReleaseAccumulator -= static_cast<float>(spawnN);
                ReleaseParticleBatch(std::min(spawnN, cap));
            }
        }
        if (Parameters.BurstEverySec > 0.01f && Parameters.BurstCount > 0u)
        {
            BurstAccumulator += dt;
            if (BurstAccumulator >= Parameters.BurstEverySec)
            {
                BurstAccumulator -= Parameters.BurstEverySec;
                ReleaseParticleBatch(std::min(Parameters.BurstCount, cap));
            }
        }
    }

    const bool isRibbon = QueryIsRibbonPreset(Parameters);
    const float thin    = ClampF(Parameters.StreakThin, 0.25f, 3.0f);

    for (uint32_t idx = 0u; idx < cap; ++idx)
    {
        ParticleRecord& rec = Particles[idx];
        if (rec.PosAge[3] >= rec.VelLife[3])
        {
            continue;
        }

        std::array<float, 3> pos { rec.PosAge[0], rec.PosAge[1], rec.PosAge[2] };
        std::array<float, 3> vel { rec.VelLife[0], rec.VelLife[1], rec.VelLife[2] };

        // Evaluate Ambient Wind + all 17 Bounded Force Models + adapted Fluid forces
        const SimulationSpace::ForceFields::BoundedForceFieldSample ff =
            SimulationSpace::ForceFields::EvaluateBoundedForceField(ambientWind, boundedForces, pos, SimTimeSeconds, 0.5f);

        if (Parameters.WindCoupling > 0.0f)
        {
            const float k = ClampF(Parameters.WindCoupling * dt, 0.0f, 1.0f);
            vel[0] += (ff.AirStreamMps[0] - vel[0]) * k;
            vel[1] += (ff.AirStreamMps[1] - vel[1]) * k;
            vel[2] += (ff.AirStreamMps[2] - vel[2]) * k;
        }
        vel[0] += ff.AccelerationMps2[0] * dt;
        vel[1] += (ff.AccelerationMps2[1] - 9.81f * Parameters.Gravity + Parameters.Buoyancy) * dt;
        vel[2] += ff.AccelerationMps2[2] * dt;

        // Curl manifold / ribbon advection (curlMode 1..3)
        if (Parameters.CurlMode >= 1u && Parameters.CurlMode <= 3u)
        {
            const std::array<float, 3> curl = EvaluateCurlField(pos, std::max(0.15f, Parameters.CurlFreq), SimTimeSeconds, Parameters.CurlRate);
            vel[0] += curl[0] * Parameters.CurlAmp * dt;
            vel[1] += curl[1] * Parameters.CurlAmp * dt;
            vel[2] += curl[2] * Parameters.CurlAmp * dt;
        }

        // Boids centering pull (Species 6)
        if (Parameters.Species == 6u)
        {
            const float dx = Parameters.OriginMeters[0] - pos[0];
            const float dy = Parameters.OriginMeters[1] - pos[1];
            const float dz = Parameters.OriginMeters[2] - pos[2];
            const float d  = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (d > std::max(0.4f, Parameters.SwarmRadiusM))
            {
                vel[0] += (dx / d) * Parameters.BoidsCohere * 2.5f * dt;
                vel[1] += (dy / d) * Parameters.BoidsCohere * 2.5f * dt;
                vel[2] += (dz / d) * Parameters.BoidsCohere * 2.5f * dt;
            }
            const std::array<float, 3> vDir = NormalizeVec3(vel);
            vel = { vDir[0] * Parameters.BoidsSpeed, vDir[1] * Parameters.BoidsSpeed, vDir[2] * Parameters.BoidsSpeed };
        }

        // Drag + viscous damping
        const float dampDecay = std::exp(-(std::max(0.0f, Parameters.Drag) + ff.DampingRatePerSec) * dt);
        vel[0] *= dampDecay;
        vel[1] *= dampDecay;
        vel[2] *= dampDecay;

        // Interactive 3D Ball collision impulse
        if (Ball.Active && Ball.RadiusMeters > 0.04f)
        {
            const float dx = pos[0] - Ball.PositionMeters[0];
            const float dy = pos[1] - Ball.PositionMeters[1];
            const float dz = pos[2] - Ball.PositionMeters[2];
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const float hitR = Ball.RadiusMeters + rec.Metrics[0] * 0.5f;
            if (dist > 1.0e-4f && dist < hitR)
            {
                const float nx = dx / dist, ny = dy / dist, nz = dz / dist;
                pos[0] = Ball.PositionMeters[0] + nx * hitR;
                pos[1] = Ball.PositionMeters[1] + ny * hitR;
                pos[2] = Ball.PositionMeters[2] + nz * hitR;
                const float kick = 3.5f * Ball.ImpulseScale;
                vel[0] = vel[0] * 0.4f + Ball.VelocityMps[0] * 0.65f + nx * kick;
                vel[1] = vel[1] * 0.4f + Ball.VelocityMps[1] * 0.65f + ny * kick;
                vel[2] = vel[2] * 0.4f + Ball.VelocityMps[2] * 0.65f + nz * kick;
            }
        }

        // Integrate position + floor bounce
        pos[0] += vel[0] * dt;
        pos[1] += vel[1] * dt;
        pos[2] += vel[2] * dt;
        if (pos[1] < 0.0f && Parameters.Bounce > 0.0f)
        {
            pos[1] = 0.0f;
            vel[1] = std::abs(vel[1]) * Parameters.Bounce;
            vel[0] *= 0.88f;
            vel[2] *= 0.88f;
        }

        rec.PosAge[0] = pos[0];
        rec.PosAge[1] = pos[1];
        rec.PosAge[2] = pos[2];
        rec.PosAge[3] += dt;
        rec.VelLife[0] = vel[0];
        rec.VelLife[1] = vel[1];
        rec.VelLife[2] = vel[2];

        const float lifeFrac = ClampF(rec.PosAge[3] / std::max(0.05f, rec.VelLife[3]), 0.0f, 1.0f);
        const float curSize  = (Parameters.SizeStartMeters + (Parameters.SizeEndMeters - Parameters.SizeStartMeters) * lifeFrac) * Parameters.SizeScale;
        rec.Metrics[0] = curSize;
        rec.Metrics[1] += rec.Metrics[2] * dt;
        rec.Colour = EvaluateParticleAttributeColour(
            Parameters, lifeFrac, pos, vel, rec.PosAge[3], rec.VelLife[3], curSize, rec.Metrics[3], rec.Metrics[1], { 0.0f, 3.0f, 8.0f }, SimTimeSeconds);

        if (isRibbon)
        {
            RecordRibbonTrail(idx, pos, curSize * 0.34f * thin);
        }

        // Bounded-lifecycle redo: the death transition. Previous code left the record at its final
        // position/velocity/colour with age >= lifetime forever: skipped by the integrator, but still
        // exposed via QueryParticles() (and any consumer not checking age would draw ghost smoke).
        // Park it now, exactly once; ReleaseParticleBatch may recycle the slot for new smoke.
        if (rec.PosAge[3] >= rec.VelLife[3])
        {
            ParkParticle(idx);
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                              UNIFORM PACKING & QUERIES
//------------------------------------------------------------------------------------------------------------------------

ParticleUnifiedUniformBlock ParticleUnifiedSimulator::BuildGpuUniformBlock(const float deltaSeconds) const noexcept
{
    ParticleRuntimeStepInputs inputs {};
    inputs.OriginMeters     = Parameters.OriginMeters;
    inputs.DeltaSeconds     = deltaSeconds;
    inputs.SimTimeSeconds   = SimTimeSeconds;
    inputs.StepIndex        = StepIndex;
    inputs.Capacity         = static_cast<uint32_t>(Particles.size());
    inputs.ReleaseCount     = LastReleaseCount;
    inputs.RingHead         = RingHead;
    inputs.SeedBase         = SeedBase;
    inputs.FireworkBurstIdx = FireworkBurstIndex;
    inputs.FireworkBurstX   = Parameters.OriginMeters[0];
    inputs.FireworkBurstZ   = Parameters.OriginMeters[2];
    inputs.CrackHitActive   = CrackHitActive;
    inputs.CrackHitX        = CrackHitX;
    inputs.CrackHitZ        = CrackHitZ;
    inputs.CrackHitTimeSec  = CrackHitTimeSec;
    return PackUnifiedParticleUniforms(Parameters, inputs);
}

ParticleGlobalUniformBlock ParticleUnifiedSimulator::BuildGlobalUniformBlock(
    const std::array<float, 3>& cameraPositionMeters,
    const float deltaSeconds) const noexcept
{
    ParticleGlobalUniformBlock g {};
    g.CamPos         = { cameraPositionMeters[0], cameraPositionMeters[1], cameraPositionMeters[2], 1.0f };
    g.Timing         = { SimTimeSeconds, deltaSeconds, static_cast<float>(StepIndex), 0.0f };
    g.BallPosRadius  = { Ball.PositionMeters[0], Ball.PositionMeters[1], Ball.PositionMeters[2], Ball.Active ? Ball.RadiusMeters : 0.0f };
    g.BallVelImpulse = { Ball.VelocityMps[0], Ball.VelocityMps[1], Ball.VelocityMps[2], Ball.ImpulseScale };
    return g;
}

std::span<const ParticleRibbonSample> ParticleUnifiedSimulator::QueryRibbonHistory(const uint32_t particleIndex) const noexcept
{
    if (particleIndex >= RibbonCounts.size())
    {
        return {};
    }
    const size_t base = static_cast<size_t>(particleIndex) * kUnifiedRibbonSegmentLimit;
    return std::span<const ParticleRibbonSample>(RibbonRing.data() + base, RibbonCounts[particleIndex]);
}

ParticleSimulationSummary ParticleUnifiedSimulator::QuerySummary() const noexcept
{
    ParticleSimulationSummary s {};
    s.Capacity             = static_cast<uint32_t>(Particles.size());
    s.PackedExecutionMode  = ResolvePackedExecutionMode(Parameters);
    s.CrackImpactTriggered = CrackHitActive;
    s.BallShieldReflected  = BallShieldReflected;
    s.BokehHeadRadiusMeters = EvaluateBokehHeadRadius(
        Parameters.SizeStartMeters, Parameters.SizeScale, Parameters.StreakThin, Parameters.HeadScale);

    double speedSum = 0.0;
    for (size_t i = 0u; i < Particles.size(); ++i)
    {
        const ParticleRecord& rec = Particles[i];
        if (rec.PosAge[3] < rec.VelLife[3])
        {
            ++s.ActiveCount;
            speedSum += std::sqrt(
                static_cast<double>(rec.VelLife[0]) * rec.VelLife[0] +
                static_cast<double>(rec.VelLife[1]) * rec.VelLife[1] +
                static_cast<double>(rec.VelLife[2]) * rec.VelLife[2]);
            if (s.PackedExecutionMode == 13u && i < GridRestAnchors.size())
            {
                const float dx = rec.PosAge[0] - GridRestAnchors[i][0];
                const float dy = rec.PosAge[1] - GridRestAnchors[i][1];
                const float dz = rec.PosAge[2] - GridRestAnchors[i][2];
                const float d  = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d > 1.0e-4f)
                {
                    ++s.DisplacedGridCount;
                    s.MaxEffectorDispMeters = std::max(s.MaxEffectorDispMeters, d);
                }
            }
        }
    }
    s.MeanSpeedMps = (s.ActiveCount > 0u) ? static_cast<float>(speedSum / static_cast<double>(s.ActiveCount)) : 0.0f;
    return s;
}

} // namespace Frontier::ParticleSpace
