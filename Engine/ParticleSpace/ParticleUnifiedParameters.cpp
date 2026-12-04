/*============================================================================================================================================
                                                     PARTICLEUNIFIEDPARAMETERS.CPP
============================================================================================================================================*/
// 🧩 Complete 1:1 C++20 implementation of ParticleUnifiedParameters, ColourRamp, Uniform Packing (PE.fillSys), and 102-preset TOML loader
// Reference: Experimental/FluidEditor/Engine/ParticleCore/{presets.js, engine.js, shaders.js}

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/ParticleSpace/ParticleUnifiedParameters.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Frontier::ParticleSpace
{
namespace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                  INTERNAL MATH HELPERS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr float kPiFloat    = 3.14159265358979323846f;
inline constexpr float kTwoPiFloat = 6.28318530717958647692f;

[[nodiscard]] inline float ClampFloat(const float v, const float lo, const float hi) noexcept
{
    return std::min(hi, std::max(lo, v));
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

[[nodiscard]] inline float HashSeedK(const float seed, const uint32_t k) noexcept
{
    const uint32_t s = static_cast<uint32_t>(std::floor(std::max(0.0f, seed)));
    const uint32_t h = HashU32(s * 31u + k * 977u + 17u);
    return static_cast<float>(h & 0xffffffu) / 16777216.0f;
}

[[nodiscard]] inline float HashLattice3(const int32_t ix, const int32_t iy, const int32_t iz) noexcept
{
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u +
                 static_cast<uint32_t>(iy) * 668265263u +
                 static_cast<uint32_t>(iz) * 2147483647u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h = h ^ (h >> 16u);
    return static_cast<float>(h) / 4294967296.0f;
}

[[nodiscard]] float EvaluateRampValueNoise3D(const float x, const float y, const float z) noexcept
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

    const float c000 = HashLattice3(ix,     iy,     iz);
    const float c100 = HashLattice3(ix + 1, iy,     iz);
    const float c010 = HashLattice3(ix,     iy + 1, iz);
    const float c110 = HashLattice3(ix + 1, iy + 1, iz);
    const float c001 = HashLattice3(ix,     iy,     iz + 1);
    const float c101 = HashLattice3(ix + 1, iy,     iz + 1);
    const float c011 = HashLattice3(ix,     iy + 1, iz + 1);
    const float c111 = HashLattice3(ix + 1, iy + 1, iz + 1);

    const float x00 = c000 + (c100 - c000) * ux;
    const float x10 = c010 + (c110 - c010) * ux;
    const float x01 = c001 + (c101 - c001) * ux;
    const float x11 = c011 + (c111 - c011) * ux;
    const float y0  = x00 + (x10 - x00) * uy;
    const float y1  = x01 + (x11 - x01) * uy;
    return y0 + (y1 - y0) * uz;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                  TOML PARSING HELPERS
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] std::string_view TrimView(std::string_view text) noexcept
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
    {
        text.remove_prefix(1u);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
    {
        text.remove_suffix(1u);
    }
    return text;
}

[[nodiscard]] std::string UnquoteTomlString(std::string_view raw)
{
    raw = TrimView(raw);
    if (raw.size() >= 2u && raw.front() == '"' && raw.back() == '"')
    {
        raw = raw.substr(1u, raw.size() - 2u);
    }
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0u; i < raw.size(); ++i)
    {
        if (raw[i] == '\\' && i + 1u < raw.size())
        {
            const char next = raw[++i];
            if (next == 'n') out.push_back('\n');
            else if (next == 't') out.push_back('\t');
            else out.push_back(next);
        }
        else
        {
            out.push_back(raw[i]);
        }
    }
    return out;
}

[[nodiscard]] bool ParseBoolToken(std::string_view raw) noexcept
{
    raw = TrimView(raw);
    return raw == "true" || raw == "1";
}

[[nodiscard]] float ParseFloatToken(std::string_view raw, const float fallback = 0.0f) noexcept
{
    raw = TrimView(raw);
    if (raw.empty())
    {
        return fallback;
    }
    std::string tmp(raw);
    char* endPtr = nullptr;
    const float parsed = std::strtof(tmp.c_str(), &endPtr);
    return (endPtr != tmp.c_str()) ? parsed : fallback;
}

[[nodiscard]] int32_t ParseIntToken(std::string_view raw, const int32_t fallback = 0) noexcept
{
    raw = TrimView(raw);
    if (raw.empty())
    {
        return fallback;
    }
    std::string tmp(raw);
    char* endPtr = nullptr;
    const long parsed = std::strtol(tmp.c_str(), &endPtr, 10);
    return (endPtr != tmp.c_str()) ? static_cast<int32_t>(parsed) : fallback;
}

[[nodiscard]] std::vector<float> ParseFloatArray(std::string_view raw)
{
    std::vector<float> result;
    raw = TrimView(raw);
    if (raw.size() >= 2u && raw.front() == '[' && raw.back() == ']')
    {
        raw = raw.substr(1u, raw.size() - 2u);
    }
    size_t pos = 0u;
    while (pos < raw.size())
    {
        const size_t comma = raw.find(',', pos);
        const std::string_view part = (comma == std::string_view::npos)
            ? raw.substr(pos)
            : raw.substr(pos, comma - pos);
        const std::string_view trimmed = TrimView(part);
        if (!trimmed.empty())
        {
            result.push_back(ParseFloatToken(trimmed, 0.0f));
        }
        if (comma == std::string_view::npos)
        {
            break;
        }
        pos = comma + 1u;
    }
    return result;
}

void AssignVec3(std::array<float, 3>& target, const std::vector<float>& parsed) noexcept
{
    if (parsed.size() >= 3u)
    {
        target = { parsed[0], parsed[1], parsed[2] };
    }
    else if (parsed.size() == 1u)
    {
        target = { parsed[0], parsed[0], parsed[0] };
    }
}

void AssignVec4(std::array<float, 4>& target, const std::vector<float>& parsed) noexcept
{
    if (parsed.size() >= 4u)
    {
        target = { parsed[0], parsed[1], parsed[2], parsed[3] };
    }
    else if (parsed.size() == 3u)
    {
        target = { parsed[0], parsed[1], parsed[2], 1.0f };
    }
}

[[nodiscard]] ParticleColourDriverOrdinal ParseColourDriver(std::string_view name) noexcept
{
    if (name == "age")        return ParticleColourDriverOrdinal::AgeFraction;
    if (name == "ageSec")     return ParticleColourDriverOrdinal::AgeSeconds;
    if (name == "speed")      return ParticleColourDriverOrdinal::Speed;
    if (name == "velY")       return ParticleColourDriverOrdinal::VerticalVel;
    if (name == "azimuth")    return ParticleColourDriverOrdinal::Azimuth;
    if (name == "velAzimuth") return ParticleColourDriverOrdinal::HeadingAngle;
    if (name == "distOrigin") return ParticleColourDriverOrdinal::Distance;
    if (name == "height")     return ParticleColourDriverOrdinal::Height;
    if (name == "noise3")     return ParticleColourDriverOrdinal::Noise3D;
    if (name == "seed")       return ParticleColourDriverOrdinal::Seed;
    if (name == "angle")      return ParticleColourDriverOrdinal::SpinAngle;
    if (name == "camDist")    return ParticleColourDriverOrdinal::CameraDist;
    if (name == "size")       return ParticleColourDriverOrdinal::Size;
    if (name == "life")       return ParticleColourDriverOrdinal::Lifetime;
    return ParticleColourDriverOrdinal::ModeDefault;
}

