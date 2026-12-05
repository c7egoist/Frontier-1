/*============================================================================================================================================
                                                   SOLIDARCARCHITECTURALPROPS.CPP
============================================================================================================================================*/
// 🧩 Exact B-rep builders for architectural modular props (Stair, Guardrail, Pillar, ArchPortal, RaisedDeck, TrafficBarrier, TrafficCone)

#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcArchitecturalProps.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcCadAccumulator.h"
#include "Engine/Workspaces/ParametricSketcher/Document/SolidArcControlDescriptors.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace Frontier::Workspaces::Sketcher
{

namespace
{

constexpr double ContactSink = 0.002; // [m] - 2 mm overlap between separate mating bodies (avoids coplanar z-fighting)

using namespace ModularSchema;

//------------------------------------------------------------------------------------------------------------------------
//                                                  1. MODULAR STAIR
//------------------------------------------------------------------------------------------------------------------------

void BuildModularStair(SolidArcCadAccumulator& Rec)
{
    const int    StepCount       = std::clamp(Rec.ReadCount("StepCount", 12), 1, 40);
    const double Going           = std::max(0.12, Rec.ReadScalar("StepGoing", 0.28));
    const double Width           = std::max(0.50, Rec.ReadScalar("StairWidth", 1.20));
    const int    HeightMode      = Rec.ReadCount("HeightMode", 0);
    const double Riser           = HeightMode == 1
        ? std::max(0.05, Rec.ReadScalar("TotalRise", 2.10) / double(StepCount))
        : std::max(0.05, Rec.ReadScalar("RiserHeight", 0.175));
    const double TreadThick      = std::clamp(Rec.ReadScalar("TreadThickness", 0.045), 0.012, 0.85 * Riser);
    const double Nosing          = std::clamp(Rec.ReadScalar("NosingOverhang", 0.025), 0.0, 0.45 * Going);
    const bool   ClosedRisers    = Rec.ReadToggle("RisersClosed", true);
    const double RiserThick      = std::clamp(Rec.ReadScalar("RiserThickness", 0.025), 0.010, 0.5 * Going);
    const int    StringerStyle   = Rec.ReadCount("StringerStyle", 0); // 0 Sawtooth · 1 Closed · 2 Mono Spine · 3 Floating
    const double StringerThick   = std::clamp(Rec.ReadScalar("StringerThickness", 0.050), 0.015, 0.22 * Width);
    const double StringerDepth   = std::max(0.08, Rec.ReadScalar("StringerDepth", 0.240));
    const bool   LandingEnabled  = Rec.ReadToggle("LandingEnabled", false);
    const double LandingLength   = std::max(0.40, Rec.ReadScalar("LandingLength", 1.20));
    const double LandingThick    = std::max(TreadThick, Rec.ReadScalar("LandingThickness", 0.120));
    const bool   RailingEnabled  = Rec.ReadToggle("RailingEnabled", true);
    const int    RailingSides    = Rec.ReadCount("RailingSides", 0); // 0 Both · 1 Left (-X) · 2 Right (+X)
    const double RailingHeight   = std::max(0.50, Rec.ReadScalar("RailingHeight", 1.00));
    const int    PostStepPitch   = std::clamp(Rec.ReadCount("PostSpacingSteps", 3), 1, 12);
    const double PostSize        = std::clamp(Rec.ReadScalar("PostThickness", 0.040), 0.015, 0.30 * Width);
    const double HandrailRadius  = std::clamp(Rec.ReadScalar("HandrailRadius", 0.022), 0.008, 0.045);
    const bool   MidRailEnabled  = RailingEnabled && Rec.ReadToggle("MidRailEnabled", true);
    const double MidRailHeight   = std::clamp(Rec.ReadScalar("MidRailHeight", 0.50), 0.15, 0.85 * RailingHeight);
    const double MidRailRadius   = std::clamp(Rec.ReadScalar("MidRailRadius", 0.014), 0.005, 0.40 * PostSize);
    const bool   Balusters       = RailingEnabled && Rec.ReadToggle("BalustersEnabled", false);
    const int    BalustersPerStep= std::clamp(Rec.ReadCount("BalustersPerStep", 2), 1, 4);
    const double BalusterRadius  = std::clamp(Rec.ReadScalar("BalusterRadius", 0.008), 0.004, 0.35 * PostSize);
    const bool   LandingRailing  = RailingEnabled && LandingEnabled && Rec.ReadToggle("LandingRailingEnabled", true);
    const double EdgeRound       = std::min(Rec.ReadScalar("TreadFillet", 0.004), 0.40 * TreadThick);

    const double TotalRun  = double(StepCount) * Going;
    const double TotalRise = double(StepCount) * Riser;
    const double PitchCos  = Going / std::hypot(Going, Riser);

    // 1. Treads: separate manifold solids so any step count / going / thickness remains transversal
    for (int Step = 0; Step < StepCount; ++Step)
    {
        const double YFront = double(Step) * Going - (Step > 0 ? Nosing : 0.0);
        const double YBack  = double(Step + 1) * Going;
        const double ZTop   = double(Step + 1) * Riser;
        const std::string TreadKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.5 * (YFront + YBack), ZTop - TreadThick }),
            0.0,
            0.0,
            Width,
            YBack - YFront,
            EdgeRound,
            SketchCornerShape::Fillet,
            TreadThick,
            FeatureCombination::Separate,
            {},
            "Stair.Tread");
        Rec.LabelAndStyleBody(TreadKey, "Tread" + std::to_string(Step + 1), SketcherStudioMatcap, "Treads");

        if (ClosedRisers)
        {
            const double RiserLowZ = Step == 0 ? 0.0 : double(Step) * Riser - 0.25 * TreadThick;
            const double RiserTopZ = ZTop - TreadThick + ContactSink;
            const double RiserY    = Step == 0 ? 0.5 * RiserThick : double(Step) * Going - 0.5 * RiserThick;
            const double InnerW    = (StringerStyle == 0 || StringerStyle == 1) ? Width - 2.0 * StringerThick : Width;
            const std::string RiserKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ 0.0, RiserY, RiserLowZ }),
                0.0,
                0.0,
                InnerW,
                RiserThick,
                std::min(EdgeRound, 0.35 * RiserThick),
                SketchCornerShape::Fillet,
                RiserTopZ - RiserLowZ,
                FeatureCombination::Separate,
                {},
                "Stair.Riser");
            Rec.LabelAndStyleBody(RiserKey, "Riser" + std::to_string(Step), SketcherStudioMatcap, "Risers");
        }
    }

    // 2. Stringers: exact planar YZ profiles extruded along X (analytical PlaneSurface carriers only)
    if (StringerStyle != 3)
    {
        const double UnderZ0 = Riser - TreadThick + ContactSink;
        const double VertDrop = StringerDepth / std::max(0.35, PitchCos);
        const double Slope   = Riser / Going;

        if (StringerStyle == 0 || StringerStyle == 1)
        {
            std::vector<Vector2> Profile {};
            Profile.push_back({ 0.0, 0.0 });
            if (StringerStyle == 0)
            {
                for (int Step = 0; Step < StepCount; ++Step)
                {
                    Profile.push_back({ double(Step) * Going, double(Step + 1) * Riser - TreadThick + ContactSink });
                    Profile.push_back({ double(Step + 1) * Going, double(Step + 1) * Riser - TreadThick + ContactSink });
                }
            }
            else
            {
                Profile.push_back({ 0.0, UnderZ0 });
                Profile.push_back({ TotalRun, TotalRise - TreadThick + ContactSink });
            }
            const double ZBotEnd = std::max(0.02, TotalRise - TreadThick - VertDrop);
            Profile.push_back({ TotalRun, ZBotEnd });
            const double YFoot = std::clamp((VertDrop - UnderZ0) / Slope, 0.0, 0.85 * TotalRun);
            if (YFoot > 1.0e-4)
            {
                Profile.push_back({ YFoot, 0.0 });
            }

            for (int Side = 0; Side < 2; ++Side)
            {
                const double XStart = Side == 0 ? -0.5 * Width : 0.5 * Width - StringerThick;
                const std::string Key = Rec.ExtrudeClosedPolyline(
                    ConstructBasisYZ({ XStart, 0.0, 0.0 }),
                    Profile,
                    0.0,
                    SketchCornerShape::Chamfer,
                    StringerThick,
                    FeatureCombination::Separate,
                    {},
                    "Stair.SideStringer");
                Rec.LabelAndStyleBody(Key, Side == 0 ? "LeftStringer" : "RightStringer", SketcherStudioMatcap, "Stringers");
            }
        }
        else // Mono Spine: inclined parallelogram centred on X = 0
        {
            const double SpineWidth = std::max(2.0 * StringerThick, 0.18 * Width);
            const double TopStart   = std::max(0.03, 0.5 * Riser - TreadThick);
            const double TopEnd     = TotalRise - TreadThick + ContactSink;
            std::vector<Vector2> Spine {
                { 0.0, TopStart },
                { TotalRun, TopEnd },
                { TotalRun, std::max(0.02, TopEnd - VertDrop) },
                { std::clamp((TopStart - VertDrop) < 0.0 ? (VertDrop - TopStart) / Slope : 0.0, 0.0, 0.8 * TotalRun),
                  std::max(0.0, TopStart - VertDrop) },
            };
            const std::string Key = Rec.ExtrudeClosedPolyline(
                ConstructBasisYZ({ -0.5 * SpineWidth, 0.0, 0.0 }),
                Spine,
                0.0,
                SketchCornerShape::Chamfer,
                SpineWidth,
                FeatureCombination::Separate,
                {},
                "Stair.MonoSpine");
            Rec.LabelAndStyleBody(Key, "MonoSpineBeam", SketcherStudioMatcap, "Stringers");
        }
    }

    // 3. Top landing platform + support cleats
    if (LandingEnabled)
    {
        const std::string LandKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, TotalRun + 0.5 * LandingLength, TotalRise - LandingThick }),
            0.0,
            0.0,
            Width,
            LandingLength,
            EdgeRound,
            SketchCornerShape::Fillet,
            LandingThick,
            FeatureCombination::Separate,
            {},
            "Stair.TopLanding");
        Rec.LabelAndStyleBody(LandKey, "TopLandingSlab", SketcherStudioMatcap, "Treads");
    }

    // 4. Railing substructure (posts + G1 pipe handrail + optional mid-rail + balusters)
    if (RailingEnabled)
    {
        const double SideInset = (StringerStyle == 0 || StringerStyle == 1)
            ? 0.5 * StringerThick
            : 0.5 * PostSize + 0.015;
        const double XRail = 0.5 * Width - SideInset;

        for (int Side = 0; Side < 2; ++Side)
        {
            if ((RailingSides == 1 && Side == 1) || (RailingSides == 2 && Side == 0))
            {
                continue;
            }
            const double XPos   = Side == 0 ? -XRail : +XRail;
            const char*  SideTag = Side == 0 ? "Left" : "Right";

            auto AppendPost = [&](double YPos, double ZFoot, double ZHead, const char* Tag)
            {
                const std::string PostKey = Rec.ExtrudeCenteredRect(
                    ConstructBasisXY({ XPos, YPos, ZFoot }),
                    0.0,
                    0.0,
                    PostSize,
                    PostSize,
                    0.25 * PostSize,
                    SketchCornerShape::Chamfer,
                    ZHead - ZFoot,
                    FeatureCombination::Separate,
                    {},
                    Tag);
                Rec.LabelAndStyleBody(PostKey, std::string(SideTag) + "Post", SketcherStudioMatcap, "Railing");
            };

            // Posts every PostStepPitch steps (plus top newel at TotalRun)
            double PreviousPostY = -1.0;
            for (int Step = 0; Step < StepCount; Step += PostStepPitch)
            {
                const double YPos = double(Step) * Going + 0.5 * Going;
                const double ZTop = double(Step + 1) * Riser;
                AppendPost(YPos, ZTop - TreadThick - 0.02, ZTop + RailingHeight, "Stair.RailingPost");
                PreviousPostY = YPos;
            }
            const double TopY = LandingEnabled ? TotalRun + 0.5 * PostSize : TotalRun - 0.5 * PostSize;
            if (TopY - PreviousPostY > 0.45 * Going)
            {
                AppendPost(TopY, TotalRise - TreadThick - 0.02, TotalRise + RailingHeight, "Stair.TopNewel");
            }
            if (LandingRailing)
            {
                AppendPost(TotalRun + LandingLength - 0.5 * PostSize, TotalRise - LandingThick,
                           TotalRise + RailingHeight, "Stair.LandingNewel");
            }

            // Handrail & mid-rail swept along YZ vertical plane at XPos
            const OrthonormalBasis RailPlane = ConstructCustomBasis(
                { XPos, 0.0, 0.0 },
                { 0.0, 1.0, 0.0 },
                { 0.0, 0.0, 1.0 });
            const double YStart = 0.5 * Going;
            const double ZStart = Riser + RailingHeight;
            const double YEndSlope = TopY;
            const double ZEndSlope = TotalRise + RailingHeight;

            std::vector<Vector2> HandrailPts { { YStart, ZStart }, { YEndSlope, ZEndSlope } };
            if (LandingRailing && LandingLength > 0.25)
            {
                HandrailPts.push_back({ TotalRun + LandingLength - 0.5 * PostSize, ZEndSlope });
            }
            const std::string RailKey = Rec.SweepBentPipe(
                RailPlane,
                HandrailPts,
                0.18,
                HandrailRadius,
                FeatureCombination::Separate,
                {},
                "Stair.Handrail");
            Rec.LabelAndStyleBody(RailKey, std::string(SideTag) + "Handrail", SketcherStudioMatcap, "Railing");

            if (MidRailEnabled)
            {
                std::vector<Vector2> MidPts {
                    { YStart, Riser + MidRailHeight },
                    { YEndSlope, TotalRise + MidRailHeight },
                };
                if (LandingRailing && LandingLength > 0.25)
                {
                    MidPts.push_back({ TotalRun + LandingLength - 0.5 * PostSize, TotalRise + MidRailHeight });
                }
                const std::string MidKey = Rec.SweepBentPipe(
                    RailPlane,
                    MidPts,
                    0.18,
                    MidRailRadius,
                    FeatureCombination::Separate,
                    {},
                    "Stair.MidRail");
                Rec.LabelAndStyleBody(MidKey, std::string(SideTag) + "MidRail", SketcherStudioMatcap, "Railing");
            }

            if (Balusters)
            {
                const double Slope = Riser / Going;
                for (int Step = 0; Step < StepCount; ++Step)
                {
                    for (int B = 1; B <= BalustersPerStep; ++B)
                    {
                        const double Frac = double(B) / double(BalustersPerStep + 1);
                        const double YPos = (double(Step) + Frac) * Going;
                        if (std::abs(YPos - YStart) < PostSize || std::abs(YPos - TopY) < PostSize)
                        {
                            continue;
                        }
                        const double ZFoot = double(Step + 1) * Riser - TreadThick;
                        const double ZHead = ZStart + (YPos - YStart) * Slope - 0.5 * HandrailRadius;
                        if (ZHead - ZFoot < 0.10)
                        {
                            continue;
                        }
                        const std::string BalKey = Rec.ExtrudeCircle(
                            ConstructBasisXY({ XPos, YPos, ZFoot }),
                            0.0,
                            0.0,
                            BalusterRadius,
                            ZHead - ZFoot,
                            FeatureCombination::Separate,
                            {},
                            "Stair.Baluster");
                        Rec.LabelAndStyleBody(BalKey, std::string(SideTag) + "Baluster", SketcherStudioMatcap, "Railing");
                    }
                }
            }
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                2. MODULAR GUARDRAIL
//------------------------------------------------------------------------------------------------------------------------

void BuildModularGuardrail(SolidArcCadAccumulator& Rec)
{
    const double Length        = std::max(0.40, Rec.ReadScalar("Length", 2.40));
    const double Height        = std::max(0.40, Rec.ReadScalar("Height", 1.10));
    const double PostPitch     = std::max(0.30, Rec.ReadScalar("PostSpacing", 1.20));
    const int    BayCount      = std::clamp(int(std::ceil(Length / PostPitch)), 1, 24);
    const double PostSize      = std::clamp(Rec.ReadScalar("PostSize", 0.045), 0.02, 0.12);
    const double RailRadius    = std::clamp(Rec.ReadScalar("TopRailRadius", 0.024), 0.010, 0.05);
    const bool   MidRail       = Rec.ReadToggle("MidRailEnabled", true);
    const double MidHeight     = std::clamp(Rec.ReadScalar("MidRailHeight", 0.55), 0.15, 0.85 * Height);
    const bool   KickPlate     = Rec.ReadToggle("KickPlateEnabled", false);
    const double KickHeight    = std::clamp(Rec.ReadScalar("KickPlateHeight", 0.10), 0.04, 0.45 * Height);
    const double KickThick     = std::clamp(Rec.ReadScalar("KickPlateThickness", 0.008), 0.003, 0.03);
    const bool   Balusters     = Rec.ReadToggle("BalustersEnabled", false);
    const double BalPitch      = std::max(0.06, Rec.ReadScalar("BalusterSpacing", 0.11));
    const double BalRadius     = std::clamp(Rec.ReadScalar("BalusterRadius", 0.008), 0.004, 0.02);
    const bool   BasePlates    = Rec.ReadToggle("BasePlatesEnabled", true);
    const double PlateWidth    = std::clamp(Rec.ReadScalar("BasePlateWidth", 0.14), 1.5 * PostSize, 0.30);

    const double ActualPitch = Length / double(BayCount);
    for (int P = 0; P <= BayCount; ++P)
    {
        const double YPos = -0.5 * Length + double(P) * ActualPitch;
        const std::string PostKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, YPos, 0.0 }),
            0.0, 0.0,
            PostSize, PostSize,
            0.20 * PostSize, SketchCornerShape::Chamfer,
            Height - 0.5 * RailRadius,
            FeatureCombination::Separate, {},
            "Guardrail.Post");
        Rec.LabelAndStyleBody(PostKey, "Post" + std::to_string(P + 1), SketcherStudioMatcap, "Posts");

        if (BasePlates)
        {
            const std::string PlateKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ 0.0, YPos, 0.0 }),
                0.0, 0.0,
                PlateWidth, PlateWidth,
                0.12 * PlateWidth, SketchCornerShape::Fillet,
                0.010,
                FeatureCombination::Separate, {},
                "Guardrail.BasePlate");
            Rec.LabelAndStyleBody(PlateKey, "BasePlate" + std::to_string(P + 1), SketcherStudioMatcap, "Hardware");
        }
    }

    const OrthonormalBasis RailPlane = ConstructCustomBasis({ 0.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 }, { 0.0, 0.0, 1.0 });
    const std::string TopKey = Rec.SweepBentPipe(
        RailPlane,
        { { -0.5 * Length, Height }, { +0.5 * Length, Height } },
        0.10,
        RailRadius,
        FeatureCombination::Separate, {},
        "Guardrail.TopRail");
    Rec.LabelAndStyleBody(TopKey, "TopHandrail", SketcherStudioMatcap, "Rails");

    if (MidRail)
    {
        const std::string MidKey = Rec.SweepBentPipe(
            RailPlane,
            { { -0.5 * Length, MidHeight }, { +0.5 * Length, MidHeight } },
            0.10,
            0.75 * RailRadius,
            FeatureCombination::Separate, {},
            "Guardrail.MidRail");
        Rec.LabelAndStyleBody(MidKey, "MidRail", SketcherStudioMatcap, "Rails");
    }

    if (KickPlate)
    {
        const std::string KickKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, 0.015 }),
            0.0, 0.0,
            KickThick, Length,
            0.0, SketchCornerShape::Chamfer,
            KickHeight,
            FeatureCombination::Separate, {},
            "Guardrail.KickPlate");
        Rec.LabelAndStyleBody(KickKey, "ToeKickPlate", SketcherStudioMatcap, "Rails");
    }

    if (Balusters)
    {
        const double ZLow  = KickPlate ? KickHeight + 0.015 : 0.02;
        const int    Count = std::clamp(int(std::floor(Length / BalPitch)) - 1, 1, 120);
        for (int B = 1; B <= Count; ++B)
        {
            const double YPos = -0.5 * Length + double(B) * (Length / double(Count + 1));
            bool NearPost = false;
            for (int P = 0; P <= BayCount; ++P)
            {
                if (std::abs(YPos - (-0.5 * Length + double(P) * ActualPitch)) < PostSize) NearPost = true;
            }
            if (NearPost) continue;
            const std::string BalKey = Rec.ExtrudeCircle(
                ConstructBasisXY({ 0.0, YPos, ZLow }),
                0.0, 0.0, BalRadius, Height - RailRadius - ZLow,
                FeatureCombination::Separate, {},
                "Guardrail.Baluster");
            Rec.LabelAndStyleBody(BalKey, "InfillBaluster", SketcherStudioMatcap, "Rails");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                 3. MODULAR PILLAR
//------------------------------------------------------------------------------------------------------------------------

void BuildModularPillar(SolidArcCadAccumulator& Rec)
{
    const double Height        = std::max(0.30, Rec.ReadScalar("Height", 3.20));
    const double Radius        = std::clamp(Rec.ReadScalar("Radius", 0.22), 0.06, 0.80);
    const bool   Plinth        = Rec.ReadToggle("PlinthEnabled", true);
    const double PlinthW       = std::max(2.2 * Radius, Rec.ReadScalar("PlinthWidth", 0.56));
    const double PlinthH       = std::clamp(Rec.ReadScalar("PlinthHeight", 0.18), 0.04, 0.30 * Height);
    const bool   Capital       = Rec.ReadToggle("CapitalEnabled", true);
    const double CapW          = std::max(2.2 * Radius, Rec.ReadScalar("CapitalWidth", 0.54));
    const double CapH          = std::clamp(Rec.ReadScalar("CapitalHeight", 0.16), 0.04, 0.30 * Height);
    const bool   Flutes        = Rec.ReadToggle("FlutesEnabled", false);
    const int    FluteCount    = std::clamp(Rec.ReadCount("FluteCount", 12), 4, 24);
    const double FluteDepth    = std::clamp(Rec.ReadScalar("FluteDepth", 0.018), 0.003, 0.35 * Radius);

    const double ZLow  = Plinth ? PlinthH - ContactSink : 0.0;
    const double ZHigh = Height - (Capital ? CapH - ContactSink : 0.0);
    const OrthonormalBasis VertPlane = ConstructCustomBasis({ 0.0, 0.0, ZLow }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 });
    const double Collar = std::min(0.12 * Radius, 0.12 * (ZHigh - ZLow));

    std::string ShaftKey = Rec.RevolveMeridian(
        VertPlane,
        {
            { 0.0, 0.0 },
            { 1.08 * Radius, 0.0 },
            { 1.08 * Radius, Collar },
            { Radius, 1.6 * Collar },
            { 0.96 * Radius, 0.5 * (ZHigh - ZLow) }, // classical entasis taper
            { Radius, ZHigh - ZLow - 1.6 * Collar },
            { 1.06 * Radius, ZHigh - ZLow - Collar },
            { 1.06 * Radius, ZHigh - ZLow },
            { 0.0, ZHigh - ZLow },
        },
        TwoPiConstant,
        FeatureCombination::Separate, {},
        "Pillar.RevolvedShaft");

    if (Flutes)
    {
        // Phase-shift by half a sector so no flute cutter lies on the revolved seam (theta = 0)
        const double FluteR = FluteDepth / (1.0 - std::cos(PiConstant / double(FluteCount))) * 0.55;
        const double SafeR  = std::min(FluteR, 0.45 * Radius);
        for (int F = 0; F < FluteCount; ++F)
        {
            const double Ang = (double(F) + 0.5) * (TwoPiConstant / double(FluteCount));
            (void)Rec.ExtrudeCircle(
                ConstructBasisXY({ (0.96 * Radius + 0.5 * SafeR) * std::cos(Ang),
                                   (0.96 * Radius + 0.5 * SafeR) * std::sin(Ang),
                                   ZLow + 2.0 * Collar }),
                0.0, 0.0, SafeR, (ZHigh - ZLow) - 4.0 * Collar,
                FeatureCombination::Difference, ShaftKey,
                "Pillar.FluteCut");
        }
    }
    Rec.LabelAndStyleBody(ShaftKey, "ColumnShaft", SketcherStudioMatcap, "Shaft");

    if (Plinth)
    {
        const std::string Key = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, 0.0 }),
            0.0, 0.0, PlinthW, PlinthW,
            0.04 * PlinthW, SketchCornerShape::Chamfer,
            PlinthH,
            FeatureCombination::Separate, {},
            "Pillar.Plinth");
        Rec.LabelAndStyleBody(Key, "PlinthBlock", SketcherStudioMatcap, "Trim");
    }
    if (Capital)
    {
        const std::string Key = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, Height - CapH }),
            0.0, 0.0, CapW, CapW,
            0.04 * CapW, SketchCornerShape::Chamfer,
            CapH,
            FeatureCombination::Separate, {},
            "Pillar.Capital");
        Rec.LabelAndStyleBody(Key, "CapitalAbacus", SketcherStudioMatcap, "Trim");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                4. MODULAR ARCH PORTAL
