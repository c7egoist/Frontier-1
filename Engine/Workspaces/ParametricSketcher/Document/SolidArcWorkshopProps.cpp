/*============================================================================================================================================
                                                     SOLIDARCWORKSHOPPROPS.CPP
============================================================================================================================================*/
// 🧩 Exact B-rep builders for workshop, garage & studio props (ported from AutoSpace procedural surfaces into SolidArc CAD)

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcWorkshopProps.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcArchitecturalProps.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcCadAccumulator.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcControlDescriptors.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace Frontier::Workspaces::Sketcher
{

namespace
{

using namespace ModularSchema;

constexpr double ContactSink = 0.002; // [m] - 2 mm mating overlap between separate bodies

// Caster wheel along Y axis at (X, Z = 0 .. 2*Radius), tyre radius Radius, width Width
void AppendCasterWheel(
    SolidArcCadAccumulator& Rec,
    Vector3              MountXY,
    double               Radius,
    double               Width,
    const char*          NamePrefix)
{
    const OrthonormalBasis WheelPlane = ConstructCustomBasis(
        { MountXY.X, MountXY.Y - 0.5 * Width, Radius },
        { 1.0, 0.0, 0.0 },
        { 0.0, 0.0, 1.0 });
    const std::string TyreKey = Rec.RevolveMeridian(
        WheelPlane,
        {
            { 0.35 * Radius, 0.0 },
            { 0.85 * Radius, 0.0 },
            { Radius, 0.22 * Width },
            { Radius, 0.78 * Width },
            { 0.85 * Radius, Width },
            { 0.35 * Radius, Width },
        },
        TwoPiConstant,
        FeatureCombination::Separate, {},
        "Workshop.CasterTyre");
    Rec.LabelAndStyleBody(TyreKey, std::string(NamePrefix) + "Tyre", SketcherStudioMatcap, "Rubber");

    const std::string ForkKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ MountXY.X, MountXY.Y, 1.55 * Radius }),
        0.0, 0.0,
        0.55 * Radius, Width + 0.024,
        0.2 * Radius, SketchCornerShape::Fillet,
        0.65 * Radius + ContactSink,
        FeatureCombination::Separate, {},
        "Workshop.CasterSwivelFork");
    Rec.LabelAndStyleBody(ForkKey, std::string(NamePrefix) + "Fork", SketcherStudioMatcap, "ChromeTrim");
}