[[nodiscard]] ParticleColourWrapOrdinal ParseColourWrap(std::string_view name) noexcept
{
    if (name == "repeat") return ParticleColourWrapOrdinal::Repeat;
    if (name == "mirror") return ParticleColourWrapOrdinal::Mirror;
    return ParticleColourWrapOrdinal::Clamp;
}

[[nodiscard]] ParticleColourInterpOrdinal ParseColourInterp(std::string_view name) noexcept
{
    if (name == "smooth")  return ParticleColourInterpOrdinal::Smooth;
    if (name == "stepped") return ParticleColourInterpOrdinal::Stepped;
    return ParticleColourInterpOrdinal::Linear;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                           COLOUR RAMP, SIZING & UNIFORM PACKING
//------------------------------------------------------------------------------------------------------------------------

ParticleUnifiedParameters ConstructDefaultUnifiedParameters() noexcept
{
    ParticleUnifiedParameters p {};
    p.ColourRamp.StopCount = 2u;
    p.ColourRamp.Stops[0]  = { 0.0f, p.ColourA };
    p.ColourRamp.Stops[1]  = { 1.0f, p.ColourB };
    p.EffectorA.Enabled      = false;
    p.EffectorA.Shape        = SimulationSpace::ForceFields::EffectorVolumeShapeOrdinal::Sphere;
    p.EffectorA.CentreMeters = { 0.0f, 1.5f, 0.0f };
    p.EffectorA.SizeMeters   = 0.0f;
    p.EffectorB.Enabled      = false;
    p.EffectorB.Shape        = SimulationSpace::ForceFields::EffectorVolumeShapeOrdinal::Sphere;
    p.EffectorB.CentreMeters = { 2.5f, 1.5f, 0.0f };
    p.EffectorB.SizeMeters   = 0.0f;
    return p;
}

std::array<float, 4> EvaluateParticleColourRamp(
    const ParticleColourRamp& ramp,
    const float normalizedCoordinate) noexcept
{
    const uint32_t count = std::min(ramp.StopCount, kMaximumRampStops);
    if (count == 0u)
    {
        return { 1.0f, 1.0f, 1.0f, 1.0f };
    }
    if (count == 1u)
    {
        return ramp.Stops[0].LinearRgba;
    }

    const float rep = std::max(0.05f, ramp.Repeat);
    const float u   = normalizedCoordinate * rep + ramp.Phase;
    float t = 0.0f;
    if (ramp.Wrap == ParticleColourWrapOrdinal::Repeat)
    {
        t = u - std::floor(u);
    }
    else if (ramp.Wrap == ParticleColourWrapOrdinal::Mirror)
    {
        const float m2 = u - 2.0f * std::floor(u * 0.5f);
        t = (m2 <= 1.0f) ? m2 : (2.0f - m2);
    }
    else
    {
        t = ClampFloat(u, 0.0f, 1.0f);
    }

    if (t <= ramp.Stops[0].Position)
    {
        return ramp.Stops[0].LinearRgba;
    }
    const uint32_t last = count - 1u;
    if (t >= ramp.Stops[last].Position)
    {
        return ramp.Stops[last].LinearRgba;
    }

    uint32_t lo = 0u;
    uint32_t hi = last;
    while (lo + 1u < hi)
    {
        const uint32_t mid = (lo + hi) >> 1u;
        if (ramp.Stops[mid].Position <= t)
        {
            lo = mid;
        }
        else
        {
            hi = mid;
        }
    }

    const ParticleColourStop& a = ramp.Stops[lo];
    const ParticleColourStop& b = ramp.Stops[lo + 1u];
    float frac = ClampFloat((t - a.Position) / std::max(1.0e-5f, b.Position - a.Position), 0.0f, 1.0f);
    if (ramp.Interp == ParticleColourInterpOrdinal::Smooth)
    {
        frac = frac * frac * (3.0f - 2.0f * frac);
    }
    else if (ramp.Interp == ParticleColourInterpOrdinal::Stepped)
    {
        frac = 0.0f;
    }

    return {
        a.LinearRgba[0] + (b.LinearRgba[0] - a.LinearRgba[0]) * frac,
        a.LinearRgba[1] + (b.LinearRgba[1] - a.LinearRgba[1]) * frac,
        a.LinearRgba[2] + (b.LinearRgba[2] - a.LinearRgba[2]) * frac,
        a.LinearRgba[3] + (b.LinearRgba[3] - a.LinearRgba[3]) * frac,
    };
}

std::array<float, 4> EvaluateParticleAttributeColour(
    const ParticleUnifiedParameters& params,
    const float defaultFactor,
    const std::array<float, 3>& worldPositionMeters,
    const std::array<float, 3>& velocityMps,
    const float ageSeconds,
    const float lifeSeconds,
    const float sizeMeters,
    const float seedReading,
    const float angleRadians,
    const std::array<float, 3>& cameraPositionMeters,
    const float simTimeSeconds) noexcept
{
    const ParticleColourRamp& ramp = params.ColourRamp;
    float scalar = defaultFactor;

    if (ramp.Driver != ParticleColourDriverOrdinal::ModeDefault)
    {
        const float lo       = ramp.MinRange;
        const float hi       = ramp.MaxRange;
        const float invSpan  = 1.0f / std::max(1.0e-4f, std::abs(hi - lo));
        const float signSpan = (hi >= lo) ? 1.0f : -1.0f;
        const std::array<float, 3>& org = params.OriginMeters;

        float raw = defaultFactor;
        switch (ramp.Driver)
        {
        case ParticleColourDriverOrdinal::AgeFraction:
            raw = ageSeconds / ((lifeSeconds > 1.0e6f) ? 3.0f : std::max(0.05f, lifeSeconds));
            break;
        case ParticleColourDriverOrdinal::AgeSeconds:
            raw = ageSeconds;
            break;
        case ParticleColourDriverOrdinal::Speed:
            raw = std::sqrt(velocityMps[0] * velocityMps[0] + velocityMps[1] * velocityMps[1] + velocityMps[2] * velocityMps[2]);
            break;
        case ParticleColourDriverOrdinal::VerticalVel:
            raw = velocityMps[1];
            break;
        case ParticleColourDriverOrdinal::Azimuth:
            raw = (std::atan2(worldPositionMeters[2] - org[2], worldPositionMeters[0] - org[0]) + kPiFloat) / kTwoPiFloat;
            break;
        case ParticleColourDriverOrdinal::HeadingAngle:
            raw = (std::atan2(velocityMps[2], velocityMps[0]) + kPiFloat) / kTwoPiFloat;
            break;
        case ParticleColourDriverOrdinal::Distance:
        {
            const float dx = worldPositionMeters[0] - org[0];
            const float dy = worldPositionMeters[1] - org[1];
            const float dz = worldPositionMeters[2] - org[2];
            raw = std::sqrt(dx * dx + dy * dy + dz * dz);
            break;
        }
        case ParticleColourDriverOrdinal::Height:
            raw = worldPositionMeters[1];
            break;
        case ParticleColourDriverOrdinal::Noise3D:
        {
            const float fq = std::max(0.25f, params.CurlFreq);
            raw = EvaluateRampValueNoise3D(
                worldPositionMeters[0] * fq,
                worldPositionMeters[1] * fq + simTimeSeconds * 0.18f,
                worldPositionMeters[2] * fq);
            break;
        }
        case ParticleColourDriverOrdinal::Seed:
            raw = HashSeedK(seedReading, 99u);
            break;
        case ParticleColourDriverOrdinal::SpinAngle:
        {
            const float an = angleRadians / kTwoPiFloat;
            raw = an - std::floor(an);
            break;
        }
        case ParticleColourDriverOrdinal::CameraDist:
        {
            const float dx = worldPositionMeters[0] - cameraPositionMeters[0];
            const float dy = worldPositionMeters[1] - cameraPositionMeters[1];
            const float dz = worldPositionMeters[2] - cameraPositionMeters[2];
            raw = std::sqrt(dx * dx + dy * dy + dz * dz);
            break;
        }
        case ParticleColourDriverOrdinal::Size:
            raw = sizeMeters;
            break;
        case ParticleColourDriverOrdinal::Lifetime:
            raw = (lifeSeconds > 1.0e6f) ? 3.0f : lifeSeconds;
            break;
        case ParticleColourDriverOrdinal::ModeDefault:
        default:
            break;
        }

        scalar = (raw - lo) * invSpan * signSpan;
        if (ramp.Wrap == ParticleColourWrapOrdinal::Clamp)
        {
            scalar = ClampFloat(scalar, 0.0f, 1.0f);
        }
    }

    return EvaluateParticleColourRamp(ramp, scalar);
}

float EvaluateBokehHeadRadius(
    const float particleSizeMeters,
    const float sizeScale,
    const float streakThin,
    const float headScale) noexcept
{
    // Exact 1:1 parity with FluidEditor shaders.js / SoftwarePreviewEngine.js:
    // ribbon half-width = size * sizeScale * 0.34 * streakThin; bokeh head radius hugs spline thickness cleanly.
    const float thin = ClampFloat(streakThin, 0.25f, 3.0f);
    const float ribbonHalfWidth = particleSizeMeters * sizeScale * 0.34f * thin;
    return std::max(0.008f, ribbonHalfWidth * 1.15f * std::max(0.1f, headScale));
}

uint32_t ResolvePackedExecutionMode(const ParticleUnifiedParameters& p) noexcept
{
    const bool arcActive   = (p.ArcMode >= 0 && p.ArcMode <= 3);
    const bool beamActive  = (p.BeamMode > 0u);
    const bool boidActive  = (p.Species == 6u);
    const bool transActive = (p.Species == 5u && p.Transition.Enabled);
    if (transActive || arcActive || beamActive || boidActive)
    {
        return 0u;
    }
    if (p.FireworkMode > 0u)  return 23u;
    if (p.FlareMode > 0u)     return 22u;
    if (p.CrackMode > 0u)     return 18u;
    if (p.FerroMode > 0u)     return 17u;
    if (p.MudSplashMode > 0u) return 16u;
    if (p.BeadsMode > 0u)     return 19u;
    if (p.SeedHeadMode > 0u)  return 20u;
    if (p.JellyMode > 0u)     return 21u;
    if (p.WebMode > 0u)       return 3u + std::min(p.WebMode, 2u);
    if (p.DynMode > 0u)
    {
        const uint32_t d = std::min(p.DynMode, 9u);
        return (d <= 7u) ? (5u + d) : (6u + d);
    }
    if (p.GridMode > 0u)      return 13u;
    return p.CurlMode;
}

ParticleUnifiedUniformBlock PackUnifiedParticleUniforms(
    const ParticleUnifiedParameters& p,
    const ParticleRuntimeStepInputs& o) noexcept
{
    ParticleUnifiedUniformBlock u {};
    const float dLen = std::max(1.0e-5f, std::sqrt(
        p.Direction[0] * p.Direction[0] +
        p.Direction[1] * p.Direction[1] +
        p.Direction[2] * p.Direction[2]));

    u.Origin = { o.OriginMeters[0], o.OriginMeters[1], o.OriginMeters[2], p.RadiusMeters };
    u.Dir    = { p.Direction[0] / dLen, p.Direction[1] / dLen, p.Direction[2] / dLen, p.SpreadRadians };
    u.Speed  = { p.SpeedMinMps, p.SpeedMaxMps, p.Drag, p.Gravity };
    u.Life   = { p.LifeMinSec, p.LifeMaxSec, p.SizeStartMeters, p.SizeEndMeters };

    const uint32_t stopCount = std::max(1u, std::min(p.ColourRamp.StopCount, kMaximumRampStops));
    u.ColA = p.ColourRamp.Stops[0].LinearRgba;
    u.ColB = p.ColourRamp.Stops[stopCount - 1u].LinearRgba;
    u.ColC = (stopCount >= 3u) ? p.ColourRamp.Stops[(stopCount - 1u) / 2u].LinearRgba : p.ColourC;

    u.Phys  = { o.DeltaSeconds, o.SimTimeSeconds, static_cast<float>(o.StepIndex), static_cast<float>(p.Species) };
    u.Phys2 = { p.WindCoupling, p.Bounce, p.Buoyancy, p.Flutter };
    u.Phys3 = { static_cast<float>(o.Capacity), static_cast<float>(p.ReleaseShape), p.FractionA, static_cast<float>(o.ReleaseCount) };
    u.Phys4 = { p.BoxHalfMeters[0], p.BoxHalfMeters[1], p.BoxHalfMeters[2], static_cast<float>(o.RingHead) };

    const bool arcActive   = (p.ArcMode >= 0 && p.ArcMode <= 3);
    const bool beamActive  = (p.BeamMode > 0u);
    const bool boidActive  = (p.Species == 6u);
    const bool transActive = (p.Species == 5u && p.Transition.Enabled);
    const uint32_t packedMode = ResolvePackedExecutionMode(p);

    const uint32_t fireworkMode = (!transActive && !arcActive && !beamActive && !boidActive) ? std::min(p.FireworkMode, 2u) : 0u;
    const uint32_t flareMode    = (!transActive && !arcActive && !beamActive && !boidActive && fireworkMode == 0u) ? std::min(p.FlareMode, 2u) : 0u;
    const uint32_t crackMode    = (packedMode == 18u) ? std::min(p.CrackMode, 2u) : 0u;
    const uint32_t ferroMode    = (packedMode == 17u) ? std::min(p.FerroMode, 2u) : 0u;
    const uint32_t mudMode      = (packedMode == 16u) ? std::min(p.MudSplashMode, 3u) : 0u;
    const uint32_t beadsMode    = (packedMode == 19u) ? std::min(p.BeadsMode, 3u) : 0u;
    const uint32_t seedHeadMode = (packedMode == 20u) ? std::min(p.SeedHeadMode, 2u) : 0u;
    const uint32_t jellyMode    = (packedMode == 21u) ? std::min(p.JellyMode, 2u) : 0u;
    const uint32_t webMode      = (packedMode == 4u || packedMode == 5u) ? std::min(p.WebMode, 2u) : 0u;
    const uint32_t dynMode      = (packedMode >= 6u && packedMode <= 15u && packedMode != 13u) ? std::min(p.DynMode, 9u) : 0u;
    const uint32_t gridMode     = (packedMode == 13u) ? std::min(p.GridMode, 2u) : 0u;
    const bool ribbonActive     = (packedMode == 3u);

    float packedRate = p.CurlRate;
    float packedFreq = p.CurlFreq;
    float packedAmp  = p.CurlAmp;
    if (fireworkMode > 0u)      { packedRate = p.BurstEverySec; packedFreq = p.FireworkScale; packedAmp = p.Gravity; }
    else if (flareMode > 0u)    { packedRate = p.BurstEverySec; packedFreq = p.Gravity;       packedAmp = p.Drag; }
    else if (jellyMode > 0u || seedHeadMode > 0u || beadsMode > 0u) { packedRate = p.DynStiff; }
    else if (crackMode > 0u)    { packedRate = p.CurlFreq;      packedFreq = p.CrackSpeed;    packedAmp = p.CrackDepth; }
    else if (ferroMode > 0u)    { packedRate = p.FerroMagnetSpeed; }
    else if (mudMode > 0u)      { packedRate = p.CarSpeedMps; }
    else if (webMode > 0u)      { packedRate = p.WebSpinRate; }
    else if (dynMode > 0u)      { packedRate = p.DynStiff; }
    else if (gridMode > 0u)     { packedRate = p.GridContrast; }

    u.Mol = { static_cast<float>(packedMode), packedFreq, packedAmp, packedRate };
    const float preseed = o.PreseedCurtain ? 1.0f : 0.0f;

    if (transActive)
    {
        const float waveId = (p.Transition.Wave == "melt") ? 1.0f : ((p.Transition.Wave == "glitch") ? 2.0f : 0.0f);
        u.Mol2 = { waveId, (p.Transition.After == "butterfly") ? 1.0f : 0.0f, static_cast<float>(p.Transition.Assemble), p.Transition.Fragment ? 1.0f : 0.0f };
        u.Mol3 = { p.Transition.HoldBase, p.Transition.HoldSpread, p.Transition.BurstShare, p.Transition.ChildLife };
    }
    else if (fireworkMode > 0u)
    {
        u.Mol2 = { static_cast<float>(fireworkMode), static_cast<float>(p.FireworkShape), static_cast<float>(o.FireworkBurstIdx), p.Drag };
        u.Mol3 = { p.WindCoupling, p.ShowSolidBacking ? 1.0f : 0.0f, o.FireworkBurstX, o.FireworkBurstZ };
    }
    else if (flareMode > 0u)
    {
        u.Mol2 = { static_cast<float>(flareMode), static_cast<float>(p.BurstCount), p.Buoyancy, p.Bounce };
        u.Mol3 = { p.WindCoupling, p.ShowSolidBacking ? 1.0f : 0.0f, 0.0f, preseed };
    }
    else if (jellyMode > 0u)
    {
        u.Mol2 = { static_cast<float>(jellyMode), p.RadiusMeters, p.DynSag, p.DynWaveSpeed };
        u.Mol3 = { p.DynTearThresh, p.Bounce, p.WindCoupling, preseed };
    }
    else if (seedHeadMode > 0u)
    {
        u.Mol2 = { static_cast<float>(seedHeadMode), static_cast<float>(p.DynRows), p.DynHeightM, p.RadiusMeters };
        u.Mol3 = { p.DynTearThresh, p.DynWaveSpeed, p.WindCoupling, preseed };
    }
    else if (beadsMode > 0u)
    {
        u.Mol2 = { static_cast<float>(beadsMode), static_cast<float>(p.DynRows), p.DynHeightM, p.SizeStartMeters };
        u.Mol3 = { p.DynSag, p.DynWaveSpeed, p.DynTearThresh, preseed };
    }
    else if (crackMode > 0u)
    {
        const float gridSide = static_cast<float>(std::max(8, static_cast<int>(std::lround(std::sqrt(std::max(64.0, static_cast<double>(o.Capacity) * 0.72))))));
        u.Mol2 = { static_cast<float>(crackMode), gridSide, o.CrackHitActive ? o.CrackHitX : o.OriginMeters[0], o.CrackHitActive ? o.CrackHitZ : o.OriginMeters[2] };
        u.Mol3 = { o.CrackHitActive ? o.CrackHitTimeSec : -1.0f, p.ShowSolidBacking ? 1.0f : 0.0f, 0.0f, preseed };
    }
    else if (ferroMode > 0u)
    {
        u.Mol2 = { static_cast<float>(ferroMode), static_cast<float>(p.FerroSpikes), 1.0f, p.RadiusMeters };
        u.Mol3 = { p.BoxHalfMeters[1], p.StreakThin, 0.0f, preseed };
    }
    else if (mudMode > 0u)
    {
        u.Mol2 = { static_cast<float>(mudMode), p.CarTrackRadiusM, p.ShowSolidBacking ? 1.0f : 0.0f, p.SizeScale };
        u.Mol3 = { p.Bounce, p.RadiusMeters, o.CrackHitActive ? o.CrackHitX : o.OriginMeters[0], preseed };
    }
    else if (webMode > 0u)
    {
        u.Mol2 = { static_cast<float>(p.WebSpokes), static_cast<float>(p.WebRings), p.WebSag, p.WebDew };
        u.Mol3 = { p.DynTearThresh, 0.0f, 0.0f, preseed };
    }
    else if (dynMode > 0u)
    {
        u.Mol2 = { static_cast<float>(p.DynRows), p.DynHeightM, p.DynSag, static_cast<float>(p.DynSub) };
        u.Mol3 = { p.DynTearThresh, p.DynWaveSpeed, static_cast<float>(p.LeafMode), preseed };
    }
    else if (gridMode > 0u)
    {
        u.Mol2 = { static_cast<float>(p.GridSurface), static_cast<float>(p.GridShape), static_cast<float>(p.GridCols), static_cast<float>(p.GridRows) };
        u.Mol3 = { static_cast<float>(p.GridEffector), p.GridMinScale, p.GridMaxHeightM, preseed };
    }
    else if (ribbonActive)
    {
        u.Mol2 = { p.EnvelopeRadiusM, p.StreakThin, static_cast<float>(p.SurfaceSolid), static_cast<float>(p.PulseMode) };
        u.Mol3 = { static_cast<float>(p.PulseAxis), p.PulseSpeed, p.PulseWidth, preseed };
    }
    else if (arcActive || beamActive)
    {
        u.Mol2 = { p.EnvelopeRadiusM, static_cast<float>(p.TrailMode), beamActive ? p.BeamWidthM : 0.0f, p.TargetRadiusM };
        u.Mol3 = { p.TargetPosMeters[0], p.TargetPosMeters[1], p.TargetPosMeters[2], preseed };
    }
    else if (boidActive)
    {
        u.Mol2 = { p.BoidsSeparate, static_cast<float>(p.TrailMode), p.BoidsCohere, p.BoidsAlign };
        u.Mol3 = { p.SwarmRadiusM, p.BoidsSpeed, p.PulseHz, p.PulseDepth };
    }
    else
    {
        u.Mol2 = { p.EnvelopeRadiusM, static_cast<float>(p.TrailMode), static_cast<float>(p.ShieldForm), 0.0f };
        u.Mol3 = { static_cast<float>(p.ShieldMask), p.ShieldSpin, p.GlitchRate, preseed };
    }

    u.Release = { static_cast<float>(o.RingHead), static_cast<float>(o.SeedBase), static_cast<float>(p.SpriteShape), static_cast<float>(p.LeafMode) };
    u.Misc = {
        p.SizeScale,
        (gridMode > 0u) ? (p.GridBillboard > 0u ? 1.0f : 0.0f) : p.StreakThin,
        arcActive ? static_cast<float>(p.ArcMode + 1) : 0.0f,
        transActive ? p.Transition.RadiusSpan : (beamActive ? static_cast<float>(p.BeamMode) : 0.0f)
    };
    u.ColourCfg = {
        static_cast<float>(stopCount),
        static_cast<float>(static_cast<uint32_t>(p.ColourRamp.Driver)),
        p.ColourRamp.MinRange,
        p.ColourRamp.MaxRange
    };
    u.ColourCfg2 = {
        p.ColourRamp.Repeat,
        static_cast<float>(static_cast<uint32_t>(p.ColourRamp.Wrap)),
        p.ColourRamp.Phase,
        static_cast<float>(static_cast<uint32_t>(p.ColourRamp.Interp))
    };
    u.Extra0 = {
        static_cast<float>(std::clamp(p.DynSegs, 2u, 32u)),
        std::max(0.1f, p.HeadScale),
        (dynMode > 0u) ? (p.DynCurveDebug ? 1.0f : 0.0f) : static_cast<float>(std::min(p.HeadStyle, 3u)),
        (p.BlendMode == ParticleBlendModeOrdinal::Additive) ? 1.0f : 0.0f
    };

    if (ferroMode > 0u)
    {
        u.Extra1 = { p.EffectorA.CentreMeters[0], p.EffectorA.CentreMeters[1], p.EffectorA.CentreMeters[2], p.FerroMagnetFree ? 1.0f : 0.0f };
    }
    else
    {
        u.Extra1 = { p.EffectorA.CentreMeters[0], p.EffectorA.CentreMeters[1], p.EffectorA.CentreMeters[2], p.EffectorA.Enabled ? std::max(0.0f, p.EffectorA.SizeMeters) : 0.0f };
    }
    u.Extra2 = { p.EffectorB.CentreMeters[0], p.EffectorB.CentreMeters[1], p.EffectorB.CentreMeters[2], p.EffectorB.Enabled ? std::max(0.0f, p.EffectorB.SizeMeters) : 0.0f };
    u.Extra3 = {
        static_cast<float>(static_cast<uint32_t>(p.EffectorA.Shape)),
        static_cast<float>(static_cast<uint32_t>(p.EffectorB.Shape)),
        std::max(0.1f, p.DynAnemThick),
        p.EffectorBlend ? 1.0f : 0.0f
    };
    return u;
}

//------------------------------------------------------------------------------------------------------------------------
//                                              102-PRESET REGISTRY
//------------------------------------------------------------------------------------------------------------------------

bool ParticleUnifiedPresetRegistry::ParsePresetToml(
    const std::string_view tomlText,
    ParticleUnifiedPresetEntry& outEntry,
    std::string* outError) const
{
    outEntry = ParticleUnifiedPresetEntry {};
    outEntry.Parameters = ConstructDefaultUnifiedParameters();
    ParticleUnifiedParameters& p = outEntry.Parameters;

    std::string section;
    size_t lineStart = 0u;
    while (lineStart < tomlText.size())
    {
        size_t lineEnd = tomlText.find('\n', lineStart);
        if (lineEnd == std::string_view::npos)
        {
            lineEnd = tomlText.size();
        }
        std::string_view line = TrimView(tomlText.substr(lineStart, lineEnd - lineStart));
        lineStart = lineEnd + 1u;
        if (line.empty() || line.front() == '#')
        {
            continue;
        }
        if (line.front() == '[' && line.back() == ']')
        {
            section = std::string(TrimView(line.substr(1u, line.size() - 2u)));
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string_view::npos)
        {
            continue;
        }
        const std::string_view key = TrimView(line.substr(0u, eq));
        const std::string_view rhs = TrimView(line.substr(eq + 1u));

        if (section == "Preset")
        {
            if (key == "Order")         outEntry.Order    = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs)));
            else if (key == "Id")       outEntry.Id       = UnquoteTomlString(rhs);
            else if (key == "Name")     outEntry.Name     = UnquoteTomlString(rhs);
            else if (key == "Category") outEntry.Category = UnquoteTomlString(rhs);
            else if (key == "Group")    outEntry.Group    = UnquoteTomlString(rhs);
            else if (key == "Sublabel") outEntry.Sublabel = UnquoteTomlString(rhs);
            else if (key == "Summary")  outEntry.Summary  = UnquoteTomlString(rhs);
        }
        else if (section == "ColourRamp")
        {
            if (key == "StopCount")       p.ColourRamp.StopCount  = static_cast<uint32_t>(std::clamp(ParseIntToken(rhs, 2), 1, static_cast<int32_t>(kMaximumRampStops)));
            else if (key == "ByCode")     p.ColourRamp.Driver     = static_cast<ParticleColourDriverOrdinal>(std::clamp(ParseIntToken(rhs, 0), 0, 14));
            else if (key == "Min")        p.ColourRamp.MinRange   = ParseFloatToken(rhs, 0.0f);
            else if (key == "Max")        p.ColourRamp.MaxRange   = ParseFloatToken(rhs, 1.0f);
            else if (key == "Repeat")     p.ColourRamp.Repeat     = ParseFloatToken(rhs, 1.0f);
            else if (key == "WrapCode")   p.ColourRamp.Wrap       = static_cast<ParticleColourWrapOrdinal>(std::clamp(ParseIntToken(rhs, 0), 0, 2));
            else if (key == "Phase")      p.ColourRamp.Phase      = ParseFloatToken(rhs, 0.0f);
            else if (key == "InterpCode") p.ColourRamp.Interp     = static_cast<ParticleColourInterpOrdinal>(std::clamp(ParseIntToken(rhs, 0), 0, 2));
            else if (key == "Positions")
            {
                const std::vector<float> pos = ParseFloatArray(rhs);
                for (size_t i = 0u; i < std::min<size_t>(pos.size(), kMaximumRampStops); ++i)
                {
                    p.ColourRamp.Stops[i].Position = pos[i];
                }
            }
            else if (key.size() == 5u && key.substr(0u, 4u) == "Stop")
            {
                const size_t idx = static_cast<size_t>(key[4] - '0');
                if (idx < kMaximumRampStops)
                {
                    AssignVec4(p.ColourRamp.Stops[idx].LinearRgba, ParseFloatArray(rhs));
                }
            }
        }
        else if (section == "Nested.transition")
        {
            p.Transition.Enabled = true;
            if (key == "wave")            p.Transition.Wave       = UnquoteTomlString(rhs);
            else if (key == "after")      p.Transition.After      = UnquoteTomlString(rhs);
            else if (key == "assemble")   p.Transition.Assemble   = ParseIntToken(rhs, 0);
            else if (key == "fragment")   p.Transition.Fragment   = ParseBoolToken(rhs);
            else if (key == "holdBase")   p.Transition.HoldBase   = ParseFloatToken(rhs, 0.5f);
            else if (key == "holdSpread") p.Transition.HoldSpread = ParseFloatToken(rhs, 1.5f);
            else if (key == "burstShare") p.Transition.BurstShare = ParseFloatToken(rhs, 0.5f);
            else if (key == "childLife")  p.Transition.ChildLife  = ParseFloatToken(rhs, 1.2f);
            else if (key == "shell")      p.Transition.RadiusSpan = ParseFloatToken(rhs, 3.0f);
        }
        else if (section == "Nested.blackHole")
        {
            p.BlackHole.Enabled = true;
            if (key == "horizon")       p.BlackHole.HorizonMeters  = ParseFloatToken(rhs, 0.42f);
            else if (key == "einstein") p.BlackHole.EinsteinRadius = ParseFloatToken(rhs, 0.72f);
        }
        else if (section == "Nested.heatShimmer")
        {
            p.HeatShimmer.Enabled = true;
            if (key == "radius")        p.HeatShimmer.RadiusMeters = ParseFloatToken(rhs, 1.8f);
            else if (key == "strength") p.HeatShimmer.Strength     = ParseFloatToken(rhs, 0.018f);
            else if (key == "freq")     p.HeatShimmer.Frequency    = ParseFloatToken(rhs, 14.0f);
            else if (key == "rate")     p.HeatShimmer.Rate         = ParseFloatToken(rhs, 2.6f);
        }
        else if (section == "Nested.attractor")
        {
            if (key == "enabled")       p.LocalAttractor.Enabled        = ParseBoolToken(rhs);
            else if (key == "strength") p.LocalAttractor.Strength       = ParseFloatToken(rhs, 0.0f);
            else if (key == "radius")   p.LocalAttractor.RadiusMeters   = ParseFloatToken(rhs, 3.0f);
            else if (key == "swirl")    p.LocalAttractor.Swirl          = ParseFloatToken(rhs, 0.0f);
            else if (key == "swallow")  p.LocalAttractor.SwallowRadiusM = ParseFloatToken(rhs, 0.0f);
        }
        else if (section == "Nested.magneticField")
        {
            p.MagneticField.Enabled = true;
            if (key == "strength")      p.MagneticField.Strength     = ParseFloatToken(rhs, 0.0f);
            else if (key == "guide")    p.MagneticField.Guide        = ParseFloatToken(rhs, 0.0f);
            else if (key == "radius")   p.MagneticField.RadiusMeters = ParseFloatToken(rhs, 3.0f);
        }
        else if (section == "WindLink")
        {
            outEntry.WindLink.Present = true;
            if (key == "Index")         outEntry.WindLink.ForceIndex   = ParseIntToken(rhs, 0);
            else if (key == "Local")    outEntry.WindLink.LocalOrigin  = ParseBoolToken(rhs);
            else if (key == "radius")   outEntry.WindLink.RadiusMeters = ParseFloatToken(rhs, 0.0f);
            else if (key == "strength") outEntry.WindLink.Strength     = ParseFloatToken(rhs, 0.0f);
            else if (key == "bearing")  outEntry.WindLink.BearingDeg   = ParseFloatToken(rhs, 0.0f);
        }
        else if (section == "Parameters")
        {
            if (key == "visible") { p.Visible          = ParseBoolToken(rhs); continue; }
            if (key == "kind") { p.Species          = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "capacity") { p.Capacity         = static_cast<uint32_t>(std::max(1, ParseIntToken(rhs, 1200))); continue; }
            if (key == "emitShape") { p.ReleaseShape     = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "shape") { p.SpriteShape      = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "leafMode") { p.LeafMode         = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "blend") { p.BlendMode        = (UnquoteTomlString(rhs) == "add") ? ParticleBlendModeOrdinal::Additive : ParticleBlendModeOrdinal::Alpha; continue; }
            if (key == "origin") { AssignVec3(p.OriginMeters, ParseFloatArray(rhs)); continue; }
            if (key == "radius") { p.RadiusMeters     = ParseFloatToken(rhs, 0.15f); continue; }
            if (key == "dir") { AssignVec3(p.Direction, ParseFloatArray(rhs)); continue; }
            if (key == "spread") { p.SpreadRadians    = ParseFloatToken(rhs, 0.65f); continue; }
            if (key == "boxHalf") { AssignVec3(p.BoxHalfMeters, ParseFloatArray(rhs)); continue; }
            if (key == "simDt") { p.SimDt            = ParseFloatToken(rhs, 1.0f / 60.0f); continue; }
            if (key == "rate") { p.RatePerSecond    = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "burstCount") { p.BurstCount       = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "burstEvery") { p.BurstEverySec    = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "burstAtOrigin") { p.BurstAtOrigin    = ParseBoolToken(rhs); continue; }
            if (key == "speedMin") { p.SpeedMinMps      = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "speedMax") { p.SpeedMaxMps      = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "drag") { p.Drag             = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "gravity") { p.Gravity          = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "lifeMin") { p.LifeMinSec       = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "lifeMax") { p.LifeMaxSec       = ParseFloatToken(rhs, 2.0f); continue; }
            if (key == "sizeStart") { p.SizeStartMeters  = ParseFloatToken(rhs, 0.08f); continue; }
            if (key == "sizeEnd") { p.SizeEndMeters    = ParseFloatToken(rhs, 0.02f); continue; }
            if (key == "sizeScale") { p.SizeScale        = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "streakThin") { p.StreakThin       = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "windCoupling") { p.WindCoupling     = ParseFloatToken(rhs, 0.5f); continue; }
            if (key == "bounce") { p.Bounce           = ParseFloatToken(rhs, 0.35f); continue; }
            if (key == "buoyancy") { p.Buoyancy         = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "flutter") { p.Flutter          = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "damping") { p.Damping          = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "colA") { AssignVec4(p.ColourA, ParseFloatArray(rhs)); continue; }
            if (key == "colB") { AssignVec4(p.ColourB, ParseFloatArray(rhs)); continue; }
            if (key == "colC") { AssignVec4(p.ColourC, ParseFloatArray(rhs)); continue; }
            if (key == "colorBy") { p.ColourRamp.Driver   = ParseColourDriver(UnquoteTomlString(rhs)); continue; }
            if (key == "colorWrap") { p.ColourRamp.Wrap     = ParseColourWrap(UnquoteTomlString(rhs)); continue; }
            if (key == "colorInterp") { p.ColourRamp.Interp   = ParseColourInterp(UnquoteTomlString(rhs)); continue; }
            if (key == "colorMin") { p.ColourRamp.MinRange = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "colorMax") { p.ColourRamp.MaxRange = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "colorRepeat") { p.ColourRamp.Repeat   = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "colorPhase") { p.ColourRamp.Phase    = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "temperature") { p.Temperature      = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "epsilon") { p.Epsilon          = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "sigma") { p.Sigma            = ParseFloatToken(rhs, 0.35f); continue; }
            if (key == "reactRate") { p.ReactRate        = ParseFloatToken(rhs, 0.3f); continue; }
            if (key == "reactRadius") { p.ReactRadius      = ParseFloatToken(rhs, 0.55f); continue; }
            if (key == "dissociation") { p.Dissociation     = ParseFloatToken(rhs, 0.04f); continue; }
            if (key == "fracA") { p.FractionA        = ParseFloatToken(rhs, 0.5f); continue; }
            if (key == "boidsSeparate") { p.BoidsSeparate    = ParseFloatToken(rhs, 2.85f); continue; }
            if (key == "boidsCohere") { p.BoidsCohere      = ParseFloatToken(rhs, 1.15f); continue; }
            if (key == "boidsAlign") { p.BoidsAlign       = ParseFloatToken(rhs, 1.65f); continue; }
            if (key == "boidsSpeed") { p.BoidsSpeed       = ParseFloatToken(rhs, 3.4f); continue; }
            if (key == "swarmRadius") { p.SwarmRadiusM     = ParseFloatToken(rhs, 1.4f); continue; }
            if (key == "pulseHz") { p.PulseHz          = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "pulseDepth") { p.PulseDepth       = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "curlMode") { p.CurlMode         = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "curlFreq") { p.CurlFreq         = ParseFloatToken(rhs, 0.85f); continue; }
            if (key == "curlAmp") { p.CurlAmp          = ParseFloatToken(rhs, 2.2f); continue; }
            if (key == "curlRate") { p.CurlRate         = ParseFloatToken(rhs, 0.24f); continue; }
            if (key == "trailMode") { p.TrailMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "headScale") { p.HeadScale        = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "headStyle") { p.HeadStyle        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "shellRadius") { p.EnvelopeRadiusM  = ParseFloatToken(rhs, 1.75f); continue; }
            if (key == "objectShape") { p.SurfaceSolid     = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "pulseMode") { p.PulseMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "pulseAxis") { p.PulseAxis        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "pulseSpeed") { p.PulseSpeed       = ParseFloatToken(rhs, 0.34f); continue; }
            if (key == "pulseWidth") { p.PulseWidth       = ParseFloatToken(rhs, 0.22f); continue; }
            if (key == "webMode") { p.WebMode          = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "webSpokes") { p.WebSpokes        = static_cast<uint32_t>(std::max(4, ParseIntToken(rhs, 18))); continue; }
            if (key == "webRings") { p.WebRings         = static_cast<uint32_t>(std::max(2, ParseIntToken(rhs, 14))); continue; }
            if (key == "webSag") { p.WebSag           = ParseFloatToken(rhs, 0.16f); continue; }
            if (key == "webDew") { p.WebDew           = ParseFloatToken(rhs, 0.85f); continue; }
            if (key == "webSpinRate") { p.WebSpinRate      = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "dynMode") { p.DynMode          = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "dynRows") { p.DynRows          = static_cast<uint32_t>(std::max(1, ParseIntToken(rhs, 28))); continue; }
            if (key == "dynSegs") { p.DynSegs          = static_cast<uint32_t>(std::clamp(ParseIntToken(rhs, 16), 2, 32)); continue; }
            if (key == "dynHeight") { p.DynHeightM       = ParseFloatToken(rhs, 2.4f); continue; }
            if (key == "dynSag") { p.DynSag           = ParseFloatToken(rhs, 0.35f); continue; }
            if (key == "dynStiff") { p.DynStiff         = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "dynSub") { p.DynSub           = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "dynTearThresh") { p.DynTearThresh    = ParseFloatToken(rhs, 0.0f); continue; }
            if (key == "dynWaveSpeed") { p.DynWaveSpeed     = ParseFloatToken(rhs, 2.2f); continue; }
            if (key == "dynAnemThick") { p.DynAnemThick     = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "dynCurveDebug") { p.DynCurveDebug    = ParseBoolToken(rhs); continue; }
            if (key == "gridMode") { p.GridMode         = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "gridSurface") { p.GridSurface      = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "gridShape") { p.GridShape        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "gridCols") { p.GridCols         = static_cast<uint32_t>(std::max(2, ParseIntToken(rhs, 24))); continue; }
            if (key == "gridRows") { p.GridRows         = static_cast<uint32_t>(std::max(2, ParseIntToken(rhs, 24))); continue; }
            if (key == "gridEffector") { p.GridEffector     = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "gridContrast") { p.GridContrast     = ParseFloatToken(rhs, 1.85f); continue; }
            if (key == "gridMinScale") { p.GridMinScale     = ParseFloatToken(rhs, 0.10f); continue; }
            if (key == "gridMaxHeight") { p.GridMaxHeightM   = ParseFloatToken(rhs, 0.95f); continue; }
            if (key == "gridBillboard") { p.GridBillboard    = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "objRot") { AssignVec3(p.SolidRotationDeg, ParseFloatArray(rhs)); continue; }
            if (key == "objSampleMode") { p.SolidSampleMode  = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "objStyle") { p.SolidVisualStyle = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "showObject") { p.ShowSolidBacking = ParseBoolToken(rhs); continue; }
            if (key == "customMeshId") { p.CustomSolidId    = UnquoteTomlString(rhs); continue; }
            if (key == "customMeshName") { p.CustomSolidName  = UnquoteTomlString(rhs); continue; }
            if (key == "effPos") { AssignVec3(p.EffectorA.CentreMeters, ParseFloatArray(rhs)); continue; }
            if (key == "effPos2") { AssignVec3(p.EffectorB.CentreMeters, ParseFloatArray(rhs)); continue; }
            if (key == "effSize") { p.EffectorA.SizeMeters = ParseFloatToken(rhs, 0.0f); p.EffectorA.Enabled = (p.EffectorA.SizeMeters > 0.01f); continue; }
            if (key == "effSize2") { p.EffectorB.SizeMeters = ParseFloatToken(rhs, 0.0f); p.EffectorB.Enabled = (p.EffectorB.SizeMeters > 0.01f); continue; }
            if (key == "effShape") { p.EffectorA.Shape  = static_cast<SimulationSpace::ForceFields::EffectorVolumeShapeOrdinal>(std::clamp(ParseIntToken(rhs, 0), 0, 4)); continue; }
            if (key == "effShape2") { p.EffectorB.Shape  = static_cast<SimulationSpace::ForceFields::EffectorVolumeShapeOrdinal>(std::clamp(ParseIntToken(rhs, 0), 0, 4)); continue; }
            if (key == "effBlend") { p.EffectorBlend    = ParseBoolToken(rhs); continue; }
            if (key == "beadsMode") { p.BeadsMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "seedHeadMode") { p.SeedHeadMode     = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "jellyMode") { p.JellyMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "ferroMode") { p.FerroMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "ferroSpikes") { p.FerroSpikes      = static_cast<uint32_t>(std::max(1, ParseIntToken(rhs, 520))); continue; }
            if (key == "ferroMagnetSpeed") { p.FerroMagnetSpeed = ParseFloatToken(rhs, 1.35f); continue; }
            if (key == "ferroMagnetFree") { p.FerroMagnetFree  = ParseBoolToken(rhs); continue; }
            if (key == "crackMode") { p.CrackMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "crackSpeed") { p.CrackSpeed       = ParseFloatToken(rhs, 2.6f); continue; }
            if (key == "crackDepth") { p.CrackDepth       = ParseFloatToken(rhs, 0.44f); continue; }
            if (key == "mudSplashMode") { p.MudSplashMode    = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "carSpeed") { p.CarSpeedMps      = ParseFloatToken(rhs, 4.2f); continue; }
            if (key == "carTrackRadius") { p.CarTrackRadiusM  = ParseFloatToken(rhs, 3.15f); continue; }
            if (key == "fireworkMode") { p.FireworkMode     = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "fireworkScale") { p.FireworkScale    = ParseFloatToken(rhs, 2.6f); continue; }
            if (key == "fireworkShape") { p.FireworkShape    = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "fireworkText") { p.FireworkText     = UnquoteTomlString(rhs); continue; }
            if (key == "flareMode") { p.FlareMode        = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "arcMode") { p.ArcMode          = ParseIntToken(rhs, -1); continue; }
            if (key == "arcCount") { p.ArcCount         = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "arcBow") { p.ArcBow           = ParseFloatToken(rhs, 0.35f); continue; }
            if (key == "arcHold") { p.ArcHoldSec       = ParseFloatToken(rhs, 0.18f); continue; }
            if (key == "arcInterval") { p.ArcIntervalSec   = ParseFloatToken(rhs, 0.32f); continue; }
            if (key == "arcJitter") { p.ArcJitter        = ParseFloatToken(rhs, 0.25f); continue; }
            if (key == "arcLoop") { p.ArcLoop          = ParseBoolToken(rhs); continue; }
            if (key == "arcRate") { p.ArcRate          = ParseFloatToken(rhs, 1.0f); continue; }
            if (key == "showElectrodes") { p.ShowElectrodes   = ParseBoolToken(rhs); continue; }
            if (key == "beamMode") { p.BeamMode         = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "beamPulse") { p.BeamPulse        = ParseFloatToken(rhs, 6.0f); continue; }
            if (key == "beamWidth") { p.BeamWidthM       = ParseFloatToken(rhs, 0.048f); continue; }
            if (key == "targetPos") { AssignVec3(p.TargetPosMeters, ParseFloatArray(rhs)); continue; }
            if (key == "targetRadius") { p.TargetRadiusM    = ParseFloatToken(rhs, 0.45f); continue; }
            if (key == "shieldForm") { p.ShieldForm       = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs))); continue; }
            if (key == "shieldMask") { p.ShieldMask       = static_cast<uint32_t>(std::max(0, ParseIntToken(rhs, 1))); continue; }
            if (key == "shieldSpin") { p.ShieldSpin       = ParseFloatToken(rhs, 0.20f); continue; }
            if (key == "glitchRate") { p.GlitchRate       = ParseFloatToken(rhs, 14.0f); continue; }
        }
    }

    if (outEntry.Id.empty())
    {
        if (outError != nullptr)
        {
            *outError = "Missing [Preset].Id in unified ParticleSpace document.";
        }
        return false;
    }
    return true;
}