//------------------------------------------------------------------------------------------------------------------------

void BuildModularArchPortal(SolidArcCadAccumulator& Rec)
{
    const double Span       = std::max(0.60, Rec.ReadScalar("SpanWidth", 3.60));
    const double LegHeight  = std::max(0.20, Rec.ReadScalar("OpeningHeight", 2.40));
    const double Thickness  = std::clamp(Rec.ReadScalar("ArchThickness", 0.30), 0.08, 0.60 * Span);
    const double Depth      = std::clamp(Rec.ReadScalar("Depth", 0.35), 0.08, 2.00);
    const int    Form       = Rec.ReadCount("ArchForm", 0); // 0 Semicircular · 1 Segmental
    const double Rise       = Form == 1
        ? std::clamp(Rec.ReadScalar("RiseHeight", 1.10), 0.15, 2.0 * Span)
        : 0.5 * Span;
    const bool   Trim       = Rec.ReadToggle("TrimEnabled", true);
    const double TrimWidth  = std::clamp(Rec.ReadScalar("TrimWidth", 0.06), 0.015, 0.45 * Thickness);

    // Exact circular arc through (-Span/2, 0), (0, Rise), (+Span/2, 0)
    const double HalfSpan = 0.5 * Span;
    const double RArc     = (HalfSpan * HalfSpan + Rise * Rise) / (2.0 * Rise);
    const double CenterZ  = LegHeight + Rise - RArc;
    const double StartAng = std::atan2(LegHeight - CenterZ, HalfSpan);
    const double SweepAng = PiConstant - 2.0 * StartAng;

    // 📝 Analytical partial-torus ring: meridian plane U starts at bisector + Sweep/2 (toward -X), V runs along +Y.
    //    Right-hand revolution about +Y sweeps U from -Sweep/2 through +Z to +Sweep/2, centring the crown on X = 0.
    const double MidAng = 0.5 * PiConstant;
    const OrthonormalBasis FinalPlane = ConstructCustomBasis(
        { 0.0, -0.5 * Depth, CenterZ },
        { std::cos(MidAng + 0.5 * SweepAng), 0.0, std::sin(MidAng + 0.5 * SweepAng) },
        { 0.0, 1.0, 0.0 });

    std::string ArchKey = Rec.RevolveMeridian(
        FinalPlane,
        {
            { RArc - Thickness, 0.0 },
            { RArc, 0.0 },
            { RArc, Depth },
            { RArc - Thickness, Depth },
        },
        SweepAng,
        FeatureCombination::Separate, {},
        "ArchPortal.RevolvedArchRing");
    Rec.LabelAndStyleBody(ArchKey, "ArchCrownRing", SketcherStudioMatcap, "ArchBody");

    // Legs: from Z = 0 up to arch spring Z = CenterZ + (RArc - 0.5*Thickness)*sin(StartAng)
    const double InnerR  = RArc - Thickness;
    const double SpringZ = CenterZ + InnerR * std::sin(StartAng) + ContactSink;
    const double XInner  = InnerR * std::cos(StartAng);
    const double XOuter  = RArc * std::cos(StartAng);
    const double LegW    = std::max(0.05, XOuter - XInner);
    const double LegX    = 0.5 * (XInner + XOuter);
    for (int Side = 0; Side < 2; ++Side)
    {
        const double SX = Side == 0 ? -LegX : +LegX;
        const std::string Key = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ SX, 0.0, 0.0 }),
            0.0, 0.0,
            LegW, Depth,
            std::min(0.008, 0.1 * LegW), SketchCornerShape::Chamfer,
            std::max(0.10, SpringZ),
            FeatureCombination::Separate, {},
            "ArchPortal.Leg");
        Rec.LabelAndStyleBody(Key, Side == 0 ? "LeftPier" : "RightPier", SketcherStudioMatcap, "ArchBody");
    }

    if (Trim)
    {
        const double RTrimOuter = RArc + TrimWidth;
        const double RTrimInner = RArc - Thickness - TrimWidth;
        const double TrimDepth  = 0.35 * Depth;
        const std::string TrimKey = Rec.RevolveMeridian(
            ConstructCustomBasis(
                { 0.0, -0.5 * Depth - 0.01, CenterZ },
                { std::cos(MidAng + 0.5 * SweepAng), 0.0, std::sin(MidAng + 0.5 * SweepAng) },
                { 0.0, 1.0, 0.0 }),
            {
                { RTrimInner, 0.0 },
                { RTrimOuter, 0.0 },
                { RTrimOuter, TrimDepth },
                { RTrimInner, TrimDepth },
            },
            SweepAng,
            FeatureCombination::Separate, {},
            "ArchPortal.FrontTrimBand");
        Rec.LabelAndStyleBody(TrimKey, "FrontArchitraveBand", SketcherStudioMatcap, "Trim");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                                 5. MODULAR RAISED DECK
//------------------------------------------------------------------------------------------------------------------------

void BuildModularRaisedDeck(SolidArcCadAccumulator& Rec)
{
    const double Width       = std::max(0.60, Rec.ReadScalar("Width", 6.00));
    const double Depth       = std::max(0.60, Rec.ReadScalar("Depth", 4.00));
    const double Height      = std::max(0.08, Rec.ReadScalar("DeckHeight", 0.45));
    const double SlabThick   = std::clamp(Rec.ReadScalar("DeckThickness", 0.06), 0.02, 0.80 * Height);
    const bool   Skirt       = Rec.ReadToggle("SkirtEnabled", true);
    const double SkirtThick  = std::clamp(Rec.ReadScalar("SkirtThickness", 0.04), 0.015, 0.15);
    const bool   Legs        = Rec.ReadToggle("SupportLegsEnabled", true);
    const double LegPitch    = std::max(0.50, Rec.ReadScalar("LegPitch", 1.50));
    const double LegSize     = std::clamp(Rec.ReadScalar("LegSize", 0.06), 0.03, 0.20);
    const bool   EdgeTrim    = Rec.ReadToggle("EdgeTrimEnabled", true);

    const std::string SlabKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, Height - SlabThick }),
        0.0, 0.0, Width, Depth,
        std::min(0.01, 0.2 * SlabThick), SketchCornerShape::Chamfer,
        SlabThick,
        FeatureCombination::Separate, {},
        "RaisedDeck.TopSlab");
    Rec.LabelAndStyleBody(SlabKey, "DeckSurface", SketcherStudioMatcap, "DeckSurface");

    if (Skirt && Height > SlabThick + 0.04)
    {
        // Hollow rectangular skirt substructure via outer minus inner extrusion (margin-extended inner cut)
        std::string SkirtKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, 0.02 }),
            0.0, 0.0, Width, Depth,
            0.0, SketchCornerShape::Chamfer,
            Height - SlabThick - 0.02 + ContactSink,
            FeatureCombination::Separate, {},
            "RaisedDeck.PerimeterSkirt");
        (void)Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, 0.01 }),
            0.0, 0.0, Width - 2.0 * SkirtThick, Depth - 2.0 * SkirtThick,
            0.0, SketchCornerShape::Chamfer,
            Height,
            FeatureCombination::Difference, SkirtKey,
            "RaisedDeck.SkirtInteriorCut");
        Rec.LabelAndStyleBody(SkirtKey, "PerimeterSkirtSupport", SketcherStudioMatcap, "Substructure");
    }

    if (Legs && Height > SlabThick + 0.05)
    {
        const int NX = std::max(2, int(std::ceil(Width / LegPitch)) + 1);
        const int NY = std::max(2, int(std::ceil(Depth / LegPitch)) + 1);
        for (int I = 0; I < NX; ++I)
        {
            for (int J = 0; J < NY; ++J)
            {
                if (I > 0 && I + 1 < NX && J > 0 && J + 1 < NY && (I + J) % 2 == 1) continue;
                const double XPos = -0.5 * Width + SkirtThick + 0.5 * LegSize +
                                    double(I) * ((Width - 2.0 * SkirtThick - LegSize) / double(NX - 1));
                const double YPos = -0.5 * Depth + SkirtThick + 0.5 * LegSize +
                                    double(J) * ((Depth - 2.0 * SkirtThick - LegSize) / double(NY - 1));
                const std::string LegKey = Rec.ExtrudeCenteredRect(
                    ConstructBasisXY({ XPos, YPos, 0.0 }),
                    0.0, 0.0, LegSize, LegSize,
                    0.15 * LegSize, SketchCornerShape::Chamfer,
                    Height - SlabThick + ContactSink,
                    FeatureCombination::Separate, {},
                    "RaisedDeck.SupportLeg");
                Rec.LabelAndStyleBody(LegKey, "SupportLeg", SketcherStudioMatcap, "Substructure");
            }
        }
    }

    if (EdgeTrim)
    {
        std::string TrimKey = Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, Height - SlabThick }),
            0.0, 0.0, Width + 0.02, Depth + 0.02,
            0.0, SketchCornerShape::Chamfer,
            0.012,
            FeatureCombination::Separate, {},
            "RaisedDeck.EdgeNosing");
        (void)Rec.ExtrudeCenteredRect(
            ConstructBasisXY({ 0.0, 0.0, Height - SlabThick - 0.01 }),
            0.0, 0.0, Width - 0.03, Depth - 0.03,
            0.0, SketchCornerShape::Chamfer,
            0.04,
            FeatureCombination::Difference, TrimKey,
            "RaisedDeck.EdgeNosingCut");
        Rec.LabelAndStyleBody(TrimKey, "PerimeterEdgeTrim", SketcherStudioMatcap, "Trim");
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                              6. MODULAR TRAFFIC BARRIER
//------------------------------------------------------------------------------------------------------------------------

