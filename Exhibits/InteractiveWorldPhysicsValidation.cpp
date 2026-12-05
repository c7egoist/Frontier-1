/*============================================================================================================================================
                                                  INTERACTIVEWORLDPHYSICSVALIDATION.CPP
============================================================================================================================================*/
// 🧩 End-to-end validation for Step 3 & Step 4:
//    1. Native GRIT .tyrx codec round-trip + Pacejka MF6.1 compilation
//    2. All 7 Jolt constraint categories (Fixed, Hinge, Slider, SwingTwist/ConeTwist, Point, SixDOF, Spring)
//    3. Dedicated 120 Hz OS PhysicsThread + lock-free/wait-free ThreadBoundaryExchange
//    4. All 4 AutoSpace Lobbies (.WorldSpace disk load) ConvexHull colliders, drivability, live Gizmo pose manipulation & Stop restoration
//    5. Visual-only 1,080-tet 3D Stable Neo-Hookean FEM tyres (zero Jolt force feedback) + Vulkan SurfelGi visual render verification

#include "Engine/Codecs/ControlVehicleSurfaceDecoder.h"
#include "Engine/Codecs/GritTyrxCodec.h"
#include "Engine/Components/Panes/OutlinerPanel.h"
#include "Engine/GeometricRaster/Gizmo/TransformGizmo.h"
#include "Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.h"
#include "Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.h"
#include "Engine/GeometricRaster/VulkanInterchange.h"
#include "Engine/Mathematics/AxisCoordinates.h"
#include "Engine/SimulationSpace/EditorSimulationAdapter.h"
#include "Engine/SimulationSpace/WorldPhysicsExchange.h"
#include "Source/Policies/LobbyPolicy.h"
#include "Source/Serialization/AutoSpaceSpaceResourceArchive.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#pragma GCC diagnostic pop

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <thread>
#include <vector>

namespace
{

using namespace Frontier;
using namespace Frontier::Codecs;
using namespace Frontier::GeometricRaster;
using namespace Frontier::Mathematics;
using namespace Frontier::SimulationSpace;
using namespace Frontier::SimulationSpace::PhysicsSpace;

int gPassed = 0;
int gFailed = 0;

void CheckCondition(bool Cond, const char* Label, const char* Detail = "")
{
    if (Cond)
    {
        ++gPassed;
        std::printf("  [PASS] %s %s\n", Label, Detail);
    }
    else
    {
        ++gFailed;
        std::printf("  [FAIL] %s %s\n", Label, Detail);
    }
}

[[nodiscard]] bool LoadDiskLobbyScene(
    const std::filesystem::path& RepoRoot,
    AutoSpace::StudioLobbyId     Lobby,
    ShowcaseWorldSceneBundle&    OutBundle,
    std::string&                 OutErr)
{
    std::vector<AutoSpace::LobbyLoadedCameraPreset> Presets {};
    AutoSpace::LobbyArchiveSummary                  Summary {};
    const std::filesystem::path AutoSpaceRoot = RepoRoot / "Projects" / "AutoSpace";
    return AutoSpace::AutoSpaceSpaceResourceArchive::LoadLobbyFromDisk(
        AutoSpaceRoot, Lobby, 960u, 540u, OutBundle, Presets, Summary, OutErr);
}

void PopulateOutlinerFromWorldBundle(
    const ShowcaseWorldSceneBundle& Bundle,
    OutlinerPanel&                  OutOutliner)
{
    OutOutliner.ClearAll();
    for (const ShowcaseWorldAssetEntry& Obj : Bundle.Objects)
    {
        if (Obj.ClusterInstanceIndex >= Bundle.Scene.ClusterInstances.size())
        {
            continue;
        }
        const auto& Inst = Bundle.Scene.ClusterInstances[Obj.ClusterInstanceIndex];
        OutlinerRecordEntry Desc {};
        Desc.Category                    = ConstructSlotCategory::GeometryVolume;
        Desc.Title                       = Obj.Title;
        Desc.CategoryLabel               = Obj.MaterialTitle;
        Desc.VisibilityEnabled           = Inst.VisibilityEnabled;
        Desc.PositionX                   = Inst.WorldTranslation.X;
        Desc.PositionY                   = Inst.WorldTranslation.Y;
        Desc.PositionZ                   = Inst.WorldTranslation.Z;
        Desc.RotationX                   = Inst.RotationXDegrees;
        Desc.RotationY                   = Inst.RotationYDegrees;
        Desc.RotationZ                   = Inst.RotationZDegrees;
        Desc.ScaleX                      = Inst.UniformScale * Inst.NonUniformScale.X;
        Desc.ScaleY                      = Inst.UniformScale * Inst.NonUniformScale.Y;
        Desc.ScaleZ                      = Inst.UniformScale * Inst.NonUniformScale.Z;
        Desc.BoundClusterInstanceOrdinal = Obj.ClusterInstanceIndex;
        (void)OutOutliner.ConstructDirectEntry(std::move(Desc));
    }
}

} // namespace

