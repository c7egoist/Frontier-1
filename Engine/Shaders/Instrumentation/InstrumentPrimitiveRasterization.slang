/*============================================================================================================================================
                                                INSTRUMENTPRIMITIVERASTERIZATION.SLANG
============================================================================================================================================*/
// 🧩 Vertex-dilated instanced quad & analytical 12-primitive SDF/MSDF rasterizer for vehicle HUD, cluster & HMI targets (zero GI coupling)

//------------------------------------------------------------------------------------------------------------------------
//                                                    UNIFORM & BUFFER LAYOUTS
//------------------------------------------------------------------------------------------------------------------------

struct InstrumentSurfaceUniformBlock
{
    float4 SurfaceDimensions; // x = WidthPx, y = HeightPx, z = 1/WidthPx, w = 1/HeightPx
    float4 TypefaceSheetMeta; // x = SheetWidthPx, y = SheetHeightPx, z = DistanceRangePx, w = ElapsedSeconds
};

struct InstrumentPrimitiveEntry
{
    float4 BoundsCenterHalf;  // xy = CenterPx, zw = HalfExtentPx
    float4 PrimaryRgba;       // rgba = Primary linear/display tint (alpha in .w)
    float4 SecondaryRgba;     // rgba = Secondary / gradient / border / redline / halo tint
    float4 ShapeParameters0;  // x = CategoryCode, y = RotationRad (or BezierP0X), z = ParamA, w = ParamB
    float4 ShapeParameters1;  // x = ParamC, y = ParamD, z = ParamE, w = ParamF
    float4 ClipScissorRect;   // xy = MinClipPx, zw = MaxClipPx
};

[[vk::binding(0, 0)]] ConstantBuffer<InstrumentSurfaceUniformBlock> SurfaceUniforms;
[[vk::binding(1, 0)]] StructuredBuffer<InstrumentPrimitiveEntry>    PrimitiveEntries;
[[vk::binding(2, 0)]] Sampler2D                                     TypefaceDistanceSheet;
[[vk::binding(3, 0)]] Sampler2D                                     WaveformRingTexture;
[[vk::binding(4, 0)]] Sampler2D                                     AuxiliaryCameraTexture;

struct InstrumentVertexOutput
{
    float4               ClipPosition     : SV_Position;
    float2               SurfacePixelPos  : TEXCOORD0;
    float2               LocalPixelOffset : TEXCOORD1;
    nointerpolation uint InstanceOrdinal  : TEXCOORD2;
};

//------------------------------------------------------------------------------------------------------------------------
//                                                  ANALYTICAL SDF OPERATIONS
//------------------------------------------------------------------------------------------------------------------------

float MedianThree(float A, float B, float C)
{
    return max(min(A, B), min(max(A, B), C));
}

float WrapSignedAngle(float AngleRad)
{
    const float TwoPi = 6.28318530718;
    const float Pi    = 3.14159265359;
    float Wrapped     = AngleRad - TwoPi * floor((AngleRad + Pi) / TwoPi);
    return Wrapped;
}

float EvaluateRoundedBoxDistance(float2 LocalPoint, float2 HalfExtent, float CornerRadius)
{
    float  ClampedRadius = min(CornerRadius, min(HalfExtent.x, HalfExtent.y));
    float2 CornerOffset  = abs(LocalPoint) - (HalfExtent - float2(ClampedRadius, ClampedRadius));
    return length(max(CornerOffset, float2(0.0, 0.0))) + min(max(CornerOffset.x, CornerOffset.y), 0.0) - ClampedRadius;
}

float EvaluateSegmentDistance(float2 LocalPoint, float2 EndpointA, float2 EndpointB)
{
    float2 SegmentVec = EndpointB - EndpointA;
    float2 PointVec   = LocalPoint - EndpointA;
    float  Denom      = max(dot(SegmentVec, SegmentVec), 1.0e-6);
    float  Projection = saturate(dot(PointVec, SegmentVec) / Denom);
    return length(PointVec - SegmentVec * Projection);
}