void BuildModularTrafficBarrier(SolidArcCadAccumulator& Rec)
{
    const int    Variant   = Rec.ReadCount("Variant", 0); // 0 Concrete Jersey · 1 Steel Crowd
    const double Length    = std::max(0.50, Rec.ReadScalar("Length", 2.00));
    const double Height    = std::max(0.30, Rec.ReadScalar("Height", 0.90));
    const double BaseWidth = std::clamp(Rec.ReadScalar("BaseWidth", 0.55), 0.20, 1.20);

    if (Variant == 0)
    {
        // F-shape / Jersey profile in XZ extruded along +Y (Basis U=-X, V=+Z → Normal=+Y)
        const double HW = 0.5 * BaseWidth;
        const double TW = 0.25 * BaseWidth;
        std::vector<Vector2> Profile {
            { -HW, 0.0 },
            { +HW, 0.0 },
            { +HW, 0.08 * Height },
            { +0.55 * HW, 0.28 * Height },
            { +TW, 0.62 * Height },
            { +0.85 * TW, Height },
            { -0.85 * TW, Height },
            { -TW, 0.62 * Height },
            { -0.55 * HW, 0.28 * Height },
            { -HW, 0.08 * Height },
        };
        const OrthonormalBasis Plane = ConstructCustomBasis({ 0.0, -0.5 * Length, 0.0 }, { -1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 });
        const std::string Key = Rec.ExtrudeClosedPolyline(
            Plane, Profile,
            0.012, SketchCornerShape::Chamfer,
            Length,
            FeatureCombination::Separate, {},
            "TrafficBarrier.JerseyProfile");
        Rec.LabelAndStyleBody(Key, "ConcreteJerseyBarrier", SketcherStudioMatcap, "BarrierBody");
    }
    else
    {
        const double TubeR = std::clamp(0.022 * Height, 0.012, 0.03);
        const OrthonormalBasis BendPlane = ConstructCustomBasis({ 0.0, 0.0, 0.0 }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 });
        const double HalfW = 0.5 * BaseWidth;
        const std::string SkirtKey = Rec.SweepBentPipe(
            BendPlane,
            {
                { -HalfW, 0.02 },
                { -HalfW, Height },
                { +HalfW, Height },
                { +HalfW, 0.02 },
            },
            0.12,
            TubeR,
            FeatureCombination::Separate, {},
            "TrafficBarrier.CrowdChassis");
        Rec.LabelAndStyleBody(SkirtKey, "BentTubularChassis", SketcherStudioMatcap, "Rails");

        const int Bars = std::clamp(int(BaseWidth / 0.11), 3, 16);
        for (int B = 1; B < Bars; ++B)
        {
            const double XPos = -HalfW + double(B) * (BaseWidth / double(Bars));
            const std::string Key = Rec.ExtrudeCircle(
                ConstructBasisXY({ XPos, 0.0, 0.18 * Height }),
                0.0, 0.0, 0.45 * TubeR, Height - 0.18 * Height - TubeR,
                FeatureCombination::Separate, {},
                "TrafficBarrier.InfillBar");
            Rec.LabelAndStyleBody(Key, "VerticalInfillBar", SketcherStudioMatcap, "Rails");
        }
        for (int Side = 0; Side < 2; ++Side)
        {
            const std::string FootKey = Rec.ExtrudeCenteredRect(
                ConstructBasisXY({ (Side == 0 ? -HalfW : +HalfW), 0.0, 0.0 }),
                0.0, 0.0, 0.06, std::min(0.65 * Length, 0.50),
                0.012, SketchCornerShape::Fillet, 0.025,
                FeatureCombination::Separate, {},
                "TrafficBarrier.FlatFoot");
            Rec.LabelAndStyleBody(FootKey, "FootPlate", SketcherStudioMatcap, "Hardware");
        }
    }
}