//------------------------------------------------------------------------------------------------------------------------
//                                              1. ROLLING TOOL CHEST
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopToolChest(SolidArcCadAccumulator& Rec)
{
    const double Width       = std::max(0.50, Rec.ReadScalar("Width", 1.86));
    const double Depth       = std::max(0.30, Rec.ReadScalar("Depth", 0.68));
    const double Height      = std::max(0.40, Rec.ReadScalar("BodyHeight", 0.82));
    const int    Rows        = std::clamp(Rec.ReadCount("DrawerRows", 5), 1, 10);
    const bool   DoubleBank  = Rec.ReadToggle("DoubleBank", true);
    const double SplitRatio  = std::clamp(Rec.ReadScalar("BankSplitRatio", 0.42), 0.25, 0.75);
    const bool   Casters     = Rec.ReadToggle("CastersEnabled", true);
    const double CasterR     = std::clamp(Rec.ReadScalar("CasterRadius", 0.062), 0.035, 0.12);
    const bool   TopMat      = Rec.ReadToggle("TopMatEnabled", true);
    const bool   SideHandle  = Rec.ReadToggle("PushHandleEnabled", true);
    const bool   Hutch       = Rec.ReadToggle("TopHutchEnabled", false);
    const int    HutchRows   = std::clamp(Rec.ReadCount("HutchRows", 3), 1, 5);

    const double BaseZ = Casters ? 2.2 * CasterR : 0.02;
    const double WallT = 0.022;

    // Hollow folded cabinet shell (outer box minus front-open interior cavity)
    std::string CabinetKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, BaseZ }),
        0.0, 0.0, Width, Depth,
        0.012, SketchCornerShape::Fillet,
        Height,
        FeatureCombination::Separate, {},
        "ToolChest.CabinetShell");
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, WallT + 0.5 * Depth, BaseZ + WallT }),
        0.0, 0.0, Width - 2.0 * WallT, Depth,
        0.0, SketchCornerShape::Chamfer,
        Height - 2.0 * WallT,
        FeatureCombination::Difference, CabinetKey,
        "ToolChest.DrawerCavityCut");
    Rec.LabelAndStyleBody(CabinetKey, "CherryRedCabinetShell", SketcherStudioMatcap, "PaintBody");

    // Drawer fronts + full-width anodized pull handles
    const int    Banks    = DoubleBank ? 2 : 1;
    const double Gap      = 0.010;
    const double UsableW  = Width - 2.0 * WallT - 0.008;
    const double LeftW    = DoubleBank ? (UsableW - Gap) * SplitRatio : UsableW;
    const double RightW   = UsableW - Gap - LeftW;
    const double RowPitch = (Height - 2.0 * WallT) / double(Rows);

    for (int Bank = 0; Bank < Banks; ++Bank)
    {
        const double BankW = Bank == 0 ? LeftW : RightW;
        const double BankX = Bank == 0
            ? (DoubleBank ? -0.5 * UsableW + 0.5 * LeftW : 0.0)
            : (+0.5 * UsableW - 0.5 * RightW);
        for (int Row = 0; Row < Rows; ++Row)
        {
            const double ZRow = BaseZ + WallT + (double(Row) + 0.5) * RowPitch;
            const double FaceH = RowPitch - 0.008;
            // Deep drawers on bottom two rows get taller visual weight only when Rows >= 4
            const std::string FrontKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ BankX, 0.5 * Depth - 0.5 * WallT, ZRow - 0.5 * FaceH }),
                0.0, 0.0, BankW, WallT + 0.004,
                0.004, SketchCornerShape::Fillet,
                FaceH,
                FeatureCombination::Separate, {},
                "ToolChest.DrawerFront");
            Rec.LabelAndStyleBody(FrontKey, "DrawerFront", SketcherStudioMatcap, "DrawerFace");

            const std::string PullKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ BankX, 0.5 * Depth + 0.008, ZRow + 0.5 * FaceH - 0.026 }),
                0.0, 0.0, 0.86 * BankW, 0.018,
                0.004, SketchCornerShape::Fillet,
                0.014,
                FeatureCombination::Separate, {},
                "ToolChest.DrawerPull");
            Rec.LabelAndStyleBody(PullKey, "AnodizedDrawerPull", SketcherStudioMatcap, "ChromeTrim");
        }
    }

    if (TopMat)
    {
        const std::string MatKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, BaseZ + Height }),
            0.0, 0.0, Width - 0.02, Depth - 0.02,
            0.006, SketchCornerShape::Fillet,
            0.014,
            FeatureCombination::Separate, {},
            "ToolChest.RibbedTopMat");
        Rec.LabelAndStyleBody(MatKey, "RubberWorkTopMat", SketcherStudioMatcap, "Rubber");
    }

    if (SideHandle)
    {
        const OrthonormalBasis HandlePlane = ConstructCustomBasis(
            { 0.5 * Width + 0.07, 0.0, BaseZ + Height - 0.07 },
            { 0.0, 1.0, 0.0 },
            { 0.0, 0.0, 1.0 });
        const std::string HandleKey = Rec.SweepBentPipe(
            HandlePlane,
            { { -0.36 * Depth, 0.0 }, { +0.36 * Depth, 0.0 } },
            0.05, 0.016,
            FeatureCombination::Separate, {},
            "ToolChest.SidePushHandle");
        Rec.LabelAndStyleBody(HandleKey, "TubularPushHandle", SketcherStudioMatcap, "ChromeTrim");
    }

    if (Casters)
    {
        for (int SX = -1; SX <= 1; SX += 2)
        {
            for (int SY = -1; SY <= 1; SY += 2)
            {
                AppendCasterWheel(Rec, { SX * 0.42 * Width, SY * 0.37 * Depth }, CasterR, 0.05, "SwivelCaster");
            }
        }
    }

    if (Hutch)
    {
        const double HutchW = DoubleBank ? LeftW : 0.62 * Width;
        const double HutchX = DoubleBank ? (-0.5 * UsableW + 0.5 * LeftW) : 0.0;
        const double HutchH = 0.13 * double(HutchRows) + 0.04;
        const double HutchD = 0.85 * Depth;
        const std::string BoxKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ HutchX, -0.04, BaseZ + Height + 0.014 }),
            0.0, 0.0, HutchW, HutchD,
            0.010, SketchCornerShape::Fillet,
            HutchH,
            FeatureCombination::Separate, {},
            "ToolChest.TopHutchBox");
        Rec.LabelAndStyleBody(BoxKey, "StackedTopChest", SketcherStudioMatcap, "PaintBody");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                           2. MECHANIC WORKBENCH
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopWorkbench(SolidArcCadAccumulator& Rec)
{
    const double Width      = std::max(0.80, Rec.ReadScalar("Width", 2.25));
    const double Depth      = std::max(0.40, Rec.ReadScalar("Depth", 0.82));
    const double Height     = std::max(0.50, Rec.ReadScalar("Height", 0.94));
    const double TopThick   = std::clamp(Rec.ReadScalar("TopThickness", 0.072), 0.03, 0.15);
    const double LegSize    = 0.055;
    const bool   Shelf      = Rec.ReadToggle("LowerShelfEnabled", true);
    const double ShelfZ     = std::clamp(Rec.ReadScalar("ShelfHeight", 0.24), 0.10, 0.70 * Height);
    const bool   Pegboard   = Rec.ReadToggle("PegboardEnabled", true);
    const double PegH       = std::clamp(Rec.ReadScalar("PegboardHeight", 0.92), 0.30, 1.60);
    const bool   TaskLight  = Rec.ReadToggle("TaskLightEnabled", true);
    const bool   Vise       = Rec.ReadToggle("ViseEnabled", true);
    const double JawW       = std::clamp(Rec.ReadScalar("ViseJawWidth", 0.15), 0.08, 0.28);

    const std::string TopKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, Height - TopThick }),
        0.0, 0.0, Width, Depth,
        0.008, SketchCornerShape::Fillet,
        TopThick,
        FeatureCombination::Separate, {},
        "Workbench.ButcherBlockTop");
    Rec.LabelAndStyleBody(TopKey, "ButcherBlockTop", SketcherStudioMatcap, "TimberTop");

    for (int SX = -1; SX <= 1; SX += 2)
    {
        for (int SY = -1; SY <= 1; SY += 2)
        {
            const double XPos = SX * (0.5 * Width - 0.06);
            const double YPos = SY * (0.5 * Depth - 0.06);
            const double ZTop = (Pegboard && SY < 0) ? Height + PegH : Height - TopThick + ContactSink;
            const std::string LegKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ XPos, YPos, 0.0 }),
                0.0, 0.0, LegSize, LegSize,
                0.006, SketchCornerShape::Chamfer,
                ZTop,
                FeatureCombination::Separate, {},
                "Workbench.SupportPost");
            Rec.LabelAndStyleBody(LegKey, "SquareTubeLeg", SketcherStudioMatcap, "SteelSupport");
        }
    }

    if (Shelf)
    {
        const std::string Key = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, ShelfZ }),
            0.0, 0.0, Width - 0.10, Depth - 0.10,
            0.004, SketchCornerShape::Chamfer,
            0.030,
            FeatureCombination::Separate, {},
            "Workbench.LowerShelf");
        Rec.LabelAndStyleBody(Key, "LowerSteelShelf", SketcherStudioMatcap, "SteelSupport");
    }

    if (Pegboard)
    {
        const std::string Key = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, -0.5 * Depth + 0.055, Height + 0.06 }),
            0.0, 0.0, Width - 0.10, 0.024,
            0.004, SketchCornerShape::Chamfer,
            PegH - 0.12,
            FeatureCombination::Separate, {},
            "Workbench.PegboardPanel");
        Rec.LabelAndStyleBody(Key, "BackPegboardPanel", SketcherStudioMatcap, "Pegboard");

        if (TaskLight)
        {
            const std::string HoodKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ 0.0, -0.5 * Depth + 0.22, Height + PegH - 0.06 }),
                0.0, 0.0, Width - 0.08, 0.30,
                0.008, SketchCornerShape::Fillet,
                0.055,
                FeatureCombination::Separate, {},
                "Workbench.OverheadLightHood");
            Rec.LabelAndStyleBody(HoodKey, "OverheadShelfHood", SketcherStudioMatcap, "SteelSupport");

            const std::string LedKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ 0.0, -0.5 * Depth + 0.24, Height + PegH - 0.064 }),
                0.0, 0.0, Width - 0.22, 0.14,
                0.004, SketchCornerShape::Fillet,
                0.006,
                FeatureCombination::Separate, {},
                "Workbench.UnderShelfLed");
            Rec.LabelAndStyleBody(LedKey, "LinearTaskDiffuser", SketcherStudioMatcap, "EmissiveDiffuser");
        }
    }

    if (Vise)
    {
        const double VX = -0.34 * Width;
        const double VY =  0.5 * Depth - 0.10;
        const std::string BodyKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ VX, VY, Height }),
            0.0, 0.0, JawW, 0.24,
            0.012, SketchCornerShape::Fillet,
            0.15,
            FeatureCombination::Separate, {},
            "Workbench.BenchViseBody");
        Rec.LabelAndStyleBody(BodyKey, "CastBenchVise", SketcherStudioMatcap, "ViseMetal");

        const OrthonormalBasis ScrewPlane = ConstructCustomBasis(
            { VX, VY + 0.12, Height + 0.07 },
            { 0.0, 1.0, 0.0 },
            { 0.0, 0.0, 1.0 });
        const std::string HandleKey = Rec.SweepBentPipe(
            ConstructCustomBasis({ VX - 0.12, VY + 0.15, Height + 0.07 }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 }),
            { { 0.0, 0.0 }, { 0.24, 0.0 } },
            0.03, 0.010,
            FeatureCombination::Separate, {},
            "Workbench.ViseTommyBar");
        (void)ScrewPlane;
        Rec.LabelAndStyleBody(HandleKey, "ViseSlideHandle", SketcherStudioMatcap, "ChromeTrim");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                              3. RACING TYRE RACK
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopTireRack(SolidArcCadAccumulator& Rec)
{
    const double Width       = std::max(0.80, Rec.ReadScalar("Width", 2.40));
    const int    Tiers       = std::clamp(Rec.ReadCount("Tiers", 2), 1, 4);
    const int    TyresPerRow = std::clamp(Rec.ReadCount("TyresPerTier", 5), 1, 8);
    const double TyreR       = std::clamp(Rec.ReadScalar("TyreRadius", 0.34), 0.20, 0.55);
    const double TyreW       = std::clamp(Rec.ReadScalar("TyreWidth", 0.32), 0.15, 0.45);
    const double RimR        = std::clamp(Rec.ReadScalar("RimRadius", 0.18), 0.10, 0.80 * TyreR);
    const double PostSize    = 0.05;

    const double Height   = 0.20 + double(Tiers) * (2.0 * TyreR + 0.14);
    const double Depth    = 0.68;
    const double RailStep = 2.0 * TyreR + 0.14;

    for (int SX = -1; SX <= 1; SX += 2)
    {
        for (int SY = -1; SY <= 1; SY += 2)
        {
            const std::string PostKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ SX * 0.5 * Width, SY * 0.5 * Depth, 0.0 }),
                0.0, 0.0, PostSize, PostSize,
                0.005, SketchCornerShape::Chamfer,
                Height,
                FeatureCombination::Separate, {},
                "TireRack.Upright");
            Rec.LabelAndStyleBody(PostKey, "RackUpright", SketcherStudioMatcap, "RackPosts");
        }
    }

    for (int Tier = 0; Tier < Tiers; ++Tier)
    {
        const double RailZ = 0.55 + double(Tier) * RailStep;
        for (int SY = -1; SY <= 1; SY += 2)
        {
            const std::string BeamKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ 0.0, SY * 0.42 * Depth, RailZ - 0.035 }),
                0.0, 0.0, Width, 0.055,
                0.004, SketchCornerShape::Chamfer,
                0.070,
                FeatureCombination::Separate, {},
                "TireRack.TierBeam");
            Rec.LabelAndStyleBody(BeamKey, "SafetyYellowBeam", SketcherStudioMatcap, "BeamPaint");
        }

        for (int T = 0; T < TyresPerRow; ++T)
        {
            const double XPos = (double(T) - 0.5 * double(TyresPerRow - 1)) *
                                std::min(TyreW + 0.04, (Width - 0.20) / double(TyresPerRow));
            const double ZSpindle = RailZ + TyreR;
            const OrthonormalBasis TyrePlane = ConstructCustomBasis(
                { XPos - 0.5 * TyreW, 0.0, ZSpindle },
                { 0.0, 1.0, 0.0 },
                { 1.0, 0.0, 0.0 });
            const std::string TyreKey = Rec.RevolveMeridian(
                TyrePlane,
                {
                    { RimR, 0.03 * TyreW },
                    { TyreR - 0.04, 0.0 },
                    { TyreR, 0.12 * TyreW },
                    { TyreR, 0.88 * TyreW },
                    { TyreR - 0.04, TyreW },
                    { RimR, 0.97 * TyreW },
                },
                TwoPiConstant,
                FeatureCombination::Separate, {},
                "TireRack.SlickTyre");
            Rec.LabelAndStyleBody(TyreKey, "RacingSlickTyre", SketcherStudioMatcap, "TyreRubber");

            const std::string RimKey = Rec.RevolveMeridian(
                TyrePlane,
                {
                    { 0.04, 0.12 * TyreW },
                    { RimR + ContactSink, 0.06 * TyreW },
                    { RimR + ContactSink, 0.94 * TyreW },
                    { 0.04, 0.88 * TyreW },
                },
                TwoPiConstant,
                FeatureCombination::Separate, {},
                "TireRack.ForgedRim");
            Rec.LabelAndStyleBody(RimKey, "ForgedAlloyRim", SketcherStudioMatcap, "RimAlloy");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                4. FLIGHT / ROAD CASE
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopFlightCase(SolidArcCadAccumulator& Rec)
{
    const double Width     = std::max(0.25, Rec.ReadScalar("Width", 0.68));
    const double Depth     = std::max(0.20, Rec.ReadScalar("Depth", 0.48));
    const double Height    = std::max(0.15, Rec.ReadScalar("Height", 0.36));
    const double CornerR   = std::clamp(Rec.ReadScalar("CornerRadius", 0.022), 0.004, 0.20 * std::min(Width, Depth));
    const double LidSplit  = std::clamp(Rec.ReadScalar("LidSplit", 0.30), 0.15, 0.50);
    const int    Ribs      = std::clamp(Rec.ReadCount("RibCount", 5), 0, 10);
    const int    Latches   = std::clamp(Rec.ReadCount("LatchCount", 2), 1, 4);
    const bool   Wheels    = Rec.ReadToggle("WheelsEnabled", false);
    const double WheelR    = std::clamp(Rec.ReadScalar("WheelRadius", 0.045), 0.025, 0.09);
    const bool   Handle    = Rec.ReadToggle("HandleEnabled", true);

    const double BaseZ   = Wheels ? 2.2 * WheelR : 0.0;
    const double LidZ    = BaseZ + Height * (1.0 - LidSplit);
    const double BandH   = 0.024;

    const std::string LowerKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, BaseZ }),
        0.0, 0.0, Width, Depth,
        CornerR, SketchCornerShape::Fillet,
        Height * (1.0 - LidSplit),
        FeatureCombination::Separate, {},
        "FlightCase.LowerShell");
    Rec.LabelAndStyleBody(LowerKey, "MouldedLowerShell", SketcherStudioMatcap, "CaseShell");

    const std::string LidKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, LidZ + 0.002 }),
        0.0, 0.0, Width, Depth,
        CornerR, SketchCornerShape::Fillet,
        Height * LidSplit - 0.002,
        FeatureCombination::Separate, {},
        "FlightCase.LidShell");
    Rec.LabelAndStyleBody(LidKey, "MouldedLidShell", SketcherStudioMatcap, "CaseShell");

    // Extruded aluminium split-valance band around the lid seam
    std::string ValanceKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, LidZ - 0.5 * BandH + 0.001 }),
        0.0, 0.0, Width + 0.006, Depth + 0.006,
        CornerR + 0.003, SketchCornerShape::Fillet,
        BandH,
        FeatureCombination::Separate, {},
        "FlightCase.AluminiumValance");
    (void)Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, LidZ - BandH }),
        0.0, 0.0, Width - 0.012, Depth - 0.012,
        std::max(0.002, CornerR - 0.006), SketchCornerShape::Fillet,
        2.0 * BandH,
        FeatureCombination::Difference, ValanceKey,
        "FlightCase.ValanceInnerCut");
    Rec.LabelAndStyleBody(ValanceKey, "SplitValanceBand", SketcherStudioMatcap, "AluminiumTrim");

    for (int R = 0; R < Ribs; ++R)
    {
        const double XPos = (double(R) - 0.5 * double(Ribs - 1)) * (0.78 * Width / double(std::max(1, Ribs - 1)));
        const std::string RibKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ XPos, 0.0, BaseZ + Height }),
            0.0, 0.0, 0.024, Depth - 0.04,
            0.005, SketchCornerShape::Fillet,
            0.010,
            FeatureCombination::Separate, {},
            "FlightCase.LidRib");
        Rec.LabelAndStyleBody(RibKey, "ReinforcingRib", SketcherStudioMatcap, "CaseShell");
    }

    for (int L = 0; L < Latches; ++L)
    {
        const double XPos = (double(L) - 0.5 * double(Latches - 1)) * (0.56 * Width / double(std::max(1, Latches)));
        const std::string LatchKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ XPos, 0.5 * Depth + 0.006, LidZ - 0.032 }),
            0.0, 0.0, 0.042, 0.012,
            0.004, SketchCornerShape::Fillet,
            0.068,
            FeatureCombination::Separate, {},
            "FlightCase.ButterflyLatch");
        Rec.LabelAndStyleBody(LatchKey, "RecessedLatch", SketcherStudioMatcap, "AluminiumTrim");
    }

    if (Handle)
    {
        const OrthonormalBasis HPlane = ConstructCustomBasis(
            { 0.0, 0.5 * Depth + 0.006, LidZ - 0.085 },
            { 1.0, 0.0, 0.0 },
            { 0.0, 1.0, 0.0 });
        const double HW = std::min(0.08, 0.20 * Width);
        const std::string HandleKey = Rec.SweepBentPipe(
            HPlane,
            { { -HW, 0.0 }, { -HW, 0.035 }, { +HW, 0.035 }, { +HW, 0.0 } },
            0.015, 0.008,
            FeatureCombination::Separate, {},
            "FlightCase.SpringHandle");
        Rec.LabelAndStyleBody(HandleKey, "SprungCarryHandle", SketcherStudioMatcap, "AluminiumTrim");
    }

    if (Wheels)
    {
        for (int SX = -1; SX <= 1; SX += 2)
        {
            AppendCasterWheel(Rec, { SX * 0.38 * Width, -0.34 * Depth }, WheelR, 0.032, "CornerWheel");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                5. WIND MACHINE FAN
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopStudioFan(SolidArcCadAccumulator& Rec)
{
    const double SpindleZ      = std::max(0.50, Rec.ReadScalar("StandHeight", 1.28));
    const double CageR     = std::clamp(Rec.ReadScalar("FanRadius", 0.52), 0.20, 1.00);
    const int    Blades    = std::clamp(Rec.ReadCount("BladeCount", 5), 2, 9);
    const double TiltRad   = Rec.ReadScalar("TiltDegrees", -4.0) * DegToRadFactor;
    const bool   Cage      = Rec.ReadToggle("RollCageEnabled", true);
    const int    CageRings = std::clamp(Rec.ReadCount("CageRings", 3), 1, 5);
    const double HalfD     = 0.36 * CageR;

    // Stand: 4 splayed legs + telescopic column + U-yoke
    const std::string ColumnKey = Rec.ExtrudeCircle(
        ConstructBasisXY({ 0.0, 0.0, 0.10 }),
        0.0, 0.0, 0.026, SpindleZ - 0.10,
        FeatureCombination::Separate, {},
        "WindFan.TelescopicColumn");
    Rec.LabelAndStyleBody(ColumnKey, "ChromedStandColumn", SketcherStudioMatcap, "Stand");

    for (int L = 0; L < 4; ++L)
    {
        const double Ang = (double(L) / 4.0) * TwoPiConstant + 0.25 * PiConstant;
        const Vector3 Foot { 0.44 * std::cos(Ang), 0.44 * std::sin(Ang), 0.02 };
        const OrthonormalBasis LegPlane = ConstructCustomBasis(
            { 0.0, 0.0, 0.16 },
            Foot,
            { 0.0, 0.0, 1.0 });
        const double Reach = std::hypot(Foot.X, Foot.Y);
        const std::string LegKey = Rec.SweepBentPipe(
            LegPlane,
            { { 0.0, 0.0 }, { Reach, -0.14 } },
            0.05, 0.018,
            FeatureCombination::Separate, {},
            "WindFan.SplayedLeg");
        Rec.LabelAndStyleBody(LegKey, "SplayedBaseLeg", SketcherStudioMatcap, "Stand");
    }

    // Tilted fan head basis: local U→+X, local V→tilted +Z, normal→tilted -Y (airflow forward)
    const Vector3 HeadOrigin { 0.0, 0.0, SpindleZ };
    const Vector3 AxisX { 1.0, 0.0, 0.0 };
    const Vector3 AxisUp { 0.0, std::sin(TiltRad), std::cos(TiltRad) };
    const OrthonormalBasis DrumPlane = ConstructCustomBasis(HeadOrigin + AxisUp * 0.0 + Vector3{ 0.0, -std::cos(TiltRad) * HalfD, std::sin(TiltRad) * HalfD },
                                                            { 0.0, -std::sin(TiltRad), -std::cos(TiltRad) },
                                                            AxisX);
    // Revolve hollow cylindrical shroud around drum axis:
    // U = radial (in plane perpendicular to drum axis), V = along drum axis.
    const Vector3 DrumAxis = Normalize(Cross(AxisX, AxisUp)); // X × Up = (0, -cos, sin) = -Y when Tilt=0 (forward!)
    const OrthonormalBasis ShroudPlane = ConstructCustomBasis(
        HeadOrigin - DrumAxis * HalfD,
        AxisUp,
        DrumAxis);
    const double Wall = 0.006;
    const std::string ShroudKey = Rec.RevolveMeridian(
        ShroudPlane,
        {
            { CageR - Wall, 0.0 },
            { CageR, 0.0 },
            { CageR, 2.0 * HalfD },
            { CageR - Wall, 2.0 * HalfD },
        },
        TwoPiConstant,
        FeatureCombination::Separate, {},
        "WindFan.RolledVenturiShroud");
    Rec.LabelAndStyleBody(ShroudKey, "VenturiDrumShroud", SketcherStudioMatcap, "Housing");

    // Spindle motor + spinner cone
    const std::string MotorKey = Rec.RevolveMeridian(
        ConstructCustomBasis(HeadOrigin - DrumAxis * (HalfD + 0.22), AxisUp, DrumAxis),
        {
            { 0.0, 0.0 },
            { 0.20 * CageR, 0.0 },
            { 0.22 * CageR, 0.04 },
            { 0.22 * CageR, HalfD + 0.20 },
            { 0.13 * CageR, HalfD + 0.24 },
            { 0.0, HalfD + 0.30 },
        },
        TwoPiConstant,
        FeatureCombination::Separate, {},
        "WindFan.SpindleMotor");
    Rec.LabelAndStyleBody(MotorKey, "DirectDriveMotorSpindle", SketcherStudioMatcap, "Housing");

    // Pitched paddle blades as thin lofted/extruded plates rotated around DrumAxis
    const double RIn  = 0.15 * CageR;
    const double ROut = 0.90 * CageR;
    for (int B = 0; B < Blades; ++B)
    {
        const double Ang = (double(B) / double(Blades)) * TwoPiConstant;
        const Vector3 Radial = AxisX * std::cos(Ang) + AxisUp * std::sin(Ang);
        const Vector3 PitchChord = Normalize(Radial * 0.30 + DrumAxis * 0.954);
        const OrthonormalBasis BladePlane = ConstructCustomBasis(
            HeadOrigin + Radial * RIn - DrumAxis * 0.01,
            Radial,
            PitchChord);
        const double ChordW = 0.34 * CageR;
        const std::string BladeKey = Rec.ExtrudeCenteredRect(
            BladePlane,
            0.5 * (ROut - RIn), 0.0,
            ROut - RIn, ChordW,
            0.3 * ChordW, SketchCornerShape::Fillet,
            0.008,
            FeatureCombination::Separate, {},
            "WindFan.PitchedBlade");
        Rec.LabelAndStyleBody(BladeKey, "AirfoilBlade", SketcherStudioMatcap, "Blades");
    }

    if (Cage)
    {
        for (int Ring = 0; Ring < CageRings; ++Ring)
        {
            const double Frac   = CageRings == 1 ? 0.68 : 0.38 + 0.58 * double(Ring) / double(CageRings - 1);
            const double RingR  = CageR * Frac;
            const OrthonormalBasis TorusPlane = ConstructCustomBasis(
                HeadOrigin + DrumAxis * (HalfD + 0.018),
                AxisUp,
                DrumAxis);
            const std::string RingKey = Rec.RevolveCircleSection(
                TorusPlane,
                RingR, 0.0, 0.005,
                TwoPiConstant,
                FeatureCombination::Separate, {},
                "WindFan.GuardRing");
            Rec.LabelAndStyleBody(RingKey, "WireGuardRing", SketcherStudioMatcap, "Stand");
        }
    }
    (void)DrumPlane;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                6. BOX CEILING TRUSS
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopCeilingTruss(SolidArcCadAccumulator& Rec)
{
    const double Length   = std::max(0.50, Rec.ReadScalar("Length", 3.00));
    const double ChordGap = std::clamp(Rec.ReadScalar("ChordSpacing", 0.29), 0.12, 0.80);
    const double TubeR    = std::clamp(Rec.ReadScalar("ChordRadius", 0.025), 0.010, 0.06);
    const int    Bays     = std::clamp(Rec.ReadCount("BayCount", 6), 1, 20);
    const bool   Diags    = Rec.ReadToggle("DiagonalsEnabled", true);

    const double HalfG = 0.5 * ChordGap;
    const double HalfL = 0.5 * Length;
    // 4 main chords along Y
    for (int SX = -1; SX <= 1; SX += 2)
    {
        for (int SZ = -1; SZ <= 1; SZ += 2)
        {
            const OrthonormalBasis Plane = ConstructCustomBasis(
                { SX * HalfG, -HalfL, SZ * HalfG },
                { 0.0, 1.0, 0.0 },
                { 0.0, 0.0, 1.0 });
            const std::string Key = Rec.SweepBentPipe(
                Plane, { { 0.0, 0.0 }, { Length, 0.0 } },
                0.05, TubeR,
                FeatureCombination::Separate, {},
                "CeilingTruss.MainChord");
            Rec.LabelAndStyleBody(Key, "MainChord", SketcherStudioMatcap, "Chords");
        }
    }

    // End bays + internal vertical & diagonal lacing on all 4 faces
    for (int Bay = 0; Bay <= Bays; ++Bay)
    {
        const double YPos = -HalfL + double(Bay) * (Length / double(Bays));
        const double YNext = -HalfL + double(Bay + 1) * (Length / double(Bays));
        for (int Face = 0; Face < 4; ++Face)
        {
            const bool VerticalFace = Face < 2;
            const double Fixed = (Face % 2 == 0 ? -HalfG : +HalfG);
            auto TubeBetween = [&](Vector3 A, Vector3 B, const char* Label, const char* Channel)
            {
                const Vector3 Delta = B - A;
                const double  Len   = std::sqrt(Dot(Delta, Delta));
                if (Len < 3.0 * TubeR) return;
                const Vector3 Dir = Delta * (1.0 / Len);
                const Vector3 Ref = std::abs(Dir.Z) < 0.9 ? Vector3{ 0.0, 0.0, 1.0 } : Vector3{ 1.0, 0.0, 0.0 };
                const Vector3 U   = Normalize(Cross(Ref, Dir));
                const OrthonormalBasis Plane = ConstructCustomBasis(A, Dir, U);
                const std::string Key = Rec.SweepBentPipe(
                    Plane, { { 0.0, 0.0 }, { Len, 0.0 } },
                    0.05, 0.55 * TubeR,
                    FeatureCombination::Separate, {},
                    Label);
                Rec.LabelAndStyleBody(Key, Label, SketcherStudioMatcap, Channel);
            };
            if (VerticalFace)
            {
                const double FX = Fixed;
                TubeBetween({ FX, YPos, -HalfG }, { FX, YPos, +HalfG }, "TrussVertical", "Lacing");
                if (Diags && Bay < Bays)
                {
                    TubeBetween({ FX, YPos, -HalfG }, { FX, YNext, +HalfG }, "TrussDiagonal", "Lacing");
                }
            }
            else
            {
                const double FZ = Fixed;
                TubeBetween({ -HalfG, YPos, FZ }, { +HalfG, YPos, FZ }, "TrussHorizontal", "Lacing");
                if (Diags && Bay < Bays)
                {
                    TubeBetween({ -HalfG, YPos, FZ }, { +HalfG, YNext, FZ }, "TrussDiagonal", "Lacing");
                }
            }
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                              7. VERTICAL AIR COMPRESSOR
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopAirCompressor(SolidArcCadAccumulator& Rec)
{
    const double TankR      = std::clamp(Rec.ReadScalar("TankRadius", 0.28), 0.12, 0.60);
    const double TankH      = std::max(0.40, Rec.ReadScalar("TankHeight", 1.34));
    const bool   Motor      = Rec.ReadToggle("MotorEnabled", true);
    const double MotorR     = std::clamp(Rec.ReadScalar("MotorRadius", 0.11), 0.05, 0.50 * TankR + 0.05);
    const bool   Cylinders  = Rec.ReadToggle("GasBottlesEnabled", true);
    const int    BottleN    = std::clamp(Rec.ReadCount("BottleCount", 2), 1, 4);

    const OrthonormalBasis VertPlane = ConstructCustomBasis({ 0.0, 0.0, 0.10 }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 });
    const std::string TankKey = Rec.RevolveMeridian(
        VertPlane,
        {
            { 0.0, 0.0 },
            { 0.55 * TankR, 0.0 },
            { 0.90 * TankR, 0.10 * TankR },
            { TankR, 0.40 * TankR },
            { TankR, TankH - 0.40 * TankR },
            { 0.90 * TankR, TankH - 0.10 * TankR },
            { 0.40 * TankR, TankH },
            { 0.0, TankH },
        },
        TwoPiConstant,
        FeatureCombination::Separate, {},
        "AirCompressor.DommedPressureVessel");
    Rec.LabelAndStyleBody(TankKey, "VerticalPressureTank", SketcherStudioMatcap, "TankPaint");

    const std::string FootKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, 0.0 }),
        0.0, 0.0, 2.4 * TankR, 2.4 * TankR,
        0.03, SketchCornerShape::Fillet,
        0.10 + ContactSink,
        FeatureCombination::Separate, {},
        "AirCompressor.BaseSkid");
    Rec.LabelAndStyleBody(FootKey, "WeldedBaseSkid", SketcherStudioMatcap, "MotorMetal");

    if (Motor)
    {
        const double TopZ = 0.10 + TankH;
        const std::string PlateKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, TopZ - ContactSink }),
            0.0, 0.0, 2.1 * TankR, 1.5 * TankR,
            0.015, SketchCornerShape::Fillet,
            0.04,
            FeatureCombination::Separate, {},
            "AirCompressor.MotorDeck");
        Rec.LabelAndStyleBody(PlateKey, "TopMotorMountDeck", SketcherStudioMatcap, "MotorMetal");

        const OrthonormalBasis MotorPlane = ConstructCustomBasis(
            { -0.55 * TankR, 0.0, TopZ + 0.04 + MotorR },
            { 0.0, 1.0, 0.0 },
            { 1.0, 0.0, 0.0 });
        const std::string MotorKey = Rec.RevolveMeridian(
            MotorPlane,
            {
                { 0.0, 0.0 },
                { MotorR, 0.0 },
                { MotorR, 1.1 * TankR },
                { 0.0, 1.1 * TankR },
            },
            TwoPiConstant,
            FeatureCombination::Separate, {},
            "AirCompressor.ElectricMotor");
        Rec.LabelAndStyleBody(MotorKey, "FinnedElectricMotor", SketcherStudioMatcap, "MotorMetal");
    }

    if (Cylinders)
    {
        for (int B = 0; B < BottleN; ++B)
        {
            const double BX   = 1.6 * TankR + double(B) * 0.26;
            const double BR   = 0.105;
            const double BH   = 1.38;
            const std::string Key = Rec.RevolveMeridian(
                ConstructCustomBasis({ BX, 0.0, 0.02 }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 }),
                {
                    { 0.0, 0.0 },
                    { BR, 0.0 },
                    { BR, BH - 0.14 },
                    { 0.6 * BR, BH - 0.03 },
                    { 0.25 * BR, BH },
                    { 0.25 * BR, BH + 0.10 },
                    { 0.0, BH + 0.10 },
                },
                TwoPiConstant,
                FeatureCombination::Separate, {},
                "AirCompressor.ShieldingGasBottle");
            Rec.LabelAndStyleBody(Key, "ShieldingGasCylinder", SketcherStudioMatcap, "GasBottlePaint");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                              8. FOUR-POST VEHICLE LIFT
//------------------------------------------------------------------------------------------------------------------------

void BuildWorkshopCarLift(SolidArcCadAccumulator& Rec)
{
    const double DeckLen   = std::max(2.50, Rec.ReadScalar("RunwayLength", 4.75));
    const double TrackGap  = std::max(1.00, Rec.ReadScalar("TrackGauge", 1.56));
    const double LiftH     = std::clamp(Rec.ReadScalar("LiftHeight", 2.12), 0.15, 2.60);
    const double PostH     = std::max(LiftH + 0.40, Rec.ReadScalar("PostHeight", 3.85));
    const bool   Ramps     = Rec.ReadToggle("ApproachRampsEnabled", true);
    const double RampLen   = std::clamp(Rec.ReadScalar("RampLength", 0.76), 0.40, 1.40);
    const bool   JackBeam  = Rec.ReadToggle("RollingJackEnabled", true);

    const double PostX = 0.44 * DeckLen;
    const double PostY = 0.5 * TrackGap + 0.32;
    const double RunW  = 0.62;

    for (int SX = -1; SX <= 1; SX += 2)
    {
        for (int SY = -1; SY <= 1; SY += 2)
        {
            const double PX = SX * PostX;
            const double PY = SY * PostY;
            const std::string PostKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ PX, PY, 0.05 }),
                0.0, 0.0, 0.22, 0.24,
                0.012, SketchCornerShape::Chamfer,
                PostH,
                FeatureCombination::Separate, {},
                "CarLift.ColumnPost");
            Rec.LabelAndStyleBody(PostKey, "LiftColumn", SketcherStudioMatcap, "PostPaint");

            const std::string FootKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ PX, PY, 0.0 }),
                0.0, 0.0, 0.44, 0.44,
                0.02, SketchCornerShape::Chamfer,
                0.05 + ContactSink,
                FeatureCombination::Separate, {},
                "CarLift.AnchorFoot");
            Rec.LabelAndStyleBody(FootKey, "AnchorBasePlate", SketcherStudioMatcap, "SafetyYellow");

            const std::string CarKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ PX, PY, LiftH - 0.28 }),
                0.0, 0.0, 0.32, 0.34,
                0.015, SketchCornerShape::Chamfer,
                0.42,
                FeatureCombination::Separate, {},
                "CarLift.CarriageBlock");
            Rec.LabelAndStyleBody(CarKey, "SlidingLockCarriage", SketcherStudioMatcap, "SafetyYellow");
        }
    }

    for (int SY = -1; SY <= 1; SY += 2)
    {
        const double RY = SY * 0.5 * TrackGap;
        const std::string RunKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, RY, LiftH - 0.12 }),
            0.0, 0.0, DeckLen, RunW,
            0.008, SketchCornerShape::Chamfer,
            0.12,
            FeatureCombination::Separate, {},
            "CarLift.RunwayBeam");
        Rec.LabelAndStyleBody(RunKey, "DriveOnRunway", SketcherStudioMatcap, "PostPaint");

        const std::string StopKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.5 * DeckLen - 0.04, RY, LiftH }),
            0.0, 0.0, 0.08, RunW - 0.04,
            0.01, SketchCornerShape::Chamfer,
            0.11,
            FeatureCombination::Separate, {},
            "CarLift.WheelStop");
        Rec.LabelAndStyleBody(StopKey, "FrontWheelStop", SketcherStudioMatcap, "SafetyYellow");

        if (Ramps)
        {
            const double X0 = -0.5 * DeckLen;
            const double X1 = X0 - RampLen;
            const double Z1 = 0.03;
            std::vector<Vector2> RampProfile {
                { X1, 0.0 },
                { X0 + ContactSink, 0.0 },
                { X0 + ContactSink, LiftH },
                { X0 - 0.02, LiftH },
                { X1, Z1 },
            };
            // Extrude XZ profile along +Y (U=-X, V=+Z → N=+Y)
            std::vector<Vector2> Flipped;
            Flipped.reserve(RampProfile.size());
            for (const Vector2& P : RampProfile) Flipped.push_back({ -P.X, P.Y });
            const std::string RampKey = Rec.ExtrudeClosedPolyline(
                ConstructCustomBasis({ 0.0, RY - 0.5 * RunW, 0.0 }, { -1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 }),
                Flipped,
                0.0, SketchCornerShape::Chamfer,
                RunW,
                FeatureCombination::Separate, {},
                "CarLift.ApproachRamp");
            Rec.LabelAndStyleBody(RampKey, "HingedApproachRamp", SketcherStudioMatcap, "SafetyYellow");
        }
    }

    if (JackBeam)
    {
        const std::string BeamKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.35, 0.0, LiftH - 0.08 }),
            0.0, 0.0, 0.84, TrackGap - 0.30,
            0.01, SketchCornerShape::Chamfer,
            0.08,
            FeatureCombination::Separate, {},
            "CarLift.RollingCrossJack");
        Rec.LabelAndStyleBody(BeamKey, "RollingCrossJack", SketcherStudioMatcap, "JackRed");
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                   PUBLIC DEFINITIONS
//------------------------------------------------------------------------------------------------------------------------