float EvaluateSweptArcDistance(
    float2 LocalPoint,
    float  InnerRadius,
    float  OuterRadius,
    float  StartAngleRad,
    float  SweepAngleRad,
    float  RoundCapSelector,
    out float OutArcProgress)
{
    float MeanRadius    = 0.5 * (InnerRadius + OuterRadius);
    float HalfThickness = max(0.5, 0.5 * (OuterRadius - InnerRadius));
    float AbsSweep      = clamp(abs(SweepAngleRad), 1.0e-4, 6.2830);
    float MidAngle      = StartAngleRad + 0.5 * SweepAngleRad;
    float HalfAperture  = 0.5 * AbsSweep;

    float PixelAngle    = atan2(LocalPoint.y, LocalPoint.x);
    float RelFromMid    = WrapSignedAngle(PixelAngle - MidAngle);
    float SignedProgress = (SweepAngleRad >= 0.0)
        ? ((RelFromMid + HalfAperture) / AbsSweep)
        : ((HalfAperture - RelFromMid) / AbsSweep);
    OutArcProgress = saturate(SignedProgress);

    float RadiusLength = length(LocalPoint);
    if (abs(RelFromMid) <= HalfAperture)
    {
        return abs(RadiusLength - MeanRadius) - HalfThickness;
    }

    float EndAngleA = StartAngleRad;
    float EndAngleB = StartAngleRad + SweepAngleRad;
    float2 CapCenterA = float2(cos(EndAngleA), sin(EndAngleA)) * MeanRadius;
    float2 CapCenterB = float2(cos(EndAngleB), sin(EndAngleB)) * MeanRadius;
    float CapDist = min(length(LocalPoint - CapCenterA), length(LocalPoint - CapCenterB));

    if (RoundCapSelector >= 0.5)
    {
        return CapDist - HalfThickness;
    }

    float2 DirA = float2(cos(EndAngleA), sin(EndAngleA));
    float2 DirB = float2(cos(EndAngleB), sin(EndAngleB));
    float  SegDist = min(
        EvaluateSegmentDistance(LocalPoint, DirA * InnerRadius, DirA * OuterRadius),
        EvaluateSegmentDistance(LocalPoint, DirB * InnerRadius, DirB * OuterRadius));
    return SegDist - 0.35;
}

float2 EvaluateQuadraticBezierDistanceParam(float2 Pos, float2 ControlA, float2 ControlB, float2 ControlC)
{
    float2 VecA = ControlB - ControlA;
    float2 VecB = ControlA - 2.0 * ControlB + ControlC;
    float2 VecC = VecA * 2.0;
    float2 VecD = ControlA - Pos;

    float DenomB = dot(VecB, VecB);
    if (DenomB < 1.0e-5)
    {
        float2 LineSeg = ControlC - ControlA;
        float  LineT   = saturate(dot(Pos - ControlA, LineSeg) / max(dot(LineSeg, LineSeg), 1.0e-5));
        return float2(length((Pos - ControlA) - LineSeg * LineT), LineT);
    }

    float InvB = 1.0 / DenomB;
    float Kx   = InvB * dot(VecA, VecB);
    float Ky   = InvB * (2.0 * dot(VecA, VecA) + dot(VecD, VecB)) / 3.0;
    float Kz   = InvB * dot(VecD, VecA);

    float P  = Ky - Kx * Kx;
    float P3 = P * P * P;
    float Q  = Kx * (2.0 * Kx * Kx - 3.0 * Ky) + Kz;
    float Discriminant = Q * Q + 4.0 * P3;

    float BestDistSq = 1.0e20;
    float BestParam  = 0.0;

    if (Discriminant >= 0.0)
    {
        float RootH = sqrt(Discriminant);
        float2 PairX = (float2(RootH, -RootH) - Q) * 0.5;
        float2 Uv = sign(PairX) * pow(abs(PairX), float2(1.0 / 3.0, 1.0 / 3.0));
        float T = clamp(Uv.x + Uv.y - Kx, 0.0, 1.0);
        float2 Offset = VecD + (VecC + VecB * T) * T;
        BestDistSq = dot(Offset, Offset);
        BestParam  = T;
    }
    else
    {
        float Z = sqrt(max(-P, 1.0e-8));
        float V = acos(clamp(Q / (P * Z * 2.0), -1.0, 1.0)) / 3.0;
        float CosV = cos(V);
        float SinV = sin(V) * 1.732050808;
        float3 Roots = clamp(float3(CosV + CosV, -SinV - CosV, SinV - CosV) * Z - Kx, 0.0, 1.0);

        float2 Off0 = VecD + (VecC + VecB * Roots.x) * Roots.x;
        float  D0   = dot(Off0, Off0);
        BestDistSq  = D0;
        BestParam   = Roots.x;

        float2 Off1 = VecD + (VecC + VecB * Roots.y) * Roots.y;
        float  D1   = dot(Off1, Off1);
        if (D1 < BestDistSq)
        {
            BestDistSq = D1;
            BestParam  = Roots.y;
        }

        float2 Off2 = VecD + (VecC + VecB * Roots.z) * Roots.z;
        float  D2   = dot(Off2, Off2);
        if (D2 < BestDistSq)
        {
            BestDistSq = D2;
            BestParam  = Roots.z;
        }
    }
    return float2(sqrt(max(BestDistSq, 0.0)), BestParam);
}

//------------------------------------------------------------------------------------------------------------------------
//                                                      VERTEX SHADER
//------------------------------------------------------------------------------------------------------------------------