//------------------------------------------------------------------------------------------------------------------------
//                                               7. MODULAR TRAFFIC CONE
//------------------------------------------------------------------------------------------------------------------------

void BuildModularTrafficCone(SolidArcCadAccumulator& Rec)
{
    const double Height     = std::max(0.15, Rec.ReadScalar("Height", 0.70));
    const double BaseWidth  = std::max(0.12, Rec.ReadScalar("BaseWidth", 0.36));
    const double BaseThick  = std::clamp(Rec.ReadScalar("BaseThickness", 0.030), 0.010, 0.20 * Height);
    const double RBottom    = std::clamp(Rec.ReadScalar("BottomRadius", 0.115), 0.04, 0.48 * BaseWidth);
    const double RTop       = std::clamp(Rec.ReadScalar("TopRadius", 0.024), 0.010, 0.80 * RBottom);
    const bool   Bands      = Rec.ReadToggle("ReflectiveBands", true);
    const int    BandCount  = std::clamp(Rec.ReadCount("BandCount", 2), 1, 3);
    const double WallThick  = std::min(0.004, 0.25 * RTop);

    const std::string BaseKey = Rec.ExtrudeCenteredRect(
        ConstructBasisXY({ 0.0, 0.0, 0.0 }),
        0.0, 0.0, BaseWidth, BaseWidth,
        0.10 * BaseWidth, SketchCornerShape::Fillet,
        BaseThick,
        FeatureCombination::Separate, {},
        "TrafficCone.WeightedBase");
    Rec.LabelAndStyleBody(BaseKey, "RecycledRubberBase", SketcherStudioMatcap, "BaseRubber");

    auto RadiusAtZ = [&](double Z) noexcept
    {
        const double T = std::clamp((Z - BaseThick) / std::max(1.0e-4, Height - BaseThick), 0.0, 1.0);
        return RBottom + (RTop - RBottom) * T;
    };

    const OrthonormalBasis VertPlane = ConstructCustomBasis({ 0.0, 0.0, BaseThick - ContactSink }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 });
    const double SpanZ = Height - BaseThick + ContactSink;
    const double R0    = RadiusAtZ(BaseThick);
    const std::string ShellKey = Rec.RevolveMeridian(
        VertPlane,
        {
            { R0 - WallThick, 0.0 },
            { R0, 0.0 },
            { RTop, SpanZ },
            { RTop - WallThick, SpanZ },
        },
        TwoPiConstant,
        FeatureCombination::Separate, {},
        "TrafficCone.HollowPvcShell");
    Rec.LabelAndStyleBody(ShellKey, "FlexiblePvcConeBody", SketcherStudioMatcap, "ConeOrange");

    if (Bands)
    {
        for (int B = 0; B < BandCount; ++B)
        {
            const double ZCentre = BaseThick + (BandCount == 1 ? 0.58 : 0.40 + 0.24 * double(B)) * (Height - BaseThick);
            const double BandH   = 0.10 * (Height - BaseThick);
            const double ZA      = ZCentre - 0.5 * BandH;
            const double ZB      = ZCentre + 0.5 * BandH;
            const double RA      = RadiusAtZ(ZA);
            const double RB      = RadiusAtZ(ZB);
            const std::string BandKey = Rec.RevolveMeridian(
                ConstructCustomBasis({ 0.0, 0.0, ZA }, { 1.0, 0.0, 0.0 }, { 0.0, 0.0, 1.0 }),
                {
                    { RA - 0.5 * WallThick, 0.0 },
                    { RA + 0.0008, 0.0 },
                    { RB + 0.0008, BandH },
                    { RB - 0.5 * WallThick, BandH },
                },
                TwoPiConstant,
                FeatureCombination::Separate, {},
                "TrafficCone.ReflectiveSleeve");
            Rec.LabelAndStyleBody(BandKey, "RetroReflectiveBand" + std::to_string(B + 1), SketcherStudioMatcap, "ReflectiveWhite");
        }
    }
}

} // namespace

