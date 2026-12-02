/*============================================================================================================================================
                                                        WORLDPHYSICSEXCHANGE.H
============================================================================================================================================*/
// 🧩 Dedicated 120 Hz Jolt PhysicsThread + wait-free ThreadBoundaryExchange coupling WorldSceneSpecification, ConvexHull colliders,
//    7-category Jolt constraints, GRIT .tyrx Pacejka MF6.1 vehicle dynamics, live Gizmo pose directives, and visual 3D Neo-Hookean FEM tyres

#pragma once

//------------------------------------------------------------------------------------------------------------------------
//                                                        INCLUDES
//------------------------------------------------------------------------------------------------------------------------

#include "Engine/Codecs/GritTyrxCodec.h"
#include "Engine/Components/Panes/OutlinerPanel.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/SimulationSpace/Deformable/VehicleTireDeformBridge.h"
#include "Engine/SimulationSpace/PhysicsSpace/PhysicsExtension.h"
#include "Engine/SimulationSpace/PhysicsSpace/VehicleDynamicsSolver.h"
#include "Engine/Threading/Sync/ThreadBoundaryExchange.h"
#include "Engine/Threading/Threads/Physics/PhysicsThread.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Frontier::SimulationSpace
{

//------------------------------------------------------------------------------------------------------------------------
//                                                      ENUMERATIONS
//------------------------------------------------------------------------------------------------------------------------

enum class WorldPhysicsDirectiveCategory : uint8_t
{
    None                    = 0u,
    VehicleDriverInput      = 1u,
    GizmoManipulateCluster  = 2u,
    AssignClusterMotion     = 3u,
    ApplyClusterImpulse     = 4u,
    IssueJointConstraint    = 5u,
    BreakJointConstraint    = 6u,
    AssignJointMotorTarget  = 7u,
    ResetHeroVehicle        = 8u
};

//------------------------------------------------------------------------------------------------------------------------
//                                                       STRUCTURES
//------------------------------------------------------------------------------------------------------------------------

struct WorldJointSpecification
{
    PhysicsSpace::ConstraintCategory Category           = PhysicsSpace::ConstraintCategory::Fixed;
    uint32_t                         FirstCluster       = UINT32_MAX;
    uint32_t                         SecondCluster      = UINT32_MAX;
    Mathematics::Axis3D              AnchorWorldZUp     { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D              SecondAnchorZUp    { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D              AxisUnitZUp        { 0.0f, 0.0f, 1.0f };
    float                            MinLimit           = 0.0f;
    float                            MaxLimit           = 0.0f;
    float                            SpringFrequencyHz  = 0.0f;
    float                            SpringDampingRatio = 0.5f;
    float                            ConeHalfAngleRad   = 0.5235988f;
    float                            TwistHalfAngleRad  = 0.5235988f;
    float                            BreakForceNewtons  = 0.0f;
    float                            BreakTorqueNm      = 0.0f;
    bool                             MotorEnabled       = false;
    bool                             MotorVelocityMode  = false;
    float                            MotorTarget        = 0.0f;
    float                            MaxMotorLoad       = 2500.0f;
};

struct WorldPhysicsDirective
{
    WorldPhysicsDirectiveCategory          Category            = WorldPhysicsDirectiveCategory::None;
    uint32_t                               TargetCluster       = UINT32_MAX;
    Mathematics::Axis3D                    WorldPositionZUp    { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D                    WorldEulerZUpDeg    { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D                    LinearImpulseZUpNs  { 0.0f, 0.0f, 0.0f };
    bool                                   ActivelyDragged     = false;
    PhysicsSpace::RigidMotionCategory      DesiredMotion       = PhysicsSpace::RigidMotionCategory::Dynamic;
    PhysicsSpace::VehicleControlDirective  VehicleInput        {};
    WorldJointSpecification                JointSpec           {};
    uint32_t                               JointSlotOrdinal    = 0u;
    float                                  JointMotorScalar    = 0.0f;
};

struct WorldClusterPoseReading
{
    uint32_t                          ClusterOrdinal    = UINT32_MAX;
    OutlinerSlotToken                 OutlinerSlot      {};
    PhysicsSpace::RigidMotionCategory MotionCategory    = PhysicsSpace::RigidMotionCategory::Static;
    Mathematics::Axis3D               PositionZUp       { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D               EulerDegreesZUp   { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D               LinearVelocityZUp { 0.0f, 0.0f, 0.0f };
    bool                              Sleeping          = false;
};

struct WorldHeroVehicleReading
{
    bool                                                  Active                 = false;
    uint32_t                                              ChassisClusterOrdinal  = UINT32_MAX;
    OutlinerSlotToken                                     ChassisOutlinerSlot    {};
    std::array<uint32_t, 4u>                              WheelClusterOrdinals   { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX };
    std::array<OutlinerSlotToken, 4u>                     WheelOutlinerSlots     {};
    Mathematics::Axis3D                                   ChassisPositionZUp     { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D                                   ChassisEulerDegreesZUp { 0.0f, 0.0f, 0.0f };
    std::array<Mathematics::Axis3D, 4u>                   WheelPositionsZUp      {};
    std::array<Mathematics::Axis3D, 4u>                   WheelEulerDegreesZUp   {};
    std::array<PhysicsSpace::WheelCornerReading, 4u>      Corners                {};
    float                                                 SpeedKph               = 0.0f;
    float                                                 EngineRpm              = 700.0f;
    int32_t                                               EngagedGear            = 1;
    float                                                 LongitudinalG          = 0.0f;
    float                                                 LateralG               = 0.0f;
};

struct WorldJointReading
{
    uint32_t                         JointSlotOrdinal = 0u;
    PhysicsSpace::ConstraintCategory Category         = PhysicsSpace::ConstraintCategory::Fixed;
    uint32_t                         FirstCluster     = UINT32_MAX;
    uint32_t                         SecondCluster    = UINT32_MAX;
    bool                             Intact           = false;
    float                            AppliedForceN    = 0.0f;
    float                            AppliedTorqueNm  = 0.0f;
    float                            CurrentCoord     = 0.0f;
};

struct WorldPhysicsListReading
{
    uint64_t                             CompletedSteps        = 0ull;
    double                               SimulatedSeconds      = 0.0;
    uint32_t                             StaticColliderCount   = 0u;
    uint32_t                             DynamicColliderCount  = 0u;
    uint32_t                             ConvexHullCount       = 0u;
    uint32_t                             ActiveJointCount      = 0u;
    WorldHeroVehicleReading              HeroVehicle           {};
    std::vector<WorldClusterPoseReading> ClusterPoses          {};
    std::vector<WorldJointReading>       Joints                {};
};

struct WorldPhysicsExchangeConfiguration
{
    float                 FixedStepHz            = 120.0f;
    bool                  SpawnDedicatedOsThread = true;
    bool                  PacedToWallClock       = true;
    bool                  EnableVisualFemTyres   = true;
    float                 FloorPlaneZMeters      = 0.0f;
    std::filesystem::path TyrxResourcePath       {};
    std::filesystem::path RepositoryRootPath     {};
};

//------------------------------------------------------------------------------------------------------------------------
//                                                  WORLD PHYSICS EXCHANGE
//------------------------------------------------------------------------------------------------------------------------

class WorldPhysicsExchange
{
public:
    using ReadingLeaseType = Threading::ReadingLease<WorldPhysicsListReading, 4u>;

    WorldPhysicsExchange() = default;
    ~WorldPhysicsExchange() noexcept;

    WorldPhysicsExchange(const WorldPhysicsExchange&)            = delete;
    WorldPhysicsExchange& operator=(const WorldPhysicsExchange&) = delete;

    /// Captures Edit-mode poses, bakes ConvexHull/analytical colliders, initializes 120 Hz Jolt + GRIT .tyrx VehiclePhysicsRig,
    /// initializes visual 3D Neo-Hookean FEM tyres, and launches the dedicated 120 Hz PhysicsThread (when configured).
    [[nodiscard]] bool StartSession(
        GeometricRaster::WorldSceneSpecification& Scene,
        OutlinerPanel*                            BoundOutliner,
        const WorldPhysicsExchangeConfiguration&  Configuration);

    /// Stops the 120 Hz PhysicsThread and optionally restores exact pre-Play Edit-mode transforms onto Scene + BoundOutliner.
    void StopSession(
        GeometricRaster::WorldSceneSpecification* SceneToRestore    = nullptr,
        OutlinerPanel*                            OutlinerToRestore = nullptr,
        bool                                      RestoreEditPoses  = true) noexcept;

    void SuspendStepping() noexcept;
    void ResumeStepping() noexcept;

    /// Executes `StepCount` deterministic 120 Hz fixed steps synchronously (for Single-Step toolbar or headless validation).
    uint32_t StepDeterministicTicks(uint32_t StepCount = 1u) noexcept;

    /// Lock-free producer directives callable safely from Editor/Main thread while PhysicsThread runs at 120 Hz.
    [[nodiscard]] bool SubmitDirective(const WorldPhysicsDirective& Directive) noexcept;
    [[nodiscard]] bool SubmitVehicleDriverInput(const PhysicsSpace::VehicleControlDirective& Input) noexcept;
    [[nodiscard]] bool SubmitGizmoClusterPose(
        uint32_t                   ClusterOrdinal,
        const Mathematics::Axis3D& WorldPosZUp,
        const Mathematics::Axis3D& WorldEulerDegZUp,
        bool                       ActivelyDragged) noexcept;
    [[nodiscard]] uint32_t SubmitJointConstraint(const WorldJointSpecification& JointSpec) noexcept;
    [[nodiscard]] bool     SubmitBreakJoint(uint32_t JointSlotOrdinal) noexcept;
    [[nodiscard]] bool     SubmitJointMotorTarget(uint32_t JointSlotOrdinal, float TargetScalar) noexcept;

    /// Wait-free consumer synchronization on Editor/Render thread: applies latest 120 Hz published poses + visual 3D Neo-Hookean FEM tyres.
    [[nodiscard]] bool SynchronizeVisualScene(
        GeometricRaster::WorldSceneSpecification& Scene,
        OutlinerPanel*                            BoundOutliner,
        double                                    RenderDeltaSeconds,
        const Mathematics::Axis3D&                CameraOriginZUp,
        uint32_t                                  ActiveGizmoDraggedCluster = UINT32_MAX) noexcept;

    /// Applies current 1,080-tet Neo-Hookean FEM tyre deformation to a wheel ClusterPyramid's rubber vertices (preserving rigid alloy rim).
    [[nodiscard]] bool ApplyVisualFemToWheelPyramid(
        uint32_t                            CornerIndex,
        SpatialAcceleration::ClusterPyramid& TargetWheelPyramid) const;

    [[nodiscard]] ReadingLeaseType AcquireLatestReading() const noexcept;
    [[nodiscard]] bool             QueryActive() const noexcept { return SessionActive_.load(std::memory_order_acquire); }
    [[nodiscard]] bool             QueryPaused() const noexcept { return Paused_.load(std::memory_order_acquire); }
    [[nodiscard]] uint64_t         QueryCompletedPhysicsSteps() const noexcept;
    [[nodiscard]] const Codecs::GritTyrxSpecification& InspectLoadedTyrx() const noexcept { return LoadedTyrx_; }
    [[nodiscard]] const Deformable::VehicleTireDeformBridge& InspectVisualFemTyres() const noexcept { return VisualFemTyres_; }

    /// Extracts up to `MaxSupportVertices` extremal convex hull vertices in Jolt RightHandedYUp meters from a ClusterPyramid.
    [[nodiscard]] static std::vector<Mathematics::Axis3D> ExtractConvexHullSupportVerticesYUp(
        const SpatialAcceleration::ClusterPyramid& Pyramid,
        float                                      ScaleX,
        float                                      ScaleY,
        float                                      ScaleZ,
        uint32_t                                   MaxSupportVertices = 42u);

private:
    static void PhysicsThreadCallbackThunk(void* OpaqueHost, double FixedDeltaSeconds) noexcept;
    void        ExecutePhysicsStepOnOwnerThread(double FixedDeltaSeconds) noexcept;
    void        DrainInboundDirectivesOnOwnerThread() noexcept;
    void        PublishReadingOnOwnerThread() noexcept;

    struct SavedEditClusterTransform
    {
        uint32_t            ClusterOrdinal   = 0u;
        Mathematics::Axis3D WorldTranslation { 0.0f, 0.0f, 0.0f };
        Mathematics::Axis3D EulerDegrees     { 0.0f, 0.0f, 0.0f };
        float               UniformScale     = 1.0f;
        Mathematics::Axis3D NonUniformScale  { 1.0f, 1.0f, 1.0f };
    };

    struct SavedEditOutlinerTransform
    {
        OutlinerSlotToken Slot      {};
        float             PosX      = 0.0f;
        float             PosY      = 0.0f;
        float             PosZ      = 0.0f;
        float             RotX      = 0.0f;
        float             RotY      = 0.0f;
        float             RotZ      = 0.0f;
        float             ScaleX    = 1.0f;
        float             ScaleY    = 1.0f;
        float             ScaleZ    = 1.0f;
    };

    struct RegisteredClusterBody
    {
        uint32_t                          ClusterOrdinal       = UINT32_MAX;
        OutlinerSlotToken                 OutlinerSlot         {};
        PhysicsSpace::RigidBodyToken      BodyToken            {};
        PhysicsSpace::RigidMotionCategory AuthoredMotion       = PhysicsSpace::RigidMotionCategory::Static;
        PhysicsSpace::RigidMotionCategory CurrentMotion        = PhysicsSpace::RigidMotionCategory::Static;
        Mathematics::Axis3D               LocalCentroidZUp     { 0.0f, 0.0f, 0.0f };
        bool                              UsedConvexHull       = false;
        bool                              GizmoDragActive      = false;
    };

    struct RegisteredWorldJoint
    {
        uint32_t                      JointSlotOrdinal = 0u;
        PhysicsSpace::ConstraintToken Token            {};
        WorldJointSpecification       Spec             {};
    };

    WorldPhysicsExchangeConfiguration                                               ActiveConfiguration_ {};
    Codecs::GritTyrxSpecification                                                   LoadedTyrx_          {};
    Threading::ThreadBoundaryExchange<WorldPhysicsListReading, WorldPhysicsDirective, 4u> Boundary_      { 2048u };
    Threading::PhysicsThread                                                        DedicatedThread_     {};

    // Owned and touched strictly on PhysicsThread while DedicatedThread_ is running (or under StepMutex_ when single-stepping)
    std::mutex                                                                      OwnerStepMutex_      {};
    std::unique_ptr<PhysicsSpace::PhysicsExtension>                                 PhysicsWorld_        {};
    std::unique_ptr<PhysicsSpace::VehiclePhysicsRig>                                HeroVehicleRig_      {};
    PhysicsSpace::VehicleRigSpecification                                           HeroVehicleSpec_     {};
    bool                                                                            HeroVehicleActive_   = false;
    uint32_t                                                                        HeroChassisCluster_  = UINT32_MAX;
    OutlinerSlotToken                                                               HeroChassisSlot_     {};
    std::array<uint32_t, 4u>                                                        HeroWheelClusters_   { UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX };
    std::array<OutlinerSlotToken, 4u>                                               HeroWheelSlots_      {};
    std::array<Mathematics::Axis3D, 4u>                                             HeroWheelLocalOffsetsZUp_ {};
    Mathematics::Axis3D                                                             HeroSpawnPosZUp_     { 0.0f, 0.0f, 0.0f };
    Mathematics::Axis3D                                                             HeroSpawnEulerZUp_   { 0.0f, 0.0f, 0.0f };
    float                                                                           HeroSettledOffsetY_  = 0.41715f;
    std::array<float, 4u>                                                           HeroSettledCompM_    { 0.0f, 0.0f, 0.0f, 0.0f };

    std::vector<RegisteredClusterBody>                                              ClusterBodies_       {};
    std::vector<int32_t>                                                            ClusterToBodyEntry_  {};
    std::vector<RegisteredWorldJoint>                                               JointEntries_        {};
    std::atomic<uint32_t>                                                           NextJointOrdinal_    { 1u };
    uint32_t                                                                        StaticBodyCount_     = 0u;
    uint32_t                                                                        DynamicBodyCount_    = 0u;
    uint32_t                                                                        ConvexHullBodyCount_ = 0u;
    uint64_t                                                                        StepCounter_         = 0ull;
    double                                                                          SimulatedSeconds_    = 0.0;

    // Visual-only Step 4 Neo-Hookean 1,080-tet FEM tyre state (main/render thread only — zero force feedback into Jolt!)
    Deformable::VehicleTireDeformBridge                                                 VisualFemTyres_            {};
    std::array<std::vector<Mathematics::Axis3D>, 4u>                                    RestWheelPositions_        {};
    std::array<const SpatialAcceleration::ClusterPyramid*, 4u>                          OriginalWheelPyramids_     { nullptr, nullptr, nullptr, nullptr };
    std::array<std::unique_ptr<SpatialAcceleration::ClusterPyramid>, 4u>                OwnedHeroWheelPyramids_    {};
    std::vector<std::unique_ptr<SpatialAcceleration::ClusterPyramid>>                   RetiredHeroWheelPyramids_  {};
    float                                                                               VisualSimClockSec_         = 0.0f;
    uint64_t                                                                        LastSyncedStep_      = 0ull;

    // Pre-Play Edit-mode state restored on StopSession
    std::vector<SavedEditClusterTransform>                                          SavedClusters_       {};
    std::vector<SavedEditOutlinerTransform>                                         SavedOutliner_       {};

    std::atomic<bool>                                                               SessionActive_       { false };
    std::atomic<bool>                                                               Paused_              { false };
};

} // namespace Frontier::SimulationSpace