[shader("vertex")]
InstrumentVertexOutput VertexEntry(uint VertexID : SV_VulkanVertexID, uint InstanceID : SV_VulkanInstanceID)
{
    InstrumentPrimitiveEntry Entry = PrimitiveEntries[InstanceID];
    uint CategoryCode = uint(Entry.ShapeParameters0.x + 0.5);

    float2 UnitCorner = float2(
        (VertexID & 1u) != 0u ? 1.0 : -1.0,
        (VertexID & 2u) != 0u ? 1.0 : -1.0);

    float HaloPadPx = (CategoryCode == 0u || CategoryCode == 1u)
        ? max(0.0, Entry.ShapeParameters1.y)
        : 0.0;
    float DilationPx = 2.5 + HaloPadPx;
    float2 LocalOffset = UnitCorner * (Entry.BoundsCenterHalf.zw + float2(DilationPx, DilationPx));

    float2 RotatedOffset = LocalOffset;
    if (CategoryCode != 5u && CategoryCode != 1u && CategoryCode != 2u && CategoryCode != 3u)
    {
        float AngleRad = Entry.ShapeParameters0.y;
        if (abs(AngleRad) > 1.0e-5)
        {
            float CosA = cos(AngleRad);
            float SinA = sin(AngleRad);
            RotatedOffset = float2(
                LocalOffset.x * CosA - LocalOffset.y * SinA,
                LocalOffset.x * SinA + LocalOffset.y * CosA);
        }
    }

    float2 SurfacePos = Entry.BoundsCenterHalf.xy + RotatedOffset;
    float2 NormalizedPos = SurfacePos * SurfaceUniforms.SurfaceDimensions.zw;
    float2 ClipXY = float2(NormalizedPos.x * 2.0 - 1.0, NormalizedPos.y * 2.0 - 1.0);

    InstrumentVertexOutput Out;
    Out.ClipPosition     = float4(ClipXY.x, ClipXY.y, 0.0, 1.0);
    Out.SurfacePixelPos  = SurfacePos;
    Out.LocalPixelOffset = LocalOffset;
    Out.InstanceOrdinal  = InstanceID;
    return Out;
}

//------------------------------------------------------------------------------------------------------------------------
//                                                     FRAGMENT SHADER
//------------------------------------------------------------------------------------------------------------------------