//------------------------------------------------------------------------------------------------------------------------
//                                                   PUBLIC DEFINITIONS
//------------------------------------------------------------------------------------------------------------------------

SketcherColourChannel ConstructSrgbColourChannel(
    std::string_view Name,
    std::string_view Caption,
    float            SrgbRed,
    float            SrgbGreen,
    float            SrgbBlue,
    float            Metallic,
    float            Roughness,
    float            Emissive)
{
    SketcherColourChannel Channel {};
    Channel.Name        = std::string(Name);
    Channel.Caption     = std::string(Caption);
    Channel.LinearRgb[0] = ConvertSrgbToLinear(SrgbRed);
    Channel.LinearRgb[1] = ConvertSrgbToLinear(SrgbGreen);
    Channel.LinearRgb[2] = ConvertSrgbToLinear(SrgbBlue);
    Channel.Metallic    = std::clamp(Metallic, 0.0f, 1.0f);
    Channel.Roughness   = std::clamp(Roughness, 0.02f, 1.0f);
    Channel.Emissive    = std::max(0.0f, Emissive);
    return Channel;
}

std::vector<ModularComponentDescriptor> QueryArchitecturalPropDescriptors()
{
    std::vector<ModularComponentDescriptor> Out;

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.Stair";
        D.Caption     = "Modular Stair";
        D.Category    = "Architecture";
        D.Summary     = "Parametric B-rep straight stair: step count, going (length), width, tread thickness, riser/total-rise modes, sawtooth/closed/mono-spine stringers, landing & nested railing controls";
        D.Controls    = {
            Count("StepCount", "Step count", "Steps", 1, 40, 12),
            Scalar("StepGoing", "Step going (length)", "Steps", "m", 0.15, 0.60, 0.28, 0.01),
            Scalar("StairWidth", "Stair width", "Steps", "m", 0.60, 3.00, 1.20, 0.05),
            Scalar("TreadThickness", "Tread thickness", "Steps", "m", 0.02, 0.15, 0.045, 0.005),
            Choice("HeightMode", "Height mode", "Steps", { "Riser height", "Total rise" }, 0),
            Scalar("RiserHeight", "Riser height", "Steps", "m", 0.08, 0.30, 0.175, 0.005,
                          ModularVisibilityRule::Equals, "HeightMode", 0.0),
            Scalar("TotalRise", "Total rise", "Steps", "m", 0.30, 8.00, 2.10, 0.05,
                          ModularVisibilityRule::Equals, "HeightMode", 1.0),
            Scalar("NosingOverhang", "Nosing overhang", "Steps", "m", 0.00, 0.06, 0.025, 0.005),
            Scalar("TreadFillet", "Edge fillet radius", "Steps", "m", 0.00, 0.015, 0.004, 0.001),
            Toggle("RisersClosed", "Closed risers", "Steps", true),
            Scalar("RiserThickness", "Riser thickness", "Steps", "m", 0.012, 0.08, 0.025, 0.002,
                          ModularVisibilityRule::Equals, "RisersClosed", 1.0),
            Choice("StringerStyle", "Stringer style", "Structure",
                          { "Sawtooth", "Closed channel", "Mono spine", "Floating (none)" }, 0),
            Scalar("StringerThickness", "Stringer thickness", "Structure", "m", 0.02, 0.15, 0.050, 0.005,
                          ModularVisibilityRule::NotEquals, "StringerStyle", 3.0),
            Scalar("StringerDepth", "Stringer depth", "Structure", "m", 0.10, 0.45, 0.240, 0.01,
                          ModularVisibilityRule::NotEquals, "StringerStyle", 3.0),
            Toggle("LandingEnabled", "Top landing", "Structure", false),
            Scalar("LandingLength", "Landing length", "Structure", "m", 0.50, 3.00, 1.20, 0.05,
                          ModularVisibilityRule::Equals, "LandingEnabled", 1.0),
            Scalar("LandingThickness", "Landing thickness", "Structure", "m", 0.04, 0.30, 0.120, 0.01,
                          ModularVisibilityRule::Equals, "LandingEnabled", 1.0),
            Toggle("RailingEnabled", "Railing", "Railing", true),
            Choice("RailingSides", "Railing sides", "Railing", { "Both", "Left (-X)", "Right (+X)" }, 0,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Scalar("RailingHeight", "Railing height", "Railing", "m", 0.70, 1.30, 1.00, 0.01,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Count("PostSpacingSteps", "Post spacing (steps)", "Railing", 1, 8, 3,
                         ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Scalar("PostThickness", "Post thickness", "Railing", "m", 0.02, 0.10, 0.040, 0.005,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Scalar("HandrailRadius", "Handrail radius", "Railing", "m", 0.012, 0.045, 0.022, 0.002,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Toggle("MidRailEnabled", "Mid-rail", "Railing", true,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Scalar("MidRailHeight", "Mid-rail height", "Railing", "m", 0.25, 0.85, 0.50, 0.01,
                          ModularVisibilityRule::Equals, "MidRailEnabled", 1.0),
            Scalar("MidRailRadius", "Mid-rail radius", "Railing", "m", 0.006, 0.025, 0.014, 0.001,
                          ModularVisibilityRule::Equals, "MidRailEnabled", 1.0),
            Toggle("BalustersEnabled", "Balusters", "Railing", false,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
            Count("BalustersPerStep", "Balusters per step", "Railing", 1, 4, 2,
                         ModularVisibilityRule::Equals, "BalustersEnabled", 1.0),
            Scalar("BalusterRadius", "Baluster radius", "Railing", "m", 0.004, 0.018, 0.008, 0.001,
                          ModularVisibilityRule::Equals, "BalustersEnabled", 1.0),
            Toggle("LandingRailingEnabled", "Landing railing", "Railing", true,
                          ModularVisibilityRule::Equals, "RailingEnabled", 1.0),
        };
        D.Controls.back().SecondaryGatingKey     = "LandingEnabled";
        D.Controls.back().SecondaryGatingReading = 1.0;
        D.ColourChannels = {
            ConstructSrgbColourChannel("Treads", "Treads & Landing", 0.58f, 0.40f, 0.24f, 0.0f, 0.48f),
            ConstructSrgbColourChannel("Risers", "Risers", 0.78f, 0.76f, 0.72f, 0.0f, 0.65f),
            ConstructSrgbColourChannel("Stringers", "Stringers", 0.16f, 0.18f, 0.21f, 0.55f, 0.38f),
            ConstructSrgbColourChannel("Railing", "Railing & Posts", 0.95f, 0.72f, 0.08f, 0.35f, 0.32f),
        };
        D.OrbitYawRadians   = -0.85;
        D.OrbitPitchRadians = 0.30;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.Guardrail";
        D.Caption     = "Modular Guardrail";
        D.Category    = "Architecture";
        D.Summary     = "Tubular guardrail / balcony balustrade with automatic bay count, mid-rail, toe kick plate, infill balusters & bolted base plates";
        D.Controls    = {
            Scalar("Length", "Length", "Dimensions", "m", 0.40, 12.00, 2.40, 0.05),
            Scalar("Height", "Height", "Dimensions", "m", 0.40, 1.60, 1.10, 0.01),
            Scalar("PostSpacing", "Max post spacing", "Dimensions", "m", 0.30, 3.00, 1.20, 0.05),
            Scalar("PostSize", "Post size", "Dimensions", "m", 0.02, 0.12, 0.045, 0.005),
            Scalar("TopRailRadius", "Top rail radius", "Dimensions", "m", 0.012, 0.05, 0.024, 0.002),
            Toggle("MidRailEnabled", "Mid-rail", "Infill", true),
            Scalar("MidRailHeight", "Mid-rail height", "Infill", "m", 0.15, 1.20, 0.55, 0.01,
                          ModularVisibilityRule::Equals, "MidRailEnabled", 1.0),
            Toggle("KickPlateEnabled", "Toe kick plate", "Infill", false),
            Scalar("KickPlateHeight", "Kick plate height", "Infill", "m", 0.04, 0.30, 0.10, 0.01,
                          ModularVisibilityRule::Equals, "KickPlateEnabled", 1.0),
            Scalar("KickPlateThickness", "Kick plate thickness", "Infill", "m", 0.003, 0.03, 0.008, 0.001,
                          ModularVisibilityRule::Equals, "KickPlateEnabled", 1.0),
            Toggle("BalustersEnabled", "Vertical balusters", "Infill", false),
            Scalar("BalusterSpacing", "Baluster spacing", "Infill", "m", 0.06, 0.30, 0.11, 0.01,
                          ModularVisibilityRule::Equals, "BalustersEnabled", 1.0),
            Scalar("BalusterRadius", "Baluster radius", "Infill", "m", 0.004, 0.02, 0.008, 0.001,
                          ModularVisibilityRule::Equals, "BalustersEnabled", 1.0),
            Toggle("BasePlatesEnabled", "Base plates", "Mounting", true),
            Scalar("BasePlateWidth", "Base plate width", "Mounting", "m", 0.08, 0.30, 0.14, 0.01,
                          ModularVisibilityRule::Equals, "BasePlatesEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("Posts", "Posts", 0.20f, 0.22f, 0.25f, 0.65f, 0.35f),
            ConstructSrgbColourChannel("Rails", "Rails & Infill", 0.95f, 0.74f, 0.10f, 0.40f, 0.30f),
            ConstructSrgbColourChannel("Hardware", "Base Plates", 0.42f, 0.44f, 0.47f, 0.85f, 0.28f),
        };
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.Pillar";
        D.Caption     = "Classical Pillar";
        D.Category    = "Architecture";
        D.Summary     = "Entasis-tapered revolved column with optional Boolean fluting, plinth block & capital abacus (Lobby 4 emerald/crimson pillars)";
        D.Controls    = {
            Scalar("Height", "Height", "Shaft", "m", 0.30, 8.00, 3.20, 0.05),
            Scalar("Radius", "Shaft radius", "Shaft", "m", 0.06, 0.80, 0.22, 0.01),
            Toggle("FlutesEnabled", "Boolean flutes", "Shaft", false),
            Count("FluteCount", "Flute count", "Shaft", 4, 24, 12,
                         ModularVisibilityRule::Equals, "FlutesEnabled", 1.0),
            Scalar("FluteDepth", "Flute depth", "Shaft", "m", 0.003, 0.06, 0.018, 0.002,
                          ModularVisibilityRule::Equals, "FlutesEnabled", 1.0),
            Toggle("PlinthEnabled", "Plinth", "Base & Crown", true),
            Scalar("PlinthWidth", "Plinth width", "Base & Crown", "m", 0.20, 2.00, 0.56, 0.02,
                          ModularVisibilityRule::Equals, "PlinthEnabled", 1.0),
            Scalar("PlinthHeight", "Plinth height", "Base & Crown", "m", 0.04, 0.60, 0.18, 0.01,
                          ModularVisibilityRule::Equals, "PlinthEnabled", 1.0),
            Toggle("CapitalEnabled", "Capital", "Base & Crown", true),
            Scalar("CapitalWidth", "Capital width", "Base & Crown", "m", 0.20, 2.00, 0.54, 0.02,
                          ModularVisibilityRule::Equals, "CapitalEnabled", 1.0),
            Scalar("CapitalHeight", "Capital height", "Base & Crown", "m", 0.04, 0.60, 0.16, 0.01,
                          ModularVisibilityRule::Equals, "CapitalEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("Shaft", "Column Shaft", 0.12f, 0.52f, 0.38f, 0.15f, 0.32f),
            ConstructSrgbColourChannel("Trim", "Plinth & Capital", 0.85f, 0.66f, 0.28f, 0.85f, 0.24f),
        };
        D.OrbitPitchRadians = 0.18;
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.ArchPortal";
        D.Caption     = "Arch Portal";
        D.Category    = "Architecture";
        D.Summary     = "Revolved analytical semicircular or segmental arch crown on twin piers with optional front architrave trim band (Lobby 4 gold arch)";
        D.Controls    = {
            Scalar("SpanWidth", "Clear span width", "Opening", "m", 0.60, 10.00, 3.60, 0.10),
            Scalar("OpeningHeight", "Spring height", "Opening", "m", 0.20, 6.00, 2.40, 0.05),
            Choice("ArchForm", "Arch form", "Opening", { "Semicircular", "Segmental" }, 0),
            Scalar("RiseHeight", "Segmental rise", "Opening", "m", 0.15, 5.00, 1.10, 0.05,
                          ModularVisibilityRule::Equals, "ArchForm", 1.0),
            Scalar("ArchThickness", "Arch thickness", "Section", "m", 0.08, 1.20, 0.30, 0.02),
            Scalar("Depth", "Depth", "Section", "m", 0.08, 2.00, 0.35, 0.02),
            Toggle("TrimEnabled", "Front trim band", "Finish", true),
            Scalar("TrimWidth", "Trim band width", "Finish", "m", 0.015, 0.20, 0.06, 0.005,
                          ModularVisibilityRule::Equals, "TrimEnabled", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("ArchBody", "Arch & Piers", 0.82f, 0.60f, 0.20f, 0.90f, 0.22f),
            ConstructSrgbColourChannel("Trim", "Architrave Trim", 0.98f, 0.84f, 0.45f, 0.95f, 0.16f),
        };
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.RaisedDeck";
        D.Caption     = "Raised Deck Platform";
        D.Category    = "Architecture";
        D.Summary     = "Modular terracotta presentation deck with hollow perimeter skirt, gridded support legs & contrasting edge nosing (Lobby 4 sunset deck)";
        D.Controls    = {
            Scalar("Width", "Width", "Deck", "m", 0.60, 16.00, 6.00, 0.10),
            Scalar("Depth", "Depth", "Deck", "m", 0.60, 16.00, 4.00, 0.10),
            Scalar("DeckHeight", "Deck height", "Deck", "m", 0.08, 2.00, 0.45, 0.05),
            Scalar("DeckThickness", "Slab thickness", "Deck", "m", 0.02, 0.20, 0.06, 0.01),
            Toggle("SkirtEnabled", "Perimeter skirt", "Substructure", true),
            Scalar("SkirtThickness", "Skirt thickness", "Substructure", "m", 0.015, 0.15, 0.04, 0.005,
                          ModularVisibilityRule::Equals, "SkirtEnabled", 1.0),
            Toggle("SupportLegsEnabled", "Support legs", "Substructure", true),
            Scalar("LegPitch", "Leg pitch", "Substructure", "m", 0.50, 3.00, 1.50, 0.10,
                          ModularVisibilityRule::Equals, "SupportLegsEnabled", 1.0),
            Scalar("LegSize", "Leg size", "Substructure", "m", 0.03, 0.20, 0.06, 0.01,
                          ModularVisibilityRule::Equals, "SupportLegsEnabled", 1.0),
            Toggle("EdgeTrimEnabled", "Edge nosing trim", "Finish", true),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("DeckSurface", "Terracotta Deck", 0.72f, 0.30f, 0.18f, 0.0f, 0.62f),
            ConstructSrgbColourChannel("Substructure", "Skirt plus Legs", 0.18f, 0.19f, 0.22f, 0.60f, 0.40f),
            ConstructSrgbColourChannel("Trim", "Edge Trim", 0.86f, 0.68f, 0.32f, 0.80f, 0.25f),
        };
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.TrafficBarrier";
        D.Caption     = "Traffic Barrier";
        D.Category    = "Architecture";
        D.Summary     = "Switchable F-shape concrete Jersey barrier (analytical extruded profile) or bent-tube steel crowd barrier with infill bars";
        D.Controls    = {
            Choice("Variant", "Barrier variant", "Dimensions", { "Concrete Jersey", "Steel Crowd" }, 0),
            Scalar("Length", "Length", "Dimensions", "m", 0.50, 4.00, 2.00, 0.10),
            Scalar("Height", "Height", "Dimensions", "m", 0.30, 1.40, 0.90, 0.05),
            Scalar("BaseWidth", "Base width", "Dimensions", "m", 0.20, 1.20, 0.55, 0.05),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("BarrierBody", "Concrete Body", 0.76f, 0.75f, 0.71f, 0.0f, 0.85f),
            ConstructSrgbColourChannel("Rails", "Galvanized Rails", 0.68f, 0.71f, 0.75f, 0.85f, 0.30f),
            ConstructSrgbColourChannel("Hardware", "Feet & Clips", 0.25f, 0.27f, 0.30f, 0.70f, 0.40f),
        };
        Out.push_back(std::move(D));
    }

    {
        ModularComponentDescriptor D {};
        D.GeneratorId = "Architectural.TrafficCone";
        D.Caption     = "Traffic Cone";
        D.Category    = "Architecture";
        D.Summary     = "Hollow revolved flexible PVC cone with weighted filleted rubber base & 1–3 retro-reflective sleeve bands";
        D.Controls    = {
            Scalar("Height", "Height", "Cone", "m", 0.15, 1.20, 0.70, 0.05),
            Scalar("BaseWidth", "Base width", "Cone", "m", 0.12, 0.80, 0.36, 0.02),
            Scalar("BaseThickness", "Base thickness", "Cone", "m", 0.010, 0.08, 0.030, 0.005),
            Scalar("BottomRadius", "Cone bottom radius", "Cone", "m", 0.04, 0.30, 0.115, 0.005),
            Scalar("TopRadius", "Cone top radius", "Cone", "m", 0.010, 0.10, 0.024, 0.002),
            Toggle("ReflectiveBands", "Reflective bands", "Visibility", true),
            Count("BandCount", "Band count", "Visibility", 1, 3, 2,
                         ModularVisibilityRule::Equals, "ReflectiveBands", 1.0),
        };
        D.ColourChannels = {
            ConstructSrgbColourChannel("ConeOrange", "Safety Orange PVC", 0.98f, 0.32f, 0.05f, 0.0f, 0.42f),
            ConstructSrgbColourChannel("ReflectiveWhite", "Reflective Sleeve", 0.94f, 0.95f, 0.97f, 0.10f, 0.18f, 0.08f),
            ConstructSrgbColourChannel("BaseRubber", "Weighted Rubber Base", 0.09f, 0.10f, 0.11f, 0.0f, 0.88f),
        };
        Out.push_back(std::move(D));
    }

    return Out;
}

void PopulateArchitecturalPropDocument(SketcherDocument& Document, std::string& OutDiagnostic)
{
    SolidArcCadAccumulator Rec { Document, OutDiagnostic, true };
    const std::string_view Id = Document.Modular.GeneratorId;
    if (Id == "Architectural.Stair")               BuildModularStair(Rec);
    else if (Id == "Architectural.Guardrail")      BuildModularGuardrail(Rec);
    else if (Id == "Architectural.Pillar")         BuildModularPillar(Rec);
    else if (Id == "Architectural.ArchPortal")     BuildModularArchPortal(Rec);
    else if (Id == "Architectural.RaisedDeck")      BuildModularRaisedDeck(Rec);
    else if (Id == "Architectural.TrafficBarrier") BuildModularTrafficBarrier(Rec);
    else if (Id == "Architectural.TrafficCone")    BuildModularTrafficCone(Rec);
    else OutDiagnostic = "Unknown architectural generator: " + std::string(Id);
}

} // namespace Frontier::Workspaces::Sketcher
