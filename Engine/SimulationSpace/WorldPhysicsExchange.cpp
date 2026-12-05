/*============================================================================================================================================
                                                       WORLDPHYSICSEXCHANGE.CPP
============================================================================================================================================*/
// 🧩 Dedicated 120 Hz Jolt PhysicsThread + wait-free ThreadBoundaryExchange coupling WorldSceneSpecification, ConvexHull colliders,
//    7-category Jolt constraints, GRIT .tyrx Pacejka MF6.1 vehicle dynamics, live Gizmo pose directives, and visual 3D Neo-Hookean FEM tyres

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/SimulationSpace/WorldPhysicsExchange.h"

#include "Engine/ComponentClass/ControlVehicleClassBuilder.h"
#include "Engine/Constants/MathConstants.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string_view>

namespace Frontier::SimulationSpace
{

namespace
{

using namespace Frontier::Mathematics;
using namespace Frontier::SimulationSpace::PhysicsSpace;

[[nodiscard]] Axis3D ConvertZUpToJoltYUp(const Axis3D& VecZUp) noexcept
{
    return ConvertVectorBetweenBases(VecZUp, WorldCoordinateBasis::RightHandedZUp, WorldCoordinateBasis::RightHandedYUp);
}

[[nodiscard]] Axis3D ConvertJoltYUpToZUp(const Axis3D& VecYUp) noexcept
{
    return ConvertVectorBetweenBases(VecYUp, WorldCoordinateBasis::RightHandedYUp, WorldCoordinateBasis::RightHandedZUp);
}

[[nodiscard]] RigidOrientationQuaternion ConvertEulerZUpToJoltQuatYUp(const Axis3D& EulerDegZUp) noexcept
{
    Axis3D UnitXZUp {}, UnitYZUp {}, UnitZZUp {};
    EvaluateEulerZyxBasisDegrees(EulerDegZUp, UnitXZUp, UnitYZUp, UnitZZUp);

    // Local (+X_ZUp, +Y_ZUp, +Z_ZUp) corresponds to Jolt YUp (+X_YUp, -Z_YUp, +Y_YUp)
    const Axis3D Col0 = ConvertZUpToJoltYUp(UnitXZUp);
    const Axis3D Col1 = ConvertZUpToJoltYUp(UnitZZUp);
    const Axis3D NegY = ConvertZUpToJoltYUp(UnitYZUp);
    const Axis3D Col2 { -NegY.X, -NegY.Y, -NegY.Z };

    // Extract unit quaternion from 3x3 rotation matrix columns [Col0, Col1, Col2]
    const float M00 = Col0.X, M01 = Col1.X, M02 = Col2.X;
    const float M10 = Col0.Y, M11 = Col1.Y, M12 = Col2.Y;
    const float M20 = Col0.Z, M21 = Col1.Z, M22 = Col2.Z;
    const float Trace = M00 + M11 + M22;

    RigidOrientationQuaternion Q {};
    if (Trace > 0.0f)
    {
        const float S = std::sqrt(Trace + 1.0f) * 2.0f;
        Q.W = 0.25f * S;
        Q.X = (M21 - M12) / S;
        Q.Y = (M02 - M20) / S;
        Q.Z = (M10 - M01) / S;
    }
    else if (M00 > M11 && M00 > M22)
    {
        const float S = std::sqrt(1.0f + M00 - M11 - M22) * 2.0f;
        Q.W = (M21 - M12) / S;
        Q.X = 0.25f * S;
        Q.Y = (M01 + M10) / S;
        Q.Z = (M02 + M20) / S;
    }
    else if (M11 > M22)
    {
        const float S = std::sqrt(1.0f + M11 - M00 - M22) * 2.0f;
        Q.W = (M02 - M20) / S;
        Q.X = (M01 + M10) / S;
        Q.Y = 0.25f * S;
        Q.Z = (M12 + M21) / S;
    }
    else
    {
        const float S = std::sqrt(1.0f + M22 - M00 - M11) * 2.0f;
        Q.W = (M10 - M01) / S;
        Q.X = (M02 + M20) / S;
        Q.Y = (M12 + M21) / S;
        Q.Z = 0.25f * S;
    }
    const float Len = std::sqrt(Q.X * Q.X + Q.Y * Q.Y + Q.Z * Q.Z + Q.W * Q.W);
    if (Len > 1.0e-6f)
    {
        const float Inv = 1.0f / Len;
        Q.X *= Inv; Q.Y *= Inv; Q.Z *= Inv; Q.W *= Inv;
    }
    else
    {
        Q = { 0.0f, 0.0f, 0.0f, 1.0f };
    }
    return Q;
}

[[nodiscard]] Axis3D RotateByJoltQuat(const RigidOrientationQuaternion& Q, const Axis3D& V) noexcept
{
    const float Tx = 2.0f * (Q.Y * V.Z - Q.Z * V.Y);
    const float Ty = 2.0f * (Q.Z * V.X - Q.X * V.Z);
    const float Tz = 2.0f * (Q.X * V.Y - Q.Y * V.X);
    return {
        V.X + Q.W * Tx + (Q.Y * Tz - Q.Z * Ty),
        V.Y + Q.W * Ty + (Q.Z * Tx - Q.X * Tz),
        V.Z + Q.W * Tz + (Q.X * Ty - Q.Y * Tx),
    };
}

[[nodiscard]] Axis3D ConvertJoltQuatYUpToEulerZUp(const RigidOrientationQuaternion& Q) noexcept
{
    const Axis3D UnitXZUp = ConvertJoltYUpToZUp(RotateByJoltQuat(Q, { 1.0f, 0.0f, 0.0f }));
    const Axis3D UnitYZUp = ConvertJoltYUpToZUp(RotateByJoltQuat(Q, { 0.0f, 0.0f, -1.0f }));
    const Axis3D UnitZZUp = ConvertJoltYUpToZUp(RotateByJoltQuat(Q, { 0.0f, 1.0f, 0.0f }));
    return ExtractEulerZyxDegreesFromBasis(UnitXZUp, UnitYZUp, UnitZZUp);
}

[[nodiscard]] std::string LowerAscii(std::string_view Text)
{
    std::string Out(Text.size(), '\0');
    for (size_t I = 0u; I < Text.size(); ++I)
    {
        Out[I] = static_cast<char>(std::tolower(static_cast<unsigned char>(Text[I])));
    }
    return Out;
}

[[nodiscard]] bool ContainsToken(std::string_view LowerHaystack, std::string_view Needle) noexcept
{
    return LowerHaystack.find(Needle) != std::string_view::npos;
}

[[nodiscard]] int32_t IdentifyWheelCornerIndex(std::string_view LowerTitle) noexcept
{
    if (ContainsToken(LowerTitle, "portal") || ContainsToken(LowerTitle, "clone"))
    {
        return -1;
    }
    const bool HasWheelWord = ContainsToken(LowerTitle, "wheel");
    if (!HasWheelWord)
    {
        return -1;
    }
    if (ContainsToken(LowerTitle, "wheel fl") || ContainsToken(LowerTitle, "wheel_fl") ||
        ContainsToken(LowerTitle, "wheelfl")  || ContainsToken(LowerTitle, "front left") ||
        ContainsToken(LowerTitle, "-wheel-fl"))
    {
        return 0;
    }
    if (ContainsToken(LowerTitle, "wheel fr") || ContainsToken(LowerTitle, "wheel_fr") ||
        ContainsToken(LowerTitle, "wheelfr")  || ContainsToken(LowerTitle, "front right") ||
        ContainsToken(LowerTitle, "-wheel-fr"))
    {
        return 1;
    }
    if (ContainsToken(LowerTitle, "wheel rl") || ContainsToken(LowerTitle, "wheel_rl") ||
        ContainsToken(LowerTitle, "wheelrl")  || ContainsToken(LowerTitle, "rear left") ||
        ContainsToken(LowerTitle, "-wheel-rl"))
    {
        return 2;
    }
    if (ContainsToken(LowerTitle, "wheel rr") || ContainsToken(LowerTitle, "wheel_rr") ||
        ContainsToken(LowerTitle, "wheelrr")  || ContainsToken(LowerTitle, "rear right") ||
        ContainsToken(LowerTitle, "-wheel-rr"))
    {
        return 3;
    }
    return -1;
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                  WORLD PHYSICS EXCHANGE
//------------------------------------------------------------------------------------------------------------------------

WorldPhysicsExchange::~WorldPhysicsExchange() noexcept
{
    StopSession(nullptr, nullptr, false);
}

std::vector<Axis3D> WorldPhysicsExchange::ExtractConvexHullSupportVerticesYUp(
    const SpatialAcceleration::ClusterPyramid& Pyramid,
    float                                      ScaleX,
    float                                      ScaleY,
    float                                      ScaleZ,
    uint32_t                                   MaxSupportVertices)
{
    std::vector<Axis3D> Out {};
    if (Pyramid.Positions.empty() || MaxSupportVertices < 4u)
    {
        return Out;
    }

    // 42 well-distributed unit directions (6 axes + 12 edge diagonals + 8 octants + 16 mid-latitude vectors)
    static constexpr std::array<Axis3D, 42u> kDirs {{
        {  1.0f,  0.0f,  0.0f }, { -1.0f,  0.0f,  0.0f },
        {  0.0f,  1.0f,  0.0f }, {  0.0f, -1.0f,  0.0f },
        {  0.0f,  0.0f,  1.0f }, {  0.0f,  0.0f, -1.0f },
        {  1.0f,  1.0f,  0.0f }, {  1.0f, -1.0f,  0.0f }, { -1.0f,  1.0f,  0.0f }, { -1.0f, -1.0f,  0.0f },
        {  1.0f,  0.0f,  1.0f }, {  1.0f,  0.0f, -1.0f }, { -1.0f,  0.0f,  1.0f }, { -1.0f,  0.0f, -1.0f },
        {  0.0f,  1.0f,  1.0f }, {  0.0f,  1.0f, -1.0f }, {  0.0f, -1.0f,  1.0f }, {  0.0f, -1.0f, -1.0f },
        {  1.0f,  1.0f,  1.0f }, {  1.0f,  1.0f, -1.0f }, {  1.0f, -1.0f,  1.0f }, {  1.0f, -1.0f, -1.0f },
        { -1.0f,  1.0f,  1.0f }, { -1.0f,  1.0f, -1.0f }, { -1.0f, -1.0f,  1.0f }, { -1.0f, -1.0f, -1.0f },
        {  2.0f,  1.0f,  0.5f }, {  2.0f, -1.0f,  0.5f }, { -2.0f,  1.0f,  0.5f }, { -2.0f, -1.0f,  0.5f },
        {  2.0f,  1.0f, -0.5f }, {  2.0f, -1.0f, -0.5f }, { -2.0f,  1.0f, -0.5f }, { -2.0f, -1.0f, -0.5f },
        {  0.5f,  2.0f,  1.0f }, { -0.5f,  2.0f,  1.0f }, {  0.5f, -2.0f,  1.0f }, { -0.5f, -2.0f,  1.0f },
        {  0.5f,  1.0f,  2.0f }, { -0.5f,  1.0f,  2.0f }, {  0.5f, -1.0f, -2.0f }, { -0.5f, -1.0f, -2.0f },
    }};

    const uint32_t DirCount = std::min<uint32_t>(MaxSupportVertices, static_cast<uint32_t>(kDirs.size()));
    std::array<float, 42u>  BestProj {};
    std::array<Axis3D, 42u> BestVert {};
    BestProj.fill(-1.0e30f);

    const std::size_t TotalV = Pyramid.Positions.size();
    const std::size_t Stride = (TotalV > 8192u) ? (TotalV / 4096u) : 1u;

    for (std::size_t I = 0u; I < TotalV; I += Stride)
    {
        const auto& P = Pyramid.Positions[I];
        const Axis3D ScaledZUp { P.X * ScaleX, P.Y * ScaleY, P.Z * ScaleZ };
        const Axis3D PtYUp = ConvertZUpToJoltYUp(ScaledZUp);
        if (!std::isfinite(PtYUp.X) || !std::isfinite(PtYUp.Y) || !std::isfinite(PtYUp.Z))
        {
            continue;
        }
        for (uint32_t D = 0u; D < DirCount; ++D)
        {
            const float Dot = PtYUp.X * kDirs[D].X + PtYUp.Y * kDirs[D].Y + PtYUp.Z * kDirs[D].Z;
            if (Dot > BestProj[D])
            {
                BestProj[D] = Dot;
                BestVert[D] = PtYUp;
            }
        }
    }

    Out.reserve(DirCount);
    for (uint32_t D = 0u; D < DirCount; ++D)
    {
        if (BestProj[D] <= -1.0e29f)
        {
            continue;
        }
        bool Duplicate = false;
        for (const Axis3D& Existing : Out)
        {
            const float Dx = Existing.X - BestVert[D].X;
            const float Dy = Existing.Y - BestVert[D].Y;
            const float Dz = Existing.Z - BestVert[D].Z;
            if (Dx * Dx + Dy * Dy + Dz * Dz < 4.0e-6f)
            {
                Duplicate = true;
                break;
            }
        }
        if (!Duplicate)
        {
            Out.push_back(BestVert[D]);
        }
    }
    return Out;
}

bool WorldPhysicsExchange::StartSession(
    GeometricRaster::WorldSceneSpecification& Scene,
    OutlinerPanel*                            BoundOutliner,
    const WorldPhysicsExchangeConfiguration&  Configuration)
{
    StopSession(nullptr, nullptr, false);

    ActiveConfiguration_ = Configuration;
    ActiveConfiguration_.FixedStepHz = std::clamp(Configuration.FixedStepHz, 30.0f, 240.0f);

    // 1. Load GRIT .tyrx tyre specification (defaulting to Projects/AutoSpace/Content/Physics/PilotSportCup2_305_30ZR20.tyrx)
    std::filesystem::path TyrxPath = ActiveConfiguration_.TyrxResourcePath;
    if (TyrxPath.empty() && !ActiveConfiguration_.RepositoryRootPath.empty())
    {
        TyrxPath = ActiveConfiguration_.RepositoryRootPath / "Projects" / "AutoSpace" / "Content" / "Physics" / "PilotSportCup2_305_30ZR20.tyrx";
    }
    LoadedTyrx_ = Codecs::GritTyrxCodec::LoadOrDefault(TyrxPath);

    // 2. Capture pre-Play Edit-mode transforms for exact restoration on StopSession
    SavedClusters_.clear();
    SavedClusters_.reserve(Scene.ClusterInstances.size());
    for (uint32_t I = 0u; I < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++I)
    {
        const auto& Inst = Scene.ClusterInstances[I];
        SavedClusters_.push_back(SavedEditClusterTransform {
            I,
            Inst.WorldTranslation,
            { Inst.RotationXDegrees, Inst.RotationYDegrees, Inst.RotationZDegrees },
            Inst.UniformScale,
            Inst.NonUniformScale,
        });
    }

    SavedOutliner_.clear();
    std::vector<OutlinerSlotToken> ClusterToOutliner(Scene.ClusterInstances.size());
    std::vector<std::string>       ClusterLowerTitles(Scene.ClusterInstances.size());
    if (BoundOutliner != nullptr)
    {
        for (const auto& Entry : BoundOutliner->QueryEntries())
        {
            if (Entry.Category == ConstructSlotCategory::Folder)
            {
                continue;
            }
            SavedOutliner_.push_back(SavedEditOutlinerTransform {
                Entry.Token,
                Entry.PositionX, Entry.PositionY, Entry.PositionZ,
                Entry.RotationX, Entry.RotationY, Entry.RotationZ,
                Entry.ScaleX,    Entry.ScaleY,    Entry.ScaleZ,
            });
            if (Entry.BoundClusterInstanceOrdinal < Scene.ClusterInstances.size())
            {
                ClusterToOutliner[Entry.BoundClusterInstanceOrdinal]  = Entry.Token;
                ClusterLowerTitles[Entry.BoundClusterInstanceOrdinal] = LowerAscii(Entry.Title);
            }
        }
    }

    // 3. Initialize 120 Hz Jolt PhysicsExtension (RightHandedYUp matching VehiclePhysicsRig)
    PhysicsSimulationParameters PhysParams {};
    PhysParams.GravityMps2        = { 0.0f, -9.80665f, 0.0f };
    PhysParams.FixedStepHz        = ActiveConfiguration_.FixedStepHz;
    PhysParams.MaxSubstepsPerTick = 4u;
    PhysicsWorld_                 = std::make_unique<PhysicsExtension>(PhysParams);
    if (!PhysicsWorld_->Initialize())
    {
        PhysicsWorld_.reset();
        return false;
    }

    StaticBodyCount_     = 0u;
    DynamicBodyCount_    = 0u;
    ConvexHullBodyCount_ = 0u;
    StepCounter_         = 0ull;
    SimulatedSeconds_    = 0.0;
    ClusterBodies_.clear();
    JointEntries_.clear();
    ClusterToBodyEntry_.assign(Scene.ClusterInstances.size(), -1);

    // 4. Identify Hero / ControlVehicle Chassis + 4 Articulated Wheel Corners (works across lobbies and the default WorldSpace)
    HeroVehicleActive_  = false;
    HeroChassisCluster_ = UINT32_MAX;
    HeroWheelClusters_  = { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX };
    HeroChassisSlot_    = {};
    HeroWheelSlots_     = {};

    for (uint32_t I = 0u; I < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++I)
    {
        const auto& Inst = Scene.ClusterInstances[I];
        if (!Inst.VisibilityEnabled || Inst.PyramidAsset == nullptr)
        {
            continue;
        }
        const std::string& Title = ClusterLowerTitles[I];
        if (ContainsToken(Title, "portal") || ContainsToken(Title, "clone"))
        {
            continue;
        }
        const int32_t WheelCorner = IdentifyWheelCornerIndex(Title);
        if (WheelCorner >= 0 && WheelCorner < 4)
        {
            if ((ContainsToken(Title, "hero") || ContainsToken(Title, "training")) &&
                HeroWheelClusters_[static_cast<size_t>(WheelCorner)] == UINT32_MAX)
            {
                HeroWheelClusters_[static_cast<size_t>(WheelCorner)] = I;
                HeroWheelSlots_[static_cast<size_t>(WheelCorner)]    = ClusterToOutliner[I];
            }
            continue;
        }
        if (HeroChassisCluster_ == UINT32_MAX &&
            (Title.rfind("hero ", 0u) == 0u ||
             Title.rfind("hero_", 0u) == 0u ||
             ContainsToken(Title, "hero coupe") ||
             ContainsToken(Title, "hero_coupe") ||
             ContainsToken(Title, "hero vehicle") ||
             ContainsToken(Title, "hero_vehicle") ||
             ContainsToken(Title, "hero gt") ||
             ContainsToken(Title, "hero_gt") ||
             ContainsToken(Title, "training hero") ||
             ContainsToken(Title, "training_hero") ||
             ContainsToken(Title, "vehicle-hero") ||
             ContainsToken(Title, "herocoupe") ||
             Title == "controlvehicle" ||
             Title == "control vehicle" ||
             Title == "control_vehicle"))
        {
            HeroChassisCluster_ = I;
            HeroChassisSlot_    = ClusterToOutliner[I];
        }
    }

    if (HeroChassisCluster_ < Scene.ClusterInstances.size())
    {
        const float ChassisRestZ = Scene.ClusterInstances[HeroChassisCluster_].WorldTranslation.Z;
        if (std::fabs(ChassisRestZ - ActiveConfiguration_.FloorPlaneZMeters) < 0.25f)
        {
            ActiveConfiguration_.FloorPlaneZMeters = ChassisRestZ;
        }
    }

    // Analytical studio / proving-ground floor collider flush at FloorPlaneZMeters
    {
        RigidBodyDescriptor FloorDesc {};
        FloorDesc.MotionCategory          = RigidMotionCategory::Static;
        FloorDesc.Shape.ShapeCategory     = CollisionShapeCategory::Box;
        FloorDesc.Shape.HalfExtentsMeters = { 500.0f, 0.5f, 500.0f };
        FloorDesc.Shape.Friction          = 0.92f;
        FloorDesc.PositionMeters          = { 0.0f, ActiveConfiguration_.FloorPlaneZMeters - 0.5f, 0.0f };
        FloorDesc.CollisionChannel        = static_cast<uint16_t>(CollisionLayerChannel::StaticEnvironment);
        if (PhysicsWorld_->IssueRigidBody(FloorDesc).Valid())
        {
            ++StaticBodyCount_;
        }
    }

    if (!Scene.Portals.empty())
    {
        RigidBodyDescriptor WorldBDeck {};
        WorldBDeck.MotionCategory          = RigidMotionCategory::Static;
        WorldBDeck.Shape.ShapeCategory     = CollisionShapeCategory::Box;
        WorldBDeck.Shape.HalfExtentsMeters = { 80.0f, 0.5f, 80.0f };
        WorldBDeck.Shape.Friction          = 0.55f;
        WorldBDeck.PositionMeters          = { 0.0f, ActiveConfiguration_.FloorPlaneZMeters - 0.5f, 680.0f };
        WorldBDeck.CollisionChannel        = static_cast<uint16_t>(CollisionLayerChannel::StaticEnvironment);
        if (PhysicsWorld_->IssueRigidBody(WorldBDeck).Valid())
        {
            ++StaticBodyCount_;
        }
    }

    // Initialize Jolt VehiclePhysicsRig + GRIT .tyrx Pacejka MF6.1 if a Hero Chassis was located
    if (HeroChassisCluster_ < Scene.ClusterInstances.size())
    {
        const auto& ChassisInst = Scene.ClusterInstances[HeroChassisCluster_];
        HeroSpawnPosZUp_   = ChassisInst.WorldTranslation;
        HeroSpawnEulerZUp_ = {
            ChassisInst.RotationXDegrees,
            ChassisInst.RotationYDegrees,
            ChassisInst.RotationZDegrees,
        };

        for (uint32_t C = 0u; C < 4u; ++C)
        {
            if (HeroWheelClusters_[C] < Scene.ClusterInstances.size())
            {
                const Axis3D DeltaWorld = Scene.ClusterInstances[HeroWheelClusters_[C]].WorldTranslation - HeroSpawnPosZUp_;
                HeroWheelLocalOffsetsZUp_[C] = InverseRotateVectorByEulerZyxDegrees(DeltaWorld, HeroSpawnEulerZUp_);
            }
            else
            {
                const float SignX = (C < 2u) ? 1.38f : -1.36f;
                const float SignY = ((C & 1u) == 0u) ? 0.82f : -0.82f;
                HeroWheelLocalOffsetsZUp_[C] = { SignX, SignY, 0.36f };
            }
        }

        ComponentClass::ControlVehicleBuildResult BuiltVehicle {};
        std::string VehicleDiag {};
        if (ComponentClass::ControlVehicleClassBuilder::ConstructControlVehicle(
                ActiveConfiguration_.RepositoryRootPath,
                BuiltVehicle,
                VehicleDiag))
        {
            HeroVehicleSpec_ = VehiclePhysicsRig::ConstructSpecificationFromControlVehicle(BuiltVehicle.ClassDefinition);
        }
        else
        {
            HeroVehicleSpec_ = VehicleRigSpecification {};
        }
        for (auto& CornerSpec : HeroVehicleSpec_.Corners)
        {
            Codecs::GritTyrxCodec::PopulatePacejkaSpecification(LoadedTyrx_, CornerSpec.Tire);
        }
        HeroVehicleSpec_.WheelContactMode          = WheelContactQueryMode::HeroThreeLaneFanArc;
        HeroVehicleSpec_.BindAttachmentConstraints = true;

        HeroVehicleRig_ = std::make_unique<VehiclePhysicsRig>();
        const Axis3D SpawnYUp = ConvertZUpToJoltYUp(HeroSpawnPosZUp_);
        const RigidOrientationQuaternion SpawnQuat = ConvertEulerZUpToJoltQuatYUp(HeroSpawnEulerZUp_);
        constexpr float kInitialChassisLiftY = 0.41715f;
        HeroVehicleActive_ = HeroVehicleRig_->Initialize(
            *PhysicsWorld_,
            HeroVehicleSpec_,
            { SpawnYUp.X, SpawnYUp.Y + kInitialChassisLiftY, SpawnYUp.Z },
            SpawnQuat);

        if (HeroVehicleActive_)
        {
            HeroVehicleRig_->AssignActivePortals(Scene.Portals);

            // Settle suspension cleanly onto floor at startup
            VehicleControlDirective HoldBrake {};
            HoldBrake.Category        = VehicleDirectiveCategory::DriverInput;
            HoldBrake.BrakeNormalized = 0.55f;
            (void)HeroVehicleRig_->SubmitControlDirective(HoldBrake);
            const double SettleDt = 1.0 / static_cast<double>(ActiveConfiguration_.FixedStepHz);
            for (int S = 0; S < 40; ++S)
            {
                HeroVehicleRig_->StepOnPhysicsThread(*PhysicsWorld_, SettleDt);
                PhysicsWorld_->Tick(SettleDt);
            }
            VehicleControlDirective Release {};
            Release.Category = VehicleDirectiveCategory::DriverInput;
            (void)HeroVehicleRig_->SubmitControlDirective(Release);

            HeroSettledOffsetY_ = kInitialChassisLiftY;
            HeroSettledCompM_   = { 0.0f, 0.0f, 0.0f, 0.0f };
            if (const auto Settled = HeroVehicleRig_->AcquireVehicleReading(); Settled.Valid())
            {
                HeroSettledOffsetY_ = std::max(0.10f, Settled->WorldPositionMeters.Y - SpawnYUp.Y);
                for (uint32_t C = 0u; C < 4u; ++C)
                {
                    HeroSettledCompM_[C] = Settled->Corners[C].SuspensionCompressionM;
                }
            }
            ++DynamicBodyCount_;
        }
    }

    // 5. Bake ConvexHull / Analytical Jolt Colliders for Remaining Scene Geometry
    for (uint32_t I = 0u; I < static_cast<uint32_t>(Scene.ClusterInstances.size()); ++I)
    {
        if (I == HeroChassisCluster_ ||
            I == HeroWheelClusters_[0] || I == HeroWheelClusters_[1] ||
            I == HeroWheelClusters_[2] || I == HeroWheelClusters_[3])
        {
            continue;
        }

        const auto& Inst = Scene.ClusterInstances[I];
        if (!Inst.VisibilityEnabled || Inst.PyramidAsset == nullptr || Inst.UniformScale <= 1.0e-4f)
        {
            continue;
        }

        const std::string& Title = ClusterLowerTitles[I];
        // Skip sky/portal/non-colliding optical diffusers, overhead ceiling rigs & companion wheel child visuals
        if (ContainsToken(Title, "portal") || ContainsToken(Title, "clone") ||
            ContainsToken(Title, "floor") || ContainsToken(Title, "asphalt") ||
            ContainsToken(Title, "ceiling") || ContainsToken(Title, "softbox") ||
            ContainsToken(Title, "led ") || ContainsToken(Title, "practical") ||
            IdentifyWheelCornerIndex(Title) >= 0)
        {
            continue;
        }

        const float Sx = Inst.UniformScale * Inst.NonUniformScale.X;
        const float Sy = Inst.UniformScale * Inst.NonUniformScale.Y;
        const float Sz = Inst.UniformScale * Inst.NonUniformScale.Z;

        // Classify Dynamic movable props vs Kinematic orbs vs Static architectural/heavy studio colliders
        RigidMotionCategory Motion = RigidMotionCategory::Static;
        float ExplicitMassKg       = 0.0f;
        if (Inst.AnalyticalShapeCode == 2u && ContainsToken(Title, "orb"))
        {
            Motion = RigidMotionCategory::Kinematic;
        }
        else if (ContainsToken(Title, "tripod") || ContainsToken(Title, "stand"))
        {
            Motion         = RigidMotionCategory::Dynamic;
            ExplicitMassKg = 16.0f;
        }
        else if (Inst.WorldTranslation.Z > 0.75f && Inst.WorldTranslation.Z < 2.80f &&
                 (ContainsToken(Title, "fixture") || ContainsToken(Title, "modifier") ||
                  ContainsToken(Title, "camera") || ContainsToken(Title, "fresnel") ||
                  ContainsToken(Title, "strobe") || ContainsToken(Title, "umbrella")))
        {
            Motion         = RigidMotionCategory::Dynamic;
            ExplicitMassKg = 3.5f;
        }
        else if (ContainsToken(Title, "case") || ContainsToken(Title, "cart") ||
                 ContainsToken(Title, "chest") || ContainsToken(Title, "cabinet") ||
                 ContainsToken(Title, "jack") || ContainsToken(Title, "creeper") ||
                 ContainsToken(Title, "stool") || ContainsToken(Title, "cone") ||
                 ContainsToken(Title, "barrel") || ContainsToken(Title, "crate") ||
                 ContainsToken(Title, "primitive") || ContainsToken(Title, "sphere") ||
                 ContainsToken(Title, "cube") || ContainsToken(Title, "cylinder"))
        {
            Motion         = RigidMotionCategory::Dynamic;
            ExplicitMassKg = 28.0f;
        }

        RigidBodyDescriptor BodyDesc {};
        BodyDesc.MotionCategory = Motion;
        BodyDesc.PositionMeters = ConvertZUpToJoltYUp(Inst.WorldTranslation);
        BodyDesc.Orientation    = ConvertEulerZUpToJoltQuatYUp({
            Inst.RotationXDegrees,
            Inst.RotationYDegrees,
            Inst.RotationZDegrees,
        });
        BodyDesc.ExplicitMassKg   = ExplicitMassKg;
        BodyDesc.LinearDamping    = 0.08f;
        BodyDesc.AngularDamping   = 0.12f;
        BodyDesc.AllowSleep       = true;
        BodyDesc.InstanceTag      = I;
        BodyDesc.CollisionChannel = static_cast<uint16_t>(
            (Motion == RigidMotionCategory::Static)
                ? CollisionLayerChannel::StaticEnvironment
                : CollisionLayerChannel::DynamicSolid);

        bool UsedHull = false;
        std::vector<Axis3D> HullVertsYUp   {};
        std::vector<Axis3D> ConcaveTrisYUp {};
        if (Inst.AnalyticalShapeCode == 2u &&
            std::fabs(Sx - Sy) < 1.0e-3f && std::fabs(Sx - Sz) < 1.0e-3f)
        {
            BodyDesc.Shape.ShapeCategory = CollisionShapeCategory::Sphere;
            BodyDesc.Shape.RadiusMeters  = std::max(0.04f, Inst.LocalHalfExtents.X * Sx);
        }
        else
        {
            HullVertsYUp = ExtractConvexHullSupportVerticesYUp(*Inst.PyramidAsset, Sx, Sy, Sz, 42u);
            Axis3D MinV {  1.0e30f,  1.0e30f,  1.0e30f };
            Axis3D MaxV { -1.0e30f, -1.0e30f, -1.0e30f };
            for (const Axis3D& V : HullVertsYUp)
            {
                MinV.X = std::min(MinV.X, V.X); MaxV.X = std::max(MaxV.X, V.X);
                MinV.Y = std::min(MinV.Y, V.Y); MaxV.Y = std::max(MaxV.Y, V.Y);
                MinV.Z = std::min(MinV.Z, V.Z); MaxV.Z = std::max(MaxV.Z, V.Z);
            }
            const float SpanX = MaxV.X - MinV.X;
            const float SpanY = MaxV.Y - MinV.Y;
            const float SpanZ = MaxV.Z - MinV.Z;

            const bool ConcaveArchitecture =
                (Motion == RigidMotionCategory::Static) &&
                (std::max(SpanX, SpanZ) > 7.5f ||
                 ContainsToken(Title, "cove") ||
                 ContainsToken(Title, "cyclorama") ||
                 ContainsToken(Title, "backdrop") ||
                 ContainsToken(Title, "garage") ||
                 ContainsToken(Title, "stadium") ||
                 ContainsToken(Title, "track") ||
                 ContainsToken(Title, "lift") ||
                 ContainsToken(Title, "mezzanine"));

            if (ConcaveArchitecture)
            {
                ConcaveTrisYUp.clear();
                const auto& Pyr = *Inst.PyramidAsset;
                uint32_t Level0TriCount = 0u;
                for (const auto& Cl : Pyr.Clusters)
                {
                    if (Cl.HierarchyLevel == 0u)
                    {
                        Level0TriCount += Cl.TriangleCount;
                    }
                }
                const uint32_t TriStride = (Level0TriCount > 4096u) ? (Level0TriCount / 4096u) : 1u;
                ConcaveTrisYUp.reserve(std::min<uint32_t>(Level0TriCount, 4096u) * 3u);

                uint32_t SeenTri = 0u;
                auto AppendScaledTriIfWall = [&](uint32_t I0, uint32_t I1, uint32_t I2)
                {
                    if (I0 >= Pyr.Positions.size() || I1 >= Pyr.Positions.size() || I2 >= Pyr.Positions.size())
                    {
                        return;
                    }
                    const Axis3D P0 = ConvertZUpToJoltYUp({ Pyr.Positions[I0].X * Sx, Pyr.Positions[I0].Y * Sy, Pyr.Positions[I0].Z * Sz });
                    const Axis3D P1 = ConvertZUpToJoltYUp({ Pyr.Positions[I1].X * Sx, Pyr.Positions[I1].Y * Sy, Pyr.Positions[I1].Z * Sz });
                    const Axis3D P2 = ConvertZUpToJoltYUp({ Pyr.Positions[I2].X * Sx, Pyr.Positions[I2].Y * Sy, Pyr.Positions[I2].Z * Sz });
                    // Skip coplanar floor triangles below 8 cm (analytical floor box handles smooth rolling contact)
                    if (std::max({ P0.Y, P1.Y, P2.Y }) <= 0.08f)
                    {
                        return;
                    }
                    const Axis3D E1 = P1 - P0;
                    const Axis3D E2 = P2 - P0;
                    const Axis3D E3 = P2 - P1;
                    if (EvaluateDot(E1, E1) < 4.0e-4f || EvaluateDot(E2, E2) < 4.0e-4f || EvaluateDot(E3, E3) < 4.0e-4f)
                    {
                        return;
                    }
                    const Axis3D Cr = EvaluateCross(E1, E2);
                    const float  SinSq = EvaluateDot(Cr, Cr) / std::max(1.0e-8f, EvaluateDot(E1, E1) * EvaluateDot(E2, E2));
                    if (EvaluateDot(Cr, Cr) <= 4.0e-4f || SinSq < 1.0e-3f)
                    {
                        return;
                    }
                    ConcaveTrisYUp.push_back(P0);
                    ConcaveTrisYUp.push_back(P1);
                    ConcaveTrisYUp.push_back(P2);
                };

                if (!Pyr.Clusters.empty())
                {
                    for (const auto& Cl : Pyr.Clusters)
                    {
                        if (Cl.HierarchyLevel != 0u)
                        {
                            continue;
                        }
                        for (uint32_t T = 0u; T < Cl.TriangleCount; ++T, ++SeenTri)
                        {
                            if ((SeenTri % TriStride) != 0u)
                            {
                                continue;
                            }
                            const uint32_t TriIdx = Cl.TriangleStartOffset + T;
                            if (TriIdx < Pyr.Triangles.size())
                            {
                                const auto& Tri = Pyr.Triangles[TriIdx];
                                AppendScaledTriIfWall(Tri.VertexIndex0, Tri.VertexIndex1, Tri.VertexIndex2);
                            }
                        }
                    }
                }
                else
                {
                    for (std::size_t T = 0u; T < Pyr.Triangles.size(); T += TriStride)
                    {
                        const auto& Tri = Pyr.Triangles[T];
                        AppendScaledTriIfWall(Tri.VertexIndex0, Tri.VertexIndex1, Tri.VertexIndex2);
                    }
                }

                if (ConcaveTrisYUp.size() >= 3u)
                {
                    BodyDesc.Shape.ShapeCategory = CollisionShapeCategory::TriangleMesh;
                    BodyDesc.Shape.MeshTriangles = ConcaveTrisYUp;
                }
                else
                {
                    continue;
                }
            }
            else if (HullVertsYUp.size() >= 6u && SpanX >= 0.03f && SpanY >= 0.03f && SpanZ >= 0.03f)
            {
                BodyDesc.Shape.ShapeCategory      = CollisionShapeCategory::ConvexHull;
                BodyDesc.Shape.ConvexVertices     = HullVertsYUp;
                BodyDesc.Shape.ConvexRadiusMeters = 0.008f;
                UsedHull                          = true;
            }
            else
            {
                BodyDesc.Shape.ShapeCategory     = CollisionShapeCategory::Box;
                BodyDesc.Shape.HalfExtentsMeters = {
                    std::max(0.04f, Inst.LocalHalfExtents.X * Sx),
                    std::max(0.04f, Inst.LocalHalfExtents.Z * Sz),
                    std::max(0.04f, Inst.LocalHalfExtents.Y * Sy),
                };
            }
        }
        BodyDesc.Shape.Friction    = 0.72f;
        BodyDesc.Shape.Restitution = 0.12f;

        RigidBodyToken Tok = PhysicsWorld_->IssueRigidBody(BodyDesc);
        if (!Tok.Valid() && UsedHull)
        {
            UsedHull                         = false;
            BodyDesc.Shape.ShapeCategory     = CollisionShapeCategory::Box;
            BodyDesc.Shape.ConvexVertices    = {};
            BodyDesc.Shape.HalfExtentsMeters = {
                std::max(0.04f, Inst.LocalHalfExtents.X * Sx),
                std::max(0.04f, Inst.LocalHalfExtents.Z * Sz),
                std::max(0.04f, Inst.LocalHalfExtents.Y * Sy),
            };
            Tok = PhysicsWorld_->IssueRigidBody(BodyDesc);
        }

        if (Tok.Valid())
        {
            ClusterToBodyEntry_[I] = static_cast<int32_t>(ClusterBodies_.size());
            ClusterBodies_.push_back(RegisteredClusterBody {
                I,
                ClusterToOutliner[I],
                Tok,
                Motion,
                Motion,
                { 0.0f, 0.0f, 0.0f },
                UsedHull,
                false,
            });
            if (Motion == RigidMotionCategory::Static)
            {
                ++StaticBodyCount_;
            }
            else
            {
                ++DynamicBodyCount_;
            }
            if (UsedHull)
            {
                ++ConvexHullBodyCount_;
            }
        }
    }

    // Automatically weld elevated lamp/camera heads to their supporting dynamic studio tripods via Jolt Fixed constraints
    for (std::size_t A = 0u; A < ClusterBodies_.size(); ++A)
    {
        const RegisteredClusterBody& Head = ClusterBodies_[A];
        if (Head.CurrentMotion != RigidMotionCategory::Dynamic)
        {
            continue;
        }
        const Axis3D& HeadPos = Scene.ClusterInstances[Head.ClusterOrdinal].WorldTranslation;
        if (HeadPos.Z <= 0.75f || HeadPos.Z >= 2.80f)
        {
            continue;
        }
        const std::string& HeadTitle = ClusterLowerTitles[Head.ClusterOrdinal];
        if (ContainsToken(HeadTitle, "tripod") || ContainsToken(HeadTitle, "stand"))
        {
            continue;
        }
        for (std::size_t B = 0u; B < ClusterBodies_.size(); ++B)
        {
            if (A == B || ClusterBodies_[B].CurrentMotion != RigidMotionCategory::Dynamic)
            {
                continue;
            }
            const std::string& StandTitle = ClusterLowerTitles[ClusterBodies_[B].ClusterOrdinal];
            if (!ContainsToken(StandTitle, "tripod") && !ContainsToken(StandTitle, "stand"))
            {
                continue;
            }
            const Axis3D& StandPos = Scene.ClusterInstances[ClusterBodies_[B].ClusterOrdinal].WorldTranslation;
            if (std::hypot(HeadPos.X - StandPos.X, HeadPos.Y - StandPos.Y) < 0.38f && StandPos.Z < 0.25f)
            {
                ConstraintDescriptor WeldDesc {};
                WeldDesc.Category          = ConstraintCategory::Fixed;
                WeldDesc.FirstBody         = ClusterBodies_[B].BodyToken;
                WeldDesc.SecondBody        = Head.BodyToken;
                WeldDesc.AnchorWorldMeters = ConvertZUpToJoltYUp(HeadPos);
                const ConstraintToken WTok = PhysicsWorld_->IssueConstraint(WeldDesc);
                if (WTok.Valid())
                {
                    const uint32_t JOrd = NextJointOrdinal_.fetch_add(1u, std::memory_order_relaxed);
                    WorldJointSpecification Spec {};
                    Spec.Category       = ConstraintCategory::Fixed;
                    Spec.FirstCluster   = ClusterBodies_[B].ClusterOrdinal;
                    Spec.SecondCluster  = Head.ClusterOrdinal;
                    Spec.AnchorWorldZUp = HeadPos;
                    JointEntries_.push_back(RegisteredWorldJoint { JOrd, WTok, Spec });
                }
                break;
            }
        }
    }

    // 6. Initialize Visual-Only Step 4 1,080-Tet Neo-Hookean FEM Tyre Bridge (strictly one-way Jolt -> Visual!)
    VisualSimClockSec_ = 0.0f;
    LastSyncedStep_    = 0ull;
    for (uint32_t C = 0u; C < 4u; ++C)
    {
        RestWheelPositions_[C].clear();
        OriginalWheelPyramids_[C] = nullptr;
        if (OwnedHeroWheelPyramids_[C])
        {
            RetiredHeroWheelPyramids_.push_back(std::move(OwnedHeroWheelPyramids_[C]));
        }
        if (HeroWheelClusters_[C] < Scene.ClusterInstances.size() &&
            Scene.ClusterInstances[HeroWheelClusters_[C]].PyramidAsset != nullptr)
        {
            OriginalWheelPyramids_[C]  = Scene.ClusterInstances[HeroWheelClusters_[C]].PyramidAsset;
            RestWheelPositions_[C]     = OriginalWheelPyramids_[C]->Positions;
            OwnedHeroWheelPyramids_[C] = std::make_unique<SpatialAcceleration::ClusterPyramid>(*OriginalWheelPyramids_[C]);
            Scene.ClusterInstances[HeroWheelClusters_[C]].PyramidAsset = OwnedHeroWheelPyramids_[C].get();
        }
    }
    if (ActiveConfiguration_.EnableVisualFemTyres)
    {
        Deformable::VehicleTireLodPolicy LodPolicy {};
        Codecs::GritTyrxCodec::PopulateDeformPolicy(LoadedTyrx_, LodPolicy);
        LodPolicy.AllowAutoLodSwitch = false; // Force WheelSolverTier::LiveFem3D (1,080 Neo-Hookean tetrahedra)
        VisualFemTyres_.Initialize(LodPolicy, nullptr);
    }

    // Seed initial published reading into wait-free 4-slot StateTripleBuffer before spawning PhysicsThread
    PublishReadingOnOwnerThread();

    Paused_.store(false, std::memory_order_release);
    SessionActive_.store(true, std::memory_order_release);

    if (ActiveConfiguration_.SpawnDedicatedOsThread)
    {
        Threading::PhysicsThreadConfiguration ThreadCfg {};
        ThreadCfg.FixedStepHz            = ActiveConfiguration_.FixedStepHz;
        ThreadCfg.SpawnDedicatedOsThread = true;
        ThreadCfg.PacedToWallClock       = ActiveConfiguration_.PacedToWallClock;
        ThreadCfg.StepCallback           = &WorldPhysicsExchange::PhysicsThreadCallbackThunk;
        ThreadCfg.OpaqueHost             = this;
        if (!DedicatedThread_.Initialize(ThreadCfg, nullptr))
        {
            SessionActive_.store(false, std::memory_order_release);
            PhysicsWorld_.reset();
            HeroVehicleRig_.reset();
            return false;
        }
    }

    return true;
}

void WorldPhysicsExchange::StopSession(
    GeometricRaster::WorldSceneSpecification* SceneToRestore,
    OutlinerPanel*                            OutlinerToRestore,
    bool                                      RestoreEditPoses) noexcept
{
    SessionActive_.store(false, std::memory_order_release);
    Paused_.store(false, std::memory_order_release);
    DedicatedThread_.Finalize();

    {
        std::lock_guard<std::mutex> Lock(OwnerStepMutex_);
        (void)Boundary_.DrainDirectives([](const WorldPhysicsDirective&) noexcept {}, 4096u);
        HeroVehicleRig_.reset();
        if (PhysicsWorld_)
        {
            PhysicsWorld_->Finalize();
            PhysicsWorld_.reset();
        }
        HeroVehicleActive_ = false;
        ClusterBodies_.clear();
        ClusterToBodyEntry_.clear();
        JointEntries_.clear();
    }

    if (SceneToRestore != nullptr)
    {
        for (uint32_t C = 0u; C < 4u; ++C)
        {
            if (HeroWheelClusters_[C] < SceneToRestore->ClusterInstances.size() &&
                OriginalWheelPyramids_[C] != nullptr)
            {
                SceneToRestore->ClusterInstances[HeroWheelClusters_[C]].PyramidAsset = OriginalWheelPyramids_[C];
            }
            OriginalWheelPyramids_[C] = nullptr;
            if (OwnedHeroWheelPyramids_[C])
            {
                RetiredHeroWheelPyramids_.push_back(std::move(OwnedHeroWheelPyramids_[C]));
            }
        }
    }
    else
    {
        for (uint32_t C = 0u; C < 4u; ++C)
        {
            OriginalWheelPyramids_[C] = nullptr;
            if (OwnedHeroWheelPyramids_[C])
            {
                RetiredHeroWheelPyramids_.push_back(std::move(OwnedHeroWheelPyramids_[C]));
            }
        }
    }

    if (RestoreEditPoses && SceneToRestore != nullptr)
    {
        for (const SavedEditClusterTransform& Saved : SavedClusters_)
        {
            if (Saved.ClusterOrdinal < SceneToRestore->ClusterInstances.size())
            {
                auto& Inst            = SceneToRestore->ClusterInstances[Saved.ClusterOrdinal];
                Inst.WorldTranslation = Saved.WorldTranslation;
                Inst.RotationXDegrees = Saved.EulerDegrees.X;
                Inst.RotationYDegrees = Saved.EulerDegrees.Y;
                Inst.RotationZDegrees = Saved.EulerDegrees.Z;
                Inst.UniformScale     = Saved.UniformScale;
                Inst.NonUniformScale  = Saved.NonUniformScale;
            }
        }
        ++SceneToRestore->DynamicLightGeneration;
    }

    if (RestoreEditPoses && OutlinerToRestore != nullptr)
    {
        for (const SavedEditOutlinerTransform& Saved : SavedOutliner_)
        {
            if (OutlinerRecordEntry* Entry = OutlinerToRestore->AccessEntry(Saved.Slot))
            {
                Entry->PositionX = Saved.PosX; Entry->PositionY = Saved.PosY; Entry->PositionZ = Saved.PosZ;
                Entry->RotationX = Saved.RotX; Entry->RotationY = Saved.RotY; Entry->RotationZ = Saved.RotZ;
                Entry->ScaleX    = Saved.ScaleX; Entry->ScaleY  = Saved.ScaleY; Entry->ScaleZ  = Saved.ScaleZ;
            }
        }
    }
}

void WorldPhysicsExchange::SuspendStepping() noexcept
{
    Paused_.store(true, std::memory_order_release);
    if (ActiveConfiguration_.SpawnDedicatedOsThread)
    {
        DedicatedThread_.SuspendPhysicsThread();
    }
}

void WorldPhysicsExchange::ResumeStepping() noexcept
{
    Paused_.store(false, std::memory_order_release);
    if (ActiveConfiguration_.SpawnDedicatedOsThread)
    {
        DedicatedThread_.ResumePhysicsThread();
    }
}

uint32_t WorldPhysicsExchange::StepDeterministicTicks(uint32_t StepCount) noexcept
{
    if (!SessionActive_.load(std::memory_order_acquire) || StepCount == 0u)
    {
        return 0u;
    }
    const double FixedDt = 1.0 / static_cast<double>(std::max(30.0f, ActiveConfiguration_.FixedStepHz));
    uint32_t Executed = 0u;
    for (uint32_t S = 0u; S < StepCount; ++S)
    {
        ExecutePhysicsStepOnOwnerThread(FixedDt);
        ++Executed;
    }
    return Executed;
}

bool WorldPhysicsExchange::SubmitDirective(const WorldPhysicsDirective& Directive) noexcept
{
    if (!SessionActive_.load(std::memory_order_acquire))
    {
        return false;
    }
    return Boundary_.EnqueueDirective(Directive);
}

bool WorldPhysicsExchange::SubmitVehicleDriverInput(const VehicleControlDirective& Input) noexcept
{
    WorldPhysicsDirective Dir {};
    Dir.Category     = WorldPhysicsDirectiveCategory::VehicleDriverInput;
    Dir.VehicleInput = Input;
    return SubmitDirective(Dir);
}

bool WorldPhysicsExchange::SubmitGizmoClusterPose(
    uint32_t      ClusterOrdinal,
    const Axis3D& WorldPosZUp,
    const Axis3D& WorldEulerDegZUp,
    bool          ActivelyDragged) noexcept
{
    WorldPhysicsDirective Dir {};
    Dir.Category         = WorldPhysicsDirectiveCategory::GizmoManipulateCluster;
    Dir.TargetCluster    = ClusterOrdinal;
    Dir.WorldPositionZUp = WorldPosZUp;
    Dir.WorldEulerZUpDeg = WorldEulerDegZUp;
    Dir.ActivelyDragged  = ActivelyDragged;
    return SubmitDirective(Dir);
}

uint32_t WorldPhysicsExchange::SubmitJointConstraint(const WorldJointSpecification& JointSpec) noexcept
{
    if (!SessionActive_.load(std::memory_order_acquire))
    {
        return 0u;
    }
    const uint32_t AssignedOrdinal = NextJointOrdinal_.fetch_add(1u, std::memory_order_relaxed);
    WorldPhysicsDirective Dir {};
    Dir.Category         = WorldPhysicsDirectiveCategory::IssueJointConstraint;
    Dir.JointSlotOrdinal = AssignedOrdinal;
    Dir.JointSpec        = JointSpec;
    return Boundary_.EnqueueDirective(Dir) ? AssignedOrdinal : 0u;
}

bool WorldPhysicsExchange::SubmitBreakJoint(uint32_t JointSlotOrdinal) noexcept
{
    WorldPhysicsDirective Dir {};
    Dir.Category         = WorldPhysicsDirectiveCategory::BreakJointConstraint;
    Dir.JointSlotOrdinal = JointSlotOrdinal;
    return SubmitDirective(Dir);
}

bool WorldPhysicsExchange::SubmitJointMotorTarget(uint32_t JointSlotOrdinal, float TargetScalar) noexcept
{
    WorldPhysicsDirective Dir {};
    Dir.Category         = WorldPhysicsDirectiveCategory::AssignJointMotorTarget;
    Dir.JointSlotOrdinal = JointSlotOrdinal;
    Dir.JointMotorScalar = TargetScalar;
    return SubmitDirective(Dir);
}

WorldPhysicsExchange::ReadingLeaseType WorldPhysicsExchange::AcquireLatestReading() const noexcept
{
    return Boundary_.AcquireReadLease();
}

uint64_t WorldPhysicsExchange::QueryCompletedPhysicsSteps() const noexcept
{
    if (ActiveConfiguration_.SpawnDedicatedOsThread)
    {
        return DedicatedThread_.QueryCompletedStepCount();
    }
    return Boundary_.QueryLatestHeader().StepOrdinal;
}

void WorldPhysicsExchange::PhysicsThreadCallbackThunk(void* OpaqueHost, double FixedDeltaSeconds) noexcept
{
    auto* Self = static_cast<WorldPhysicsExchange*>(OpaqueHost);
    if (Self != nullptr && Self->SessionActive_.load(std::memory_order_acquire))
    {
        Self->ExecutePhysicsStepOnOwnerThread(FixedDeltaSeconds);
    }
}

void WorldPhysicsExchange::ExecutePhysicsStepOnOwnerThread(double FixedDeltaSeconds) noexcept
{
    std::lock_guard<std::mutex> Lock(OwnerStepMutex_);
    if (!PhysicsWorld_)
    {
        return;
    }

    DrainInboundDirectivesOnOwnerThread();

    const double SafeDt = std::clamp(FixedDeltaSeconds, 1.0 / 480.0, 1.0 / 20.0);
    if (HeroVehicleActive_ && HeroVehicleRig_)
    {
        HeroVehicleRig_->StepOnPhysicsThread(*PhysicsWorld_, SafeDt);
    }
    PhysicsWorld_->Tick(SafeDt);

    ++StepCounter_;
    SimulatedSeconds_ += SafeDt;
    PublishReadingOnOwnerThread();
}

void WorldPhysicsExchange::DrainInboundDirectivesOnOwnerThread() noexcept
{
    (void)Boundary_.DrainDirectives([this](const WorldPhysicsDirective& Dir) noexcept
    {
        if (!PhysicsWorld_)
        {
            return;
        }
        switch (Dir.Category)
        {
            case WorldPhysicsDirectiveCategory::VehicleDriverInput:
            {
                if (HeroVehicleActive_ && HeroVehicleRig_)
                {
                    (void)HeroVehicleRig_->SubmitControlDirective(Dir.VehicleInput);
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::GizmoManipulateCluster:
            {
                if (HeroVehicleActive_ && HeroVehicleRig_ &&
                    (Dir.TargetCluster == HeroChassisCluster_ ||
                     Dir.TargetCluster == HeroWheelClusters_[0] ||
                     Dir.TargetCluster == HeroWheelClusters_[1] ||
                     Dir.TargetCluster == HeroWheelClusters_[2] ||
                     Dir.TargetCluster == HeroWheelClusters_[3]))
                {
                    Axis3D ChassisTargetZUp = Dir.WorldPositionZUp;
                    if (Dir.TargetCluster != HeroChassisCluster_)
                    {
                        for (uint32_t C = 0u; C < 4u; ++C)
                        {
                            if (Dir.TargetCluster == HeroWheelClusters_[C])
                            {
                                ChassisTargetZUp = Dir.WorldPositionZUp -
                                    RotateVectorByEulerZyxDegrees(HeroWheelLocalOffsetsZUp_[C], Dir.WorldEulerZUpDeg);
                                break;
                            }
                        }
                    }
                    const Axis3D PosYUp = ConvertZUpToJoltYUp(ChassisTargetZUp);
                    const RigidOrientationQuaternion QuatYUp = ConvertEulerZUpToJoltQuatYUp(Dir.WorldEulerZUpDeg);
                    PhysicsWorld_->TeleportBody(
                        HeroVehicleRig_->QueryChassisBodyToken(),
                        { PosYUp.X, PosYUp.Y + HeroSettledOffsetY_, PosYUp.Z },
                        QuatYUp);
                    PhysicsWorld_->AssignBodyVelocity(
                        HeroVehicleRig_->QueryChassisBodyToken(),
                        { 0.0f, 0.0f, 0.0f },
                        { 0.0f, 0.0f, 0.0f });
                    break;
                }

                if (Dir.TargetCluster < ClusterToBodyEntry_.size() && ClusterToBodyEntry_[Dir.TargetCluster] >= 0)
                {
                    RegisteredClusterBody& Entry = ClusterBodies_[static_cast<size_t>(ClusterToBodyEntry_[Dir.TargetCluster])];
                    const Axis3D PosYUp = ConvertZUpToJoltYUp(Dir.WorldPositionZUp);
                    const RigidOrientationQuaternion QuatYUp = ConvertEulerZUpToJoltQuatYUp(Dir.WorldEulerZUpDeg);
                    PhysicsWorld_->TeleportBody(Entry.BodyToken, PosYUp, QuatYUp);
                    if (Entry.CurrentMotion != RigidMotionCategory::Static)
                    {
                        PhysicsWorld_->AssignBodyVelocity(Entry.BodyToken, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f });
                    }
                    Entry.GizmoDragActive = Dir.ActivelyDragged;
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::ApplyClusterImpulse:
            {
                const Axis3D ImpYUp = ConvertZUpToJoltYUp(Dir.LinearImpulseZUpNs);
                if (HeroVehicleActive_ && HeroVehicleRig_ && Dir.TargetCluster == HeroChassisCluster_)
                {
                    PhysicsWorld_->ApplyLinearImpulse(HeroVehicleRig_->QueryChassisBodyToken(), ImpYUp);
                }
                else if (Dir.TargetCluster < ClusterToBodyEntry_.size() && ClusterToBodyEntry_[Dir.TargetCluster] >= 0)
                {
                    const auto& Entry = ClusterBodies_[static_cast<size_t>(ClusterToBodyEntry_[Dir.TargetCluster])];
                    PhysicsWorld_->ApplyLinearImpulse(Entry.BodyToken, ImpYUp);
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::IssueJointConstraint:
            {
                auto ResolveClusterBodyToken = [&](uint32_t ClusterOrd) noexcept -> RigidBodyToken
                {
                    if (HeroVehicleActive_ && HeroVehicleRig_ && ClusterOrd == HeroChassisCluster_)
                    {
                        return HeroVehicleRig_->QueryChassisBodyToken();
                    }
                    if (ClusterOrd < ClusterToBodyEntry_.size() && ClusterToBodyEntry_[ClusterOrd] >= 0)
                    {
                        return ClusterBodies_[static_cast<size_t>(ClusterToBodyEntry_[ClusterOrd])].BodyToken;
                    }
                    return {};
                };
                const RigidBodyToken BodyA = ResolveClusterBodyToken(Dir.JointSpec.FirstCluster);
                const RigidBodyToken BodyB = ResolveClusterBodyToken(Dir.JointSpec.SecondCluster);
                if (BodyA.Valid() && BodyB.Valid())
                {
                    ConstraintDescriptor CDesc {};
                    CDesc.Category              = Dir.JointSpec.Category;
                    CDesc.FirstBody             = BodyA;
                    CDesc.SecondBody            = BodyB;
                    CDesc.AnchorWorldMeters     = ConvertZUpToJoltYUp(Dir.JointSpec.AnchorWorldZUp);
                    CDesc.SecondAnchorMeters    = ConvertZUpToJoltYUp(Dir.JointSpec.SecondAnchorZUp);
                    CDesc.AxisUnit              = NormalizeAxis(ConvertZUpToJoltYUp(Dir.JointSpec.AxisUnitZUp), { 0.0f, 1.0f, 0.0f });
                    CDesc.MinLimit              = Dir.JointSpec.MinLimit;
                    CDesc.MaxLimit              = Dir.JointSpec.MaxLimit;
                    CDesc.SpringFrequencyHz     = Dir.JointSpec.SpringFrequencyHz;
                    CDesc.SpringDampingRatio    = Dir.JointSpec.SpringDampingRatio;
                    CDesc.ConeHalfAngleRad      = Dir.JointSpec.ConeHalfAngleRad;
                    CDesc.TwistHalfAngleRad     = Dir.JointSpec.TwistHalfAngleRad;
                    CDesc.BreakForceN           = Dir.JointSpec.BreakForceNewtons;
                    CDesc.BreakTorqueNm         = Dir.JointSpec.BreakTorqueNm;
                    CDesc.MotorDriveEnabled     = Dir.JointSpec.MotorEnabled;
                    CDesc.MotorVelocityMode     = Dir.JointSpec.MotorVelocityMode;
                    CDesc.TargetMotorCoordinate = Dir.JointSpec.MotorTarget;
                    CDesc.MaxMotorTorqueOrForce = Dir.JointSpec.MaxMotorLoad;

                    const ConstraintToken CTok = PhysicsWorld_->IssueConstraint(CDesc);
                    if (CTok.Valid())
                    {
                        JointEntries_.push_back(RegisteredWorldJoint { Dir.JointSlotOrdinal, CTok, Dir.JointSpec });
                    }
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::BreakJointConstraint:
            {
                for (const RegisteredWorldJoint& J : JointEntries_)
                {
                    if (J.JointSlotOrdinal == Dir.JointSlotOrdinal && J.Token.Valid())
                    {
                        (void)PhysicsWorld_->BreakConstraint(J.Token);
                        break;
                    }
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::AssignJointMotorTarget:
            {
                for (const RegisteredWorldJoint& J : JointEntries_)
                {
                    if (J.JointSlotOrdinal == Dir.JointSlotOrdinal && J.Token.Valid())
                    {
                        (void)PhysicsWorld_->AssignConstraintMotorTarget(J.Token, Dir.JointMotorScalar);
                        break;
                    }
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::ResetHeroVehicle:
            {
                if (HeroVehicleActive_ && HeroVehicleRig_)
                {
                    const Axis3D PosYUp = ConvertZUpToJoltYUp(HeroSpawnPosZUp_);
                    const RigidOrientationQuaternion QuatYUp = ConvertEulerZUpToJoltQuatYUp(HeroSpawnEulerZUp_);
                    PhysicsWorld_->TeleportBody(
                        HeroVehicleRig_->QueryChassisBodyToken(),
                        { PosYUp.X, PosYUp.Y + HeroSettledOffsetY_, PosYUp.Z },
                        QuatYUp);
                    PhysicsWorld_->AssignBodyVelocity(
                        HeroVehicleRig_->QueryChassisBodyToken(),
                        { 0.0f, 0.0f, 0.0f },
                        { 0.0f, 0.0f, 0.0f });
                }
                break;
            }
            case WorldPhysicsDirectiveCategory::AssignClusterMotion:
            case WorldPhysicsDirectiveCategory::None:
            default:
                break;
        }
    }, 512u);
}

void WorldPhysicsExchange::PublishReadingOnOwnerThread() noexcept
{
    (void)Boundary_.PublishReadingInPlace([this](WorldPhysicsListReading& Out) noexcept
    {
        Out.CompletedSteps       = StepCounter_;
        Out.SimulatedSeconds     = SimulatedSeconds_;
        Out.StaticColliderCount  = StaticBodyCount_;
        Out.DynamicColliderCount = DynamicBodyCount_;
        Out.ConvexHullCount      = ConvexHullBodyCount_;

        Out.HeroVehicle                       = {};
        Out.HeroVehicle.Active                = HeroVehicleActive_;
        Out.HeroVehicle.ChassisClusterOrdinal = HeroChassisCluster_;
        Out.HeroVehicle.ChassisOutlinerSlot   = HeroChassisSlot_;
        Out.HeroVehicle.WheelClusterOrdinals  = HeroWheelClusters_;
        Out.HeroVehicle.WheelOutlinerSlots    = HeroWheelSlots_;

        if (HeroVehicleActive_ && HeroVehicleRig_)
        {
            if (const auto VRead = HeroVehicleRig_->AcquireVehicleReading(); VRead.Valid())
            {
                Axis3D ChassisZUp = ConvertJoltYUpToZUp({
                    VRead->WorldPositionMeters.X,
                    VRead->WorldPositionMeters.Y - HeroSettledOffsetY_,
                    VRead->WorldPositionMeters.Z,
                });
                ChassisZUp.Z = std::max(ActiveConfiguration_.FloorPlaneZMeters, ChassisZUp.Z);
                const Axis3D ChassisEuler = ConvertJoltQuatYUpToEulerZUp(VRead->WorldOrientation);

                Out.HeroVehicle.ChassisPositionZUp     = ChassisZUp;
                Out.HeroVehicle.ChassisEulerDegreesZUp = ChassisEuler;
                Out.HeroVehicle.Corners                = VRead->Corners;
                Out.HeroVehicle.SpeedKph               = VRead->SpeedKph;
                Out.HeroVehicle.EngineRpm              = VRead->EngineRpm;
                Out.HeroVehicle.EngagedGear            = VRead->ActiveGear;
                Out.HeroVehicle.LongitudinalG          = VRead->LongitudinalG;
                Out.HeroVehicle.LateralG               = VRead->LateralG;

                for (uint32_t C = 0u; C < 4u; ++C)
                {
                    const auto& Corner = VRead->Corners[C];
                    const float SuspDeltaZ = std::clamp(Corner.SuspensionCompressionM - HeroSettledCompM_[C], -0.10f, 0.10f);
                    Axis3D LocalWheel = HeroWheelLocalOffsetsZUp_[C];
                    LocalWheel.Z += SuspDeltaZ;

                    Out.HeroVehicle.WheelPositionsZUp[C] =
                        ChassisZUp + RotateVectorByEulerZyxDegrees(LocalWheel, ChassisEuler);

                    const float CamberSign = ((C & 1u) == 0u) ? -1.0f : 1.0f;
                    Out.HeroVehicle.WheelEulerDegreesZUp[C] = Mathematics::ComposeArticulatedWheelEulerZyxDegrees(
                        ChassisEuler,
                        Corner.SteerAngleRad,
                        CamberSign * Corner.DynamicCamberRad,
                        Corner.SpinAngleRad);
                }
            }
        }

        Out.ClusterPoses.clear();
        Out.ClusterPoses.reserve(ClusterBodies_.size());
        for (const RegisteredClusterBody& Entry : ClusterBodies_)
        {
            if (Entry.CurrentMotion == RigidMotionCategory::Static)
            {
                continue;
            }
            const RigidBodyReading BodySnap = PhysicsWorld_->InspectBodyReading(Entry.BodyToken);
            if (!BodySnap.Token.Valid())
            {
                continue;
            }
            Out.ClusterPoses.push_back(WorldClusterPoseReading {
                Entry.ClusterOrdinal,
                Entry.OutlinerSlot,
                Entry.CurrentMotion,
                ConvertJoltYUpToZUp(BodySnap.PositionMeters),
                ConvertJoltQuatYUpToEulerZUp(BodySnap.Orientation),
                ConvertJoltYUpToZUp(BodySnap.LinearVelocity),
                !BodySnap.Awake,
            });
        }

        Out.Joints.clear();
        Out.Joints.reserve(JointEntries_.size());
        uint32_t IntactCount = 0u;
        for (const RegisteredWorldJoint& J : JointEntries_)
        {
            const ConstraintReading CSnap = PhysicsWorld_->InspectConstraintReading(J.Token);
            if (CSnap.Intact)
            {
                ++IntactCount;
            }
            Out.Joints.push_back(WorldJointReading {
                J.JointSlotOrdinal,
                J.Spec.Category,
                J.Spec.FirstCluster,
                J.Spec.SecondCluster,
                CSnap.Intact,
                CSnap.AppliedForceN,
                CSnap.AppliedTorqueNm,
                CSnap.CurrentCoordinate,
            });
        }
        Out.ActiveJointCount = IntactCount;
    }, SimulatedSeconds_, StepCounter_);
}

bool WorldPhysicsExchange::SynchronizeVisualScene(
    GeometricRaster::WorldSceneSpecification& Scene,
    OutlinerPanel*                            BoundOutliner,
    double                                    RenderDeltaSeconds,
    const Axis3D&                             CameraOriginZUp,
    uint32_t                                  ActiveGizmoDraggedCluster) noexcept
{
    if (!SessionActive_.load(std::memory_order_acquire))
    {
        return false;
    }

    const ReadingLeaseType Lease = AcquireLatestReading();
    if (!Lease.Valid())
    {
        return false;
    }

    const WorldPhysicsListReading& Reading = *Lease;
    bool AnyVisualChanged = (Reading.CompletedSteps != LastSyncedStep_);
    LastSyncedStep_       = Reading.CompletedSteps;

    auto ApplyClusterPose = [&](uint32_t ClusterOrd, OutlinerSlotToken Slot, const Axis3D& PosZUp, const Axis3D& EulerDegZUp) noexcept
    {
        if (ClusterOrd >= Scene.ClusterInstances.size() || ClusterOrd == ActiveGizmoDraggedCluster)
        {
            return;
        }
        auto& Inst = Scene.ClusterInstances[ClusterOrd];
        Inst.WorldTranslation = PosZUp;
        Inst.RotationXDegrees = EulerDegZUp.X;
        Inst.RotationYDegrees = EulerDegZUp.Y;
        Inst.RotationZDegrees = EulerDegZUp.Z;

        if (BoundOutliner != nullptr && Slot.Valid())
        {
            if (OutlinerRecordEntry* Entry = BoundOutliner->AccessEntry(Slot))
            {
                Entry->PositionX = PosZUp.X;
                Entry->PositionY = PosZUp.Y;
                Entry->PositionZ = PosZUp.Z;
                Entry->RotationX = EulerDegZUp.X;
                Entry->RotationY = EulerDegZUp.Y;
                Entry->RotationZ = EulerDegZUp.Z;
            }
        }
        AnyVisualChanged = true;
    };

    // 1. Step Visual-Only 3D Neo-Hookean FEM Tyres (1,080 tetrahedra/wheel) strictly from Jolt WheelCornerReading
    std::array<float, 4u> FemRadialSquishM { 0.0f, 0.0f, 0.0f, 0.0f };
    if (Reading.HeroVehicle.Active && ActiveConfiguration_.EnableVisualFemTyres && VisualFemTyres_.Initialized())
    {
        const float DtSec = static_cast<float>(std::clamp(RenderDeltaSeconds, 1.0 / 240.0, 1.0 / 20.0));
        VisualSimClockSec_ += DtSec;

        std::array<Deformable::VehicleWheelDeformInput, 4u> FemInputs {};
        for (uint32_t C = 0u; C < 4u; ++C)
        {
            const auto& Corner                  = Reading.HeroVehicle.Corners[C];
            FemInputs[C].InContact              = Corner.InContact;
            FemInputs[C].VerticalLoadNewtons    = Corner.VerticalLoadNewtons;
            FemInputs[C].AngularVelocityRadS    = Corner.AngularVelocityRadS;
            FemInputs[C].SpinAngleRad           = Corner.SpinAngleRad;
            FemInputs[C].SuspensionCompressionM = Corner.SuspensionCompressionM;
            FemInputs[C].DynamicCamberRad       = Corner.DynamicCamberRad;
            FemInputs[C].SteerAngleRad          = Corner.SteerAngleRad;
            FemInputs[C].CarcassTempKelvin        = Corner.CarcassTempKelvin;
            FemInputs[C].ColdPressurePsi          = LoadedTyrx_.ColdPressurePsi;
            FemInputs[C].LivePressurePsi          = Corner.InflationPressurePsi;
            FemInputs[C].LateralForceNewtons      = Corner.LateralForceN;
            FemInputs[C].LongitudinalForceNewtons = Corner.LongitudinalForceN;
            FemInputs[C].BlowoutActive            = Corner.BlowoutActive;
        }

        const Axis3D CamDelta = CameraOriginZUp - Reading.HeroVehicle.ChassisPositionZUp;
        const float  CamDist  = std::sqrt(CamDelta.X * CamDelta.X + CamDelta.Y * CamDelta.Y + CamDelta.Z * CamDelta.Z);
        VisualFemTyres_.StepAllWheels(FemInputs, DtSec, VisualSimClockSec_, CamDist);

        for (uint32_t C = 0u; C < 4u; ++C)
        {
            const auto& Tel = VisualFemTyres_.InspectTelemetry(static_cast<Deformable::WheelCornerOrdinal>(C));
            FemRadialSquishM[C] = std::clamp(Tel.RadialDeflectionMeters * 0.35f, 0.0f, 0.032f);
        }
    }

    // 2. Apply Hero Vehicle Chassis + 4 Articulated Wheels
    if (Reading.HeroVehicle.Active)
    {
        ApplyClusterPose(
            Reading.HeroVehicle.ChassisClusterOrdinal,
            Reading.HeroVehicle.ChassisOutlinerSlot,
            Reading.HeroVehicle.ChassisPositionZUp,
            Reading.HeroVehicle.ChassisEulerDegreesZUp);

        const Axis3D ChassisUpWorld = RotateVectorByEulerZyxDegrees(
            { 0.0f, 0.0f, 1.0f },
            Reading.HeroVehicle.ChassisEulerDegreesZUp);
        for (uint32_t C = 0u; C < 4u; ++C)
        {
            const Axis3D WheelPos = Reading.HeroVehicle.WheelPositionsZUp[C] - ChassisUpWorld * FemRadialSquishM[C];
            ApplyClusterPose(
                Reading.HeroVehicle.WheelClusterOrdinals[C],
                Reading.HeroVehicle.WheelOutlinerSlots[C],
                WheelPos,
                Reading.HeroVehicle.WheelEulerDegreesZUp[C]);
        }

        if (!Scene.Portals.empty() && Reading.HeroVehicle.ChassisClusterOrdinal < Scene.ClusterInstances.size())
        {
            const auto Overlap = World::EvaluateVehiclePortalOverlap(
                Scene.Portals,
                Reading.HeroVehicle.ChassisPositionZUp,
                Reading.HeroVehicle.ChassisEulerDegreesZUp.Z,
                2.38f,
                0.98f,
                0.72f);
            auto ApplyClip = [&](uint32_t Ord) noexcept
            {
                if (Ord >= Scene.ClusterInstances.size())
                {
                    return;
                }
                auto& Inst = Scene.ClusterInstances[Ord];
                Inst.ClipPlaneEnabled = Overlap.OverlapActive;
                if (Overlap.OverlapActive)
                {
                    for (int K = 0; K < 4; ++K)
                    {
                        Inst.ClipPlaneWorld[K] = Overlap.ClipPlanePrimary[K];
                    }
                }
            };
            ApplyClip(Reading.HeroVehicle.ChassisClusterOrdinal);
            for (uint32_t C = 0u; C < 4u; ++C)
            {
                ApplyClip(Reading.HeroVehicle.WheelClusterOrdinals[C]);
            }
        }
    }

    // 3. Apply Dynamic & Kinematic Rigid Body Poses (wait-free from published snapshot — zero cross-thread vector access!)
    for (const WorldClusterPoseReading& Pose : Reading.ClusterPoses)
    {
        ApplyClusterPose(Pose.ClusterOrdinal, Pose.OutlinerSlot, Pose.PositionZUp, Pose.EulerDegreesZUp);
    }

    if (AnyVisualChanged)
    {
        ++Scene.DynamicLightGeneration;
    }
    return AnyVisualChanged;
}

bool WorldPhysicsExchange::ApplyVisualFemToWheelPyramid(
    uint32_t                            CornerIndex,
    SpatialAcceleration::ClusterPyramid& TargetWheelPyramid) const
{
    if (CornerIndex >= 4u || !VisualFemTyres_.Initialized() || TargetWheelPyramid.Positions.empty())
    {
        return false;
    }
    const std::vector<Axis3D>& RestPos = RestWheelPositions_[CornerIndex];
    if (RestPos.size() != TargetWheelPyramid.Positions.size())
    {
        return false;
    }

    const auto& Tel = VisualFemTyres_.InspectTelemetry(static_cast<Deformable::WheelCornerOrdinal>(CornerIndex));
    float MaxRad = 0.05f;
    for (const Axis3D& V : RestPos)
    {
        MaxRad = std::max(MaxRad, std::hypot(V.X, V.Z));
    }
    // Preserve rigid alloy rim/brake disc inside 68% of outer tyre radius; deform rubber sidewall & tread belt outside
    const float RimOuterR    = MaxRad * 0.68f;
    const float SidewallSpan = std::max(0.02f, MaxRad - RimOuterR);
    const float DeflectM     = std::clamp(Tel.RadialDeflectionMeters, 0.0f, SidewallSpan * 0.78f);
    const float SideShearM   = std::clamp(Tel.SidewallShearMeters, -SidewallSpan * 0.45f, SidewallSpan * 0.45f);
    const float PressureGain = std::clamp((Tel.EffectivePressurePsi - LoadedTyrx_.ColdPressurePsi) * 0.00045f, -0.008f, 0.008f);
    const float PoissonNu    = LoadedTyrx_.CarcassPoissonRatio;

    const ReadingLeaseType Lease = AcquireLatestReading();
    const float SpinRad = (Lease.Valid() && Lease->HeroVehicle.Active)
        ? Lease->HeroVehicle.Corners[CornerIndex].SpinAngleRad
        : 0.0f;
    const float SlipAngle = (Lease.Valid() && Lease->HeroVehicle.Active)
        ? std::clamp(Lease->HeroVehicle.Corners[CornerIndex].SlipAngleRad, -0.35f, 0.35f)
        : 0.0f;
    const float CosS = std::cos(SpinRad);
    const float SinS = std::sin(SpinRad);

    for (std::size_t I = 0u; I < RestPos.size(); ++I)
    {
        const Axis3D& Rest = RestPos[I];
        const float   R    = std::hypot(Rest.X, Rest.Z);
        if (R <= RimOuterR || DeflectM <= 1.0e-5f)
        {
            TargetWheelPyramid.Positions[I] = Rest;
            continue;
        }

        const float RubberWeight = std::clamp((R - RimOuterR) / SidewallSpan, 0.0f, 1.0f);
        // Evaluate vertex in ground-aligned (unspun) axle coordinates via Ry(SpinRad)
        const float AxleX =  CosS * Rest.X + SinS * Rest.Z;
        const float AxleZ = -SinS * Rest.X + CosS * Rest.Z;
        float DefX = AxleX;
        float DefY = Rest.Y;
        float DefZ = AxleZ;

        // Thermal pneumatic crown inflation
        const float RadialScale = 1.0f + PressureGain * RubberWeight;
        DefX *= RadialScale;
        DefZ *= RadialScale;

        // Contact-patch chord flattening + incompressible Neo-Hookean sidewall bulge + lateral slip shear
        const float GroundChordZ = -MaxRad + DeflectM;
        if (DefZ < GroundChordZ)
        {
            const float Pen = (GroundChordZ - DefZ) * RubberWeight;
            DefZ += Pen;
            // Incompressible Neo-Hookean volume preservation: vertical squash bulges lateral sidewall outward
            const float SideSign = (DefY >= 0.0f) ? 1.0f : -1.0f;
            DefY += SideSign * Pen * PoissonNu * 0.65f;
            DefX -= SlipAngle * DeflectM * 0.35f * RubberWeight;
        }
        else if (DefZ < -RimOuterR * 0.75f)
        {
            // Smooth sidewall cheek bulge above contact patch + drift lateral sidewall shear
            const float CheekT   = std::clamp((-DefZ - RimOuterR * 0.75f) / std::max(0.02f, MaxRad - RimOuterR * 0.75f), 0.0f, 1.0f);
            const float SideSign = (DefY >= 0.0f) ? 1.0f : -1.0f;
            DefY += SideSign * DeflectM * PoissonNu * 0.32f * std::sin(CheekT * Constants::PiFloat) * RubberWeight;
            DefY += (SlipAngle * SidewallSpan * 0.22f + SideShearM) * CheekT * RubberWeight;
        }

        // Transform deformed hub position back into local wheel coordinates via Ry(-SpinRad)
        TargetWheelPyramid.Positions[I] = {
             CosS * DefX - SinS * DefZ,
             DefY,
             SinS * DefX + CosS * DefZ,
        };
    }
    return true;
}

} // namespace Frontier::SimulationSpace