[shader("fragment")]
float4 FragmentEntry(InstrumentVertexOutput In) : SV_Target0
{
    InstrumentPrimitiveEntry Entry = PrimitiveEntries[In.InstanceOrdinal];

    // Hardware-free per-instance scissor clip with 1 px anti-aliased edge
    float2 ClipMin = Entry.ClipScissorRect.xy;
    float2 ClipMax = Entry.ClipScissorRect.zw;
    float  ClipDist = max(
        max(ClipMin.x - In.SurfacePixelPos.x, In.SurfacePixelPos.x - ClipMax.x),
        max(ClipMin.y - In.SurfacePixelPos.y, In.SurfacePixelPos.y - ClipMax.y));
    float  ScissorWeight = saturate(0.5 - ClipDist);
    if (ScissorWeight <= 1.0e-4)
    {
        discard;
    }

    uint   CategoryCode = uint(Entry.ShapeParameters0.x + 0.5);
    float2 LocalPos     = In.LocalPixelOffset;
    float2 HalfExtent   = Entry.BoundsCenterHalf.zw;

    float4 ResolvedRgba = float4(0.0, 0.0, 0.0, 0.0);

    if (CategoryCode == 0u)
    {
        // 0: RoundedBox (fill + gradient + border + optional outer luminance halo)
        float CornerRadius  = Entry.ShapeParameters0.z;
        float BorderWidth   = Entry.ShapeParameters0.w;
        float GradientMode  = Entry.ShapeParameters1.x;
        float HaloRadiusPx  = Entry.ShapeParameters1.y;
        float SignedDist    = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerRadius);
        float AaWidth       = max(fwidth(SignedDist), 0.75);
        float OuterOpacity  = saturate(0.5 - SignedDist / AaWidth);

        float GradientFactor = 0.0;
        if (GradientMode > 0.5 && GradientMode < 1.5)
        {
            GradientFactor = saturate((LocalPos.y + HalfExtent.y) / max(2.0 * HalfExtent.y, 1.0));
        }
        else if (GradientMode >= 1.5 && GradientMode < 2.5)
        {
            GradientFactor = saturate((LocalPos.x + HalfExtent.x) / max(2.0 * HalfExtent.x, 1.0));
        }
        else if (GradientMode >= 2.5)
        {
            GradientFactor = saturate(length(LocalPos / max(HalfExtent, float2(1.0, 1.0))));
        }

        float4 FillColor = (BorderWidth > 0.05)
            ? Entry.PrimaryRgba
            : lerp(Entry.PrimaryRgba, Entry.SecondaryRgba, GradientFactor);

        if (BorderWidth > 0.05)
        {
            float InnerDist   = SignedDist + BorderWidth;
            float BorderMix   = saturate(0.5 + InnerDist / AaWidth);
            FillColor         = lerp(Entry.PrimaryRgba, Entry.SecondaryRgba, BorderMix);
        }

        float HaloOpacity = 0.0;
        if (HaloRadiusPx > 0.25 && SignedDist > 0.0)
        {
            HaloOpacity = exp(-SignedDist / max(HaloRadiusPx * 0.45, 0.5)) * 0.38 * Entry.PrimaryRgba.a;
        }

        float CombinedAlpha = saturate(FillColor.a * OuterOpacity + HaloOpacity);
        float3 CombinedRgb  = (CombinedAlpha > 1.0e-5)
            ? ((FillColor.rgb * (FillColor.a * OuterOpacity) + Entry.PrimaryRgba.rgb * HaloOpacity) / CombinedAlpha)
            : FillColor.rgb;
        ResolvedRgba = float4(CombinedRgb, CombinedAlpha);
    }
    else if (CategoryCode == 1u)
    {
        // 1: SweptCircularArc (analytical polar ring sector + angular color ramp + halo)
        float InnerRadius   = Entry.ShapeParameters0.z;
        float OuterRadius   = Entry.ShapeParameters0.w;
        float StartAngleRad = Entry.ShapeParameters1.x;
        float SweepAngleRad = Entry.ShapeParameters1.y;
        float HaloRadiusPx  = Entry.ShapeParameters1.z;
        float RoundCaps     = Entry.ShapeParameters1.w;
        float ArcProgress   = 0.0;

        float SignedDist   = EvaluateSweptArcDistance(
            LocalPos, InnerRadius, OuterRadius, StartAngleRad, SweepAngleRad, RoundCaps, ArcProgress);
        float AaWidth      = max(fwidth(SignedDist), 0.75);
        float CoreOpacity  = saturate(0.5 - SignedDist / AaWidth);
        float4 ArcColor    = lerp(Entry.PrimaryRgba, Entry.SecondaryRgba, ArcProgress);

        float HaloOpacity  = 0.0;
        if (HaloRadiusPx > 0.25 && SignedDist > 0.0)
        {
            HaloOpacity = exp(-SignedDist / max(HaloRadiusPx * 0.42, 0.5)) * 0.42 * ArcColor.a;
        }
        float CombinedAlpha = saturate(ArcColor.a * CoreOpacity + HaloOpacity);
        ResolvedRgba = float4(ArcColor.rgb, CombinedAlpha);
    }
    else if (CategoryCode == 2u)
    {
        // 2: PolarTickRing (1 instance evaluates N major/minor radial tachometer ticks via polar repetition)
        float MajorInnerR      = Entry.ShapeParameters0.z;
        float OuterRadius      = Entry.ShapeParameters0.w;
        float StartAngleRad    = Entry.ShapeParameters1.x;
        float SweepAngleRad    = Entry.ShapeParameters1.y;
        float TickCount        = max(2.0, Entry.ShapeParameters1.z);
        float MajorStrideRedPk = Entry.ShapeParameters1.w; // floor = MajorStride, frac*10 = RedlineStartFrac*10
        float MajorStride      = max(1.0, floor(MajorStrideRedPk));
        float RedlineStartFrac = saturate(frac(MajorStrideRedPk));

        float AbsSweep   = max(abs(SweepAngleRad), 1.0e-4);
        float MidAngle   = StartAngleRad + 0.5 * SweepAngleRad;
        float PixelAngle = atan2(LocalPos.y, LocalPos.x);
        float RelMid     = WrapSignedAngle(PixelAngle - MidAngle);
        float NormU      = (SweepAngleRad >= 0.0)
            ? ((RelMid + 0.5 * AbsSweep) / AbsSweep)
            : ((0.5 * AbsSweep - RelMid) / AbsSweep);

        float NearestIdx = clamp(round(NormU * (TickCount - 1.0)), 0.0, TickCount - 1.0);
        float TickFrac   = NearestIdx / max(TickCount - 1.0, 1.0);
        float TickAngle  = StartAngleRad + SweepAngleRad * TickFrac;
        float2 TickAxis  = float2(cos(TickAngle), sin(TickAngle));

        float MajorRem   = abs(NearestIdx - MajorStride * round(NearestIdx / MajorStride));
        bool  MajorTick  = (MajorRem < 0.25);
        float MinorInner = lerp(OuterRadius, MajorInnerR, 0.52);
        float TickInnerR = MajorTick ? MajorInnerR : MinorInner;
        float HalfWidth  = MajorTick ? max(1.15, Entry.ShapeParameters0.y) : max(0.65, Entry.ShapeParameters0.y * 0.56);

        float RadialProj = clamp(dot(LocalPos, TickAxis), TickInnerR, OuterRadius);
        float SignedDist = length(LocalPos - TickAxis * RadialProj) - HalfWidth;
        float AaWidth    = max(fwidth(SignedDist), 0.75);
        float Opacity    = saturate(0.5 - SignedDist / AaWidth);

        float4 TickColor = (TickFrac >= RedlineStartFrac - 1.0e-3) ? Entry.SecondaryRgba : Entry.PrimaryRgba;
        if (!MajorTick && TickFrac < RedlineStartFrac - 1.0e-3)
        {
            TickColor.a *= 0.62;
        }
        ResolvedRgba = float4(TickColor.rgb, TickColor.a * Opacity);
    }
    else if (CategoryCode == 3u)
    {
        // 3: TaperedNeedle (dynamic gauge needle + swept angular motion trail + pivot boss)
        float NeedleAngleRad = Entry.ShapeParameters0.y;
        float RootHalfWidth  = Entry.ShapeParameters0.z;
        float TipRadius      = Entry.ShapeParameters0.w;
        float TrailSweepRad  = Entry.ShapeParameters1.x;
        float BossRadius     = Entry.ShapeParameters1.y;
        float InnerStartR    = Entry.ShapeParameters1.z;
        float TipHalfWidth   = max(0.6, Entry.ShapeParameters1.w);

        float2 NeedleDir  = float2(cos(NeedleAngleRad), sin(NeedleAngleRad));
        float2 NeedlePerp = float2(-NeedleDir.y, NeedleDir.x);
        float  Along      = dot(LocalPos, NeedleDir);
        float  Across     = abs(dot(LocalPos, NeedlePerp));

        float SpanLen     = max(TipRadius - InnerStartR, 1.0);
        float ClampedAlong = clamp(Along, InnerStartR, TipRadius);
        float TaperT      = saturate((ClampedAlong - InnerStartR) / SpanLen);
        float HalfW       = lerp(RootHalfWidth, TipHalfWidth, TaperT);
        float2 ClosestPt  = NeedleDir * ClampedAlong;
        float NeedleDist  = length(LocalPos - ClosestPt) - HalfW;
        float AaWidth     = max(fwidth(NeedleDist), 0.75);
        float NeedleAlpha = saturate(0.5 - NeedleDist / AaWidth);

        // Swept angular motion-blur trail behind fast-moving RPM needle
        float TrailAlpha = 0.0;
        float PixelR     = length(LocalPos);
        if (abs(TrailSweepRad) > 0.015 && PixelR >= max(InnerStartR, BossRadius) && PixelR <= TipRadius)
        {
            float RelAngle = WrapSignedAngle(atan2(LocalPos.y, LocalPos.x) - NeedleAngleRad);
            bool InTrail   = (TrailSweepRad > 0.0)
                ? (RelAngle <= 0.0 && RelAngle >= -TrailSweepRad)
                : (RelAngle >= 0.0 && RelAngle <= -TrailSweepRad);
            if (InTrail)
            {
                float TrailFrac = 1.0 - saturate(abs(RelAngle) / max(abs(TrailSweepRad), 1.0e-3));
                float RadialFade = smoothstep(max(InnerStartR, BossRadius), TipRadius, PixelR);
                TrailAlpha = TrailFrac * TrailFrac * RadialFade * Entry.SecondaryRgba.a * 0.45;
            }
        }

        // Center pivot boss cap
        float BossAlpha = 0.0;
        if (BossRadius > 0.5)
        {
            float BossDist = PixelR - BossRadius;
            BossAlpha = saturate(0.5 - BossDist / AaWidth);
        }

        float HaloAlpha = (NeedleDist > 0.0) ? exp(-NeedleDist * 0.28) * 0.30 * Entry.PrimaryRgba.a : 0.0;
        float OutAlpha  = saturate(max(max(NeedleAlpha * Entry.PrimaryRgba.a, TrailAlpha), max(BossAlpha, HaloAlpha)));
        float3 OutRgb   = lerp(Entry.SecondaryRgba.rgb, Entry.PrimaryRgba.rgb, saturate(NeedleAlpha + BossAlpha * 0.8));
        if (BossAlpha > NeedleAlpha && PixelR < BossRadius * 0.62)
        {
            OutRgb *= 0.22;
        }
        ResolvedRgba = float4(OutRgb, OutAlpha);
    }
    else if (CategoryCode == 4u)
    {
        // 4: ChevronSignal (AR turn-by-turn navigation & progressive shift-light chevrons)
        float ArmHalfSpan   = Entry.ShapeParameters0.z;
        float StrokeHalfW   = Entry.ShapeParameters0.w;
        float ApexOffsetPx  = Entry.ShapeParameters1.x;
        float HaloRadiusPx  = Entry.ShapeParameters1.y;

        float2 MirroredPos  = float2(LocalPos.x, abs(LocalPos.y));
        float2 ArmStart     = float2(-ApexOffsetPx, ArmHalfSpan);
        float2 ArmApex      = float2(ApexOffsetPx, 0.0);
        float  SignedDist   = EvaluateSegmentDistance(MirroredPos, ArmStart, ArmApex) - StrokeHalfW;
        float  AaWidth      = max(fwidth(SignedDist), 0.75);
        float  CoreOpacity  = saturate(0.5 - SignedDist / AaWidth);
        float  HaloOpacity  = (HaloRadiusPx > 0.25 && SignedDist > 0.0)
            ? exp(-SignedDist / max(HaloRadiusPx * 0.42, 0.5)) * 0.36 * Entry.PrimaryRgba.a
            : 0.0;
        ResolvedRgba = float4(Entry.PrimaryRgba.rgb, saturate(Entry.PrimaryRgba.a * CoreOpacity + HaloOpacity));
    }
    else if (CategoryCode == 5u)
    {
        // 5: QuadraticBezierCurve (exact cubic-solved SDF for routes, torque curves, backup guidelines & air streams)
        float2 PointA       = float2(Entry.ShapeParameters0.y, Entry.ShapeParameters0.z);
        float  HalfStroke   = max(0.5, Entry.ShapeParameters0.w);
        float2 PointB       = float2(Entry.ShapeParameters1.x, Entry.ShapeParameters1.y);
        float2 PointC       = float2(Entry.ShapeParameters1.z, Entry.ShapeParameters1.w);

        float2 DistParam    = EvaluateQuadraticBezierDistanceParam(LocalPos, PointA, PointB, PointC);
        float  SignedDist   = DistParam.x - HalfStroke;
        float  CurveT       = DistParam.y;
        float  AaWidth      = max(fwidth(SignedDist), 0.75);
        float  CoreOpacity  = saturate(0.5 - SignedDist / AaWidth);
        float4 StrokeColor  = lerp(Entry.PrimaryRgba, Entry.SecondaryRgba, CurveT);
        float  HaloOpacity  = (SignedDist > 0.0) ? exp(-SignedDist * 0.32) * 0.26 * StrokeColor.a : 0.0;
        ResolvedRgba = float4(StrokeColor.rgb, saturate(StrokeColor.a * CoreOpacity + HaloOpacity));
    }
    else if (CategoryCode == 6u)
    {
        // 6: MsdfCharacter (Multi-Channel Signed Distance Field text & vector automotive icons)
        float2 UvMin        = float2(Entry.ShapeParameters0.z, Entry.ShapeParameters0.w);
        float2 UvMax        = float2(Entry.ShapeParameters1.x, Entry.ShapeParameters1.y);
        float  WeightBias   = Entry.ShapeParameters1.z;
        float  HaloStrength = Entry.ShapeParameters1.w;

        float2 QuadUv       = saturate((LocalPos + HalfExtent) / max(2.0 * HalfExtent, float2(1.0e-3, 1.0e-3)));
        float2 SheetUv      = lerp(UvMin, UvMax, float2(QuadUv.x, 1.0 - QuadUv.y));
        float4 SampledMsdf  = TypefaceDistanceSheet.Sample(SheetUv);
        float  SignedField  = MedianThree(SampledMsdf.r, SampledMsdf.g, SampledMsdf.b) - 0.5 + WeightBias;

        float2 UnitRange    = float2(SurfaceUniforms.TypefaceSheetMeta.z, SurfaceUniforms.TypefaceSheetMeta.z) /
                              max(SurfaceUniforms.TypefaceSheetMeta.xy, float2(1.0, 1.0));
        float2 ScreenTexSz  = float2(1.0, 1.0) / max(fwidth(SheetUv), float2(1.0e-5, 1.0e-5));
        float  ScreenPxRange = max(0.5 * dot(UnitRange, ScreenTexSz), 1.0);
        float  ScreenPxDist = SignedField * ScreenPxRange;
        float  CharOpacity  = saturate(ScreenPxDist + 0.5);

        float  HaloOpacity  = 0.0;
        if (HaloStrength > 0.01 && ScreenPxDist < 0.5)
        {
            HaloOpacity = exp(min(ScreenPxDist, 0.0) * 0.42) * HaloStrength * Entry.SecondaryRgba.a;
        }
        float OutAlpha = saturate(Entry.PrimaryRgba.a * CharOpacity + HaloOpacity);
        float3 OutRgb  = lerp(Entry.SecondaryRgba.rgb, Entry.PrimaryRgba.rgb, CharOpacity);
        ResolvedRgba   = float4(OutRgb, OutAlpha);
    }
    else if (CategoryCode == 7u)
    {
        // 7: SegmentedMeter (discrete multi-cell LED bar for boost, fuel, audio spectrum, thermal & seat levels)
        float SegmentCount  = max(1.0, round(Entry.ShapeParameters0.z));
        float ActiveRatio   = saturate(Entry.ShapeParameters0.w);
        float GapPx         = max(1.0, Entry.ShapeParameters1.x);
        float CornerRadius  = Entry.ShapeParameters1.y;
        float VerticalMode  = Entry.ShapeParameters1.z;

        float2 NormUv = (LocalPos + HalfExtent) / max(2.0 * HalfExtent, float2(1.0, 1.0));
        float  AxisCoord    = (VerticalMode >= 0.5) ? NormUv.y : NormUv.x;
        float  AxisSpanPx   = (VerticalMode >= 0.5) ? (2.0 * HalfExtent.y) : (2.0 * HalfExtent.x);
        float  CrossHalfPx  = (VerticalMode >= 0.5) ? HalfExtent.x : HalfExtent.y;
        float  CrossLocalPx = (VerticalMode >= 0.5) ? LocalPos.x : LocalPos.y;

        float CellPitchPx   = AxisSpanPx / SegmentCount;
        float CellIndex     = clamp(floor(AxisCoord * SegmentCount), 0.0, SegmentCount - 1.0);
        float CellCenterPx  = -0.5 * AxisSpanPx + (CellIndex + 0.5) * CellPitchPx;
        float AxisLocalPx   = ((VerticalMode >= 0.5) ? LocalPos.y : LocalPos.x) - CellCenterPx;
        float CellHalfSpan  = max(0.8, 0.5 * CellPitchPx - 0.5 * GapPx);

        float2 CellLocal = (VerticalMode >= 0.5)
            ? float2(CrossLocalPx, AxisLocalPx)
            : float2(AxisLocalPx, CrossLocalPx);
        float2 CellHalf  = (VerticalMode >= 0.5)
            ? float2(CrossHalfPx, CellHalfSpan)
            : float2(CellHalfSpan, CrossHalfPx);

        float SignedDist = EvaluateRoundedBoxDistance(CellLocal, CellHalf, CornerRadius);
        float AaWidth    = max(fwidth(SignedDist), 0.75);
        float Opacity    = saturate(0.5 - SignedDist / AaWidth);

        float CellFrac   = (CellIndex + 0.5) / SegmentCount;
        bool  LitCell    = (CellIndex < round(ActiveRatio * SegmentCount));
        float4 LitColor  = lerp(Entry.PrimaryRgba, Entry.SecondaryRgba, CellFrac);
        float4 DimColor  = float4(Entry.PrimaryRgba.rgb * 0.16, Entry.PrimaryRgba.a * 0.24);
        float4 Picked    = LitCell ? LitColor : DimColor;
        ResolvedRgba     = float4(Picked.rgb, Picked.a * Opacity);
    }
    else if (CategoryCode == 8u)
    {
        // 8: CollimatedReticle (HUD G-force target rings + cardinal ticks + live G-vector dot)
        float OuterRadius = Entry.ShapeParameters0.z;
        float StrokeHalfW = max(0.6, Entry.ShapeParameters0.w);
        float DotOffsetX  = Entry.ShapeParameters1.x;
        float DotOffsetY  = Entry.ShapeParameters1.y;
        float DotRadius   = max(2.0, Entry.ShapeParameters1.z);

        float RadiusLen   = length(LocalPos);
        float RingOuter   = abs(RadiusLen - OuterRadius) - StrokeHalfW;
        float RingInner   = abs(RadiusLen - OuterRadius * 0.52) - StrokeHalfW * 0.75;
        float Crosshair   = min(
            max(abs(LocalPos.x) - StrokeHalfW * 0.7, abs(abs(LocalPos.y) - OuterRadius * 0.76) - OuterRadius * 0.22),
            max(abs(LocalPos.y) - StrokeHalfW * 0.7, abs(abs(LocalPos.x) - OuterRadius * 0.76) - OuterRadius * 0.22));
        float GridDist    = min(min(RingOuter, RingInner), Crosshair);
        float DotDist     = length(LocalPos - float2(DotOffsetX, DotOffsetY)) - DotRadius;

        float AaWidth     = 0.9;
        float GridAlpha   = saturate(0.5 - GridDist / AaWidth) * Entry.PrimaryRgba.a;
        float DotAlpha    = saturate(0.5 - DotDist / AaWidth) * Entry.SecondaryRgba.a;
        float DotHalo     = (DotDist > 0.0) ? exp(-DotDist * 0.28) * 0.35 * Entry.SecondaryRgba.a : 0.0;
        float OutAlpha    = saturate(max(GridAlpha, DotAlpha + DotHalo));
        float3 OutRgb     = lerp(Entry.PrimaryRgba.rgb, Entry.SecondaryRgba.rgb, saturate(DotAlpha + DotHalo));
        ResolvedRgba      = float4(OutRgb, OutAlpha);
    }
    else if (CategoryCode == 9u)
    {
        // 9: OscilloscopeStrip (GPU-sampled live telemetry trace with slope-normalized stroke & under-curve fill)
        float ChannelRowUv  = Entry.ShapeParameters0.z;
        float StrokeHalfW   = max(0.8, Entry.ShapeParameters0.w);
        float FillOpacity   = Entry.ShapeParameters1.x;
        float CornerRadius  = Entry.ShapeParameters1.y;

        float BoxDist       = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerRadius);
        float BoxMask       = saturate(0.5 - BoxDist);
        float2 NormUv       = saturate((LocalPos + HalfExtent) / max(2.0 * HalfExtent, float2(1.0, 1.0)));

        float SampleL       = WaveformRingTexture.Sample(float2(max(0.0, NormUv.x - 0.015), ChannelRowUv)).r;
        float SampleC       = WaveformRingTexture.Sample(float2(NormUv.x, ChannelRowUv)).r;
        float SampleR       = WaveformRingTexture.Sample(float2(min(1.0, NormUv.x + 0.015), ChannelRowUv)).r;

        float WaveY         = lerp(-HalfExtent.y * 0.82, HalfExtent.y * 0.82, SampleC);
        float SlopeDyDx     = ((SampleR - SampleL) * 2.0 * HalfExtent.y * 0.82) / max(0.03 * 2.0 * HalfExtent.x, 1.0);
        float PerpDist      = abs(LocalPos.y - WaveY) / sqrt(1.0 + SlopeDyDx * SlopeDyDx) - StrokeHalfW;
        float LineAlpha     = saturate(0.5 - PerpDist);
        float UnderFill     = (LocalPos.y <= WaveY)
            ? FillOpacity * saturate((LocalPos.y + HalfExtent.y) / max(WaveY + HalfExtent.y, 1.0))
            : 0.0;

        float OutAlpha      = BoxMask * saturate(max(LineAlpha * Entry.PrimaryRgba.a, UnderFill * Entry.SecondaryRgba.a));
        float3 OutRgb       = lerp(Entry.SecondaryRgba.rgb, Entry.PrimaryRgba.rgb, LineAlpha);
        ResolvedRgba        = float4(OutRgb, OutAlpha);
    }
    else if (CategoryCode == 10u)
    {
        // 10: AuxiliaryCameraRegion (zero-readback GPU FBO surround/backup camera feed inside rounded bezel)
        float CornerRadius  = Entry.ShapeParameters0.z;
        float VignetteGain  = Entry.ShapeParameters0.w;
        float SignedDist    = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerRadius);
        float AaWidth       = max(fwidth(SignedDist), 0.75);
        float MaskOpacity   = saturate(0.5 - SignedDist / AaWidth);

        float2 FeedUv       = saturate((LocalPos + HalfExtent) / max(2.0 * HalfExtent, float2(1.0, 1.0)));
        float4 FeedTexel    = AuxiliaryCameraTexture.Sample(float2(FeedUv.x, 1.0 - FeedUv.y));
        float2 CenteredUv   = FeedUv * 2.0 - 1.0;
        float  Vignette     = 1.0 - VignetteGain * dot(CenteredUv, CenteredUv) * 0.28;
        ResolvedRgba        = float4(FeedTexel.rgb * Vignette * Entry.PrimaryRgba.rgb, MaskOpacity * Entry.PrimaryRgba.a);
    }
    else if (CategoryCode == 11u)
    {
        // 11: ChassisThermalZone (analytical top-down sculpted GT vehicle silhouette for dynamics & climate views)
        float2 NormP        = LocalPos / max(HalfExtent, float2(1.0, 1.0));
        float  TaperWidth   = 0.74 - 0.12 * NormP.y * NormP.y + 0.08 * sin(NormP.y * 2.6);
        float  BodyDist     = EvaluateRoundedBoxDistance(
            LocalPos,
            float2(HalfExtent.x * TaperWidth, HalfExtent.y * 0.94),
            min(HalfExtent.x, HalfExtent.y) * 0.34);
        float  CabinDist    = EvaluateRoundedBoxDistance(
            LocalPos - float2(0.0, -HalfExtent.y * 0.06),
            float2(HalfExtent.x * 0.50, HalfExtent.y * 0.42),
            min(HalfExtent.x, HalfExtent.y) * 0.20);

        float  AaWidth      = max(fwidth(BodyDist), 0.8);
        float  BodyFill     = saturate(0.5 - BodyDist / AaWidth);
        float  BodyBorder   = saturate(1.0 - abs(BodyDist) / (AaWidth * 1.6));
        float  CabinBorder  = saturate(1.0 - abs(CabinDist) / (AaWidth * 1.4)) * BodyFill;

        float  OutAlpha     = saturate(BodyFill * Entry.PrimaryRgba.a + max(BodyBorder, CabinBorder) * Entry.SecondaryRgba.a);
        float3 OutRgb       = lerp(Entry.PrimaryRgba.rgb, Entry.SecondaryRgba.rgb, saturate(max(BodyBorder, CabinBorder * 0.85)));
        ResolvedRgba        = float4(OutRgb, OutAlpha);
    }

    ResolvedRgba.a *= ScissorWeight;
    return ResolvedRgba;
}
