/*============================================================================================================================================
                                                         BOUNDEDFORCEMODEL.CPP
============================================================================================================================================*/
// 🧩 1:1 C++20 implementation of all 17 bounded particle force models, Ambient Wind, Fluid-to-Particle adapter, and 3D Effector SDF volumes
// Reference: Experimental/FluidEditor/Engine/ParticleCore/ForceFieldCatalogue.js & ParticleEngineHost.js & shaders.js

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/ForceFields/BoundedForceModel.h"
#include "Engine/SimulationSpace/ForceFields/ForceFieldSampler.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Frontier::SimulationSpace::ForceFields
{
namespace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                 INTERNAL MATH HELPERS
//------------------------------------------------------------------------------------------------------------------------

inline constexpr double kPiDouble     = 3.14159265358979323846;
inline constexpr double kDegToRad     = kPiDouble / 180.0;
inline constexpr float  kDegToRadF    = 3.14159265358979323846f / 180.0f;
inline constexpr float  kRadToDegF    = 180.0f / 3.14159265358979323846f;

[[nodiscard]] inline double ClampDouble(const double reading, const double lo, const double hi) noexcept
{
    return std::min(hi, std::max(lo, reading));
}

[[nodiscard]] inline float ClampFloat(const float reading, const float lo, const float hi) noexcept
{
    return std::min(hi, std::max(lo, reading));
}

[[nodiscard]] inline double Smooth01Double(const double share) noexcept
{
    const double t = ClampDouble(share, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

[[nodiscard]] inline float SmoothStepFloat(const float edge0, const float edge1, const float x) noexcept
{
    const float span = std::max(1.0e-6f, edge1 - edge0);
    const float t = ClampFloat((x - edge0) / span, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

[[nodiscard]] inline uint32_t HashGrid2D(const int32_t columnIndex, const int32_t rowIndex, const int32_t seed) noexcept
{
    uint32_t mixed =
        static_cast<uint32_t>(columnIndex * 374761393) ^
        static_cast<uint32_t>(rowIndex * 668265263) ^
        static_cast<uint32_t>(seed * 1274126177);
    mixed = (mixed ^ (mixed >> 13u)) * 1274126177u;
    return mixed ^ (mixed >> 16u);
}

struct GradientDirectionTable
{
    std::array<double, 32> Components {};

    GradientDirectionTable() noexcept
    {
        for (size_t index = 0u; index < 16u; ++index)
        {
            const double angle = (static_cast<double>(index) + 0.5) / 16.0 * kPiDouble * 2.0;
            Components[index * 2u]      = std::cos(angle);
            Components[index * 2u + 1u] = std::sin(angle);
        }
    }
};

[[nodiscard]] const GradientDirectionTable& QueryGradientDirections() noexcept
{
    static const GradientDirectionTable kDirections {};
    return kDirections;
}

/// Bit-accurate C++20 mirror of ForceFieldCatalogue.js NoiseGradient(U, V, Seed, Gradient).
[[nodiscard]] double EvaluateNoiseGradient2D(
    const double u,
    const double v,
    const int32_t seed,
    std::array<double, 2>& outGradient) noexcept
{
    const auto& dirs = QueryGradientDirections().Components;
    const int32_t col = static_cast<int32_t>(std::floor(u));
    const int32_t row = static_cast<int32_t>(std::floor(v));
    const double x = u - static_cast<double>(col);
    const double y = v - static_cast<double>(row);

    const double fadeX  = x * x * x * (x * (x * 6.0 - 15.0) + 10.0);
    const double fadeY  = y * y * y * (y * (y * 6.0 - 15.0) + 10.0);
    const double slopeX = 30.0 * x * x * (x * (x - 2.0) + 1.0);
    const double slopeY = 30.0 * y * y * (y * (y - 2.0) + 1.0);

    const size_t a = static_cast<size_t>(HashGrid2D(col,     row,     seed) & 15u) * 2u;
    const size_t b = static_cast<size_t>(HashGrid2D(col + 1, row,     seed) & 15u) * 2u;
    const size_t c = static_cast<size_t>(HashGrid2D(col,     row + 1, seed) & 15u) * 2u;
    const size_t d = static_cast<size_t>(HashGrid2D(col + 1, row + 1, seed) & 15u) * 2u;

    const double ax = dirs[a], ay = dirs[a + 1u];
    const double bx = dirs[b], by = dirs[b + 1u];
    const double cx = dirs[c], cy = dirs[c + 1u];
    const double dx = dirs[d], dy = dirs[d + 1u];

    const double n00 = ax * x + ay * y;
    const double n10 = bx * (x - 1.0) + by * y;
    const double n01 = cx * x + cy * (y - 1.0);
    const double n11 = dx * (x - 1.0) + dy * (y - 1.0);
    const double crossTerm = n00 - n10 - n01 + n11;

    const double reading = n00 + fadeX * (n10 - n00) + fadeY * (n01 - n00) + fadeX * fadeY * crossTerm;
    outGradient[0] = (ax + fadeX * (bx - ax) + fadeY * (cx - ax) + fadeX * fadeY * (ax - bx - cx + dx) +
                      slopeX * (n10 - n00 + fadeY * crossTerm)) * 1.41;
    outGradient[1] = (ay + fadeX * (by - ay) + fadeY * (cy - ay) + fadeX * fadeY * (ay - by - cy + dy) +
                      slopeY * (n01 - n00 + fadeX * crossTerm)) * 1.41;
    return reading * 1.41;
}

[[nodiscard]] inline double EvaluateResolvable(const double wavelength, const double cellSpan) noexcept
{
    return Smooth01Double((wavelength / std::max(1.0e-6, cellSpan) - 2.0) / 4.0);
}

struct BoxExtentMetrics
{
    double HalfX   = 2.2;
    double HalfZ   = 2.2;
    double Height  = 4.5;
    double OffsetZ = 0.0;
};

[[nodiscard]] BoxExtentMetrics ResolveBoxExtents(const BoundedForceSource& source) noexcept
{
    switch (source.ModelCode)
    {
    case BoundedForceModelOrdinal::JetCorridor:
        return {
            static_cast<double>(source.InnerRadiusMeters) * 2.6,
            static_cast<double>(source.LengthMeters) * 0.75,
            static_cast<double>(source.CentreMeters[1]) + static_cast<double>(source.InnerRadiusMeters) * 2.6,
            static_cast<double>(source.LengthMeters) * 0.5
        };
    case BoundedForceModelOrdinal::VehicleWake:
        return {
            static_cast<double>(source.HalfWidthMeters) * 3.0,
            static_cast<double>(source.LengthMeters) * 1.15,
            static_cast<double>(source.HeightMeters) * 2.0,
            -static_cast<double>(source.LengthMeters)
        };
    case BoundedForceModelOrdinal::GustFront:
        return {
            static_cast<double>(source.HalfWidthMeters) * 1.1,
            static_cast<double>(source.CrestDepthMeters) * 1.4,
            static_cast<double>(source.HeightMeters) * 1.25,
            -static_cast<double>(source.CrestDepthMeters) * 0.85
        };
    default:
        return {
            std::max(0.25, static_cast<double>(source.HalfXMeters)),
            std::max(0.25, static_cast<double>(source.HalfZMeters)),
            std::max(0.5,  static_cast<double>(source.HeightMeters)),
            0.0
        };
    }
}

[[nodiscard]] std::array<float, 3> ResolveSourceCentre(
    const BoundedForceSource& source,
    const AmbientWindParameters& wind,
    const float ageSeconds) noexcept
{
    if (source.ModelCode == BoundedForceModelOrdinal::TwisterColumn && source.TrackSpeedMps > 0.0f)
    {
        const double turn   = static_cast<double>(source.TrackBearingDeg) * kDegToRad;
        const double travel = static_cast<double>(source.TrackSpeedMps) * static_cast<double>(ageSeconds);
        return {
            static_cast<float>(static_cast<double>(source.CentreMeters[0]) + std::sin(turn) * travel),
            source.CentreMeters[1],
            static_cast<float>(static_cast<double>(source.CentreMeters[2]) - std::cos(turn) * travel)
        };
    }
    if (source.ModelCode == BoundedForceModelOrdinal::WindPuff && source.DriftFactor > 0.0f && wind.Enabled)
    {
        const double altKm  = std::max(0.0, static_cast<double>(source.CentreMeters[1] - wind.GroundHeightM)) / 1000.0;
        const double turn   = (static_cast<double>(wind.BearingDegrees) + static_cast<double>(wind.VeerDegrees) * altKm) * kDegToRad;
        const double gain   = std::max(0.15, 1.0 + static_cast<double>(wind.Shear) * std::min(altKm, 12.0));
        const double travel = static_cast<double>(wind.SpeedMps) * gain * static_cast<double>(source.DriftFactor) * static_cast<double>(ageSeconds);
        return {
            static_cast<float>(static_cast<double>(source.CentreMeters[0]) + std::sin(turn) * travel),
            source.CentreMeters[1],
            static_cast<float>(static_cast<double>(source.CentreMeters[2]) - std::cos(turn) * travel)
        };
    }
    if (source.ModelCode == BoundedForceModelOrdinal::GustFront && source.FrontSpeedMps > 0.0f)
    {
        const double turn   = static_cast<double>(source.BearingDegrees) * kDegToRad;
        const double span   = std::max(8.0, static_cast<double>(source.RadiusMeters > 0.0f ? source.RadiusMeters : 4.0f) * 3.0);
        const double travel = std::fmod(static_cast<double>(source.FrontSpeedMps) * static_cast<double>(ageSeconds), span);
        return {
            static_cast<float>(static_cast<double>(source.CentreMeters[0]) + std::sin(turn) * travel),
            source.CentreMeters[1],
            static_cast<float>(static_cast<double>(source.CentreMeters[2]) - std::cos(turn) * travel)
        };
    }
    return source.CentreMeters;
}

[[nodiscard]] double EvaluateSourceReachShare(
    const BoundedForceSource& source,
    const std::array<float, 3>& centre,
    const double x,
    const double y,
    const double z,
    const double groundHeight) noexcept
{
    const double dx = x - static_cast<double>(centre[0]);
    const double dz = z - static_cast<double>(centre[2]);
    const double columnFoot = (source.ModelCode == BoundedForceModelOrdinal::Microburst)
        ? groundHeight
        : static_cast<double>(centre[1]);
    const double dy = y - columnFoot;

    if (source.Reach == BoundedForceReachOrdinal::Sphere)
    {
        const double separation = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (separation >= static_cast<double>(source.RadiusMeters))
        {
            return 0.0;
        }
        return static_cast<double>(EvaluateBoundedFalloff(source.Falloff, static_cast<float>(separation), source.RadiusMeters));
    }

    if (source.Reach == BoundedForceReachOrdinal::Column)
    {
        const double height = std::max(
            0.5,
            (source.ModelCode == BoundedForceModelOrdinal::Microburst)
                ? std::max(static_cast<double>(source.HeightMeters), (static_cast<double>(centre[1]) - columnFoot) * 1.4)
                : static_cast<double>(source.HeightMeters));
        if (dy < -std::min(15.0, height * 0.5) || dy > height * 1.3)
        {
            return 0.0;
        }
        const double separation = std::hypot(dx, dz);
        if (separation >= static_cast<double>(source.RadiusMeters))
        {
            return 0.0;
        }
        const double taper = (dy <= height) ? 1.0 : (1.0 - Smooth01Double((dy - height) / (0.3 * height)));
        return static_cast<double>(EvaluateBoundedFalloff(source.Falloff, static_cast<float>(separation), source.RadiusMeters)) * taper;
    }

    // Oriented Box reach
    const double turn   = static_cast<double>(source.BearingDegrees) * kDegToRad;
    const double cosine = std::cos(turn);
    const double sine   = std::sin(turn);
    const BoxExtentMetrics extents = ResolveBoxExtents(source);
    const double localX = dx * cosine + dz * sine;
    const double localZ = -dx * sine + dz * cosine + extents.OffsetZ;
    const double shareY = (dy < 0.0)
        ? (-dy / std::max(1.5, extents.Height * 0.5))
        : (dy / std::max(1.0, extents.Height));
    const double share = std::max({
        std::abs(localX) / extents.HalfX,
        std::abs(localZ) / extents.HalfZ,
        shareY
    });
    if (share >= 1.0)
    {
        return 0.0;
    }
    return static_cast<double>(EvaluateBoundedFalloff(source.Falloff, static_cast<float>(share), 1.0f));
}

void EvaluateAirStreamModel(
    const BoundedForceSource& source,
    const AmbientWindParameters& wind,
    const double x,
    const double y,
    const double z,
    const double ageSeconds,
    const double envelope,
    const std::array<float, 3>& centre,
    const double simTimeSeconds,
    std::array<double, 3>& inOutVelocity) noexcept
{
    const double ground = static_cast<double>(wind.GroundHeightM);
    std::array<double, 2> grad {};

    switch (source.ModelCode)
    {
    case BoundedForceModelOrdinal::WindGenerator:
    {
        const double turn  = static_cast<double>(source.BearingDegrees) * kDegToRad;
        const double dirX  = std::sin(turn);
        const double dirZ  = -std::cos(turn);
        const double along = (x - static_cast<double>(centre[0])) * dirX + (z - static_cast<double>(centre[2])) * dirZ;
        const double waveK = (source.RadiusMeters > 25.0f) ? 0.018 : 0.45;
        const double freq  = (source.GustFrequencyHz > 0.0f) ? static_cast<double>(source.GustFrequencyHz) : 0.14;
        const double phase = 2.0 * kPiDouble * freq * simTimeSeconds - waveK * along;
        const double gust  = 0.65 * std::sin(phase) + 0.35 * std::sin(2.1 * phase + 0.9);
        const double speed = static_cast<double>(source.Strength) * envelope * (1.0 + static_cast<double>(source.GustStrength) * gust);
        inOutVelocity[0] += dirX * speed;
        inOutVelocity[2] += dirZ * speed;
        if (source.Turbulence > 0.0f)
        {
            const double scale = std::max(0.4, static_cast<double>(source.TurbulenceScaleM > 0.0f ? source.TurbulenceScaleM : 2.2f));
            const double drift = 0.4 * static_cast<double>(source.Strength) * simTimeSeconds;
            const double u = (x - dirX * drift) / scale;
            const double v = (z - dirZ * drift) / scale;
            const double gain = static_cast<double>(source.Turbulence) * static_cast<double>(source.Strength) * 0.42 * envelope;
            (void)EvaluateNoiseGradient2D(u, v + y / scale * 0.35, 3109, grad);
            inOutVelocity[0] += grad[1] * gain;
            inOutVelocity[2] -= grad[0] * gain;
            inOutVelocity[1] += EvaluateNoiseGradient2D(u + 21.7, v - 14.3, 3113, grad) * gain * 0.22;
        }
        return;
    }

    case BoundedForceModelOrdinal::TwisterColumn:
    {
        const double relY  = y - static_cast<double>(centre[1]);
        const double spanH = std::max(1.5, static_cast<double>(source.HeightMeters));
        if (relY < -std::min(15.0, spanH * 0.5) || relY > spanH * 1.3)
        {
            return;
        }
        const double heightShare = ClampDouble(relY / spanH, 0.0, 1.0);
        const double topTaper    = (relY <= spanH) ? 1.0 : (1.0 - Smooth01Double((relY - spanH) / (0.3 * spanH)));
        const double dx = x - static_cast<double>(centre[0]);
        const double dz = z - static_cast<double>(centre[2]);
        const double sep = std::hypot(dx, dz);
        const double innerR = std::max(
            0.15,
            static_cast<double>(source.InnerRadiusMeters) +
            (static_cast<double>(source.CollarRadiusMeters) - static_cast<double>(source.InnerRadiusMeters)) * Smooth01Double(heightShare));
        const double rho     = sep / innerR;
        const double profile = (2.0 * rho) / (1.0 + rho * rho);
        const double tang    = envelope * topTaper * static_cast<double>(source.Strength) * profile * (source.SpinSign < 0.0f ? -1.0 : 1.0);
        const double inBand  = std::exp(-std::max(0.0, relY) / std::max(1.0, 0.25 * spanH)) - 0.35 * Smooth01Double((heightShare - 0.72) / 0.28);
        const double radial  = -envelope * topTaper * static_cast<double>(source.InflowMps) * inBand * profile;
        const double updraft = envelope * topTaper * static_cast<double>(source.UpdraftMps) * std::exp(-0.42 * rho * rho) *
                               Smooth01Double(relY / std::max(1.0, spanH * 0.22) + 0.25);
        const double unitX = (sep > 1.0e-5) ? (dx / sep) : 1.0;
        const double unitZ = (sep > 1.0e-5) ? (dz / sep) : 0.0;
        const double turn  = static_cast<double>(source.TrackBearingDeg) * kDegToRad;
        const double carry = envelope * 0.25 * static_cast<double>(source.TrackSpeedMps);
        inOutVelocity[0] += unitZ * tang + unitX * radial + std::sin(turn) * carry;
        inOutVelocity[1] += updraft;
        inOutVelocity[2] += -unitX * tang + unitZ * radial - std::cos(turn) * carry;
        return;
    }

    case BoundedForceModelOrdinal::GustFront:
    {
        const double turn  = static_cast<double>(source.BearingDegrees) * kDegToRad;
        const double propX = std::sin(turn);
        const double propZ = -std::cos(turn);
        const double behind  = (static_cast<double>(centre[0]) - x) * propX + (static_cast<double>(centre[2]) - z) * propZ;
        const double lateral = std::abs((x - static_cast<double>(centre[0])) * -propZ + (z - static_cast<double>(centre[2])) * propX);
        const double depth   = std::max(0.4, static_cast<double>(source.CrestDepthMeters));
        const double relY    = y - static_cast<double>(centre[1]);
        if (behind < -0.25 * depth || behind > 2.4 * depth || relY < 0.0 ||
            relY > static_cast<double>(source.HeightMeters) * 1.25 || lateral > static_cast<double>(source.HalfWidthMeters) * 1.2)
        {
            return;
        }
        const double noseRise   = Smooth01Double((behind + 0.25 * depth) / (0.35 * depth));
        const double wakeDecay  = std::exp(-std::max(0.0, behind - 0.1 * depth) / depth);
        const double heightEnv  = 1.0 - Smooth01Double(relY / std::max(0.5, static_cast<double>(source.HeightMeters)));
        const double lateralEnv = 1.0 - Smooth01Double((lateral - static_cast<double>(source.HalfWidthMeters) * 0.8) /
                                                       (static_cast<double>(source.HalfWidthMeters) * 0.4));
        const double surge    = envelope * noseRise * wakeDecay * heightEnv * lateralEnv;
        const double noseLift = envelope * noseRise * std::exp(-std::abs(behind) / (0.28 * depth)) *
                                heightEnv * lateralEnv * 0.28 * static_cast<double>(source.Strength);
        inOutVelocity[0] += propX * static_cast<double>(source.Strength) * surge;
        inOutVelocity[1] += noseLift;
        inOutVelocity[2] += propZ * static_cast<double>(source.Strength) * surge;
        return;
    }

    case BoundedForceModelOrdinal::Microburst:
    {
        const double dx  = x - static_cast<double>(centre[0]);
        const double dz  = z - static_cast<double>(centre[2]);
        const double sep = std::hypot(dx, dz);
        const double relY = y - ground;
        const double colR = std::max(0.25, static_cast<double>(source.InnerRadiusMeters));
        const double ring = std::max(0.5,  static_cast<double>(source.RingRadiusMeters));
        const double ceilH = std::max({ 2.5, static_cast<double>(centre[1]) * 1.4, static_cast<double>(source.HeightMeters > 0.0f ? source.HeightMeters : 4.0f) });
        if (relY < 0.0 || relY > ceilH)
        {
            return;
        }
        const double softFloor = std::min(35.0, std::max(0.8, ceilH * 0.22));
        const double downdraft = std::exp(-(sep * sep) / (colR * colR)) * Smooth01Double(relY / softFloor);
        const double ratio     = sep / ring;
        const double outRing   = ratio * std::exp(-0.5 * ratio * ratio) * std::exp(-relY / std::max(1.2, ring * 0.55));
        const double invSep    = (sep > 1.0e-4) ? (1.0 / sep) : 0.0;
        inOutVelocity[0] += envelope * static_cast<double>(source.Strength) * outRing * dx * invSep;
        inOutVelocity[1] -= envelope * static_cast<double>(source.DowndraftMps) * downdraft;
        inOutVelocity[2] += envelope * static_cast<double>(source.Strength) * outRing * dz * invSep;
        return;
    }

    case BoundedForceModelOrdinal::ThermalPlume:
    {
        const double relY = y - static_cast<double>(centre[1]);
        const double colH = std::max(1.5, static_cast<double>(source.HeightMeters));
        if (relY < 0.0 || relY > colH * 1.35)
        {
            return;
        }
        const double heightShare = ClampDouble(relY / colH, 0.0, 1.35);
        const double dx  = x - static_cast<double>(centre[0]);
        const double dz  = z - static_cast<double>(centre[2]);
        const double sep = std::hypot(dx, dz);
        const double plumeR = std::max(0.2, static_cast<double>(source.InnerRadiusMeters) * (1.0 + 0.45 * heightShare));
        const double rho = sep / plumeR;
        if (rho >= 3.5)
        {
            return;
        }
        const double softBase   = std::min(10.0, std::max(0.6, colH * 0.18));
        const double chimneyEnv = envelope * std::exp(-0.5 * rho * rho) * Smooth01Double(relY / softBase + 0.2) *
                                  (1.0 - Smooth01Double((heightShare - 1.0) / 0.35));
        const double radialMode = -Smooth01Double(0.35 - heightShare) + 0.55 * Smooth01Double((heightShare - 0.72) / 0.28);
        const double invSep     = (sep > 1.0e-4) ? (1.0 / sep) : 0.0;
        const double radial     = envelope * static_cast<double>(source.InflowMps) * radialMode * (2.0 * rho / (1.0 + rho * rho));
        inOutVelocity[0] += dx * invSep * radial;
        inOutVelocity[1] += static_cast<double>(source.Strength) * chimneyEnv;
        inOutVelocity[2] += dz * invSep * radial;
        return;
    }

    case BoundedForceModelOrdinal::JetCorridor:
    {
        const double turn  = static_cast<double>(source.BearingDegrees) * kDegToRad;
        const double axisX = std::sin(turn);
        const double axisZ = -std::cos(turn);
        const double relX  = x - static_cast<double>(centre[0]);
        const double relY  = y - static_cast<double>(centre[1]);
        const double relZ  = z - static_cast<double>(centre[2]);
        const double axial = relX * axisX + relZ * axisZ;
        const double len   = std::max(0.5, static_cast<double>(source.LengthMeters));
        const double corrR = std::max(0.2, static_cast<double>(source.InnerRadiusMeters));
        if (axial < -0.2 * corrR || axial > 1.25 * len)
        {
            return;
        }
        const double perpX  = relX - axisX * axial;
        const double perpZ  = relZ - axisZ * axial;
        const double radSq  = perpX * perpX + relY * relY + perpZ * perpZ;
        const double jetR   = corrR * (1.0 + 0.35 * std::max(0.0, axial) / len);
        if (radSq >= 9.0 * jetR * jetR)
        {
            return;
        }
        const double axialEnv = Smooth01Double((axial + 0.2 * corrR) / (0.4 * corrR)) *
                                (1.0 - Smooth01Double((axial - 0.85 * len) / (0.4 * len)));
        const double gain = envelope * axialEnv * std::exp(-0.5 * radSq / (jetR * jetR)) * static_cast<double>(source.Strength);
        inOutVelocity[0] += axisX * gain;
        inOutVelocity[2] += axisZ * gain;
        return;
    }

    case BoundedForceModelOrdinal::WindPuff:
    {
        const double radXZ = std::max(0.3, static_cast<double>(source.RadiusMeters));
        const double radY  = std::max(0.3, static_cast<double>(source.RadiusYMeters));
        const double u = (x - static_cast<double>(centre[0])) / radXZ;
        const double v = (y - static_cast<double>(centre[1])) / radY;
        const double w = (z - static_cast<double>(centre[2])) / radXZ;
        const double sq = u * u + v * v + w * w;
        if (sq >= 9.0)
        {
            return;
        }
        const double gauss = envelope * std::exp(-0.5 * sq);
        const double turn  = static_cast<double>(source.BearingDegrees) * kDegToRad;
        inOutVelocity[0] += std::sin(turn) * static_cast<double>(source.Strength) * gauss;
        inOutVelocity[1] += static_cast<double>(source.LiftMps) * gauss;
        inOutVelocity[2] += -std::cos(turn) * static_cast<double>(source.Strength) * gauss;
        return;
    }

    case BoundedForceModelOrdinal::BlastWave:
    {
        const double initR  = std::max(0.15, static_cast<double>(source.InitialRadiusM));
        const double frontR = initR + std::max(0.0, static_cast<double>(source.ExpansionMps)) * ageSeconds;
        const double thick  = std::max(0.15, static_cast<double>(source.ThicknessMeters));
        const double dx = x - static_cast<double>(centre[0]);
        const double dy = y - static_cast<double>(centre[1]);
        const double dz = z - static_cast<double>(centre[2]);
        const double sep = std::sqrt(dx * dx + dy * dy + dz * dz);
        const double share = (sep - frontR) / thick;
        if (std::abs(share) >= 3.2 || sep < 1.0e-4)
        {
            return;
        }
        const double atten   = std::pow(initR / std::max(initR, frontR), 0.55);
        const double outward = static_cast<double>(source.Strength) * envelope * atten * std::exp(-0.5 * share * share) / sep;
        inOutVelocity[0] += dx * outward;
        inOutVelocity[1] += dy * outward;
        inOutVelocity[2] += dz * outward;
        return;
    }

    case BoundedForceModelOrdinal::VehicleWake:
    {
        const double turn  = static_cast<double>(source.BearingDegrees) * kDegToRad;
        const double fwdX  = std::sin(turn);
        const double fwdZ  = -std::cos(turn);
        const double rightX = -fwdZ;
        const double rightZ = fwdX;
        const double relX  = x - static_cast<double>(centre[0]);
        const double relY  = y - ground;
        const double relZ  = z - static_cast<double>(centre[2]);
        const double trail = -(relX * fwdX + relZ * fwdZ);
        const double lat   = relX * rightX + relZ * rightZ;
        const double wakeL = std::max(0.8, static_cast<double>(source.LengthMeters));
        const double halfW = std::max(0.2, static_cast<double>(source.HalfWidthMeters));
        const double wakeH = std::max(0.4, static_cast<double>(source.HeightMeters));
        if (trail < -0.5 * halfW || trail > 2.2 * wakeL || relY < 0.0 || relY > 2.4 * wakeH)
        {
            return;
        }
        const double spread   = 1.0 + 0.85 * std::max(0.0, trail) / wakeL;
        const double longEnv  = Smooth01Double((trail + 0.5 * halfW) / halfW) * std::exp(-std::max(0.0, trail) / wakeL);
        const double latShare = lat / (halfW * spread);
        const double weight   = envelope * longEnv * std::exp(-0.5 * latShare * latShare) *
                                (1.0 - Smooth01Double(relY / (1.8 * wakeH * spread)));
        const double upwash     = std::max(0.0, (1.0 - 0.8 * latShare * latShare) * static_cast<double>(source.CirculationMps));
        const double inwardRoll = -latShare * 0.65 * static_cast<double>(source.CirculationMps);
        const double tow        = static_cast<double>(source.Strength) * std::min(1.0, static_cast<double>(source.CraftSpeedMps) / 12.0);
        inOutVelocity[0] += weight * (fwdX * tow + rightX * inwardRoll);
        inOutVelocity[1] += weight * upwash;
        inOutVelocity[2] += weight * (fwdZ * tow + rightZ * inwardRoll);
        return;
    }

    case BoundedForceModelOrdinal::CurrentZone:
    {
        const double turn = static_cast<double>(source.BearingDegrees) * kDegToRad;
        inOutVelocity[0] += std::sin(turn) * static_cast<double>(source.Strength) * envelope;
        inOutVelocity[2] += -std::cos(turn) * static_cast<double>(source.Strength) * envelope;
        return;
    }

    default:
        return;
    }
}

void EvaluateAccelerationModel(
    const BoundedForceSource& source,
    const double x,
    const double y,
    const double z,
    const double envelope,
    const double share,
    const std::array<float, 3>& centre,
    std::array<double, 3>& inOutAcceleration) noexcept
{
    const double scale = static_cast<double>(source.Strength) * share * envelope;
    if (source.ModelCode == BoundedForceModelOrdinal::GravityWell)
    {
        inOutAcceleration[1] -= scale;
        return;
    }
    if (source.ModelCode == BoundedForceModelOrdinal::LiftColumn)
    {
        inOutAcceleration[1] += scale;
        return;
    }

    const double dx  = x - static_cast<double>(centre[0]);
    const double dy  = y - static_cast<double>(centre[1]);
    const double dz  = z - static_cast<double>(centre[2]);
    const double sep = std::max(1.0e-3, std::sqrt(dx * dx + dy * dy + dz * dz));
    const double outX = dx / sep;
    const double outY = dy / sep;
    const double outZ = dz / sep;

    if (source.ModelCode == BoundedForceModelOrdinal::PointRepulsor)
    {
        inOutAcceleration[0] += outX * scale;
        inOutAcceleration[1] += outY * scale;
        inOutAcceleration[2] += outZ * scale;
        return;
    }
    if (source.ModelCode == BoundedForceModelOrdinal::MagneticDipole)
    {
        const double clipped = std::max(sep, 0.4);
        const double unitX = dx / clipped;
        const double unitY = dy / clipped;
        const double unitZ = dz / clipped;
        const double along = unitZ * 3.0;
        const double fx = along * unitX;
        const double fy = along * unitY;
        const double fz = along * unitZ - 1.0;
        const double len = std::sqrt(fx * fx + fy * fy + fz * fz);
        const double invLen = (len > 1.0e-12) ? (1.0 / len) : 1.0;
        inOutAcceleration[0] += fx * invLen * scale;
        inOutAcceleration[1] += fy * invLen * scale;
        inOutAcceleration[2] += fz * invLen * scale;
        return;
    }

    const double tangLen = std::hypot(outZ, outX);
    const double invTang = (tangLen > 1.0e-12) ? (1.0 / tangLen) : 1.0;
    const double tangX = -outZ * invTang;
    const double tangZ = outX * invTang;
    if (source.ModelCode == BoundedForceModelOrdinal::OrbitSpin)
    {
        inOutAcceleration[0] += tangX * scale;
        inOutAcceleration[2] += tangZ * scale;
        return;
    }

    // PointAttractor
    const double turn = static_cast<double>(source.SwirlAcceleration) * share * envelope;
    inOutAcceleration[0] += -outX * scale + tangX * turn;
    inOutAcceleration[1] += -outY * scale;
    inOutAcceleration[2] += -outZ * scale + tangZ * turn;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                               CONSTRUCTION & ADAPTERS
//------------------------------------------------------------------------------------------------------------------------

BoundedForceContributionOrdinal QueryBoundedForceContribution(const BoundedForceModelOrdinal modelCode) noexcept
{
    const uint32_t ordinal = static_cast<uint32_t>(modelCode);
    if (ordinal <= static_cast<uint32_t>(BoundedForceModelOrdinal::CurrentZone))
    {
        return BoundedForceContributionOrdinal::AirStream;
    }
    if (ordinal <= static_cast<uint32_t>(BoundedForceModelOrdinal::GravityWell))
    {
        return BoundedForceContributionOrdinal::Acceleration;
    }
    return BoundedForceContributionOrdinal::Damping;
}

std::string_view QueryBoundedForceTomlId(const BoundedForceModelOrdinal modelCode) noexcept
{
    switch (modelCode)
    {
    case BoundedForceModelOrdinal::WindGenerator:  return "WindGenerator";
    case BoundedForceModelOrdinal::TwisterColumn:  return "Tornado";
    case BoundedForceModelOrdinal::JetCorridor:    return "Jet";
    case BoundedForceModelOrdinal::GustFront:      return "GustFront";
    case BoundedForceModelOrdinal::Microburst:     return "Microburst";
    case BoundedForceModelOrdinal::ThermalPlume:   return "Thermal";
    case BoundedForceModelOrdinal::WindPuff:       return "Puff";
    case BoundedForceModelOrdinal::BlastWave:      return "Blast";
    case BoundedForceModelOrdinal::VehicleWake:    return "Wake";
    case BoundedForceModelOrdinal::CurrentZone:    return "Current";
    case BoundedForceModelOrdinal::PointAttractor: return "Attractor";
    case BoundedForceModelOrdinal::PointRepulsor:  return "Repulsor";
    case BoundedForceModelOrdinal::OrbitSpin:      return "Orbit";
    case BoundedForceModelOrdinal::LiftColumn:     return "Lift";
    case BoundedForceModelOrdinal::MagneticDipole: return "Magnetic";
    case BoundedForceModelOrdinal::GravityWell:    return "Gravity";
    case BoundedForceModelOrdinal::DragVolume:     return "Drag";
    }
    return "WindGenerator";
}

bool ParseBoundedForceTomlId(const std::string_view tomlId, BoundedForceModelOrdinal& outModelCode) noexcept
{
    for (uint32_t i = 0u; i < kBoundedForceModelCount; ++i)
    {
        const auto candidate = static_cast<BoundedForceModelOrdinal>(i);
        if (QueryBoundedForceTomlId(candidate) == tomlId)
        {
            outModelCode = candidate;
            return true;
        }
    }
    return false;
}

BoundedForceSource ConstructBoundedForceSource(const BoundedForceModelOrdinal modelCode, const bool chamberScale) noexcept
{
    BoundedForceSource s {};
    s.ModelCode = modelCode;
    s.Enabled   = true;
    s.Falloff   = BoundedForceFalloffOrdinal::Smooth;
    s.Activation = BoundedForceActivationOrdinal::Always;

    switch (modelCode)
    {
    case BoundedForceModelOrdinal::WindGenerator:
        s.Name = "Wind Generator"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = chamberScale ? 8.5f : 18.0f; s.BearingDegrees = chamberScale ? 72.0f : 75.0f;
        s.GustStrength = 0.25f; s.GustFrequencyHz = chamberScale ? 0.18f : 0.14f;
        s.Turbulence = 0.42f; s.TurbulenceScaleM = chamberScale ? 2.2f : 42.0f;
        s.RadiusMeters = chamberScale ? 3.6f : 240.0f; s.HeightMeters = chamberScale ? 5.5f : 220.0f;
        s.HalfXMeters = chamberScale ? 2.8f : 160.0f; s.HalfZMeters = chamberScale ? 3.4f : 220.0f;
        break;
    case BoundedForceModelOrdinal::TwisterColumn:
        s.Name = "Twister Column"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = chamberScale ? 14.5f : 46.0f; s.InnerRadiusMeters = chamberScale ? 0.85f : 28.0f;
        s.CollarRadiusMeters = chamberScale ? 1.75f : 82.0f; s.InflowMps = chamberScale ? 4.5f : 14.0f;
        s.UpdraftMps = chamberScale ? 6.5f : 26.0f; s.HeightMeters = chamberScale ? 5.5f : 1400.0f;
        s.RadiusMeters = chamberScale ? 3.5f : 280.0f; s.TrackBearingDeg = 55.0f; s.TrackSpeedMps = 0.0f; s.SpinSign = 1.0f;
        break;
    case BoundedForceModelOrdinal::JetCorridor:
        s.Name = "Jet Corridor"; s.Reach = BoundedForceReachOrdinal::Box;
        s.Strength = chamberScale ? 11.5f : 26.0f; s.BearingDegrees = chamberScale ? 105.0f : 95.0f;
        s.LengthMeters = chamberScale ? 4.2f : 800.0f; s.InnerRadiusMeters = chamberScale ? 0.85f : 110.0f;
        s.RadiusMeters = chamberScale ? 3.2f : 240.0f; s.HalfXMeters = chamberScale ? 2.2f : 160.0f;
        s.HalfZMeters = chamberScale ? 3.5f : 280.0f; s.HeightMeters = chamberScale ? 3.5f : 240.0f;
        s.CentreMeters[1] = chamberScale ? 1.6f : 0.0f;
        break;
    case BoundedForceModelOrdinal::GustFront:
        s.Name = "Gust Front"; s.Reach = BoundedForceReachOrdinal::Box;
        s.Strength = chamberScale ? 10.5f : 24.0f; s.FrontSpeedMps = chamberScale ? 1.8f : 12.0f;
        s.CrestDepthMeters = chamberScale ? 2.2f : 220.0f; s.HalfWidthMeters = chamberScale ? 4.0f : 650.0f;
        s.HeightMeters = chamberScale ? 4.5f : 480.0f; s.BearingDegrees = chamberScale ? 90.0f : 115.0f;
        s.RadiusMeters = chamberScale ? 3.8f : 320.0f; s.HalfXMeters = chamberScale ? 3.6f : 300.0f;
        s.HalfZMeters = chamberScale ? 2.8f : 220.0f;
        break;
    case BoundedForceModelOrdinal::Microburst:
        s.Name = "Microburst"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = chamberScale ? 12.0f : 28.0f; s.DowndraftMps = chamberScale ? 9.0f : 20.0f;
        s.InnerRadiusMeters = chamberScale ? 0.8f : 70.0f; s.RingRadiusMeters = chamberScale ? 1.8f : 190.0f;
        s.HeightMeters = chamberScale ? 4.8f : 450.0f; s.RadiusMeters = chamberScale ? 3.6f : 340.0f;
        s.CentreMeters[1] = chamberScale ? 3.8f : 220.0f;
        break;
    case BoundedForceModelOrdinal::ThermalPlume:
        s.Name = "Thermal Plume"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = chamberScale ? 8.5f : 14.0f; s.InnerRadiusMeters = chamberScale ? 0.75f : 55.0f;
        s.InflowMps = chamberScale ? 3.2f : 4.0f; s.HeightMeters = chamberScale ? 5.5f : 600.0f;
        s.RadiusMeters = chamberScale ? 3.0f : 210.0f;
        break;
    case BoundedForceModelOrdinal::WindPuff:
        s.Name = "Wind Puff"; s.Reach = BoundedForceReachOrdinal::Sphere;
        s.Strength = chamberScale ? 9.0f : 18.0f; s.BearingDegrees = chamberScale ? 60.0f : 75.0f;
        s.LiftMps = chamberScale ? 2.2f : 1.8f; s.DriftFactor = 0.35f;
        s.RadiusMeters = chamberScale ? 2.4f : 130.0f; s.RadiusYMeters = chamberScale ? 1.6f : 65.0f;
        s.CentreMeters[1] = chamberScale ? 1.5f : 0.0f;
        break;
    case BoundedForceModelOrdinal::BlastWave:
        s.Name = "Blast Outflow"; s.Reach = BoundedForceReachOrdinal::Sphere;
        s.Strength = chamberScale ? 18.0f : 38.0f; s.InitialRadiusM = chamberScale ? 0.35f : 14.0f;
        s.ExpansionMps = chamberScale ? 2.6f : 36.0f; s.ThicknessMeters = chamberScale ? 0.7f : 24.0f;
        s.RadiusMeters = chamberScale ? 3.2f : 280.0f; s.CentreMeters[1] = chamberScale ? 1.0f : 0.0f;
        break;
    case BoundedForceModelOrdinal::VehicleWake:
        s.Name = "Vehicle Wake"; s.Reach = BoundedForceReachOrdinal::Box;
        s.Strength = chamberScale ? 8.0f : 16.0f; s.CraftSpeedMps = chamberScale ? 10.0f : 22.0f;
        s.BearingDegrees = chamberScale ? 30.0f : 20.0f; s.HalfWidthMeters = chamberScale ? 0.9f : 42.0f;
        s.HeightMeters = chamberScale ? 2.2f : 35.0f; s.LengthMeters = chamberScale ? 3.8f : 240.0f;
        s.CirculationMps = 2.4f; s.RadiusMeters = chamberScale ? 3.2f : 180.0f;
        s.HalfXMeters = chamberScale ? 2.2f : 90.0f; s.HalfZMeters = chamberScale ? 3.4f : 160.0f;
        s.CentreMeters[1] = chamberScale ? 0.6f : 0.0f;
        break;
    case BoundedForceModelOrdinal::CurrentZone:
        s.Name = "Current Volume"; s.Reach = BoundedForceReachOrdinal::Box; s.Falloff = BoundedForceFalloffOrdinal::Linear;
        s.Strength = chamberScale ? 6.5f : 12.0f; s.BearingDegrees = 90.0f;
        s.RadiusMeters = chamberScale ? 3.0f : 180.0f; s.HalfXMeters = chamberScale ? 2.6f : 160.0f;
        s.HalfZMeters = chamberScale ? 2.2f : 120.0f; s.HeightMeters = chamberScale ? 3.6f : 140.0f;
        break;
    case BoundedForceModelOrdinal::PointAttractor:
        s.Name = "Attractor"; s.Reach = BoundedForceReachOrdinal::Sphere;
        s.Strength = chamberScale ? 9.5f : 14.0f; s.SwirlAcceleration = chamberScale ? 4.8f : 4.5f;
        s.SwallowRadiusM = chamberScale ? 0.12f : 0.0f; s.RadiusMeters = chamberScale ? 2.8f : 220.0f;
        s.CentreMeters[1] = chamberScale ? 1.6f : 0.0f;
        break;
    case BoundedForceModelOrdinal::PointRepulsor:
        s.Name = "Repulsor"; s.Reach = BoundedForceReachOrdinal::Sphere;
        s.Strength = chamberScale ? 11.5f : 16.0f; s.RadiusMeters = chamberScale ? 2.2f : 190.0f;
        s.CentreMeters[1] = chamberScale ? 1.5f : 0.0f;
        break;
    case BoundedForceModelOrdinal::OrbitSpin:
        s.Name = "Orbit Spin"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = chamberScale ? 9.0f : 12.0f; s.HeightMeters = chamberScale ? 4.5f : 260.0f;
        s.RadiusMeters = chamberScale ? 2.8f : 200.0f;
        break;
    case BoundedForceModelOrdinal::LiftColumn:
        s.Name = "Lift Column"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = chamberScale ? 10.0f : 11.0f; s.HeightMeters = chamberScale ? 5.0f : 300.0f;
        s.RadiusMeters = chamberScale ? 2.4f : 170.0f;
        break;
    case BoundedForceModelOrdinal::MagneticDipole:
        s.Name = "Magnetic Dipole"; s.Reach = BoundedForceReachOrdinal::Sphere;
        s.Strength = chamberScale ? 10.0f : 12.0f; s.GuideRate = chamberScale ? 2.4f : 0.0f;
        s.RadiusMeters = chamberScale ? 2.8f : 210.0f; s.CentreMeters[1] = chamberScale ? 1.6f : 0.0f;
        break;
    case BoundedForceModelOrdinal::GravityWell:
        s.Name = "Gravity Well"; s.Reach = BoundedForceReachOrdinal::Column;
        s.Strength = 9.81f; s.HeightMeters = chamberScale ? 5.0f : 300.0f;
        s.RadiusMeters = chamberScale ? 3.0f : 220.0f;
        break;
    case BoundedForceModelOrdinal::DragVolume:
        s.Name = "Drag Volume"; s.Reach = BoundedForceReachOrdinal::Box; s.Falloff = BoundedForceFalloffOrdinal::Linear;
        s.Strength = chamberScale ? 2.8f : 2.2f; s.BearingDegrees = chamberScale ? 15.0f : 0.0f;
        s.HalfXMeters = chamberScale ? 2.0f : 140.0f; s.HalfZMeters = chamberScale ? 2.4f : 140.0f;
        s.HeightMeters = chamberScale ? 4.0f : 180.0f; s.RadiusMeters = chamberScale ? 2.6f : 180.0f;
        break;
    }
    return s;
}

bool ConvertFluidForceToBoundedSource(
    const ForceModelNode& fluidForce,
    const float simulationTimeSeconds,
    const float floorElevationMeters,
    BoundedForceSource& outSource) noexcept
{
    if (!fluidForce.Enabled)
    {
        return false;
    }

    // Envelope timing weight matching ForceGeneratorCatalog.js nodeWeight()
    float weight = 1.0f;
    if (fluidForce.StartTimeSec > 0.0f || fluidForce.DurationSec > 0.0f || fluidForce.RepeatSec > 0.0f)
    {
        float localT = simulationTimeSeconds - fluidForce.StartTimeSec;
        if (localT < 0.0f)
        {
            return false;
        }
        if (fluidForce.RepeatSec > 0.0f)
        {
            localT = std::fmod(localT, fluidForce.RepeatSec);
        }
        if (fluidForce.DurationSec > 0.0f && localT > fluidForce.DurationSec)
        {
            return false;
        }
        const float fade = std::max(0.0f, fluidForce.FadeSec);
        if (fade > 1.0e-5f)
        {
            const float rise = ClampFloat(localT / fade, 0.0f, 1.0f);
            float fall = 1.0f;
            if (fluidForce.DurationSec > 0.0f)
            {
                fall = ClampFloat((fluidForce.DurationSec - localT) / fade, 0.0f, 1.0f);
            }
            weight = std::min(rise, fall);
        }
    }
    if (weight <= 0.001f)
    {
        return false;
    }

    const float strength = fluidForce.Strength * weight;
    if (std::abs(strength) < 1.0e-4f)
    {
        return false;
    }

    BoundedForceModelOrdinal mapped = BoundedForceModelOrdinal::WindGenerator;
    switch (fluidForce.ModelCode)
    {
    case ForceModelOrdinal::DirectionalWind:
    case ForceModelOrdinal::WindShear:
    case ForceModelOrdinal::CurlNoiseTurbulence:
    case ForceModelOrdinal::BrownianJitter:     mapped = BoundedForceModelOrdinal::WindGenerator;  break;
    case ForceModelOrdinal::DirectedStream:     mapped = BoundedForceModelOrdinal::JetCorridor;    break;
    case ForceModelOrdinal::DirectionalBurst:   mapped = BoundedForceModelOrdinal::WindPuff;       break;
    case ForceModelOrdinal::PointAttractor:
    case ForceModelOrdinal::AxisAttractor:
    case ForceModelOrdinal::Containment:
    case ForceModelOrdinal::Implosion:          mapped = BoundedForceModelOrdinal::PointAttractor; break;
    case ForceModelOrdinal::PointRepulsor:      mapped = BoundedForceModelOrdinal::PointRepulsor;  break;
    case ForceModelOrdinal::Orbit:              mapped = BoundedForceModelOrdinal::OrbitSpin;      break;
    case ForceModelOrdinal::MagneticDipole:     mapped = BoundedForceModelOrdinal::MagneticDipole; break;
    case ForceModelOrdinal::RotationalColumn:
    case ForceModelOrdinal::RotationalRing:
    case ForceModelOrdinal::Spin:               mapped = BoundedForceModelOrdinal::TwisterColumn;  break;
    case ForceModelOrdinal::RadialBurst:
    case ForceModelOrdinal::ShockwaveShell:     mapped = BoundedForceModelOrdinal::BlastWave;      break;
    case ForceModelOrdinal::DragBaffle:         mapped = BoundedForceModelOrdinal::DragVolume;     break;
    case ForceModelOrdinal::ThermalUpdraft:     mapped = BoundedForceModelOrdinal::ThermalPlume;   break;
    }

    outSource = ConstructBoundedForceSource(mapped, true);
    outSource.Token = "fluid_" + fluidForce.NodeId;
    outSource.Name  = fluidForce.Name.empty() ? std::string(QueryBoundedForceTomlId(mapped)) : fluidForce.Name;
    outSource.Enabled = true;
    outSource.Strength = (fluidForce.ModelCode == ForceModelOrdinal::Implosion) ? std::abs(strength) : strength;
    outSource.RadiusMeters = std::max(0.5f, fluidForce.RadiusMeters);
    outSource.CentreMeters = {
        fluidForce.PositionMeters[0],
        fluidForce.PositionMeters[1] - floorElevationMeters,
        fluidForce.PositionMeters[2]
    };
    const std::array<float, 3> dir = SafeNormalizeVector(fluidForce.Direction);
    float bearing = std::atan2(dir[0], dir[2]) * kRadToDegF;
    bearing = std::fmod(bearing + 360.0f, 360.0f);
    outSource.BearingDegrees = bearing;
    outSource.Reach = (mapped == BoundedForceModelOrdinal::TwisterColumn || mapped == BoundedForceModelOrdinal::WindGenerator)
        ? BoundedForceReachOrdinal::Column
        : BoundedForceReachOrdinal::Sphere;
    outSource.HeightMeters = std::max(4.5f, outSource.RadiusMeters * 1.6f);
    outSource.Falloff      = BoundedForceFalloffOrdinal::Smooth;
    outSource.Activation   = BoundedForceActivationOrdinal::Always;
    return true;
}

//------------------------------------------------------------------------------------------------------------------------
//                                             CPU BIT-ACCURATE EVALUATION
//------------------------------------------------------------------------------------------------------------------------

float EvaluateBoundedFalloff(
    const BoundedForceFalloffOrdinal falloff,
    const float distanceMeters,
    const float reachMeters) noexcept
{
    if (falloff == BoundedForceFalloffOrdinal::Uniform)
    {
        return (distanceMeters <= reachMeters) ? 1.0f : 0.0f;
    }
    const double q = ClampDouble(static_cast<double>(distanceMeters) / std::max(1.0e-4, static_cast<double>(reachMeters)), 0.0, 1.0);
    if (q >= 1.0)
    {
        return 0.0f;
    }
    if (falloff == BoundedForceFalloffOrdinal::Linear)
    {
        return static_cast<float>(1.0 - q);
    }
    if (falloff == BoundedForceFalloffOrdinal::InverseSquare)
    {
        return static_cast<float>((1.0 - q * q) / (1.0 + 8.0 * q * q));
    }
    const double s = 1.0 - q * q;
    return static_cast<float>(s * s);
}

BoundedForceActivationReading EvaluateBoundedActivation(
    const BoundedForceSource& source,
    const float simulationTimeSeconds) noexcept
{
    if (!source.Enabled)
    {
        return { 0.0f, 0.0f };
    }
    if (source.Activation == BoundedForceActivationOrdinal::Always)
    {
        return { 1.0f, simulationTimeSeconds };
    }
    float start = source.BeginsSeconds;
    if (source.Activation == BoundedForceActivationOrdinal::Trigger)
    {
        if (!source.TriggerArmed)
        {
            return { 0.0f, 0.0f };
        }
        start = source.TriggeredAtSeconds;
    }
    float local = simulationTimeSeconds - start;
    if (local < 0.0f)
    {
        return { 0.0f, 0.0f };
    }
    if (source.Activation == BoundedForceActivationOrdinal::Window && source.RepeatsSeconds > 0.0f && source.LastsSeconds > 0.0f)
    {
        local = std::fmod(local, source.RepeatsSeconds);
    }
    if (source.LastsSeconds > 0.0f && local > source.LastsSeconds)
    {
        return { 0.0f, local };
    }
    double envelope = (source.RampInSeconds > 1.0e-4f)
        ? Smooth01Double(static_cast<double>(local) / static_cast<double>(source.RampInSeconds))
        : 1.0;
    if (source.LastsSeconds > 0.0f && source.RampOutSeconds > 1.0e-4f)
    {
        envelope *= 1.0 - Smooth01Double(
            (static_cast<double>(local) - static_cast<double>(source.LastsSeconds - source.RampOutSeconds)) /
            static_cast<double>(source.RampOutSeconds));
    }
    return { static_cast<float>(envelope), local };
}

PreparedBoundedForce PrepareBoundedForceSource(
    const BoundedForceSource& source,
    const AmbientWindParameters& wind,
    const float simulationTimeSeconds) noexcept
{
    PreparedBoundedForce prepared {};
    prepared.Source       = source;
    prepared.Contribution = QueryBoundedForceContribution(source.ModelCode);
    const BoundedForceActivationReading activation = EvaluateBoundedActivation(source, simulationTimeSeconds);
    prepared.Envelope       = activation.Envelope;
    prepared.AgeSeconds     = activation.AgeSeconds;
    prepared.ResolvedCentre = ResolveSourceCentre(source, wind, activation.AgeSeconds);

    double boundX = static_cast<double>(prepared.ResolvedCentre[0]);
    double boundZ = static_cast<double>(prepared.ResolvedCentre[2]);
    double bound  = static_cast<double>(source.RadiusMeters > 0.0f ? source.RadiusMeters : 3.0f);

    if (source.ModelCode == BoundedForceModelOrdinal::GustFront || source.Reach == BoundedForceReachOrdinal::Box)
    {
        const BoxExtentMetrics extents = ResolveBoxExtents(source);
        const double turn = static_cast<double>(source.BearingDegrees) * kDegToRad;
        boundX += std::sin(turn) * extents.OffsetZ;
        boundZ -= std::cos(turn) * extents.OffsetZ;
        bound   = std::hypot(extents.HalfX, extents.HalfZ);
    }
    else if (source.ModelCode == BoundedForceModelOrdinal::BlastWave)
    {
        bound = std::min(
            static_cast<double>(source.RadiusMeters),
            static_cast<double>(source.InitialRadiusM) +
            static_cast<double>(source.ExpansionMps) * static_cast<double>(activation.AgeSeconds) +
            3.2 * static_cast<double>(source.ThicknessMeters));
    }

    prepared.BoundX       = static_cast<float>(boundX);
    prepared.BoundZ       = static_cast<float>(boundZ);
    prepared.BoundSquared = static_cast<float>(bound * bound);
    return prepared;
}

void EvaluateAmbientWind(
    const AmbientWindParameters& wind,
    const std::array<float, 3>& worldPositionMeters,
    const float simulationTimeSeconds,
    const float cellSpanMeters,
    std::array<float, 3>& inOutAirStreamMps) noexcept
{
    if (!wind.Enabled || wind.SpeedMps <= 0.0f)
    {
        return;
    }

    const double x = static_cast<double>(worldPositionMeters[0]);
    const double y = static_cast<double>(worldPositionMeters[1]);
    const double z = static_cast<double>(worldPositionMeters[2]);
    const double t = static_cast<double>(simulationTimeSeconds);

    double influence = 1.0;
    if (wind.Bounded && wind.RegionRadiusMeters > 0.0f)
    {
        const double dist = std::hypot(x, z);
        influence = static_cast<double>(EvaluateBoundedFalloff(
            BoundedForceFalloffOrdinal::Smooth, static_cast<float>(dist), wind.RegionRadiusMeters));
        if (influence <= 0.0)
        {
            return;
        }
    }

    const double altKm = std::max(0.0, y - static_cast<double>(wind.GroundHeightM)) / 1000.0;
    double bearing     = static_cast<double>(wind.BearingDegrees) + static_cast<double>(wind.VeerDegrees) * altKm;
    double speedGain   = std::max(0.15, 1.0 + static_cast<double>(wind.Shear) * std::min(altKm, 12.0));
    const double drift = 0.35 * static_cast<double>(wind.SpeedMps) * t;
    const double headX = std::sin(static_cast<double>(wind.BearingDegrees) * kDegToRad);
    const double headZ = -std::cos(static_cast<double>(wind.BearingDegrees) * kDegToRad);

    std::array<double, 2> grad {};
    if (wind.MesoscaleStrength > 0.0f && wind.MesoscaleScaleM > 0.0f)
    {
        const double visible = EvaluateResolvable(static_cast<double>(wind.MesoscaleScaleM) * 2.0, static_cast<double>(cellSpanMeters));
        if (visible > 0.0)
        {
            const double u = (x - headX * drift) / static_cast<double>(wind.MesoscaleScaleM);
            const double v = (z - headZ * drift) / static_cast<double>(wind.MesoscaleScaleM);
            const double speedShift = EvaluateNoiseGradient2D(u, v, wind.NoiseSeed + 11, grad);
            const double turnShift  = EvaluateNoiseGradient2D(u + 37.1, v - 19.7, wind.NoiseSeed + 23, grad);
            speedGain *= 1.0 + static_cast<double>(wind.MesoscaleStrength) * speedShift * visible;
            bearing   += static_cast<double>(wind.MesoscaleStrength) * 55.0 * turnShift * visible;
        }
    }

    const double dirX  = std::sin(bearing * kDegToRad);
    const double dirZ  = -std::cos(bearing * kDegToRad);
    const double along = x * dirX + z * dirZ;
    const double phase = 2.0 * kPiDouble * static_cast<double>(wind.GustFrequencyHz) * t - 0.14 * along;
    const double gust  = 0.62 * std::sin(phase) + 0.38 * std::sin(2.17 * phase + 1.13);
    const double speed = static_cast<double>(wind.SpeedMps) * speedGain * (1.0 + static_cast<double>(wind.GustStrength) * gust) * influence;

    double outX = static_cast<double>(inOutAirStreamMps[0]) + dirX * speed;
    double outY = static_cast<double>(inOutAirStreamMps[1]);
    double outZ = static_cast<double>(inOutAirStreamMps[2]) + dirZ * speed;

    if (wind.IncludeTurbulence && wind.Turbulence > 0.0f)
    {
        const double scale   = std::max(0.4, static_cast<double>(wind.TurbulenceScaleM));
        const double visible = std::max(0.25, EvaluateResolvable(scale * 2.0, static_cast<double>(cellSpanMeters)));
        const double u       = (x - headX * drift) / scale;
        const double v       = (z - headZ * drift) / scale;
        const double gain    = static_cast<double>(wind.Turbulence) * static_cast<double>(wind.SpeedMps) * 0.45 * visible * influence;
        (void)EvaluateNoiseGradient2D(u, v + y / scale * 0.37, wind.NoiseSeed, grad);
        outX += grad[1] * gain;
        outZ -= grad[0] * gain;
        outY += EvaluateNoiseGradient2D(u + 71.3, v + 13.9, wind.NoiseSeed + 5, grad) * gain * 0.2;
    }

    inOutAirStreamMps[0] = static_cast<float>(outX);
    inOutAirStreamMps[1] = static_cast<float>(outY);
    inOutAirStreamMps[2] = static_cast<float>(outZ);
}

bool EvaluatePreparedBoundedForce(
    const PreparedBoundedForce& prepared,
    const AmbientWindParameters& wind,
    const std::array<float, 3>& worldPositionMeters,
    const float simulationTimeSeconds,
    BoundedForceFieldSample& inOutSample) noexcept
{
    if (prepared.Envelope <= 1.0e-5f)
    {
        return false;
    }
    const float boundDx = worldPositionMeters[0] - prepared.BoundX;
    const float boundDz = worldPositionMeters[2] - prepared.BoundZ;
    if (boundDx * boundDx + boundDz * boundDz > prepared.BoundSquared)
    {
        return false;
    }

    const double x = static_cast<double>(worldPositionMeters[0]);
    const double y = static_cast<double>(worldPositionMeters[1]);
    const double z = static_cast<double>(worldPositionMeters[2]);
    const double share = EvaluateSourceReachShare(
        prepared.Source, prepared.ResolvedCentre, x, y, z, static_cast<double>(wind.GroundHeightM));
    if (share <= 0.0)
    {
        return false;
    }

    if (prepared.Contribution == BoundedForceContributionOrdinal::AirStream)
    {
        std::array<double, 3> localStream { 0.0, 0.0, 0.0 };
        EvaluateAirStreamModel(
            prepared.Source, wind, x, y, z,
            static_cast<double>(prepared.AgeSeconds),
            static_cast<double>(prepared.Envelope),
            prepared.ResolvedCentre,
            static_cast<double>(simulationTimeSeconds),
            localStream);
        const double factor = (share >= 0.999) ? 1.0 : share;
        inOutSample.AirStreamMps[0] += static_cast<float>(localStream[0] * factor);
        inOutSample.AirStreamMps[1] += static_cast<float>(localStream[1] * factor);
        inOutSample.AirStreamMps[2] += static_cast<float>(localStream[2] * factor);
        return true;
    }

    if (prepared.Contribution == BoundedForceContributionOrdinal::Acceleration)
    {
        std::array<double, 3> localAccel { 0.0, 0.0, 0.0 };
        EvaluateAccelerationModel(
            prepared.Source, x, y, z,
            static_cast<double>(prepared.Envelope),
            share,
            prepared.ResolvedCentre,
            localAccel);
        inOutSample.AccelerationMps2[0] += static_cast<float>(localAccel[0]);
        inOutSample.AccelerationMps2[1] += static_cast<float>(localAccel[1]);
        inOutSample.AccelerationMps2[2] += static_cast<float>(localAccel[2]);
        return true;
    }

    inOutSample.DampingRatePerSec += static_cast<float>(
        static_cast<double>(prepared.Source.Strength) * share * static_cast<double>(prepared.Envelope));
    return true;
}

BoundedForceFieldSample EvaluateBoundedForceField(
    const AmbientWindParameters& wind,
    const std::span<const PreparedBoundedForce> preparedSources,
    const std::array<float, 3>& worldPositionMeters,
    const float simulationTimeSeconds,
    const float cellSpanMeters) noexcept
{
    BoundedForceFieldSample sample {};
    EvaluateAmbientWind(wind, worldPositionMeters, simulationTimeSeconds, cellSpanMeters, sample.AirStreamMps);
    for (const PreparedBoundedForce& entry : preparedSources)
    {
        (void)EvaluatePreparedBoundedForce(entry, wind, worldPositionMeters, simulationTimeSeconds, sample);
    }
    return sample;
}

BoundedForceGpuRecord PackBoundedForceGpuRecord(const PreparedBoundedForce& prepared) noexcept
{
    const BoundedForceSource& s = prepared.Source;
    BoundedForceGpuRecord gpu {};
    gpu.CentreRadius[0]  = prepared.ResolvedCentre[0];
    gpu.CentreRadius[1]  = prepared.ResolvedCentre[1];
    gpu.CentreRadius[2]  = prepared.ResolvedCentre[2];
    gpu.CentreRadius[3]  = std::max(0.05f, s.RadiusMeters);

    gpu.ModelReachBox[0] = static_cast<float>(static_cast<uint32_t>(s.ModelCode));
    gpu.ModelReachBox[1] = static_cast<float>(static_cast<uint32_t>(s.Reach));
    gpu.ModelReachBox[2] = static_cast<float>(static_cast<uint32_t>(s.Falloff));
    gpu.ModelReachBox[3] = prepared.Envelope;

    gpu.MotionParamsA[0] = s.Strength;
    gpu.MotionParamsA[1] = s.BearingDegrees * kDegToRadF;
    gpu.MotionParamsA[2] = s.HeightMeters;
    gpu.MotionParamsA[3] = prepared.AgeSeconds;

    switch (s.ModelCode)
    {
    case BoundedForceModelOrdinal::TwisterColumn:
        gpu.MotionParamsB[0] = s.InnerRadiusMeters;
        gpu.MotionParamsB[1] = s.CollarRadiusMeters;
        gpu.MotionParamsB[2] = s.InflowMps;
        gpu.MotionParamsB[3] = s.UpdraftMps * (s.SpinSign < 0.0f ? -1.0f : 1.0f);
        break;
    case BoundedForceModelOrdinal::BlastWave:
        gpu.MotionParamsB[0] = s.InitialRadiusM;
        gpu.MotionParamsB[1] = s.ExpansionMps;
        gpu.MotionParamsB[2] = s.ThicknessMeters;
        gpu.MotionParamsB[3] = 0.0f;
        break;
    case BoundedForceModelOrdinal::PointAttractor:
        gpu.MotionParamsB[0] = s.SwallowRadiusM;
        gpu.MotionParamsB[1] = s.SwirlAcceleration;
        gpu.MotionParamsB[2] = 0.0f;
        gpu.MotionParamsB[3] = 0.0f;
        break;
    default:
        gpu.MotionParamsB[0] = s.InnerRadiusMeters;
        gpu.MotionParamsB[1] = s.HalfZMeters;
        gpu.MotionParamsB[2] = s.LengthMeters;
        gpu.MotionParamsB[3] = s.LiftMps;
        break;
    }
    return gpu;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           3D EFFECTOR VOLUME SDF & DISPLACEMENT
//------------------------------------------------------------------------------------------------------------------------

float EvaluateEffectorVolumeSdf(
    const std::array<float, 3>& offsetMeters,
    const EffectorVolumeShapeOrdinal shape,
    const float sizeMeters) noexcept
{
    const float s = std::max(sizeMeters, 0.05f);
    const float dx = offsetMeters[0];
    const float dy = offsetMeters[1];
    const float dz = offsetMeters[2];

    switch (shape)
    {
    case EffectorVolumeShapeOrdinal::Box:
    {
        const float qx = std::abs(dx) - s;
        const float qy = std::abs(dy) - s;
        const float qz = std::abs(dz) - s;
        const float ox = std::max(qx, 0.0f);
        const float oy = std::max(qy, 0.0f);
        const float oz = std::max(qz, 0.0f);
        return std::sqrt(ox * ox + oy * oy + oz * oz) + std::min(std::max({ qx, qy, qz }), 0.0f);
    }
    case EffectorVolumeShapeOrdinal::Torus:
    {
        const float radialXZ = std::hypot(dx, dz) - s;
        return std::hypot(radialXZ, dy) - s * 0.32f;
    }
    case EffectorVolumeShapeOrdinal::Disc:
    {
        const float h  = s * 0.12f;
        const float qx = std::hypot(dx, dz) - s;
        const float qy = std::abs(dy) - h;
        const float ox = std::max(qx, 0.0f);
        const float oy = std::max(qy, 0.0f);
        return std::hypot(ox, oy) + std::min(std::max(qx, qy), 0.0f);
    }
    case EffectorVolumeShapeOrdinal::Cone:
    {
        const float r   = std::hypot(dx, dz);
        const float h   = s;
        const float hh  = ClampFloat((dy + h) / std::max(2.0f * h, 1.0e-4f), 0.0f, 1.0f);
        const float rad = s * (1.0f - hh);
        const float side = (r - rad) * 0.86f;
        const float cap  = std::max(dy - h, -dy - h);
        return std::max(side, cap);
    }
    case EffectorVolumeShapeOrdinal::Sphere:
    default:
        return std::sqrt(dx * dx + dy * dy + dz * dz) - s;
    }
}

float EvaluateEffectorWeight(
    const EffectorVolumeParameters& effector,
    const std::array<float, 3>& worldPositionMeters) noexcept
{
    if (!effector.Enabled || effector.SizeMeters <= 0.01f)
    {
        return 0.0f;
    }
    const std::array<float, 3> offset {
        worldPositionMeters[0] - effector.CentreMeters[0],
        worldPositionMeters[1] - effector.CentreMeters[1],
        worldPositionMeters[2] - effector.CentreMeters[2]
    };
    const float sdf = EvaluateEffectorVolumeSdf(offset, effector.Shape, effector.SizeMeters);
    const float feather = std::max(0.35f, effector.SizeMeters * 0.55f);
    return ClampFloat(1.0f - SmoothStepFloat(0.0f, feather, sdf), 0.0f, 1.0f);
}

EffectorDisplacementResult EvaluateDualEffectorDisplacement(
    const EffectorVolumeParameters& effectorA,
    const EffectorVolumeParameters& effectorB,
    const std::array<float, 3>& anchorPositionMeters,
    const std::array<float, 3>& anchorNormal,
    const float maxHeightMeters) noexcept
{
    EffectorDisplacementResult result {};
    result.DisplacedMeters = anchorPositionMeters;

    const float weightA = EvaluateEffectorWeight(effectorA, anchorPositionMeters);
    const float weightB = EvaluateEffectorWeight(effectorB, anchorPositionMeters);
    const float effW    = std::max(weightA, weightB);
    result.Weight = effW;
    if (effW <= 0.001f)
    {
        return result;
    }

    const std::array<float, 3>& effCentre = (weightA >= weightB) ? effectorA.CentreMeters : effectorB.CentreMeters;
    const float px = (anchorPositionMeters[0] - effCentre[0]) + anchorNormal[0] * 0.35f;
    const float py = (anchorPositionMeters[1] - effCentre[1]) + anchorNormal[1] * 0.35f + 0.001f;
    const float pz = (anchorPositionMeters[2] - effCentre[2]) + anchorNormal[2] * 0.35f;
    const float invLen = 1.0f / std::max(1.0e-6f, std::sqrt(px * px + py * py + pz * pz));
    const float pushX  = px * invLen;
    const float pushY  = py * invLen;
    const float pushZ  = pz * invLen;

    const float dispAmt = std::max(0.18f, std::max(0.02f, maxHeightMeters) * 0.72f) * effW;
    result.DisplacedMeters[0] += (anchorNormal[0] * 0.65f + pushX * 0.55f) * dispAmt;
    result.DisplacedMeters[1] += (anchorNormal[1] * 0.65f + pushY * 0.55f) * dispAmt;
    result.DisplacedMeters[2] += (anchorNormal[2] * 0.65f + pushZ * 0.55f) * dispAmt;
    return result;
}

} // namespace Frontier::SimulationSpace::ForceFields
