/*============================================================================================================================================
                                                              AXISCOORDINATES.H
============================================================================================================================================*/
// 🧩 Axis3D, Axis2D, zero-overhead Scalar3D/Scalar2D aliases, dedicated UVAxes, SpatialTransform, and 16B-aligned .slang GPU layout structs

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Constants/MathConstants.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Frontier::Mathematics
{

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct Axis3D
{
    float X = 0.0f; // [m | rad] - Primary X-axis coordinate or angular component
    float Y = 0.0f; // [m | rad] - Primary Y-axis coordinate or angular component
    float Z = 0.0f; // [m | rad] - Primary Z-axis coordinate or angular component

    [[nodiscard]] constexpr bool operator==(const Axis3D&) const noexcept = default;
};

struct Axis2D
{
    float X = 0.0f; // [m | px]  - Primary horizontal planar coordinate
    float Y = 0.0f; // [m | px]  - Primary vertical planar coordinate

    [[nodiscard]] constexpr bool operator==(const Axis2D&) const noexcept = default;
};

// 📝 Zero-overhead C++20 aliases sharing all operators while expressing non-positional scale, extent, or linear RGB triplets
using Scalar3D = Axis3D;
using Scalar2D = Axis2D;

// 📝 Dedicated separate UV parameter struct preserving explicit .U and .V fields across UDIM tiles
struct UVAxes
{
    float U = 0.0f; // [uv] - Horizontal texture parameter coordinate (TileU + local [0,1])
    float V = 0.0f; // [uv] - Vertical texture parameter coordinate   (TileV + local [0,1])

    [[nodiscard]] constexpr bool operator==(const UVAxes&) const noexcept = default;
};

struct SpatialTransform
{
    Axis3D   Position { 0.0f, 0.0f, 0.0f }; // [m]   - Translation along X, Y, Z axes
    Axis3D   Rotation { 0.0f, 0.0f, 0.0f }; // [rad] - Euler orientation around X, Y, Z axes
    Scalar3D Scale    { 1.0f, 1.0f, 1.0f }; // [-]   - Scale multiplier along X, Y, Z axes

    [[nodiscard]] constexpr bool operator==(const SpatialTransform&) const noexcept = default;
};

struct alignas(16) GPUAxis4
{
    float X = 0.0f; // [-] - First 32-bit float lane
    float Y = 0.0f; // [-] - Second 32-bit float lane
    float Z = 0.0f; // [-] - Third 32-bit float lane
    float W = 0.0f; // [-] - Fourth 32-bit float lane
};

static_assert(sizeof(Axis3D)   == 12u, "Axis3D must occupy 12 contiguous bytes.");
static_assert(sizeof(Axis2D)   == 8u,  "Axis2D must occupy 8 contiguous bytes.");
static_assert(sizeof(UVAxes)   == 8u,  "UVAxes must occupy 8 contiguous bytes.");
static_assert(sizeof(GPUAxis4) == 16u, "GPUAxis4 must occupy 16 aligned bytes for .slang parity.");
static_assert(offsetof(GPUAxis4, W) == 12u, "GPUAxis4::W must sit at byte offset 12.");

//------------------------------------------------------------------------------------------------------------------------
//                                                  FUNCTION PROTOTYPES
//------------------------------------------------------------------------------------------------------------------------

[[nodiscard]] constexpr Axis3D operator+(Axis3D Left, Axis3D Right) noexcept;
[[nodiscard]] constexpr Axis3D operator-(Axis3D Left, Axis3D Right) noexcept;
[[nodiscard]] constexpr Axis3D operator-(Axis3D Operand) noexcept;
[[nodiscard]] constexpr Axis3D operator*(Axis3D Vector, float Factor) noexcept;
[[nodiscard]] constexpr Axis3D operator*(float Factor, Axis3D Vector) noexcept;
[[nodiscard]] constexpr Axis3D HadamardMultiply(Axis3D Left, Axis3D Right) noexcept;

[[nodiscard]] constexpr Axis2D operator+(Axis2D Left, Axis2D Right) noexcept;
[[nodiscard]] constexpr Axis2D operator-(Axis2D Left, Axis2D Right) noexcept;
[[nodiscard]] constexpr Axis2D operator*(Axis2D Vector, float Factor) noexcept;

[[nodiscard]] constexpr UVAxes operator+(UVAxes Left, UVAxes Right) noexcept;
[[nodiscard]] constexpr UVAxes operator-(UVAxes Left, UVAxes Right) noexcept;
[[nodiscard]] constexpr UVAxes operator*(UVAxes Coordinate, float Factor) noexcept;

[[nodiscard]] constexpr float  EvaluateDot(Axis3D Left, Axis3D Right) noexcept;
[[nodiscard]] constexpr float  EvaluateDot(Axis2D Left, Axis2D Right) noexcept;
[[nodiscard]] constexpr float  EvaluateDot(UVAxes Left, UVAxes Right) noexcept;
[[nodiscard]] constexpr Axis3D EvaluateCross(Axis3D Left, Axis3D Right) noexcept;
[[nodiscard]] constexpr float  EvaluateCross2D(UVAxes Left, UVAxes Right) noexcept;

[[nodiscard]] constexpr float  EvaluateLengthSquared(Axis3D Vector) noexcept;
[[nodiscard]] inline    float  EvaluateLength(Axis3D Vector) noexcept;
[[nodiscard]] inline    Axis3D NormalizeAxis(Axis3D Vector, Axis3D Fallback = { 0.0f, 1.0f, 0.0f }) noexcept;
[[nodiscard]] inline    float  EvaluateDistance(Axis3D First, Axis3D Second) noexcept;
[[nodiscard]] inline    float  EvaluateUVDistance(UVAxes First, UVAxes Second) noexcept;

[[nodiscard]] constexpr Axis3D InterpolateLinear(Axis3D Start, Axis3D Finish, float Parameter) noexcept;
[[nodiscard]] constexpr UVAxes InterpolateLinear(UVAxes Start, UVAxes Finish, float Parameter) noexcept;
[[nodiscard]] inline    Axis3D ApplySpatialTransform(const SpatialTransform& Transform, Axis3D LocalAxes) noexcept;
inline    void   EvaluateEulerZyxBasisDegrees(Axis3D EulerDegrees, Axis3D& OutAxisX, Axis3D& OutAxisY, Axis3D& OutAxisZ) noexcept;
[[nodiscard]] inline    Axis3D ExtractEulerZyxDegreesFromBasis(Axis3D AxisX, Axis3D AxisY, Axis3D AxisZ) noexcept;
[[nodiscard]] inline    Axis3D RotateVectorByEulerZyxDegrees(Axis3D Vector, Axis3D EulerDegrees) noexcept;
[[nodiscard]] inline    Axis3D InverseRotateVectorByEulerZyxDegrees(Axis3D Vector, Axis3D EulerDegrees) noexcept;
[[nodiscard]] inline    Axis3D RotateVectorAroundAxisDegrees(Axis3D Vector, Axis3D UnitAxis, float AngleDegrees) noexcept;
[[nodiscard]] constexpr GPUAxis4 PackGPUAxis4(Axis3D XYZ, float W = 1.0f) noexcept;

//------------------------------------------------------------------------------------------------------------------------
//                                                 INLINE IMPLEMENTATIONS
//------------------------------------------------------------------------------------------------------------------------

constexpr Axis3D operator+(Axis3D Left, Axis3D Right) noexcept
{
    return { Left.X + Right.X, Left.Y + Right.Y, Left.Z + Right.Z };
}

constexpr Axis3D operator-(Axis3D Left, Axis3D Right) noexcept
{
    return { Left.X - Right.X, Left.Y - Right.Y, Left.Z - Right.Z };
}

constexpr Axis3D operator-(Axis3D Operand) noexcept
{
    return { -Operand.X, -Operand.Y, -Operand.Z };
}

constexpr Axis3D operator*(Axis3D Vector, float Factor) noexcept
{
    return { Vector.X * Factor, Vector.Y * Factor, Vector.Z * Factor };
}

constexpr Axis3D operator*(float Factor, Axis3D Vector) noexcept
{
    return { Vector.X * Factor, Vector.Y * Factor, Vector.Z * Factor };
}

constexpr Axis3D HadamardMultiply(Axis3D Left, Axis3D Right) noexcept
{
    return { Left.X * Right.X, Left.Y * Right.Y, Left.Z * Right.Z };
}

constexpr Axis2D operator+(Axis2D Left, Axis2D Right) noexcept
{
    return { Left.X + Right.X, Left.Y + Right.Y };
}

constexpr Axis2D operator-(Axis2D Left, Axis2D Right) noexcept
{
    return { Left.X - Right.X, Left.Y - Right.Y };
}

constexpr Axis2D operator*(Axis2D Vector, float Factor) noexcept
{
    return { Vector.X * Factor, Vector.Y * Factor };
}

constexpr UVAxes operator+(UVAxes Left, UVAxes Right) noexcept
{
    return { Left.U + Right.U, Left.V + Right.V };
}

constexpr UVAxes operator-(UVAxes Left, UVAxes Right) noexcept
{
    return { Left.U - Right.U, Left.V - Right.V };
}

constexpr UVAxes operator*(UVAxes Coordinate, float Factor) noexcept
{
    return { Coordinate.U * Factor, Coordinate.V * Factor };
}

constexpr float EvaluateDot(Axis3D Left, Axis3D Right) noexcept
{
    return Left.X * Right.X + Left.Y * Right.Y + Left.Z * Right.Z;
}

constexpr float EvaluateDot(Axis2D Left, Axis2D Right) noexcept
{
    return Left.X * Right.X + Left.Y * Right.Y;
}

constexpr float EvaluateDot(UVAxes Left, UVAxes Right) noexcept
{
    return Left.U * Right.U + Left.V * Right.V;
}

constexpr Axis3D EvaluateCross(Axis3D Left, Axis3D Right) noexcept
{
    return {
        Left.Y * Right.Z - Left.Z * Right.Y,
        Left.Z * Right.X - Left.X * Right.Z,
        Left.X * Right.Y - Left.Y * Right.X,
    };
}

constexpr float EvaluateCross2D(UVAxes Left, UVAxes Right) noexcept
{
    return Left.U * Right.V - Left.V * Right.U;
}

constexpr float EvaluateLengthSquared(Axis3D Vector) noexcept
{
    return EvaluateDot(Vector, Vector);
}

inline float EvaluateLength(Axis3D Vector) noexcept
{
    return std::sqrt(EvaluateLengthSquared(Vector));
}

inline Axis3D NormalizeAxis(Axis3D Vector, Axis3D Fallback) noexcept
{
    const float LengthSq = EvaluateLengthSquared(Vector);
    if (LengthSq <= Constants::SingleEpsilon * Constants::SingleEpsilon)
    {
        return Fallback;
    }
    const float InvLength = 1.0f / std::sqrt(LengthSq);
    return Vector * InvLength;
}

inline float EvaluateDistance(Axis3D First, Axis3D Second) noexcept
{
    return EvaluateLength(Second - First);
}

inline float EvaluateUVDistance(UVAxes First, UVAxes Second) noexcept
{
    const UVAxes Delta = Second - First;
    return std::sqrt(EvaluateDot(Delta, Delta));
}

constexpr Axis3D InterpolateLinear(Axis3D Start, Axis3D Finish, float Parameter) noexcept
{
    return Start + (Finish - Start) * Parameter;
}

constexpr UVAxes InterpolateLinear(UVAxes Start, UVAxes Finish, float Parameter) noexcept
{
    return Start + (Finish - Start) * Parameter;
}

inline Axis3D ApplySpatialTransform(const SpatialTransform& Transform, Axis3D LocalAxes) noexcept
{
    Axis3D Scaled = HadamardMultiply(LocalAxes, Transform.Scale);

    const float CosX = std::cos(Transform.Rotation.X), SinX = std::sin(Transform.Rotation.X);
    const float CosY = std::cos(Transform.Rotation.Y), SinY = std::sin(Transform.Rotation.Y);
    const float CosZ = std::cos(Transform.Rotation.Z), SinZ = std::sin(Transform.Rotation.Z);

    // ① Rotate around X-axis
    const Axis3D RotX {
        Scaled.X,
        Scaled.Y * CosX - Scaled.Z * SinX,
        Scaled.Y * SinX + Scaled.Z * CosX,
    };
    // ② Rotate around Y-axis
    const Axis3D RotXY {
        RotX.X * CosY + RotX.Z * SinY,
        RotX.Y,
        -RotX.X * SinY + RotX.Z * CosY,
    };
    // ③ Rotate around Z-axis + translate
    const Axis3D RotXYZ {
        RotXY.X * CosZ - RotXY.Y * SinZ,
        RotXY.X * SinZ + RotXY.Y * CosZ,
        RotXY.Z,
    };
    return RotXYZ + Transform.Position;
}

inline void EvaluateEulerZyxBasisDegrees(Axis3D EulerDegrees, Axis3D& OutAxisX, Axis3D& OutAxisY, Axis3D& OutAxisZ) noexcept
{
    const float RollRad  = EulerDegrees.X * Constants::DegToRadFloat;
    const float PitchRad = EulerDegrees.Y * Constants::DegToRadFloat;
    const float YawRad   = EulerDegrees.Z * Constants::DegToRadFloat;
    const float Cx = std::cos(RollRad),  Sx = std::sin(RollRad);
    const float Cy = std::cos(PitchRad), Sy = std::sin(PitchRad);
    const float Cz = std::cos(YawRad),   Sz = std::sin(YawRad);

    OutAxisX = { Cz * Cy,                  Sz * Cy,                  -Sy      };
    OutAxisY = { Cz * Sy * Sx - Sz * Cx,   Sz * Sy * Sx + Cz * Cx,    Cy * Sx };
    OutAxisZ = { Cz * Sy * Cx + Sz * Sx,   Sz * Sy * Cx - Cz * Sx,    Cy * Cx };
}

inline Axis3D ExtractEulerZyxDegreesFromBasis(Axis3D AxisX, Axis3D AxisY, Axis3D AxisZ) noexcept
{
    const Axis3D UnitX = NormalizeAxis(AxisX, { 1.0f, 0.0f, 0.0f });
    const Axis3D UnitY = NormalizeAxis(AxisY, { 0.0f, 1.0f, 0.0f });
    const Axis3D UnitZ = NormalizeAxis(AxisZ, { 0.0f, 0.0f, 1.0f });

    const float SinPitch = (UnitX.Z < -1.0f) ? 1.0f : ((UnitX.Z > 1.0f) ? -1.0f : -UnitX.Z);
    const float PitchRad = std::asin(SinPitch);
    float       RollRad  = 0.0f;
    float       YawRad   = 0.0f;

    if (std::fabs(UnitX.Z) < 0.999999f)
    {
        RollRad = std::atan2(UnitY.Z, UnitZ.Z);
        YawRad  = std::atan2(UnitX.Y, UnitX.X);
    }
    else
    {
        RollRad = 0.0f;
        YawRad  = std::atan2(-UnitY.X, UnitY.Y);
    }

    return {
        RollRad  * Constants::RadToDegFloat,
        PitchRad * Constants::RadToDegFloat,
        YawRad   * Constants::RadToDegFloat,
    };
}

inline Axis3D RotateVectorByEulerZyxDegrees(Axis3D Vector, Axis3D EulerDegrees) noexcept
{
    Axis3D AxisX {}, AxisY {}, AxisZ {};
    EvaluateEulerZyxBasisDegrees(EulerDegrees, AxisX, AxisY, AxisZ);
    return AxisX * Vector.X + AxisY * Vector.Y + AxisZ * Vector.Z;
}

inline Axis3D InverseRotateVectorByEulerZyxDegrees(Axis3D Vector, Axis3D EulerDegrees) noexcept
{
    Axis3D AxisX {}, AxisY {}, AxisZ {};
    EvaluateEulerZyxBasisDegrees(EulerDegrees, AxisX, AxisY, AxisZ);
    return {
        EvaluateDot(Vector, AxisX),
        EvaluateDot(Vector, AxisY),
        EvaluateDot(Vector, AxisZ),
    };
}

inline Axis3D RotateVectorAroundAxisDegrees(Axis3D Vector, Axis3D UnitAxis, float AngleDegrees) noexcept
{
    const Axis3D K   = NormalizeAxis(UnitAxis, { 0.0f, 0.0f, 1.0f });
    const float  Rad = AngleDegrees * Constants::DegToRadFloat;
    const float  C   = std::cos(Rad);
    const float  S   = std::sin(Rad);
    return Vector * C + EvaluateCross(K, Vector) * S + K * (EvaluateDot(K, Vector) * (1.0f - C));
}

/// Composes exact physical wheel 3x3 orientation R_wheel = R_chassis * Rz(-SteerRad) * Rx(SignedCamberRad) * Ry(SpinRad)
/// in RightHandedZUp (+X forward, +Y left axle, +Z up) so spin occurs strictly around the wheel's local Y-axle BEFORE
/// camber tilt and steering yaw — eliminating camber-into-toe precession wobble across full 360° wheel revolutions.
inline Axis3D ComposeArticulatedWheelEulerZyxDegrees(
    Axis3D ChassisEulerDegreesZUp,
    float  SteerAngleRad,
    float  SignedCamberRad,
    float  SpinAngleRad) noexcept
{
    const float Cp = std::cos(SpinAngleRad),    Sp = std::sin(SpinAngleRad);
    const float Cc = std::cos(SignedCamberRad), Sc = std::sin(SignedCamberRad);
    const float Cs = std::cos(-SteerAngleRad),  Ss = std::sin(-SteerAngleRad);

    // 1. Ry(SpinAngleRad) columns in local wheel space
    //    Col0 = ( Cp, 0, -Sp), Col1 = (0, 1, 0), Col2 = ( Sp, 0, Cp)
    // 2. Rx(SignedCamberRad) * Ry(SpinAngleRad)
    const Axis3D Cam0 {  Cp,  Sp * Sc, -Sp * Cc };
    const Axis3D Cam1 { 0.0f, Cc,       Sc      };
    const Axis3D Cam2 {  Sp, -Cp * Sc,  Cp * Cc };

    // 3. Rz(-SteerAngleRad) * Rx(SignedCamberRad) * Ry(SpinAngleRad) in chassis local space
    const Axis3D Loc0 { Cs * Cam0.X - Ss * Cam0.Y, Ss * Cam0.X + Cs * Cam0.Y, Cam0.Z };
    const Axis3D Loc1 { Cs * Cam1.X - Ss * Cam1.Y, Ss * Cam1.X + Cs * Cam1.Y, Cam1.Z };
    const Axis3D Loc2 { Cs * Cam2.X - Ss * Cam2.Y, Ss * Cam2.X + Cs * Cam2.Y, Cam2.Z };

    // 4. R_chassis * Loc
    Axis3D ChassisX {}, ChassisY {}, ChassisZ {};
    EvaluateEulerZyxBasisDegrees(ChassisEulerDegreesZUp, ChassisX, ChassisY, ChassisZ);
    const Axis3D World0 = ChassisX * Loc0.X + ChassisY * Loc0.Y + ChassisZ * Loc0.Z;
    const Axis3D World1 = ChassisX * Loc1.X + ChassisY * Loc1.Y + ChassisZ * Loc1.Z;
    const Axis3D World2 = ChassisX * Loc2.X + ChassisY * Loc2.Y + ChassisZ * Loc2.Z;

    return ExtractEulerZyxDegreesFromBasis(World0, World1, World2);
}

constexpr GPUAxis4 PackGPUAxis4(Axis3D XYZ, float W) noexcept
{
    return { XYZ.X, XYZ.Y, XYZ.Z, W };
}

} // namespace Frontier::Mathematics