std::vector<ModularComponentDescriptor> QueryWorkshopPropDescriptors()
{
    std::vector<ModularComponentDescriptor> Out;

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.ToolChest";
        D.Caption     = "Rolling Tool Chest";
        D.Category    = "Workshop";
        D.Summary     = "Double-bank cherry-red rolling cabinet with hollow drawer cavity, parametric rows/banks, anodized pulls, swivel casters, top mat & stacked hutch";
        D.Controls    = {
            Scalar("Width", "Width", "Cabinet", "m", 0.50, 2.60, 1.86, 0.05),
            Scalar("Depth", "Depth", "Cabinet", "m", 0.30, 1.00, 0.68, 0.02),
            Scalar("BodyHeight", "Body height", "Cabinet", "m", 0.40, 1.40, 0.82, 0.02),
            Count("DrawerRows", "Drawer rows", "Drawers", 1, 10, 5),
            Toggle("DoubleBank", "Double bank", "Drawers", true),
            Scalar("BankSplitRatio", "Left bank width ratio", "Drawers", "", 0.25, 0.75, 0.42, 0.01,
                   ModularVisibilityRule::Equals, "DoubleBank", 1.0),
            Toggle("TopHutchEnabled", "Stacked top hutch", "Drawers", false),
            Count("HutchRows", "Hutch rows", "Drawers", 1, 5, 3,
                  ModularVisibilityRule::Equals, "TopHutchEnabled", 1.0),
            Toggle("CastersEnabled", "Swivel casters", "Hardware", true),
            Scalar("CasterRadius", "Caster radius", "Hardware", "m", 0.035, 0.12, 0.062, 0.005,
                   ModularVisibilityRule::Equals, "CastersEnabled", 1.0),
            Toggle("TopMatEnabled", "Rubber top mat", "Hardware", true),
            Toggle("PushHandleEnabled", "Side push handle", "Hardware", true),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("PaintBody", "Cherry-Red Enamel", 0.72f, 0.08f, 0.09f, 0.25f, 0.28f),
            ConstructSrgbColourChannel("DrawerFace", "Drawer Fronts", 0.62f, 0.07f, 0.08f, 0.25f, 0.32f),
            ConstructSrgbColourChannel("ChromeTrim", "Anodized Pulls", 0.78f, 0.80f, 0.83f, 0.95f, 0.18f),
            ConstructSrgbColourChannel("Rubber", "Casters & Top Mat", 0.08f, 0.08f, 0.09f, 0.0f, 0.85f),
        };
        D.OrbitYawRadians   = 0.85;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.Workbench";
        D.Caption     = "Mechanic Workbench";
        D.Category    = "Workshop";
        D.Summary     = "Butcher-block workbench with square-tube support, lower shelf, back pegboard, under-shelf linear LED task light & cast bench vise";
        D.Controls    = {
            Scalar("Width", "Width", "Bench", "m", 0.80, 3.60, 2.25, 0.05),
            Scalar("Depth", "Depth", "Bench", "m", 0.40, 1.20, 0.82, 0.02),
            Scalar("Height", "Work height", "Bench", "m", 0.50, 1.20, 0.94, 0.01),
            Scalar("TopThickness", "Top thickness", "Bench", "m", 0.03, 0.15, 0.072, 0.005),
            Toggle("LowerShelfEnabled", "Lower shelf", "Storage", true),
            Scalar("ShelfHeight", "Shelf height", "Storage", "m", 0.10, 0.80, 0.24, 0.02,
                   ModularVisibilityRule::Equals, "LowerShelfEnabled", 1.0),
            Toggle("PegboardEnabled", "Back pegboard", "Backboard", true),
            Scalar("PegboardHeight", "Pegboard height above top", "Backboard", "m", 0.30, 1.60, 0.92, 0.05,
                   ModularVisibilityRule::Equals, "PegboardEnabled", 1.0),
            Toggle("TaskLightEnabled", "Overhead LED task light", "Backboard", true,
                   ModularVisibilityRule::Equals, "PegboardEnabled", 1.0),
            Toggle("ViseEnabled", "Bench vise", "Tooling", true),
            Scalar("ViseJawWidth", "Vise jaw width", "Tooling", "m", 0.08, 0.28, 0.15, 0.01,
                   ModularVisibilityRule::Equals, "ViseEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("TimberTop", "Butcher-Block Top", 0.68f, 0.46f, 0.26f, 0.0f, 0.52f),
            ConstructSrgbColourChannel("SteelSupport", "Powder-Coat Support", 0.15f, 0.17f, 0.20f, 0.60f, 0.40f),
            ConstructSrgbColourChannel("Pegboard", "Pegboard Panel", 0.26f, 0.29f, 0.33f, 0.50f, 0.45f),
            ConstructSrgbColourChannel("ViseMetal", "Cast Vise", 0.16f, 0.32f, 0.52f, 0.65f, 0.35f),
            ConstructSrgbColourChannel("ChromeTrim", "Chrome Hardware", 0.80f, 0.82f, 0.85f, 0.95f, 0.16f),
            ConstructSrgbColourChannel("EmissiveDiffuser", "LED Task Diffuser", 0.95f, 0.96f, 0.98f, 0.0f, 0.30f, 2.5f),
        };
                D.OrbitYawRadians   = 0.80;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.TireRack";
        D.Caption     = "Racing Tyre Rack";
        D.Category    = "Workshop";
        D.Summary     = "Multi-tier racing slick storage rack with revolved toroidal tyres, forged alloy rims & safety-yellow tier beams";
        D.Controls    = {
            Scalar("Width", "Rack width", "Rack", "m", 0.80, 4.80, 2.40, 0.10),
            Count("Tiers", "Tiers", "Rack", 1, 4, 2),
            Count("TyresPerTier", "Tyres per tier", "Tyres", 1, 8, 5),
            Scalar("TyreRadius", "Tyre outer radius", "Tyres", "m", 0.20, 0.55, 0.34, 0.01),
            Scalar("TyreWidth", "Tyre width", "Tyres", "m", 0.15, 0.45, 0.32, 0.01),
            Scalar("RimRadius", "Rim radius", "Tyres", "m", 0.10, 0.40, 0.18, 0.01),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("RackPosts", "Rack Uprights", 0.16f, 0.18f, 0.21f, 0.65f, 0.38f),
            ConstructSrgbColourChannel("BeamPaint", "Safety-Yellow Beams", 0.95f, 0.72f, 0.08f, 0.30f, 0.35f),
            ConstructSrgbColourChannel("TyreRubber", "Slick Rubber", 0.07f, 0.07f, 0.08f, 0.0f, 0.78f),
            ConstructSrgbColourChannel("RimAlloy", "Forged Alloy Rims", 0.72f, 0.74f, 0.78f, 0.95f, 0.20f),
        };
                D.OrbitYawRadians   = 0.80;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.FlightCase";
        D.Caption     = "Flight Case";
        D.Category    = "Workshop";
        D.Summary     = "Moulded Pelican-style road case with filleted shells, extruded split valance, lid ribs, butterfly latches, sprung handle & optional wheels";
        D.Controls    = {
            Scalar("Width", "Width", "Shell", "m", 0.25, 1.40, 0.68, 0.02),
            Scalar("Depth", "Depth", "Shell", "m", 0.20, 1.00, 0.48, 0.02),
            Scalar("Height", "Height", "Shell", "m", 0.15, 1.00, 0.36, 0.02),
            Scalar("CornerRadius", "Corner radius", "Shell", "m", 0.004, 0.08, 0.022, 0.002),
            Scalar("LidSplit", "Lid split fraction", "Shell", "", 0.15, 0.50, 0.30, 0.01),
            Count("RibCount", "Lid reinforcing ribs", "Hardware", 0, 10, 5),
            Count("LatchCount", "Front latches", "Hardware", 1, 4, 2),
            Toggle("HandleEnabled", "Carry handle", "Hardware", true),
            Toggle("WheelsEnabled", "Corner wheels", "Hardware", false),
            Scalar("WheelRadius", "Wheel radius", "Hardware", "m", 0.025, 0.09, 0.045, 0.005,
                   ModularVisibilityRule::Equals, "WheelsEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("CaseShell", "Moulded Polymer", 0.10f, 0.11f, 0.13f, 0.0f, 0.55f),
            ConstructSrgbColourChannel("AluminiumTrim", "Extruded Valance", 0.76f, 0.78f, 0.81f, 0.92f, 0.22f),
            ConstructSrgbColourChannel("Rubber", "Corner Wheels", 0.07f, 0.07f, 0.08f, 0.0f, 0.85f),
            ConstructSrgbColourChannel("ChromeTrim", "Caster Forks", 0.78f, 0.80f, 0.83f, 0.95f, 0.18f),
        };
        D.OrbitYawRadians   = 0.85;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.WindFan";
        D.Caption     = "Wind Machine Fan";
        D.Category    = "Workshop";
        D.Summary     = "Tilting venturi wind machine on splayed telescopic stand with revolved shroud, pitched airfoil blades & concentric wire guard tori";
        D.Controls    = {
            Scalar("StandHeight", "Spindle height", "Stand", "m", 0.50, 2.40, 1.28, 0.02),
            Scalar("FanRadius", "Shroud radius", "Head", "m", 0.20, 1.00, 0.52, 0.02),
            Scalar("TiltDegrees", "Head tilt", "Head", "deg", -45.0, 45.0, -4.0, 1.0),
            Count("BladeCount", "Blade count", "Head", 2, 9, 5),
            Toggle("RollCageEnabled", "Wire guard rings", "Safety", true),
            Count("CageRings", "Guard ring count", "Safety", 1, 5, 3,
                  ModularVisibilityRule::Equals, "RollCageEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("Housing", "Venturi Housing", 0.14f, 0.16f, 0.19f, 0.70f, 0.32f),
            ConstructSrgbColourChannel("Blades", "Airfoil Blades", 0.22f, 0.25f, 0.30f, 0.80f, 0.25f),
            ConstructSrgbColourChannel("Stand", "Stand & Wire Guard", 0.70f, 0.73f, 0.77f, 0.95f, 0.20f),
        };
                D.OrbitYawRadians   = -1.10;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.CeilingTruss";
        D.Caption     = "Box Ceiling Truss";
        D.Category    = "Workshop";
        D.Summary     = "4-chord square aluminium box truss with parametric bay count, tube radius & 4-face diagonal lacing";
        D.Controls    = {
            Scalar("Length", "Length", "Chords", "m", 0.50, 12.00, 3.00, 0.10),
            Scalar("ChordSpacing", "Chord spacing", "Chords", "m", 0.12, 0.80, 0.29, 0.01),
            Scalar("ChordRadius", "Main chord radius", "Chords", "m", 0.010, 0.06, 0.025, 0.002),
            Count("BayCount", "Bay count", "Lacing", 1, 20, 6),
            Toggle("DiagonalsEnabled", "Diagonal lacing", "Lacing", true),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("Chords", "Main Chords", 0.78f, 0.80f, 0.83f, 0.92f, 0.22f),
            ConstructSrgbColourChannel("Lacing", "Web Lacing", 0.66f, 0.69f, 0.73f, 0.90f, 0.28f),
        };
                D.OrbitYawRadians   = -0.85;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.AirCompressor";
        D.Caption     = "Air Compressor";
        D.Category    = "Workshop";
        D.Summary     = "Domed vertical 80-gal pressure vessel on welded skid with top electric motor deck & optional shielding-gas cylinders";
        D.Controls    = {
            Scalar("TankRadius", "Tank radius", "Vessel", "m", 0.12, 0.60, 0.28, 0.02),
            Scalar("TankHeight", "Tank shell height", "Vessel", "m", 0.40, 2.20, 1.34, 0.05),
            Toggle("MotorEnabled", "Top electric motor", "Drive", true),
            Scalar("MotorRadius", "Motor radius", "Drive", "m", 0.05, 0.25, 0.11, 0.01,
                   ModularVisibilityRule::Equals, "MotorEnabled", 1.0),
            Toggle("GasBottlesEnabled", "Welding gas bottles", "Welding", true),
            Count("BottleCount", "Gas bottle count", "Welding", 1, 4, 2,
                  ModularVisibilityRule::Equals, "GasBottlesEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("TankPaint", "Cherry-Red Vessel", 0.72f, 0.09f, 0.10f, 0.30f, 0.26f),
            ConstructSrgbColourChannel("MotorMetal", "Motor & Skid", 0.17f, 0.19f, 0.22f, 0.75f, 0.35f),
            ConstructSrgbColourChannel("GasBottlePaint", "Shielding Gas Bottle", 0.22f, 0.52f, 0.80f, 0.35f, 0.30f),
        };
                D.OrbitYawRadians   = 0.65;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Workshop.CarLift";
        D.Caption     = "Four-Post Car Lift";
        D.Category    = "Workshop";
        D.Summary     = "Four-post alignment lift with drive-on runways, sliding lock carriages, anchor plates, approach ramps & rolling cross jack";
        D.Controls    = {
            Scalar("RunwayLength", "Runway length", "Runways", "m", 2.50, 7.00, 4.75, 0.10),
            Scalar("TrackGauge", "Track centre gauge", "Runways", "m", 1.00, 2.40, 1.56, 0.05),
            Scalar("LiftHeight", "Lift height", "Elevation", "m", 0.15, 2.60, 2.12, 0.05),
            Scalar("PostHeight", "Post height", "Elevation", "m", 1.00, 5.00, 3.85, 0.05),
            Toggle("ApproachRampsEnabled", "Approach ramps", "Accessories", true),
            Scalar("RampLength", "Ramp length", "Accessories", "m", 0.40, 1.40, 0.76, 0.05,
                   ModularVisibilityRule::Equals, "ApproachRampsEnabled", 1.0),
            Toggle("RollingJackEnabled", "Rolling cross jack", "Accessories", true),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("PostPaint", "Columns & Runways", 0.20f, 0.23f, 0.28f, 0.65f, 0.36f),
            ConstructSrgbColourChannel("SafetyYellow", "Carriages & Ramps", 0.95f, 0.74f, 0.08f, 0.30f, 0.34f),
            ConstructSrgbColourChannel("JackRed", "Cross Jack", 0.72f, 0.09f, 0.10f, 0.30f, 0.28f),
        };
                D.OrbitYawRadians   = -2.30;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    return Out;
}

void PopulateWorkshopPropDocument(SketcherDocument& Document, std::string& OutDiagnostic)
{
    SolidArcCadAccumulator Rec { Document, OutDiagnostic, true };
    const std::string_view Id = Document.Modular.GeneratorId;
    if (Id == "Workshop.ToolChest")          BuildWorkshopToolChest(Rec);
    else if (Id == "Workshop.Workbench")     BuildWorkshopWorkbench(Rec);
    else if (Id == "Workshop.TireRack")      BuildWorkshopTireRack(Rec);
    else if (Id == "Workshop.FlightCase")    BuildWorkshopFlightCase(Rec);
    else if (Id == "Workshop.WindFan")     BuildWorkshopStudioFan(Rec);
    else if (Id == "Workshop.CeilingTruss")  BuildWorkshopCeilingTruss(Rec);
    else if (Id == "Workshop.AirCompressor") BuildWorkshopAirCompressor(Rec);
    else if (Id == "Workshop.CarLift")       BuildWorkshopCarLift(Rec);
    else OutDiagnostic = "Unknown workshop generator: " + std::string(Id);
}

} // namespace Frontier::Workspaces::Sketcher