bool ParticleUnifiedPresetRegistry::LoadFromDirectory(
    const std::string_view directoryPath,
    std::string* outError)
{
    Presets.clear();
    const std::filesystem::path dir(directoryPath);
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec))
    {
        if (outError != nullptr)
        {
            *outError = "ParticlePresets directory not found: " + dir.string();
        }
        return false;
    }

    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (!entry.is_regular_file(ec))
        {
            continue;
        }
        if (entry.path().extension() != ".ParticleSpace")
        {
            continue;
        }
        std::ifstream file(entry.path(), std::ios::binary);
        if (!file.is_open())
        {
            if (outError != nullptr)
            {
                *outError = "Failed to open preset file: " + entry.path().string();
            }
            return false;
        }
        std::ostringstream buffer;
        buffer << file.rdbuf();
        ParticleUnifiedPresetEntry parsed {};
        std::string parseError;
        if (!ParsePresetToml(buffer.str(), parsed, &parseError))
        {
            if (outError != nullptr)
            {
                *outError = entry.path().filename().string() + ": " + parseError;
            }
            return false;
        }
        Presets.push_back(std::move(parsed));
    }

    std::sort(Presets.begin(), Presets.end(), [](const ParticleUnifiedPresetEntry& a, const ParticleUnifiedPresetEntry& b) noexcept
    {
        if (a.Order != b.Order)
        {
            return a.Order < b.Order;
        }
        return a.Id < b.Id;
    });
    return !Presets.empty();
}

const ParticleUnifiedPresetEntry* ParticleUnifiedPresetRegistry::FindById(const std::string_view presetId) const noexcept
{
    for (const ParticleUnifiedPresetEntry& entry : Presets)
    {
        if (entry.Id == presetId)
        {
            return &entry;
        }
    }
    return nullptr;
}

} // namespace Frontier::ParticleSpace