int main()
{
    const std::filesystem::path RepoRoot(FRONTIER_REPO_ROOT_DIR);
    std::printf("=== InteractiveWorldPhysicsValidation ===\n");

    // -----------------------------------------------------------------------------------------------------------------
    // 1. GRIT .tyrx Codec Round-Trip & Pacejka MF6.1 Compilation
    // -----------------------------------------------------------------------------------------------------------------
    std::printf("\n[Section 1] GRIT .tyrx Tyre Specification Codec & Pacejka MF6.1 Compilation\n");
    {
        const std::filesystem::path TyrxPath =
            RepoRoot / "Projects" / "AutoSpace" / "Content" / "Physics" / "PilotSportCup2_305_30ZR20.tyrx";
        GritTyrxSpecification DiskSpec {};
        std::string Diag {};
        const bool LoadedOk = GritTyrxCodec::DecodeFromFile(TyrxPath, DiskSpec, Diag);
        CheckCondition(LoadedOk, "Decode PilotSportCup2_305_30ZR20.tyrx from disk", Diag.c_str());
        CheckCondition(
            std::fabs(DiskSpec.SectionWidthMm - 305.0f) < 1.0e-3f &&
            std::fabs(DiskSpec.OuterRadiusMeters - 0.50855f) < 1.0e-4f &&
            std::fabs(DiskSpec.ColdPressurePsi - 29.0f) < 1.0e-3f,
            "Parsed .tyrx dimensions & GRIT GT3 cold inflation pressure (305/30ZR20 @ 29.0 psi / 2.0 bar)");

        const std::string Encoded = GritTyrxCodec::EncodeToText(DiskSpec);
        GritTyrxSpecification RoundTrip {};
        const bool RtOk = GritTyrxCodec::DecodeFromText(Encoded, RoundTrip, Diag);
        CheckCondition(
            RtOk &&
            std::fabs(RoundTrip.PDx1 - DiskSpec.PDx1) < 1.0e-5f &&
            std::fabs(RoundTrip.PDy1 - DiskSpec.PDy1) < 1.0e-5f &&
            std::fabs(RoundTrip.CarcassYoungsModulusPa - DiskSpec.CarcassYoungsModulusPa) < 1.0f,
            "GRIT .tyrx TOML encode -> decode round-trip bit-accurate");

        PacejkaTireSpecification TireSpec {};
        GritTyrxCodec::PopulatePacejkaSpecification(DiskSpec, TireSpec);
        CheckCondition(
            std::fabs(TireSpec.Compiled.PDx1Scaled - DiskSpec.PDx1) < 1.0e-4f &&
            std::fabs(TireSpec.Compiled.PDy1Scaled - DiskSpec.PDy1) < 1.0e-4f &&
            TireSpec.Compiled.InvRadius > 1.90f,
            "PopulatePacejkaSpecification compiles MF6.1 coefficients");
    }

    // -----------------------------------------------------------------------------------------------------------------
    // 2. All 7 Jolt Constraint Categories (Fixed, Hinge, Slider, SwingTwist, Point, SixDOF, Spring)
    // -----------------------------------------------------------------------------------------------------------------
    std::printf("\n[Section 2] All 7 Jolt Constraint Categories in PhysicsExtension\n");
    {
        PhysicsSimulationParameters Params {};
        Params.FixedStepHz = 120.0f;
        PhysicsExtension Phys(Params);
        CheckCondition(Phys.Initialize(), "Initialize 120 Hz Jolt PhysicsExtension");

        const std::array<ConstraintCategory, 7u> Categories {{
            ConstraintCategory::Fixed,
            ConstraintCategory::Hinge,
            ConstraintCategory::Slider,
            ConstraintCategory::SwingTwist,
            ConstraintCategory::Point,
            ConstraintCategory::SixDOF,
            ConstraintCategory::Spring,
        }};
        const std::array<const char*, 7u> CategoryNames {{
            "Fixed", "Hinge", "Slider", "SwingTwist (ConeTwist)", "Point", "SixDOF", "Spring"
        }};

        for (size_t K = 0u; K < Categories.size(); ++K)
        {
            const float OffsetX = static_cast<float>(K) * 4.0f;
            RigidBodyDescriptor AnchorDesc {};
            AnchorDesc.MotionCategory          = RigidMotionCategory::Static;
            AnchorDesc.Shape.ShapeCategory     = CollisionShapeCategory::Box;
            AnchorDesc.Shape.HalfExtentsMeters = { 0.25f, 0.25f, 0.25f };
            AnchorDesc.PositionMeters          = { OffsetX, 4.0f, 0.0f };
            const RigidBodyToken AnchorTok     = Phys.IssueRigidBody(AnchorDesc);

            RigidBodyDescriptor PendulumDesc {};
            PendulumDesc.MotionCategory          = RigidMotionCategory::Dynamic;
            PendulumDesc.Shape.ShapeCategory     = CollisionShapeCategory::Box;
            PendulumDesc.Shape.HalfExtentsMeters = { 0.20f, 0.20f, 0.20f };
            PendulumDesc.PositionMeters          = { OffsetX + 0.35f, 3.4f, 0.0f };
            PendulumDesc.ExplicitMassKg          = 12.0f;
            const RigidBodyToken BodyTok         = Phys.IssueRigidBody(PendulumDesc);

            ConstraintDescriptor Joint {};
            Joint.Category           = Categories[K];
            Joint.FirstBody          = AnchorTok;
            Joint.SecondBody         = BodyTok;
            Joint.AnchorWorldMeters  = { OffsetX, 4.0f, 0.0f };
            Joint.SecondAnchorMeters = { OffsetX + 0.35f, 3.4f, 0.0f };
            Joint.AxisUnit           = { 0.0f, 1.0f, 0.0f };
            Joint.MinLimit           = -0.45f;
            Joint.MaxLimit           = 0.45f;
            Joint.SpringFrequencyHz  = 3.5f;
            Joint.SpringDampingRatio = 0.6f;
            Joint.ConeHalfAngleRad   = 0.55f;
            Joint.TwistHalfAngleRad  = 0.40f;

            const ConstraintToken CTok = Phys.IssueConstraint(Joint);
            for (int S = 0; S < 60; ++S)
            {
                Phys.Tick(1.0 / 120.0);
            }
            const ConstraintReading CRead = Phys.InspectConstraintReading(CTok);
            const RigidBodyReading  BRead = Phys.InspectBodyReading(BodyTok);
            const bool HeldAboveFloor     = BRead.Token.Valid() && BRead.PositionMeters.Y > 1.8f && std::isfinite(BRead.PositionMeters.Y);
            CheckCondition(CTok.Valid() && CRead.Intact && HeldAboveFloor, "Jolt constraint active & holding load:", CategoryNames[K]);
        }
        Phys.Finalize();
    }

    // -----------------------------------------------------------------------------------------------------------------
    // 3. Dedicated 120 Hz OS PhysicsThread + ThreadBoundaryExchange Live Concurrency
    // -----------------------------------------------------------------------------------------------------------------
    std::printf("\n[Section 3] Dedicated 120 Hz OS PhysicsThread + Wait-Free ThreadBoundaryExchange\n");
    {
        ShowcaseWorldSceneBundle Bundle {};
        std::string Err {};
        const bool Loaded = LoadDiskLobbyScene(
            RepoRoot, AutoSpace::StudioLobbyId::StudioLobby1Cyclorama, Bundle, Err);
        CheckCondition(Loaded, "Load Lobby 1 from disk for 120 Hz OS thread test", Err.c_str());

        OutlinerPanel Outliner {};
        PopulateOutlinerFromWorldBundle(Bundle, Outliner);

        WorldPhysicsExchange Exchange {};
        WorldPhysicsExchangeConfiguration Cfg {};
        Cfg.FixedStepHz            = 120.0f;
        Cfg.SpawnDedicatedOsThread = true;
        Cfg.PacedToWallClock       = true;
        Cfg.EnableVisualFemTyres   = true;
        Cfg.RepositoryRootPath     = RepoRoot;

        const bool Started = Exchange.StartSession(Bundle.Scene, &Outliner, Cfg);
        CheckCondition(Started, "StartSession with SpawnDedicatedOsThread = true (120 Hz)");

        VehicleControlDirective DriveCmd {};
        DriveCmd.Category           = VehicleDirectiveCategory::DriverInput;
        DriveCmd.ThrottleNormalized = 0.85f;
        DriveCmd.SteeringNormalized = 0.20f;
        (void)Exchange.SubmitVehicleDriverInput(DriveCmd);

        std::this_thread::sleep_for(std::chrono::milliseconds(220));

        const uint64_t StepsCompleted = Exchange.QueryCompletedPhysicsSteps();
        const auto     Lease          = Exchange.AcquireLatestReading();
        char Detail[160]{};
        std::snprintf(
            Detail, sizeof(Detail),
            "(Steps=%llu, ConvexHulls=%u, HeroActive=%d)",
            static_cast<unsigned long long>(StepsCompleted),
            Lease.Valid() ? Lease->ConvexHullCount : 0u,
            (Lease.Valid() && Lease->HeroVehicle.Active) ? 1 : 0);
        CheckCondition(
            StepsCompleted >= 12ull && Lease.Valid() && Lease->HeroVehicle.Active && Lease->ConvexHullCount > 0u,
            "Dedicated 120 Hz PhysicsThread advancing & publishing wait-free readings",
            Detail);

        Exchange.StopSession(&Bundle.Scene, &Outliner, true);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // 3B. Default WorldSpace ControlVehicle Play / Simulate Binding
    // -----------------------------------------------------------------------------------------------------------------
    std::printf("\n[Section 3B] Default WorldSpace ControlVehicle Play / Simulate Binding\n");
    {
        ShowcaseWorldSceneBundle Bundle {};
        std::string Err {};
        const bool Loaded = LoadWorldSceneFromSpaceFile(
            RepoRoot / "Content" / "Worlds" / "VehicleClearSkyDefault.WorldSpace",
            RepoRoot,
            Bundle,
            960u,
            540u,
            Err);
        CheckCondition(Loaded, "Load default VehicleClearSky WorldSpace for editor Play binding", Err.c_str());
        if (Loaded)
        {
            OutlinerPanel Outliner {};
            RegisterShowcaseGalleryInOutliner(Outliner, Bundle);

            EditorSimulationAdapter Adapter {};
            WorldSimulationSession  ComponentSession {};
            EditorSimulationToolbarState Toolbar {};
            Toolbar.PlayOrSimulateActive = true;
            Toolbar.DeltaSeconds         = 1.0 / 60.0;
            Toolbar.BoundWorldScene      = &Bundle.Scene;
            Toolbar.BoundOutliner        = &Outliner;
            Toolbar.RepositoryRootPath   = RepoRoot;

            bool ComponentSessionAttempted = false;
            (void)Adapter.SynchronizeToolbarControls(
                ComponentSession,
                Toolbar,
                [&ComponentSessionAttempted]()
                {
                    ComponentSessionAttempted = true;
                    return false; // The default scene has no ComponentWorldPlacementRegister entries.
                });

            const auto& Exchange = Adapter.InspectWorldExchange();
            const auto  Lease    = Exchange.AcquireLatestReading();
            CheckCondition(
                ComponentSessionAttempted &&
                    ComponentSession.QueryStatus() == PreviewRunStatus::Idle &&
                    Exchange.QueryActive() && Lease.Valid() && Lease->HeroVehicle.Active,
                "Editor Play / Simulate starts the default ControlVehicle physics rig independently of optional component placements");

            Adapter.StopActiveSession(ComponentSession, &Bundle.Scene, &Outliner, true);
            Adapter.Teardown();
        }
    }

    // -----------------------------------------------------------------------------------------------------------------
    // 4. Multi-Lobby Drivability, ConvexHull Collisions, Live Gizmo Drag, & Stop Pose Restoration (Lobbies 1..4)
    // -----------------------------------------------------------------------------------------------------------------
    std::printf("\n[Section 4] All 4 AutoSpace Lobbies: Drivability, ConvexHulls, Live Gizmo & Stop Restore\n");
    const std::array<AutoSpace::StudioLobbyId, 4u> Lobbies {{
        AutoSpace::StudioLobbyId::StudioLobby1Cyclorama,
        AutoSpace::StudioLobbyId::StudioLobby2ForestStage,
        AutoSpace::StudioLobbyId::StudioLobby3RacingGarage,
        AutoSpace::StudioLobbyId::StudioLobby4TrainingGround,
    }};

    for (size_t L = 0u; L < Lobbies.size(); ++L)
    {
        ShowcaseWorldSceneBundle Bundle {};
        std::string Err {};
        const bool Loaded = LoadDiskLobbyScene(RepoRoot, Lobbies[L], Bundle, Err);
        CheckCondition(Loaded, "Load .WorldSpace from disk", std::string(AutoSpace::LobbyPolicyEngine::QueryLabel(Lobbies[L])).c_str());
        if (!Loaded)
        {
            continue;
        }

        OutlinerPanel Outliner {};
        PopulateOutlinerFromWorldBundle(Bundle, Outliner);

        // Append a compact dynamic crate prop so every lobby also tests dynamic ConvexHull rigid-body drop + Gizmo drag
        uint32_t DynamicPropCluster = UINT32_MAX;
        uint32_t CompactSourceIdx   = 0u;
        for (uint32_t S = 0u; S < static_cast<uint32_t>(Bundle.Scene.ClusterInstances.size()); ++S)
        {
            const auto& Cand = Bundle.Scene.ClusterInstances[S];
            if (Cand.PyramidAsset != nullptr &&
                Cand.LocalHalfExtents.X > 0.08f && Cand.LocalHalfExtents.X < 1.5f &&
                Cand.LocalHalfExtents.Z > 0.08f)
            {
                CompactSourceIdx = S;
                break;
            }
        }
        if (!Bundle.Scene.ClusterInstances.empty() && Bundle.Scene.ClusterInstances[CompactSourceIdx].PyramidAsset != nullptr)
        {
            RigidClusterInstance PropInst = Bundle.Scene.ClusterInstances[CompactSourceIdx];
            PropInst.WorldTranslation     = { -6.5f, -5.5f, 1.8f };
            PropInst.RotationXDegrees     = 8.0f;
            PropInst.RotationYDegrees     = -6.0f;
            PropInst.RotationZDegrees     = 25.0f;
            PropInst.UniformScale         = 0.35f;
            PropInst.NonUniformScale      = { 1.0f, 1.0f, 1.0f };
            DynamicPropCluster            = static_cast<uint32_t>(Bundle.Scene.ClusterInstances.size());
            Bundle.Scene.ClusterInstances.push_back(PropInst);

            OutlinerRecordEntry PropDesc {};
            PropDesc.Category                    = ConstructSlotCategory::GeometryVolume;
            PropDesc.Title                       = "Studio Utility Crate";
            PropDesc.PositionX                   = PropInst.WorldTranslation.X;
            PropDesc.PositionY                   = PropInst.WorldTranslation.Y;
            PropDesc.PositionZ                   = PropInst.WorldTranslation.Z;
            PropDesc.RotationX                   = PropInst.RotationXDegrees;
            PropDesc.RotationY                   = PropInst.RotationYDegrees;
            PropDesc.RotationZ                   = PropInst.RotationZDegrees;
            PropDesc.ScaleX                      = PropInst.UniformScale;
            PropDesc.ScaleY                      = PropInst.UniformScale;
            PropDesc.ScaleZ                      = PropInst.UniformScale;
            PropDesc.BoundClusterInstanceOrdinal = DynamicPropCluster;
            (void)Outliner.ConstructDirectEntry(std::move(PropDesc));
        }

        const Axis3D InitialHeroPos = Bundle.Scene.ClusterInstances[1].WorldTranslation;
        std::vector<Axis3D> PrePlayTranslations(Bundle.Scene.ClusterInstances.size());
        for (size_t I = 0u; I < Bundle.Scene.ClusterInstances.size(); ++I)
        {
            PrePlayTranslations[I] = Bundle.Scene.ClusterInstances[I].WorldTranslation;
        }

        WorldPhysicsExchange Exchange {};
        WorldPhysicsExchangeConfiguration Cfg {};
        Cfg.FixedStepHz            = 120.0f;
        Cfg.SpawnDedicatedOsThread = false; // Deterministic synchronous stepping
        Cfg.EnableVisualFemTyres   = true;
        Cfg.RepositoryRootPath     = RepoRoot;

        const bool Started = Exchange.StartSession(Bundle.Scene, &Outliner, Cfg);
        const auto InitLease = Exchange.AcquireLatestReading();
        const Axis3D SpawnChassisPos = InitLease.Valid() ? InitLease->HeroVehicle.ChassisPositionZUp : InitialHeroPos;

        // Accelerate forward along open lane for 180 fixed ticks (1.50 s @ 120 Hz)
        VehicleControlDirective FullThrottle {};
        FullThrottle.Category           = VehicleDirectiveCategory::DriverInput;
        FullThrottle.ThrottleNormalized = 1.0f;
        FullThrottle.SteeringNormalized = (L == 0u) ? -0.28f : 0.22f;
        (void)Exchange.SubmitVehicleDriverInput(FullThrottle);
        (void)Exchange.StepDeterministicTicks(180u);
        (void)Exchange.SynchronizeVisualScene(Bundle.Scene, &Outliner, 1.0 / 60.0, Bundle.EditorCamera.CameraOrigin);

        const auto DriveLease = Exchange.AcquireLatestReading();
        const Axis3D DrivenPos = DriveLease->HeroVehicle.ChassisPositionZUp;
        const float TravelDist = std::hypot(DrivenPos.X - SpawnChassisPos.X, DrivenPos.Y - SpawnChassisPos.Y);
        const float WheelOmega = std::max(
            std::fabs(DriveLease->HeroVehicle.Corners[2].AngularVelocityRadS),
            std::fabs(DriveLease->HeroVehicle.Corners[3].AngularVelocityRadS));

        char DriveMsg[196]{};
        std::snprintf(
            DriveMsg, sizeof(DriveMsg),
            "%s (Travel=%.2f m, Speed=%.1f km/h, RearOmega=%.1f rad/s, ConvexHulls=%u)",
            std::string(AutoSpace::LobbyPolicyEngine::QueryLabel(Lobbies[L])).c_str(),
            TravelDist,
            DriveLease->HeroVehicle.SpeedKph,
            WheelOmega,
            DriveLease->ConvexHullCount);
        CheckCondition(
            Started && DriveLease->HeroVehicle.Active && TravelDist > 2.6f &&
            DriveLease->HeroVehicle.SpeedKph > 16.0f && WheelOmega > 12.0f,
            "Vehicle accelerates, steers & spins wheels on floor:",
            DriveMsg);

        // On Lobby 1, also verify physical ConvexHull collision knocks the wheeled Umbrella Fill Tripod at (3.45, -1.85)
        if (L == 0u)
        {
            uint32_t UmbCluster = UINT32_MAX;
            for (const auto& Obj : Bundle.Objects)
            {
                if (Obj.Title.find("Umbrella Fill Tripod") != std::string::npos)
                {
                    UmbCluster = Obj.ClusterInstanceIndex;
                    break;
                }
            }
            const Axis3D UmbBefore = (UmbCluster < Bundle.Scene.ClusterInstances.size())
                ? PrePlayTranslations[UmbCluster]
                : Axis3D{ 3.45f, -1.85f, 0.0f };

            WorldPhysicsDirective ResetDir {};
            ResetDir.Category = WorldPhysicsDirectiveCategory::ResetHeroVehicle;
            (void)Exchange.SubmitDirective(ResetDir);
            VehicleControlDirective AimAtTripod {};
            AimAtTripod.Category           = VehicleDirectiveCategory::DriverInput;
            AimAtTripod.ThrottleNormalized = 1.0f;
            AimAtTripod.SteeringNormalized = 0.22f;
            (void)Exchange.SubmitVehicleDriverInput(AimAtTripod);
            (void)Exchange.StepDeterministicTicks(180u);
            (void)Exchange.SynchronizeVisualScene(Bundle.Scene, &Outliner, 1.0 / 60.0, Bundle.EditorCamera.CameraOrigin);

            const Axis3D UmbAfter = (UmbCluster < Bundle.Scene.ClusterInstances.size())
                ? Bundle.Scene.ClusterInstances[UmbCluster].WorldTranslation
                : UmbBefore;
            const float TripodMovedM = std::hypot(UmbAfter.X - UmbBefore.X, UmbAfter.Y - UmbBefore.Y);
            char HitMsg[144]{};
            std::snprintf(HitMsg, sizeof(HitMsg), "(Wheeled Umbrella Tripod knocked %.2f m across floor by Hero Coupe)", TripodMovedM);
            CheckCondition(
                std::isfinite(TripodMovedM) && TripodMovedM > 0.20f,
                "Hero vehicle physically collides & knocks Lobby 1 wheeled tripod ConvexHull:",
                HitMsg);
        }

        // Live Gizmo manipulation during Play on Lobbies 1..4
        if (DynamicPropCluster < Bundle.Scene.ClusterInstances.size())
        {
            const Axis3D GizmoTarget { -2.25f, 3.10f, 2.40f };
            const Axis3D GizmoEuler  { 0.0f, 0.0f, 45.0f };
            (void)Exchange.SubmitGizmoClusterPose(DynamicPropCluster, GizmoTarget, GizmoEuler, true);
            (void)Exchange.StepDeterministicTicks(2u);
            const auto GizmoLease = Exchange.AcquireLatestReading();
            bool GizmoMatched = false;
            for (const auto& P : GizmoLease->ClusterPoses)
            {
                if (P.ClusterOrdinal == DynamicPropCluster)
                {
                    const float ErrDist = std::sqrt(
                        (P.PositionZUp.X - GizmoTarget.X) * (P.PositionZUp.X - GizmoTarget.X) +
                        (P.PositionZUp.Y - GizmoTarget.Y) * (P.PositionZUp.Y - GizmoTarget.Y));
                    GizmoMatched = (ErrDist < 0.08f);
                    break;
                }
            }
            (void)Exchange.SubmitGizmoClusterPose(DynamicPropCluster, GizmoTarget, GizmoEuler, false);
            (void)Exchange.StepDeterministicTicks(24u);
            CheckCondition(GizmoMatched, "Live Gizmo drag teleports Jolt rigid body & resumes fall cleanly");
        }

        // StopSession -> verify exact Edit-mode pose restoration
        Exchange.StopSession(&Bundle.Scene, &Outliner, true);
        float MaxRestoreErrorM = 0.0f;
        for (size_t I = 0u; I < PrePlayTranslations.size(); ++I)
        {
            const Axis3D& Cur = Bundle.Scene.ClusterInstances[I].WorldTranslation;
            const Axis3D& Ref = PrePlayTranslations[I];
            const float ErrM = std::sqrt(
                (Cur.X - Ref.X) * (Cur.X - Ref.X) +
                (Cur.Y - Ref.Y) * (Cur.Y - Ref.Y) +
                (Cur.Z - Ref.Z) * (Cur.Z - Ref.Z));
            MaxRestoreErrorM = std::max(MaxRestoreErrorM, ErrM);
        }
        CheckCondition(MaxRestoreErrorM < 1.0e-5f, "StopSession restores exact pre-Play Edit poses (MaxErr < 1e-5 m)");
    }

    // -----------------------------------------------------------------------------------------------------------------
    // 5. Step 4 Visual-Only 1,080-Tet Neo-Hookean FEM Tyres + One-Way Determinism + Vulkan Proof Renders
    // -----------------------------------------------------------------------------------------------------------------
    std::printf("\n[Section 5] Visual-Only 1,080-Tet 3D Neo-Hookean FEM Tyres & Vulkan SurfelGi Proof Render\n");
    {
        // 5A. Verify 1,080-tet LiveFem3D radial deflection, sidewall bulge & rigid alloy rim preservation
        Deformable::VehicleTireDeformBridge FemTyreSolver {};
        Deformable::VehicleTireLodPolicy Policy {};
        Policy.AllowAutoLodSwitch     = false;
        Policy.ReferenceCornerLoadN   = 3850.0f;
        FemTyreSolver.Initialize(Policy, nullptr);

        std::array<Deformable::VehicleWheelDeformInput, 4u> Unloaded {};
        for (auto& W : Unloaded) { W.InContact = false; W.VerticalLoadNewtons = 0.0f; W.ColdPressurePsi = 32.5f; }
        FemTyreSolver.StepAllWheels(Unloaded, 1.0f / 60.0f, 0.05f, 3.0f);
        const float DeflectZero = FemTyreSolver.InspectTelemetry(Deformable::WheelCornerOrdinal::FrontLeft).RadialDeflectionMeters;

        std::array<Deformable::VehicleWheelDeformInput, 4u> StaticLoad {};
        for (auto& W : StaticLoad)
        {
            W.InContact           = true;
            W.VerticalLoadNewtons = 3900.0f;
            W.ColdPressurePsi     = 32.5f;
            W.CarcassTempKelvin   = 330.0f;
        }
        for (int S = 0; S < 8; ++S) { FemTyreSolver.StepAllWheels(StaticLoad, 1.0f / 60.0f, 0.1f + S * 0.016f, 3.0f); }
        const auto TelStatic = FemTyreSolver.InspectTelemetry(Deformable::WheelCornerOrdinal::FrontLeft);

        std::array<Deformable::VehicleWheelDeformInput, 4u> HeavyCornerLoad = StaticLoad;
        HeavyCornerLoad[0].VerticalLoadNewtons = 8600.0f;
        HeavyCornerLoad[0].CarcassTempKelvin   = 365.0f;
        for (int S = 0; S < 8; ++S) { FemTyreSolver.StepAllWheels(HeavyCornerLoad, 1.0f / 60.0f, 0.3f + S * 0.016f, 3.0f); }
        const auto TelHeavy = FemTyreSolver.InspectTelemetry(Deformable::WheelCornerOrdinal::FrontLeft);

        char FemMsg[196]{};
        std::snprintf(
            FemMsg, sizeof(FemMsg),
            "(Tier=%u LiveFem3D, 0N=%.4fm, 3.9kN=%.4fm, 8.6kN=%.4fm, Patch=%.3fm, HotPsi=%.1f)",
            static_cast<unsigned>(TelHeavy.ActiveTier),
            DeflectZero,
            TelStatic.RadialDeflectionMeters,
            TelHeavy.RadialDeflectionMeters,
            TelHeavy.ContactPatchLengthMeters,
            TelHeavy.EffectivePressurePsi);
        CheckCondition(
            TelHeavy.ActiveTier == Deformable::WheelSolverTier::LiveFem3D &&
            DeflectZero < 0.030f &&
            TelStatic.RadialDeflectionMeters > DeflectZero + 0.020f &&
            TelHeavy.RadialDeflectionMeters > TelStatic.RadialDeflectionMeters + 0.020f &&
            TelHeavy.ContactPatchLengthMeters > 0.10f &&
            TelHeavy.EffectivePressurePsi > 33.5f,
            "1,080-tet Stable Neo-Hookean FEM monotonic load deflection & ideal-gas pressure:",
            FemMsg);

        // 5B. Verify 100% one-way coupling (Visual FEM ON vs OFF produces bit-identical Jolt trajectory) + Vulkan Render
        ShowcaseWorldSceneBundle BundleA {}, BundleB {};
        std::string Err {};
        (void)LoadDiskLobbyScene(
            RepoRoot, AutoSpace::StudioLobbyId::StudioLobby1Cyclorama, BundleA, Err);
        (void)LoadDiskLobbyScene(
            RepoRoot, AutoSpace::StudioLobbyId::StudioLobby1Cyclorama, BundleB, Err);
        OutlinerPanel OutlinerA {}, OutlinerB {};
        PopulateOutlinerFromWorldBundle(BundleA, OutlinerA);
        PopulateOutlinerFromWorldBundle(BundleB, OutlinerB);

        // Render Edit-mode baseline frame before Play
        VulkanInterchange VkDevice {};
        const bool SkipVk = (std::getenv("SKIP_VK") != nullptr);
        const bool VkOk = !SkipVk && VkDevice.InitializeInterchange(RepoRoot);
        if (!SkipVk)
        {
            CheckCondition(VkOk, "Initialize headless Vulkan device for Lobby 1 physics visual verification");
        }

        VulkanWorldRenderSequence WorldSeq {};
        const std::filesystem::path SpvDir = RepoRoot / "build" / "CompiledShaders";
        const std::filesystem::path OutImgDir = RepoRoot / "Exhibits" / "Images" / "Physics";
        std::filesystem::create_directories(OutImgDir);

        constexpr uint32_t kRenderW = 480u;
        constexpr uint32_t kRenderH = 270u;

        if (VkOk && WorldSeq.InitializeSequence(VkDevice, SpvDir))
        {
            BundleA.EditorCamera.CameraOrigin     = { 3.85f, -5.10f, 1.35f };
            BundleA.EditorCamera.TargetPoint      = { 0.15f, -0.35f, 0.55f };
            BundleA.EditorCamera.ViewportWidthPx  = kRenderW;
            BundleA.EditorCamera.ViewportHeightPx = kRenderH;

            WorldRenderConfiguration RenderOpt {};
            RenderOpt.Engine           = WorldRenderEngine::SurfelGi;
            RenderOpt.ShadowAlgorithm  = SolarShadowAlgorithm::ContactPcss;
            RenderOpt.LightingMode     = UnifiedLightingMode::ExactReference;
            RenderOpt.ExposureGain     = 1.18f;
            RenderOpt.NaniteLodEnabled = false;

            WorldSeq.SynchronizeSceneResources(BundleA.Scene, true, false);
            std::vector<uint8_t> EditRgba {};
            for (uint32_t F = 0u; F < 2u; ++F)
            {
                (void)WorldSeq.RenderWorldViewportWithEngine(RenderOpt, 0u, BundleA.EditorCamera, BundleA.Scene, EditRgba);
            }
            if (EditRgba.size() == kRenderW * kRenderH * 4u)
            {
                const std::string PathEdit = (OutImgDir / "Lobby1_EditPose_BeforePlay.png").string();
                stbi_write_png(PathEdit.c_str(), kRenderW, kRenderH, 4, EditRgba.data(), kRenderW * 4);
            }

            // Run 150 ticks with FEM ON (BundleA) then 150 identical ticks with FEM OFF (BundleB)
            VehicleControlDirective SteerDrive {};
            SteerDrive.Category           = VehicleDirectiveCategory::DriverInput;
            SteerDrive.ThrottleNormalized = 0.90f;
            SteerDrive.SteeringNormalized = -0.45f;

            WorldPhysicsExchangeConfiguration CfgOn {}, CfgOff {};
            CfgOn.FixedStepHz = 120.0f; CfgOn.SpawnDedicatedOsThread = false; CfgOn.EnableVisualFemTyres = true; CfgOn.RepositoryRootPath = RepoRoot;
            CfgOff = CfgOn; CfgOff.EnableVisualFemTyres = false;

            WorldPhysicsExchange ExFemOn {};
            (void)ExFemOn.StartSession(BundleA.Scene, &OutlinerA, CfgOn);
            (void)ExFemOn.SubmitVehicleDriverInput(SteerDrive);
            (void)ExFemOn.StepDeterministicTicks(150u);
            (void)ExFemOn.SynchronizeVisualScene(BundleA.Scene, &OutlinerA, 1.0 / 60.0, BundleA.EditorCamera.CameraOrigin);
            const auto SnapOn = *ExFemOn.AcquireLatestReading();

            // Deform wheel rubber vertices via ApplyVisualFemToWheelPyramid and verify rim stays rigid while rubber bulges
            const uint32_t FlOrd = SnapOn.HeroVehicle.WheelClusterOrdinals[0];
            if (FlOrd < BundleA.Scene.ClusterInstances.size() && BundleA.Scene.ClusterInstances[FlOrd].PyramidAsset != nullptr)
            {
                auto& Pyr = *const_cast<SpatialAcceleration::ClusterPyramid*>(BundleA.Scene.ClusterInstances[FlOrd].PyramidAsset);
                const std::vector<Axis3D> BeforeVerts = Pyr.Positions;
                const bool DeformedOk = ExFemOn.ApplyVisualFemToWheelPyramid(0u, Pyr);

                float MaxRad = 0.05f;
                for (const Axis3D& V : BeforeVerts) { MaxRad = std::max(MaxRad, std::hypot(V.X, V.Z)); }
                const float RimCut = MaxRad * 0.68f;
                float MaxRimDelta    = 0.0f;
                float MaxRubberDelta = 0.0f;
                for (size_t V = 0u; V < BeforeVerts.size(); ++V)
                {
                    const float R  = std::hypot(BeforeVerts[V].X, BeforeVerts[V].Z);
                    const float Dv = std::sqrt(
                        (Pyr.Positions[V].X - BeforeVerts[V].X) * (Pyr.Positions[V].X - BeforeVerts[V].X) +
                        (Pyr.Positions[V].Y - BeforeVerts[V].Y) * (Pyr.Positions[V].Y - BeforeVerts[V].Y) +
                        (Pyr.Positions[V].Z - BeforeVerts[V].Z) * (Pyr.Positions[V].Z - BeforeVerts[V].Z));
                    if (R <= RimCut) { MaxRimDelta = std::max(MaxRimDelta, Dv); }
                    else             { MaxRubberDelta = std::max(MaxRubberDelta, Dv); }
                }
                char RubberDefMsg[160]{};
                std::snprintf(RubberDefMsg, sizeof(RubberDefMsg), "(RimMaxDelta=%.6f m, RubberMaxDelta=%.5f m)", MaxRimDelta, MaxRubberDelta);
                CheckCondition(
                    DeformedOk && MaxRimDelta == 0.0f && MaxRubberDelta > 0.004f,
                    "Wheel rubber contact-patch flattens & bulges while alloy rim stays 100% rigid:",
                    RubberDefMsg);
            }
            ExFemOn.StopSession(&BundleA.Scene, &OutlinerA, false);

            WorldPhysicsExchange ExFemOff {};
            (void)ExFemOff.StartSession(BundleB.Scene, &OutlinerB, CfgOff);
            (void)ExFemOff.SubmitVehicleDriverInput(SteerDrive);
            (void)ExFemOff.StepDeterministicTicks(150u);
            (void)ExFemOff.SynchronizeVisualScene(BundleB.Scene, &OutlinerB, 1.0 / 60.0, BundleA.EditorCamera.CameraOrigin);
            const auto SnapOff = *ExFemOff.AcquireLatestReading();
            ExFemOff.StopSession(&BundleB.Scene, &OutlinerB, true);

            const float OneWayTrajectoryDiff = std::sqrt(
                (SnapOn.HeroVehicle.ChassisPositionZUp.X - SnapOff.HeroVehicle.ChassisPositionZUp.X) *
                (SnapOn.HeroVehicle.ChassisPositionZUp.X - SnapOff.HeroVehicle.ChassisPositionZUp.X) +
                (SnapOn.HeroVehicle.ChassisPositionZUp.Y - SnapOff.HeroVehicle.ChassisPositionZUp.Y) *
                (SnapOn.HeroVehicle.ChassisPositionZUp.Y - SnapOff.HeroVehicle.ChassisPositionZUp.Y) +
                (SnapOn.HeroVehicle.ChassisPositionZUp.Z - SnapOff.HeroVehicle.ChassisPositionZUp.Z) *
                (SnapOn.HeroVehicle.ChassisPositionZUp.Z - SnapOff.HeroVehicle.ChassisPositionZUp.Z));
            char OneWayMsg[96]{};
            std::snprintf(OneWayMsg, sizeof(OneWayMsg), "(%.8f m Jolt trajectory perturbation)", OneWayTrajectoryDiff);
            CheckCondition(
                OneWayTrajectoryDiff == 0.0f,
                "Strict one-way Jolt -> Visual FEM coupling:",
                OneWayMsg);

            // Render live-driven frame via fast zero-stall DeferDynamicForSurfelGi sync!
            WorldSeq.SynchronizeSceneResources(BundleA.Scene, false, true);
            std::vector<uint8_t> DriveRgba {};
            for (uint32_t F = 0u; F < 2u; ++F)
            {
                (void)WorldSeq.RenderWorldViewportWithEngine(RenderOpt, 0u, BundleA.EditorCamera, BundleA.Scene, DriveRgba);
            }
            if (DriveRgba.size() == EditRgba.size() && !EditRgba.empty())
            {
                const std::string PathDrive = (OutImgDir / "Lobby1_LiveDrive_FemTyres.png").string();
                stbi_write_png(PathDrive.c_str(), kRenderW, kRenderH, 4, DriveRgba.data(), kRenderW * 4);

                double SumSq = 0.0;
                for (size_t P = 0u; P < DriveRgba.size(); ++P)
                {
                    const double D = (static_cast<double>(DriveRgba[P]) - static_cast<double>(EditRgba[P])) / 255.0;
                    SumSq += D * D;
                }
                const double Rmse = std::sqrt(SumSq / static_cast<double>(DriveRgba.size()));
                char ImgMsg[128]{};
                std::snprintf(ImgMsg, sizeof(ImgMsg), "(Edit vs Driven Frame RMSE = %.4f)", Rmse);
                CheckCondition(Rmse > 0.04, "Vulkan zero-stall dynamic TLAS + SurfelGi reflects live driven vehicle pose:", ImgMsg);
            }

            ExFemOn.StopSession(&BundleA.Scene, &OutlinerA, true);

            // ---------------------------------------------------------------------------------------------------------
            // 6. Steered Tyre Arch Clearance, OpenPbrDirect Checkerboard, Dynamic Emissive Orb, 3D Gizmo & Scene Switch
            // ---------------------------------------------------------------------------------------------------------
            std::printf("\n[Section 6] Steered Arch Clearance, OpenPbrDirect, Dynamic Orb, 3D Gizmo & Scene-Switch Safety\n");

            // 6A. Verify ControlVehicleSurfaceDecoder inner arch liner recessing eliminates 28-deg steered tyre poke
            {
                AssembledControlVehicle Assembled {};
                std::string DecDiag {};
                const bool DecOk = ControlVehicleSurfaceDecoder::DecodeAssembledVehicle(
                    RepoRoot, VehicleCoordinateConvention::FrontierWorldZUp, Assembled, DecDiag);
                uint32_t IntrudingWellVerts = 0u;
                for (const auto& Tri : Assembled.Triangles)
                {
                    if (Tri.Part != VehicleSubassemblyPart::BodyChassis) continue;
                    if (Tri.PartGroupCode != 8u && Tri.PartGroupCode != 9u) continue;
                    const Axis3D Corners[3] = { Tri.CornerA, Tri.CornerB, Tri.CornerC };
                    for (const Axis3D& C : Corners)
                    {
                        // Interior of steered front tyre envelope (hub X=1.7274, |Y|=1.0475, Z=0.5086, swept inboard to |Y|>0.63)
                        if (std::hypot(C.X - 1.7274f, C.Z - 0.5086f) < 0.48f && std::fabs(C.Y) > 0.62f && std::fabs(C.Y) < 0.94f)
                        {
                            ++IntrudingWellVerts;
                        }
                    }
                }
                char ArchMsg[96]{};
                std::snprintf(ArchMsg, sizeof(ArchMsg), "(IntrudingInnerArchVerts=%u)", IntrudingWellVerts);
                CheckCondition(DecOk && IntrudingWellVerts == 0u,
                    "Recessed inner wheel-house liner clears 28-deg steered front tyre envelope:", ArchMsg);
            }

            // 6B. Render close-up steered front wheel arch at full left lock (-0.95 steer) in Lobby 1
            {
                WorldPhysicsExchange ExSteer {};
                (void)ExSteer.StartSession(BundleA.Scene, &OutlinerA, CfgOff);
                VehicleControlDirective HardSteer {};
                HardSteer.Category           = VehicleDirectiveCategory::DriverInput;
                HardSteer.ThrottleNormalized = 0.25f;
                HardSteer.SteeringNormalized = -0.95f;
                (void)ExSteer.SubmitVehicleDriverInput(HardSteer);
                (void)ExSteer.StepDeterministicTicks(48u);
                (void)ExSteer.SynchronizeVisualScene(BundleA.Scene, &OutlinerA, 1.0 / 60.0, BundleA.EditorCamera.CameraOrigin);

                const auto SteerSnap = *ExSteer.AcquireLatestReading();
                const uint32_t FlOrd = SteerSnap.HeroVehicle.WheelClusterOrdinals[0];
                PerspectiveCameraBasis WheelCam = BundleA.EditorCamera;
                if (FlOrd < BundleA.Scene.ClusterInstances.size())
                {
                    const Axis3D WPos = BundleA.Scene.ClusterInstances[FlOrd].WorldTranslation;
                    WheelCam.TargetPoint  = { WPos.X - 0.06f, WPos.Y - 0.12f, WPos.Z + 0.02f };
                    WheelCam.CameraOrigin = { WPos.X + 0.92f, WPos.Y + 1.48f, WPos.Z + 0.18f };
                }
                WorldSeq.SynchronizeSceneResources(BundleA.Scene, false, true);
                std::vector<uint8_t> SteerCloseRgba {};
                for (uint32_t F = 0u; F < 3u; ++F)
                {
                    (void)WorldSeq.RenderWorldViewportWithEngine(RenderOpt, F, WheelCam, BundleA.Scene, SteerCloseRgba);
                }
                if (SteerCloseRgba.size() == kRenderW * kRenderH * 4u)
                {
                    const std::string PathSteer = (OutImgDir / "SteeredFrontWheel_CloseUp.png").string();
                    stbi_write_png(PathSteer.c_str(), kRenderW, kRenderH, 4, SteerCloseRgba.data(), kRenderW * 4);
                }
                ExSteer.StopSession(&BundleA.Scene, &OutlinerA, true);
            }

            // 6C. OpenPbrDirect checkerboard verification (render + spatial (x+y)&1 parity difference check)
            {
                WorldRenderConfiguration DirectOpt = RenderOpt;
                DirectOpt.Engine = WorldRenderEngine::OpenPbrDirect;
                WorldSeq.SynchronizeSceneResources(BundleA.Scene, true, false);
                std::vector<uint8_t> DirectRgba {};
                (void)WorldSeq.RenderWorldViewportWithEngine(DirectOpt, 0u, BundleA.EditorCamera, BundleA.Scene, DirectRgba);
                if (DirectRgba.size() == kRenderW * kRenderH * 4u)
                {
                    const std::string PathDirect = (OutImgDir / "Lobby1_OpenPbrDirect_NoCheckerboard.png").string();
                    stbi_write_png(PathDirect.c_str(), kRenderW, kRenderH, 4, DirectRgba.data(), kRenderW * 4);

                    // Measure local 2x2 checkerboard residual |I(x,y) + I(x+1,y+1) - I(x+1,y) - I(x,y+1)| / 4 on smooth studio floor patch
                    double SumChecker = 0.0;
                    uint32_t CountBlocks = 0u;
                    for (uint32_t Y = kRenderH * 3u / 4u; Y + 1u < kRenderH - 16u; ++Y)
                    {
                        for (uint32_t X = 64u; X + 1u < kRenderW / 3u; ++X)
                        {
                            auto LumaAt = [&](uint32_t Px, uint32_t Py) -> double {
                                const size_t Off = (static_cast<size_t>(Py) * kRenderW + Px) * 4u;
                                return 0.2126 * DirectRgba[Off] + 0.7152 * DirectRgba[Off + 1u] + 0.0722 * DirectRgba[Off + 2u];
                            };
                            const double DiagDiff = std::fabs((LumaAt(X, Y) + LumaAt(X + 1u, Y + 1u)) - (LumaAt(X + 1u, Y) + LumaAt(X, Y + 1u))) * 0.25;
                            SumChecker += DiagDiff;
                            ++CountBlocks;
                        }
                    }
                    const double MeanCheckerLuma = (CountBlocks > 0u) ? (SumChecker / CountBlocks) : 99.0;
                    char ChkMsg[96]{};
                    std::snprintf(ChkMsg, sizeof(ChkMsg), "(Mean2x2CheckerResidual=%.3f / 255)", MeanCheckerLuma);
                    CheckCondition(MeanCheckerLuma < 1.25,
                        "OpenPbrDirect renders smooth studio surfaces without 1-tap IGN / half-res AO checkerboard:", ChkMsg);
                }
            }

            // 6D. Dynamic Emissive Orb motion & live luminaire invalidation across frames
            {
                uint32_t OrbObjIdx = UINT32_MAX;
                for (uint32_t Oi = 0u; Oi < static_cast<uint32_t>(BundleA.Objects.size()); ++Oi)
                {
                    if (BundleA.Objects[Oi].Title.find("Orb") != std::string::npos ||
                        BundleA.Objects[Oi].Title.find("orb") != std::string::npos)
                    {
                        OrbObjIdx = Oi;
                        break;
                    }
                }
                if (OrbObjIdx < BundleA.Objects.size())
                {
                    OutlinerPanel HierOutliner {};
                    RegisterShowcaseGalleryInOutliner(HierOutliner, BundleA);

                    auto& OrbObj  = BundleA.Objects[OrbObjIdx];
                    auto& OrbInst = BundleA.Scene.ClusterInstances[OrbObj.ClusterInstanceIndex];
                    const Axis3D StartOrbPos = OrbInst.WorldTranslation;

                    PerspectiveCameraBasis OrbCam = BundleA.EditorCamera;
                    OrbCam.CameraOrigin = { 3.20f, -4.60f, 1.85f };
                    OrbCam.TargetPoint  = { -1.20f, 1.80f, 0.65f };

                    WorldSeq.SynchronizeSceneResources(BundleA.Scene, true, false);
                    std::vector<uint8_t> OrbRgba0 {}, OrbRgba1 {};
                    for (uint32_t F = 0u; F < 3u; ++F)
                    {
                        (void)WorldSeq.RenderWorldViewportWithEngine(RenderOpt, F, OrbCam, BundleA.Scene, OrbRgba0);
                    }
                    stbi_write_png((OutImgDir / "Lobby1_DynamicOrb_T0.png").string().c_str(), kRenderW, kRenderH, 4, OrbRgba0.data(), kRenderW * 4);

                    // Move Dynamic Emissive Orb +2.6m right & -1.8m closer, sync Outliner + SynchronizeShowcaseGallerySceneLive (exact EditorLifecycle order!)
                    const Axis3D MovedOrbPos { StartOrbPos.X + 2.60f, StartOrbPos.Y - 1.80f, StartOrbPos.Z };
                    OrbObj.CenterWorld       = MovedOrbPos;
                    OrbInst.WorldTranslation = MovedOrbPos;
                    if (OutlinerRecordEntry* OrbEntry = HierOutliner.AccessEntry(OrbObj.SlotToken))
                    {
                        OrbEntry->PositionX = MovedOrbPos.X;
                        OrbEntry->PositionY = MovedOrbPos.Y;
                        OrbEntry->PositionZ = MovedOrbPos.Z;
                    }
                    bool ReqRebuild = false;
                    (void)SynchronizeShowcaseGallerySceneLive(HierOutliner, BundleA, ReqRebuild, false, false);

                    const float ClobberErr = EvaluateDistance(BundleA.Scene.ClusterInstances[OrbObj.ClusterInstanceIndex].WorldTranslation, MovedOrbPos);
                    WorldSeq.SynchronizeSceneResources(BundleA.Scene, false, true);
                    for (uint32_t F = 3u; F < 7u; ++F)
                    {
                        (void)WorldSeq.RenderWorldViewportWithEngine(RenderOpt, F, OrbCam, BundleA.Scene, OrbRgba1);
                    }
                    stbi_write_png((OutImgDir / "Lobby1_DynamicOrb_Moved.png").string().c_str(), kRenderW, kRenderH, 4, OrbRgba1.data(), kRenderW * 4);

                    double DiffSq = 0.0;
                    for (size_t P = 0u; P < OrbRgba0.size(); ++P)
                    {
                        const double D = (static_cast<double>(OrbRgba1[P]) - static_cast<double>(OrbRgba0[P])) / 255.0;
                        DiffSq += D * D;
                    }
                    const double OrbRmse = std::sqrt(DiffSq / static_cast<double>(OrbRgba0.size()));
                    char OrbMsg[128]{};
                    std::snprintf(OrbMsg, sizeof(OrbMsg), "(ClobberErr=%.6f m, FrameRMSE=%.4f)", ClobberErr, OrbRmse);
                    CheckCondition(ClobberErr < 1.0e-5f && OrbRmse > 0.015,
                        "Dynamic Emissive Orb preserves live world position & updates cast GI illumination:", OrbMsg);

                    // 6E. Verify Outliner Hierarchy Parenting & 3D SO(3) Parent->Child Transform Propagation
                    OutlinerSlotToken HeroParentTok {};
                    std::vector<OutlinerSlotToken> ChildWheelToks {};
                    for (const auto& Entry : HierOutliner.QueryEntries())
                    {
                        if (Entry.Category != ConstructSlotCategory::Folder && Entry.Title.find("Hero Coupe") != std::string::npos &&
                            Entry.Title.find("Wheel") == std::string::npos)
                        {
                            HeroParentTok = Entry.Token;
                        }
                    }
                    for (const auto& Entry : HierOutliner.QueryEntries())
                    {
                        if (HeroParentTok.Valid() && Entry.EnclosingToken == HeroParentTok)
                        {
                            ChildWheelToks.push_back(Entry.Token);
                        }
                    }
                    bool HierarchyPropagated = (HeroParentTok.Valid() && ChildWheelToks.size() >= 4u);
                    float MaxRigidDistErr = 0.0f;
                    if (HierarchyPropagated)
                    {
                        const auto* ParBefore = HierOutliner.FindEntry(HeroParentTok);
                        std::vector<float> InitialRadii {};
                        for (OutlinerSlotToken Ct : ChildWheelToks)
                        {
                            const auto* Ce = HierOutliner.FindEntry(Ct);
                            InitialRadii.push_back(EvaluateDistance(
                                { Ce->PositionX, Ce->PositionY, Ce->PositionZ },
                                { ParBefore->PositionX, ParBefore->PositionY, ParBefore->PositionZ }));
                        }
                        if (OutlinerRecordEntry* ParMut = HierOutliner.AccessEntry(HeroParentTok))
                        {
                            ParMut->PositionX += 1.40f;
                            ParMut->PositionY -= 0.85f;
                            ParMut->PositionZ += 0.25f;
                            ParMut->RotationX += 11.0f;
                            ParMut->RotationY -= 7.5f;
                            ParMut->RotationZ += 38.0f;
                        }
                        std::vector<OutlinerSlotToken> MovedChildren {};
                        const bool PropFired = PropagateShowcaseOutlinerHierarchyPoses(
                            HierOutliner, BundleA, false, HeroParentTok, &MovedChildren);
                        const auto* ParAfter = HierOutliner.FindEntry(HeroParentTok);
                        for (size_t K = 0u; K < ChildWheelToks.size(); ++K)
                        {
                            const auto* Ce = HierOutliner.FindEntry(ChildWheelToks[K]);
                            const float NewRad = EvaluateDistance(
                                { Ce->PositionX, Ce->PositionY, Ce->PositionZ },
                                { ParAfter->PositionX, ParAfter->PositionY, ParAfter->PositionZ });
                            MaxRigidDistErr = std::max(MaxRigidDistErr, std::fabs(NewRad - InitialRadii[K]));
                        }
                        HierarchyPropagated = PropFired && (MovedChildren.size() >= 4u) && (MaxRigidDistErr < 1.0e-4f);
                    }
                    char HierMsg[128]{};
                    std::snprintf(HierMsg, sizeof(HierMsg), "(AttachedChildren=%zu, MaxRigidOrbitErr=%.6f m)", ChildWheelToks.size(), MaxRigidDistErr);
                    CheckCondition(HierarchyPropagated,
                        ".WorldSpace ParentStableIdentifier attaches wheels & propagates 3D SO(3) parent pose:", HierMsg);
                }
            }

            // 6F. Verify 3D TransformGizmo (360-deg Gimbal Rings in RotateOnly, Grazing Edge-On Drag, Global Parent Space)
            {
                Editor::TransformGizmo Gizmo {};
                Gizmo.ConfigureDimensionMode(Editor::GizmoDimensionMode::Spatial3D);
                Gizmo.ConfigureHandleFilter(Editor::GizmoHandleFilter::RotateOnly);
                Gizmo.ConfigureCoordinateSpace(Editor::GizmoCoordinateSpace::Global);
                Gizmo.ConfigureAnchor({ 0.0f, 0.0f, 1.0f }, 1.0f, { 15.0f, -20.0f, 45.0f }, { 0.0f, 0.0f, 90.0f });

                Axis3D AxX {}, AxY {}, AxZ {};
                Gizmo.EvaluateOrientedAxes(AxX, AxY, AxZ);
                const bool GlobalMatchesParent = ( std::fabs(AxX.Y - 1.0f) < 1.0e-4f && std::fabs(AxY.X + 1.0f) < 1.0e-4f );

                // Pick Z ring at 225 deg (-0.5515, -0.5515, r=0.78, 180 deg opposite legacy 45-deg quarter arc!)
                Editor::ViewportRay3D PickRay {};
                PickRay.Origin    = { -0.5515f, -0.5515f, 4.0f };
                PickRay.Direction = { 0.0f, 0.0f, -1.0f };
                const auto PickedBackSide = Gizmo.EvaluateRayHover(PickRay);

                // Grazing edge-on X-ring drag (ray nearly in ring plane: PlaneCos ~ 0.003)
                Gizmo.ConfigureCoordinateSpace(Editor::GizmoCoordinateSpace::World);
                Gizmo.ConfigureAnchor({ 0.0f, 0.0f, 1.0f }, 1.0f, { 22.0f, -14.0f, 33.0f });
                SpatialTransform ObjXf {};
                ObjXf.Position = { 0.0f, 0.0f, 1.0f };
                ObjXf.Rotation = { 22.0f, -14.0f, 33.0f };
                Editor::ViewportRay3D GrazingStart {};
                GrazingStart.Origin    = { 0.01f, -3.0f, 1.0f };
                GrazingStart.Direction = NormalizeAxis({ -0.003f, 1.0f, 0.0f });
                const bool BegunGrazing = Gizmo.BeginDragInteraction(Editor::GizmoHandleOrdinal::RotateX, GrazingStart, ObjXf);
                Editor::ViewportRay3D GrazingMove = GrazingStart;
                GrazingMove.Origin.Z += 1.65f; // Linear tangent sweep > 120 deg without wrap snap!
                Configuration::GizmoSnapSettings SnapCfg {};
                const auto DragRes = Gizmo.EvaluateDragInteraction(GrazingMove, false, SnapCfg, ObjXf);
                Gizmo.EndDragInteraction();

                const float RotChangeMag =
                    std::fabs(ObjXf.Rotation.X - 22.0f) +
                    std::fabs(ObjXf.Rotation.Y + 14.0f) +
                    std::fabs(ObjXf.Rotation.Z - 33.0f);
                const bool ValidRot = std::isfinite(ObjXf.Rotation.X) && std::isfinite(ObjXf.Rotation.Y) &&
                                      std::isfinite(ObjXf.Rotation.Z) && (RotChangeMag > 30.0f);
                CheckCondition(
                    GlobalMatchesParent && PickedBackSide == Editor::GizmoHandleOrdinal::RotateZ && BegunGrazing && DragRes.TransformChanged && ValidRot,
                    "3D TransformGizmo supports 360-deg RotateOnly rings, Global parent space & edge-on grazing drag");
            }

            // 6G. Rapid Play -> Step -> StopActiveSession -> Scene Switch stress test (FrontierCrash.log regression guard)
            {
                EditorSimulationAdapter Adapter {};
                WorldSimulationSession  SimSession {};
                bool CleanSwitches = true;
                for (int Cycle = 0; Cycle < 3; ++Cycle)
                {
                    ShowcaseWorldSceneBundle SwitchBundle {};
                    std::string SwErr {};
                    const auto TargetLobby = (Cycle == 0) ? AutoSpace::StudioLobbyId::StudioLobby1Cyclorama
                                           : ((Cycle == 1) ? AutoSpace::StudioLobbyId::StudioLobby2ForestStage
                                                           : AutoSpace::StudioLobbyId::StudioLobby3RacingGarage);
                    if (!LoadDiskLobbyScene(RepoRoot, TargetLobby, SwitchBundle, SwErr))
                    {
                        CleanSwitches = false;
                        break;
                    }
                    OutlinerPanel SwitchOutliner {};
                    RegisterShowcaseGalleryInOutliner(SwitchOutliner, SwitchBundle);

                    EditorSimulationToolbarState Tb {};
                    Tb.PlayOrSimulateActive     = true;
                    Tb.DeltaSeconds             = 1.0 / 60.0;
                    Tb.BoundWorldScene          = &SwitchBundle.Scene;
                    Tb.BoundOutliner            = &SwitchOutliner;
                    Tb.EnableVehicleDriverInput = true;
                    Tb.VehicleDriverInput.Category           = VehicleDirectiveCategory::DriverInput;
                    Tb.VehicleDriverInput.ThrottleNormalized = 0.85f;
                    Tb.RepositoryRootPath       = RepoRoot;

                    for (int Tick = 0; Tick < 8; ++Tick)
                    {
                        (void)Adapter.SynchronizeToolbarControls(SimSession, Tb, []() { return true; });
                        bool SwReqRebuild = false;
                        (void)SynchronizeShowcaseGallerySceneLive(SwitchOutliner, SwitchBundle, SwReqRebuild, true, true);
                    }
                    // StopActiveSession BEFORESwitchBundle & SwitchOutliner go out of scope (exact PopulateWorldSceneSession fix!)
                    Adapter.StopActiveSession(SimSession, &SwitchBundle.Scene, &SwitchOutliner, true);
                    if (Adapter.InspectWorldExchange().QueryActive())
                    {
                        CleanSwitches = false;
                    }
                }
                Adapter.Teardown();
                CheckCondition(CleanSwitches,
                    "EditorSimulationAdapter::StopActiveSession cleanly halts 120 Hz physics across rapid scene switches");
            }
        }
    }

    std::printf("\n=== InteractiveWorldPhysicsValidation Summary: Passed=%d Failed=%d ===\n", gPassed, gFailed);
    return (gFailed == 0) ? 0 : 1;
}
