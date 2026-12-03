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

float EvaluateMandalaFiligreeLineMask(float2 LocalPos, float InnerRadius, float OuterRadius, out float OutDiamondPipMask)
{
    OutDiamondPipMask = 0.0;
    float SpanR = max(OuterRadius - InnerRadius, 1.0);
    float Rad   = length(LocalPos);
    float Ur    = saturate((Rad - InnerRadius) / SpanR);
    float Theta = atan2(LocalPos.y, LocalPos.x);
    const float TwoPi  = 6.28318530718;
    const float HalfPi = 1.57079632679;

    // 1. Concentric horological structural rings
    float RingDist = min(
        min(abs(Ur - 0.018), abs(Ur - 0.048)),
        min(min(abs(Ur - 0.258), abs(Ur - 0.288)), abs(Ur - 0.982))) * SpanR;
    float LineMask = saturate(1.15 - RingDist);

    // 2. Inner Band (Ur in [0.048, 0.258]): 28 paired spiral Ionic volute scrolls
    if (Ur > 0.048 && Ur < 0.258)
    {
        float ScrollCoord = (Theta + HalfPi) * (28.0 / TwoPi);
        float ScrollIdx   = floor(ScrollCoord);
        float Su          = ( ScrollCoord - ScrollIdx ) - 0.5;
        float Sv          = (Ur - 0.153) / 0.105;
        float Chiral      = (fmod(abs(ScrollIdx), 2.0) < 1.0) ? 1.0 : -1.0;

        float2 EyeVec = float2(Su * 1.65, Sv * 0.88 + 0.08);
        float  Rho    = length(EyeVec);
        float  Phi    = atan2(EyeVec.y, EyeVec.x * Chiral);
        float  Coil   = abs(frac(Rho * 2.35 - Phi / TwoPi) - 0.5) * 2.0;
        float  CoilPx = (1.0 - Coil) * 3.4;
        float  ScrollMask = saturate(1.10 - CoilPx) * smoothstep(1.18, 0.82, Rho);

        // Delicate divider & keystone stem between mirrored scroll pairs
        float StemPx = abs(abs(Su) - 0.48) * (Rad * TwoPi / 28.0);
        LineMask = max(LineMask, max(ScrollMask, saturate(0.95 - StemPx) * 0.75));
    }

    // 3. Outer Band (Ur in [0.288, 0.982]): 14-fold Gothic lotus arches, palmettes & sunburst ribs
    float SectorCoord = (Theta + HalfPi) * (14.0 / TwoPi) + 0.5;
    float As          = abs(frac(SectorCoord) - 0.5) * 2.0; // 0 = Major Lotus Apex, 1 = Secondary Valley
    float SectorWidthPx = max(Rad * (TwoPi / 14.0) * 0.5, 4.0);

    if (Ur >= 0.288 && Ur <= 0.982)
    {
        float ArchOuter = 0.915 - 0.627 * pow(max(As, 1.0e-4), 0.88);
        float ArchMid   = 0.815 - 0.527 * pow(max(As, 1.0e-4), 0.88);
        float ArchInner = 0.665 - 0.377 * pow(max(As, 1.0e-4), 0.90);

        float DOuter = abs(Ur - ArchOuter) * SpanR * 0.72;
        float DMid   = abs(Ur - ArchMid)   * SpanR * 0.72;
        float DInner = abs(Ur - ArchInner) * SpanR * 0.72;
        float ArchStroke = saturate(1.15 - min(DOuter, min(DMid, DInner)));

        // Ladder guilloche cross-rungs between ArchMid and ArchOuter
        if (Ur < ArchOuter && Ur > ArchMid)
        {
            float RungWave = abs(frac((Ur + As * 0.35) * 24.0) - 0.5) * 2.0;
            ArchStroke = max(ArchStroke, saturate((RungWave - 0.66) * 3.0) * 0.78);
        }

        // Twin palmette heart finial inside upper major arch vault
        if (Ur < ArchMid && Ur > ArchInner && As < 0.42)
        {
            float2 HeartP = float2((As - 0.14) * 3.2, (Ur - (ArchInner + 0.07)) * 9.5);
            float  HeartR = abs(length(HeartP) - 0.42) * 5.2;
            ArchStroke = max(ArchStroke, saturate(1.10 - HeartR) * 0.90);
        }

        // Inner ribbed lotus core + central spine
        if (Ur < ArchInner)
        {
            float SpinePx  = As * SectorWidthPx;
            float RibWave  = abs(frac((Ur - As * 0.22) * 30.0) - 0.5) * 2.0;
            ArchStroke = max(ArchStroke, saturate(0.95 - SpinePx) * 0.85);
            ArchStroke = max(ArchStroke, saturate((RibWave - 0.68) * 3.2) * 0.72);
        }

        // Secondary interleaved spire peaking at As = 1.0 + radial sunburst rays
        float Bs       = 1.0 - As;
        float SpireOut = 0.835 - 0.547 * pow(max(Bs, 1.0e-4), 0.90);
        float SpireIn  = 0.725 - 0.437 * pow(max(Bs, 1.0e-4), 0.90);
        if (Ur > ArchOuter)
        {
            float DSpire = min(abs(Ur - SpireOut), abs(Ur - SpireIn)) * SpanR * 0.74;
            ArchStroke   = max(ArchStroke, saturate(1.10 - DSpire));

            float RayWave = abs(frac(As * 7.0) - 0.5) * 2.0;
            float ValleySpine = Bs * SectorWidthPx;
            ArchStroke = max(ArchStroke, saturate(0.95 - ValleySpine) * step(Ur, SpireOut));
            ArchStroke = max(ArchStroke, saturate((RayWave - 0.68) * 3.0) * 0.68);
        }

        LineMask = max(LineMask, ArchStroke);
    }

    // 4. Outer Rim Golden Diamond Index Pips at each of the 14 major lotus tips
    float PipDx = As * SectorWidthPx;
    float PipDy = abs(Ur - 0.942) * SpanR;
    float DiamondSdf = (PipDx + PipDy * 0.85) - 3.4;
    OutDiamondPipMask = saturate(0.85 - DiamondSdf);

    return saturate(LineMask);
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

float EvaluateRegularOctagonDistance(float2 Pos, float ApothemRadius)
{
    const float3 OctConst = float3(-0.9238795325, 0.3826834323, 0.4142135623);
    float2 P = abs(Pos);
    P -= 2.0 * min(dot(float2( OctConst.x, OctConst.y), P), 0.0) * float2( OctConst.x, OctConst.y);
    P -= 2.0 * min(dot(float2(-OctConst.x, OctConst.y), P), 0.0) * float2(-OctConst.x, OctConst.y);
    P -= float2(clamp(P.x, -OctConst.z * ApothemRadius, OctConst.z * ApothemRadius), ApothemRadius);
    return length(P) * sign(P.y);
}

float EvaluateEquilateralTriangleUpDistance(float2 Pos, float Radius)
{
    const float Sqrt3 = 1.7320508;
    float2 P = float2(abs(Pos.x) - Radius, -Pos.y + Radius / Sqrt3);
    if (P.x + Sqrt3 * P.y > 0.0)
    {
        P = float2(P.x - Sqrt3 * P.y, -Sqrt3 * P.x - P.y) * 0.5;
    }
    P.x -= clamp(P.x, -2.0 * Radius, 0.0);
    return -length(P) * sign(P.y);
}

float EvaluateUnevenDropDistance(float2 Pos, float BulbRadius, float TipRadius, float SpanHeight)
{
    float2 P = float2(abs(Pos.x), -Pos.y);
    float  B = (BulbRadius - TipRadius) / max(SpanHeight, 1.0e-4);
    float  A = sqrt(max(0.0, 1.0 - B * B));
    float  K = dot(P, float2(-B, A));
    if (K < 0.0) return length(P) - BulbRadius;
    if (K > A * SpanHeight) return length(P - float2(0.0, SpanHeight)) - TipRadius;
    return dot(P, float2(A, B)) - BulbRadius;
}

float EvaluateLightningPolygonDistance(float2 Pos)
{
    const float2 Verts[6] = {
        float2( 0.16, -0.84),
        float2(-0.54,  0.08),
        float2(-0.04,  0.08),
        float2(-0.18,  0.86),
        float2( 0.54, -0.06),
        float2( 0.06, -0.06)
    };
    float MinDistSq = dot(Pos - Verts[0], Pos - Verts[0]);
    float Polarity  = 1.0;
    for (int I = 0; I < 6; ++I)
    {
        int    J  = (I + 5) % 6;
        float2 E  = Verts[J] - Verts[I];
        float2 W  = Pos - Verts[I];
        float2 B  = W - E * clamp(dot(W, E) / max(dot(E, E), 1.0e-6), 0.0, 1.0);
        MinDistSq = min(MinDistSq, dot(B, B));
        bool3 Cond = bool3(Pos.y >= Verts[I].y, Pos.y < Verts[J].y, E.x * W.y > E.y * W.x);
        if (all(Cond) || all(!Cond)) Polarity = -Polarity;
    }
    return Polarity * sqrt(MinDistSq);
}

float EvaluateCroppedLightningBoltDistance(float2 PixelPos, float2 CardHalfExtent)
{
    const float2 NormVerts[7] = {
        float2( 0.52, -1.08),
        float2( 1.28, -1.08),
        float2( 0.62, -0.10),
        float2( 1.26, -0.10),
        float2(-0.06,  1.12),
        float2( 0.28,  0.16),
        float2(-0.16,  0.16)
    };
    float2 V0 = NormVerts[0] * CardHalfExtent;
    float  MinDistSq = dot(PixelPos - V0, PixelPos - V0);
    float  Polarity  = 1.0;
    for (int I = 0; I < 7; ++I)
    {
        int    J  = (I + 6) % 7;
        float2 Vi = NormVerts[I] * CardHalfExtent;
        float2 Vj = NormVerts[J] * CardHalfExtent;
        float2 E  = Vj - Vi;
        float2 W  = PixelPos - Vi;
        float2 B  = W - E * clamp(dot(W, E) / max(dot(E, E), 1.0e-6), 0.0, 1.0);
        MinDistSq = min(MinDistSq, dot(B, B));
        bool3 Cond = bool3(PixelPos.y >= Vi.y, PixelPos.y < Vj.y, E.x * W.y > E.y * W.x);
        if (all(Cond) || all(!Cond)) Polarity = -Polarity;
    }
    float CornerSoft = min(CardHalfExtent.x, CardHalfExtent.y) * 0.032;
    return Polarity * sqrt(MinDistSq) - CornerSoft;
}

float EvaluateArcStrokeDistance(float2 P, float ArcRad, float MidAngle, float HalfSpan, float HalfWidth)
{
    float RelA = abs(WrapSignedAngle(atan2(P.y, P.x) - MidAngle));
    if (RelA <= HalfSpan)
    {
        return abs(length(P) - ArcRad) - HalfWidth;
    }
    float2 CapA = float2(cos(MidAngle - HalfSpan), sin(MidAngle - HalfSpan)) * ArcRad;
    float2 CapB = float2(cos(MidAngle + HalfSpan), sin(MidAngle + HalfSpan)) * ArcRad;
    return min(length(P - CapA), length(P - CapB)) - HalfWidth;
}

float EvaluateFiveVertexPolygonDistance(float2 P, float2 V0, float2 V1, float2 V2, float2 V3, float2 V4)
{
    float2 Verts[5] = { V0, V1, V2, V3, V4 };
    float  MinDistSq = dot(P - Verts[0], P - Verts[0]);
    float  Polarity  = 1.0;
    for (int I = 0; I < 5; ++I)
    {
        int    J  = (I + 4) % 5;
        float2 E  = Verts[J] - Verts[I];
        float2 W  = P - Verts[I];
        float2 B  = W - E * clamp(dot(W, E) / max(dot(E, E), 1.0e-6), 0.0, 1.0);
        MinDistSq = min(MinDistSq, dot(B, B));
        bool3 Cond = bool3(P.y >= Verts[I].y, P.y < Verts[J].y, E.x * W.y > E.y * W.x);
        if (all(Cond) || all(!Cond)) Polarity = -Polarity;
    }
    return Polarity * sqrt(MinDistSq);
}

float EvaluateTelltalePictogramDistance(uint PictogramKind, float2 P, float SubMode)
{
    const float Pi = 3.14159265359;
    const float W  = 0.070;

    if (PictogramKind == 0u)
    {
        float RingD = abs(length(P) - 0.56) - W;
        float ShoeR = EvaluateArcStrokeDistance(P, 0.78, 0.0, 0.66, W);
        float ShoeL = EvaluateArcStrokeDistance(P, 0.78, Pi,  0.66, W);
        float D     = min(RingD, min(ShoeR, ShoeL));
        if (SubMode > 1.5 && SubMode < 2.5)
        {
            float Stem = EvaluateSegmentDistance(P, float2(0.0, -0.26), float2(0.0, 0.06)) - W * 1.15;
            float Dot  = length(P - float2(0.0, 0.25)) - W * 1.25;
            D          = min(D, min(Stem, Dot));
        }
        else if (SubMode >= 2.5)
        {
            float Pedal = EvaluateSegmentDistance(P, float2(-0.28, 0.06), float2(-0.10, 0.28)) - W * 0.95;
            float Sole  = EvaluateSegmentDistance(P, float2(-0.14, 0.14), float2( 0.28, -0.16)) - W * 1.25;
            float Ankle = EvaluateSegmentDistance(P, float2( 0.18, -0.10), float2( 0.26, -0.32)) - W * 1.15;
            D           = min(D, min(Pedal, min(Sole, Ankle)));
        }
        return D;
    }
    if (PictogramKind == 1u)
    {
        float D = abs(length(P) - 0.54) - W;
        for (int K = -1; K <= 1; ++K)
        {
            float Off = float(K) * 0.50;
            D = min(D, EvaluateArcStrokeDistance(P, 0.78, Off,      0.14, W));
            D = min(D, EvaluateArcStrokeDistance(P, 0.78, Pi + Off, 0.14, W));
        }
        return D;
    }
    if (PictogramKind == 2u)
    {
        float Head      = length(P - float2(0.0, -0.60)) - 0.18;
        float Shoulders = EvaluateRoundedBoxDistance(P - float2(0.0, -0.10), float2(0.32, 0.24), 0.12);
        float Legs      = EvaluateRoundedBoxDistance(P - float2(0.0,  0.46), float2(0.22, 0.22), 0.06);
        float BeltGap   = EvaluateSegmentDistance(P, float2(-0.56, -0.44), float2(0.54, 0.26)) - 0.125;
        float LapGap    = abs(P.y - 0.20) - 0.095;
        float Body      = max(min(Head, min(Shoulders, Legs)), -min(BeltGap, LapGap));
        float StrapA    = EvaluateSegmentDistance(P, float2(-0.54, -0.42), float2(0.52, 0.24)) - 0.052;
        float LapBelt   = EvaluateSegmentDistance(P, float2(-0.46,  0.20), float2(0.46, 0.20)) - 0.050;
        return min(Body, min(StrapA, LapBelt));
    }
    if (PictogramKind == 3u)
    {
        float Box   = abs(EvaluateRoundedBoxDistance(P - float2(0.0, 0.10), float2(0.76, 0.46), 0.05)) - W * 0.92;
        float PostL = EvaluateRoundedBoxDistance(P - float2(-0.42, -0.44), float2(0.13, 0.08), 0.02);
        float PostR = EvaluateRoundedBoxDistance(P - float2( 0.42, -0.44), float2(0.13, 0.08), 0.02);
        float MinB  = EvaluateSegmentDistance(P, float2(-0.52, 0.08), float2(-0.24, 0.08)) - W * 0.85;
        float PlsH  = EvaluateSegmentDistance(P, float2( 0.24, 0.08), float2( 0.52, 0.08)) - W * 0.85;
        float PlsV  = EvaluateSegmentDistance(P, float2( 0.38, -0.06), float2(0.38, 0.22)) - W * 0.85;
        return min(min(Box, min(PostL, PostR)), min(MinB, min(PlsH, PlsV)));
    }
    if (PictogramKind == 4u)
    {
        float Hull  = abs(EvaluateRoundedBoxDistance(P, float2(0.38, 0.72), 0.16)) - W * 0.92;
        float Cabin = abs(EvaluateRoundedBoxDistance(P - float2(0.0, 0.04), float2(0.25, 0.34), 0.08)) - W * 0.72;
        float DoorL = EvaluateSegmentDistance(P, float2(-0.38, -0.22), float2(-0.78, 0.18)) - W * 0.95;
        float DoorR = EvaluateSegmentDistance(P, float2( 0.38, -0.22), float2( 0.78, 0.18)) - W * 0.95;
        return min(min(Hull, Cabin), min(DoorL, DoorR));
    }
    if (PictogramKind == 5u)
    {
        float CanPoly = EvaluateFiveVertexPolygonDistance(
            P,
            float2(-0.46, -0.06),
            float2( 0.06, -0.06),
            float2( 0.82, -0.20),
            float2( 0.24,  0.34),
            float2(-0.46,  0.34));
        float CanBody = (SubMode >= 0.5) ? CanPoly : (abs(CanPoly) - W * 0.88);
        float CapStem = EvaluateSegmentDistance(P, float2(-0.18, -0.06), float2(-0.18, -0.22)) - W * 0.85;
        float CapTop  = EvaluateSegmentDistance(P, float2(-0.33, -0.22), float2(-0.03, -0.22)) - W * 0.85;
        float HndA    = EvaluateSegmentDistance(P, float2(-0.46, -0.04), float2(-0.76, -0.14)) - W * 0.82;
        float HndB    = EvaluateSegmentDistance(P, float2(-0.76, -0.14), float2(-0.70,  0.16)) - W * 0.82;
        float HndC    = EvaluateSegmentDistance(P, float2(-0.70,  0.16), float2(-0.46,  0.16)) - W * 0.82;
        float Drop    = EvaluateUnevenDropDistance(P - float2(0.80, 0.20), 0.105, 0.020, 0.20);
        return min(min(CanBody, Drop), min(min(CapStem, CapTop), min(HndA, min(HndB, HndC))));
    }
    if (PictogramKind == 6u)
    {
        float Stem  = EvaluateSegmentDistance(P, float2(0.0, -0.74), float2(0.0, 0.16)) - W * 0.92;
        float Bulb  = length(P - float2(0.0, 0.18)) - 0.15;
        float Tick1 = EvaluateSegmentDistance(P, float2(0.0, -0.62), float2(0.28, -0.62)) - W * 0.78;
        float Tick2 = EvaluateSegmentDistance(P, float2(0.0, -0.42), float2(0.28, -0.42)) - W * 0.78;
        float Tick3 = EvaluateSegmentDistance(P, float2(0.0, -0.22), float2(0.28, -0.22)) - W * 0.78;
        float Wave1 = (abs(P.x) <= 0.74) ? (abs(P.y - (0.52 + 0.065 * sin(P.x * 8.5))) - W * 0.82) : 1.0;
        float Wave2 = (abs(P.x) >= 0.25 && abs(P.x) <= 0.74) ? (abs(P.y - (0.24 + 0.065 * sin(P.x * 8.5))) - W * 0.82) : 1.0;
        return min(min(min(Stem, Bulb), min(Tick1, min(Tick2, Tick3))), min(Wave1, Wave2));
    }
    if (PictogramKind == 7u)
    {
        float Ang   = atan2(P.y, P.x);
        float Tooth = clamp(cos(Ang * 12.0) * 2.4, -1.0, 1.0);
        float Gear  = abs(length(P) - (0.68 + 0.075 * Tooth)) - W * 0.90;
        float Stem  = EvaluateSegmentDistance(P, float2(0.0, -0.30), float2(0.0, 0.06)) - W * 1.15;
        float Dot   = length(P - float2(0.0, 0.26)) - W * 1.25;
        return min(Gear, min(Stem, Dot));
    }
    if (PictogramKind == 8u)
    {
        float2 C       = float2(-0.18, 0.02);
        float  Rim     = abs(length(P - C) - 0.58) - W * 0.92;
        float  CenterR = abs(length(P - C) - 0.18) - W * 0.82;
        float  SpkL    = EvaluateSegmentDistance(P, C + float2(-0.58, 0.0), C + float2(-0.18, 0.0)) - W * 0.82;
        float  SpkR    = EvaluateSegmentDistance(P, C + float2( 0.18, 0.0), C + float2( 0.58, 0.0)) - W * 0.82;
        float  SpkB    = EvaluateSegmentDistance(P, C + float2( 0.0, 0.18), C + float2( 0.0, 0.58)) - W * 0.82;
        float  Stem    = EvaluateSegmentDistance(P, float2(0.64, -0.38), float2(0.64, 0.10)) - W * 1.15;
        float  Dot     = length(P - float2(0.64, 0.34)) - W * 1.25;
        return min(min(min(Rim, CenterR), min(SpkL, min(SpkR, SpkB))), min(Stem, Dot));
    }
    if (PictogramKind == 9u)
    {
        float Shell = abs(EvaluateRoundedBoxDistance(P - float2(0.0, -0.10), float2(0.66, 0.32), 0.18)) - W * 0.92;
        float Inner = EvaluateSegmentDistance(P, float2(-0.44, -0.38), float2(-0.44, 0.18)) - W * 0.75;
        float Arm   = EvaluateSegmentDistance(P, float2(-0.22,  0.28), float2( 0.18, 0.66)) - W * 1.05;
        return min(Shell, min(Inner, Arm));
    }
    if (PictogramKind == 10u)
    {
        float WhF   = abs(length(P - float2(-0.44, 0.26)) - 0.16) - W * 0.85;
        float WhR   = abs(length(P - float2( 0.44, 0.26)) - 0.16) - W * 0.85;
        float Sill  = EvaluateSegmentDistance(P, float2(-0.26, 0.26), float2( 0.26, 0.26)) - W * 0.85;
        float Nose  = min(EvaluateSegmentDistance(P, float2(-0.76, 0.24), float2(-0.62, 0.24)),
                          EvaluateSegmentDistance(P, float2(-0.76, 0.24), float2(-0.74, 0.04))) - W * 0.85;
        float Tail  = min(EvaluateSegmentDistance(P, float2( 0.62, 0.24), float2( 0.76, 0.24)),
                          EvaluateSegmentDistance(P, float2( 0.76, 0.24), float2( 0.74, 0.04))) - W * 0.85;
        float Roof  = min(EvaluateSegmentDistance(P, float2(-0.32, 0.02), float2(-0.14, -0.24)),
                      min(EvaluateSegmentDistance(P, float2(-0.14, -0.24), float2(0.22, -0.24)),
                          EvaluateSegmentDistance(P, float2( 0.22, -0.24), float2(0.40,  0.02)))) - W * 0.85;
        float Hood  = (SubMode < 0.5)
            ? (EvaluateSegmentDistance(P, float2(-0.32, 0.02), float2(-0.72, -0.28)) - W * 0.95)
            : (EvaluateSegmentDistance(P, float2(-0.74, 0.04), float2(-0.32,  0.02)) - W * 0.85);
        float Trunk = (SubMode >= 0.5)
            ? (EvaluateSegmentDistance(P, float2( 0.40, 0.02), float2( 0.72, -0.28)) - W * 0.95)
            : (EvaluateSegmentDistance(P, float2( 0.40, 0.02), float2( 0.74,  0.04)) - W * 0.85);
        return min(min(min(WhF, WhR), min(Sill, Roof)), min(min(Nose, Tail), min(Hood, Trunk)));
    }
    if (PictogramKind == 11u || PictogramKind == 12u)
    {
        float2 Q    = (PictogramKind == 11u && SubMode >= 0.5) ? (P - float2(0.0, -0.24)) : P;
        float  K    = (PictogramKind == 11u && SubMode >= 0.5) ? 0.74 : 0.92;
        float2 C    = Q / K;
        float Body  = EvaluateRoundedBoxDistance(C - float2(0.0, 0.10), float2(0.68, 0.22), 0.10);
        float CabW  = clamp(0.46 - (C.y + 0.22) * 0.30, 0.28, 0.56);
        float Cabin = EvaluateRoundedBoxDistance(C - float2(0.0, -0.22), float2(CabW, 0.20), 0.08);
        float Tires = EvaluateRoundedBoxDistance(float2(abs(C.x) - 0.52, C.y - 0.36), float2(0.13, 0.14), 0.04);
        float Hull  = min(Body, min(Cabin, Tires));
        if (PictogramKind == 12u)
        {
            float Bolt = EvaluateLightningPolygonDistance((C - float2(0.0, -0.02)) / 0.46) * 0.46;
            return max(Hull, -Bolt) * K;
        }
        float WinW  = clamp(0.35 - (C.y + 0.22) * 0.22, 0.20, 0.44);
        float Win   = EvaluateRoundedBoxDistance(C - float2(0.0, -0.22), float2(WinW, 0.11), 0.04);
        float Lamps = length(float2(abs(C.x) - 0.44, C.y - 0.08)) - 0.085;
        float CarD  = max(Hull, -min(Win, Lamps)) * K;
        if (SubMode >= 0.5)
        {
            float SkidX = 0.13 * sin((P.y - 0.16) * 9.5);
            float Skid  = (P.y >= 0.16 && P.y <= 0.74)
                ? (min(abs(P.x - (-0.34 + SkidX)), abs(P.x - (0.34 + SkidX))) - W * 0.92)
                : 1.0;
            return min(CarD, Skid);
        }
        return CarD;
    }
    if (PictogramKind == 13u)
    {
        float SideR = EvaluateArcStrokeDistance(P, 0.68, 0.0, 0.72, W * 0.92);
        float SideL = EvaluateArcStrokeDistance(P, 0.68, Pi,  0.72, W * 0.92);
        float Bot   = EvaluateSegmentDistance(P, float2(-0.46,  0.52), float2( 0.46,  0.52)) - W * 0.92;
        float LipL  = EvaluateSegmentDistance(P, float2(-0.50, -0.46), float2(-0.32, -0.46)) - W * 0.92;
        float LipR  = EvaluateSegmentDistance(P, float2( 0.32, -0.46), float2( 0.50, -0.46)) - W * 0.92;
        float D     = min(min(SideR, SideL), min(Bot, min(LipL, LipR)));
        for (int K = -2; K <= 2; ++K)
        {
            float Cx = float(K) * 0.19;
            D = min(D, EvaluateSegmentDistance(P, float2(Cx, 0.52), float2(Cx, 0.64)) - W * 0.75);
        }
        if (SubMode >= 0.5)
        {
            float Stem = EvaluateSegmentDistance(P, float2(0.0, -0.30), float2(0.0, 0.08)) - W * 1.15;
            float Dot  = length(P - float2(0.0, 0.30)) - W * 1.25;
            D = min(D, min(Stem, Dot));
        }
        return D;
    }
    if (PictogramKind == 14u)
    {
        float2 Q   = (SubMode >= 1.5) ? float2(-P.x, P.y) : P;
        float Lens = EvaluateSegmentDistance(Q, float2(0.06, -0.46), float2(0.06, 0.46)) - W * 0.90;
        float2 E   = float2((Q.x - 0.06) * 0.76, Q.y);
        float Dome = EvaluateArcStrokeDistance(E, 0.46, 0.0, 1.5708, W * 0.85) / 0.88;
        float D    = min(Lens, Dome);
        if (SubMode < 0.5)
        {
            for (int K = -2; K <= 2; ++K)
            {
                float Ry = float(K) * 0.19;
                D = min(D, EvaluateSegmentDistance(Q, float2(-0.74, Ry), float2(-0.12, Ry)) - W * 0.80);
            }
        }
        else
        {
            for (int K = -1; K <= 1; ++K)
            {
                float Ry = float(K) * 0.27;
                D = min(D, EvaluateSegmentDistance(Q, float2(-0.74, Ry + 0.16), float2(-0.12, Ry)) - W * 0.82);
            }
            float FogWave = (abs(Q.y) <= 0.54) ? (abs(Q.x - (-0.42 + 0.075 * sin(Q.y * 8.5))) - W * 0.82) : 1.0;
            D = min(D, FogWave);
        }
        return D;
    }
    if (PictogramKind == 15u)
    {
        float Globe = abs(length(P - float2(0.0, 0.04)) - 0.38) - W * 0.88;
        float Cap   = abs(EvaluateRoundedBoxDistance(P - float2(0.0, -0.44), float2(0.18, 0.12), 0.03)) - W * 0.82;
        float Stem  = EvaluateSegmentDistance(P, float2(0.0, -0.14), float2(0.0, 0.08)) - W * 1.05;
        float Dot   = length(P - float2(0.0, 0.24)) - W * 1.15;
        float D     = min(min(Globe, Cap), min(Stem, Dot));
        for (int K = 0; K < 7; ++K)
        {
            float A  = -0.52 + float(K) * 0.698;
            float2 U = float2(cos(A), sin(A));
            D = min(D, EvaluateSegmentDistance(P - float2(0.0, 0.04), U * 0.50, U * 0.68) - W * 0.75);
        }
        return D;
    }
    if (PictogramKind == 16u)
    {
        float Block = abs(EvaluateRoundedBoxDistance(P - float2(0.02, 0.08), float2(0.40, 0.28), 0.06)) - W * 0.88;
        float Sump  = EvaluateSegmentDistance(P, float2(-0.18, 0.46), float2(0.28, 0.46)) - W * 0.85;
        float SumpL = EvaluateSegmentDistance(P, float2(-0.18, 0.36), float2(-0.18, 0.46)) - W * 0.85;
        float SumpR = EvaluateSegmentDistance(P, float2( 0.28, 0.36), float2( 0.28, 0.46)) - W * 0.85;
        float TopS  = EvaluateSegmentDistance(P, float2( 0.0, -0.20), float2( 0.0, -0.38)) - W * 0.85;
        float TopB  = EvaluateSegmentDistance(P, float2(-0.24, -0.38), float2(0.24, -0.38)) - W * 0.85;
        float FanS  = EvaluateSegmentDistance(P, float2(-0.38, 0.06), float2(-0.58, 0.06)) - W * 0.85;
        float FanB  = EvaluateSegmentDistance(P, float2(-0.58, -0.20), float2(-0.58, 0.32)) - W * 0.85;
        float Snout = abs(EvaluateRoundedBoxDistance(P - float2(0.54, 0.10), float2(0.12, 0.18), 0.03)) - W * 0.85;
        return min(min(min(Block, Snout), min(Sump, min(SumpL, SumpR))), min(min(TopS, TopB), min(FanS, FanB)));
    }
    if (PictogramKind == 17u)
    {
        float LoopL = abs(length(P - float2(-0.18, 0.10)) - 0.21) - W * 0.88;
        float LoopR = abs(length(P - float2( 0.18, 0.10)) - 0.21) - W * 0.88;
        float TopB  = EvaluateSegmentDistance(P, float2(-0.46, -0.11), float2(0.46, -0.11)) - W * 0.88;
        float ArmL  = EvaluateArcStrokeDistance(P - float2(-0.46, 0.14), 0.25, -2.30, 0.78, W * 0.88);
        float ArmR  = EvaluateArcStrokeDistance(P - float2( 0.46, 0.14), 0.25, -0.84, 0.78, W * 0.88);
        return min(min(LoopL, LoopR), min(TopB, min(ArmL, ArmR)));
    }
    if (PictogramKind == 18u)
    {
        float Can   = abs(EvaluateRoundedBoxDistance(P, float2(0.46, 0.34), 0.08)) - W * 0.88;
        float PipeL = EvaluateSegmentDistance(P, float2(-0.78, -0.12), float2(-0.46, -0.12)) - W * 0.88;
        float PipeR = EvaluateSegmentDistance(P, float2( 0.46,  0.12), float2( 0.76,  0.12)) - W * 0.88;
        float D     = min(Can, min(PipeL, PipeR));
        for (int Ix = -1; Ix <= 1; ++Ix)
        {
            for (int Iy = -1; Iy <= 1; ++Iy)
            {
                D = min(D, length(P - float2(float(Ix) * 0.22, float(Iy) * 0.16)) - 0.048);
            }
        }
        return D;
    }
    if (PictogramKind == 19u)
    {
        float Bag   = length(P - float2(-0.24, -0.30)) - 0.26;
        float Head  = length(P - float2( 0.24, -0.44)) - 0.14;
        float Torso = EvaluateSegmentDistance(P, float2( 0.22, -0.22), float2( 0.06,  0.16)) - W * 1.35;
        float Lap   = EvaluateSegmentDistance(P, float2( 0.06,  0.16), float2(-0.32,  0.16)) - W * 1.25;
        float Shin  = EvaluateSegmentDistance(P, float2(-0.32,  0.16), float2(-0.52,  0.54)) - W * 1.20;
        float Seat  = EvaluateSegmentDistance(P, float2( 0.42, -0.26), float2( 0.22,  0.38)) - W * 0.90;
        return min(min(Bag, Head), min(min(Torso, Lap), min(Shin, Seat)));
    }
    if (PictogramKind == 20u)
    {
        float2 C    = float2(0.0, 0.48);
        float ArcO  = EvaluateArcStrokeDistance(P - C, 0.92, -1.5708, 0.66, W * 0.82);
        float ArcI  = EvaluateArcStrokeDistance(P - C, 0.40, -1.5708, 0.66, W * 0.82);
        float EdgeL = EvaluateSegmentDistance(P - C, float2(-0.25, -0.31), float2(-0.56, -0.73)) - W * 0.82;
        float EdgeR = EvaluateSegmentDistance(P - C, float2( 0.25, -0.31), float2( 0.56, -0.73)) - W * 0.82;
        float Jet   = EvaluateSegmentDistance(P, float2(0.0, 0.42), float2(0.0, -0.58)) - W * 0.78;
        float SprL  = EvaluateArcStrokeDistance(P - float2(-0.28, -0.36), 0.28, -0.95, 1.05, W * 0.78);
        float SprR  = EvaluateArcStrokeDistance(P - float2( 0.28, -0.36), 0.28, -2.19, 1.05, W * 0.78);
        return min(min(min(ArcO, ArcI), min(EdgeL, EdgeR)), min(Jet, min(SprL, SprR)));
    }
    if (PictogramKind == 21u)
    {
        float2 C    = (SubMode >= 0.5) ? (P - float2(0.10, 0.0)) : P;
        float BoxR  = EvaluateRoundedBoxDistance(C - float2(-0.10, 0.02), float2(0.28, 0.52), 0.06);
        float WinR  = EvaluateRoundedBoxDistance(C - float2(-0.10, -0.24), float2(0.17, 0.15), 0.03);
        float Base  = EvaluateRoundedBoxDistance(C - float2(-0.10, 0.56), float2(0.36, 0.05), 0.02);
        float CabD  = (SubMode >= 0.5)
            ? min(max(BoxR, -WinR), Base)
            : min(min(abs(BoxR) - W * 0.85, abs(WinR) - W * 0.75), Base);
        float HoseA = EvaluateSegmentDistance(C, float2(0.18, -0.02), float2(0.42,  0.08)) - W * 0.82;
        float HoseB = EvaluateSegmentDistance(C, float2(0.42,  0.08), float2(0.42,  0.42)) - W * 0.82;
        float HoseC = EvaluateSegmentDistance(C, float2(0.42,  0.42), float2(0.26,  0.42)) - W * 0.82;
        float Nozz  = EvaluateSegmentDistance(C, float2(0.24, -0.34), float2(0.42, -0.18)) - W * 0.85;
        float D     = min(CabD, min(min(HoseA, HoseB), min(HoseC, Nozz)));
        if (SubMode >= 0.5)
        {
            float2 T   = P - float2(-0.56, 0.04);
            float Arr  = EvaluateFiveVertexPolygonDistance(
                T,
                float2(-0.20,  0.00),
                float2( 0.06, -0.18),
                float2( 0.06,  0.18),
                float2( 0.06,  0.18),
                float2(-0.20,  0.00));
            D = min(D, Arr);
        }
        return D;
    }
    if (PictogramKind == 22u)
    {
        float LaneL = EvaluateSegmentDistance(P, float2(-0.68, 0.54), float2(-0.30, -0.52)) - W * 1.05;
        float LaneR = EvaluateSegmentDistance(P, float2( 0.68, 0.54), float2( 0.30, -0.52)) - W * 1.05;
        float D1    = EvaluateSegmentDistance(P, float2(0.0, -0.50), float2(0.0, -0.28)) - W * 0.90;
        float D2    = EvaluateSegmentDistance(P, float2(0.0, -0.10), float2(0.0,  0.14)) - W * 0.90;
        float D3    = EvaluateSegmentDistance(P, float2(0.0,  0.32), float2(0.0,  0.56)) - W * 0.90;
        return min(min(LaneL, LaneR), min(D1, min(D2, D3)));
    }
    if (PictogramKind == 23u)
    {
        float2 Q    = float2(abs(P.x) - 0.46, P.y);
        float Shaft = EvaluateRoundedBoxDistance(Q - float2(-0.13, 0.0), float2(0.16, 0.14), 0.01);
        float Head  = EvaluateFiveVertexPolygonDistance(
            Q,
            float2(0.00, -0.32),
            float2(0.34,  0.00),
            float2(0.00,  0.32),
            float2(0.00,  0.14),
            float2(0.00, -0.14));
        return abs(min(Shaft, Head)) - W * 0.78;
    }
    if (SubMode < 0.5)
    {
        float2 C    = float2(0.06, 0.08);
        float Dial  = EvaluateArcStrokeDistance(P - C, 0.58, -1.5708, 2.25, W * 0.90);
        float Need  = EvaluateSegmentDistance(P, C, C + float2(-0.32, -0.32)) - W * 0.95;
        float ArrS  = EvaluateSegmentDistance(P, float2(-0.72, -0.72), float2(-0.42, -0.42)) - W * 0.95;
        float ArrA  = EvaluateSegmentDistance(P, float2(-0.42, -0.42), float2(-0.62, -0.42)) - W * 0.85;
        float ArrB  = EvaluateSegmentDistance(P, float2(-0.42, -0.42), float2(-0.42, -0.62)) - W * 0.85;
        return min(min(Dial, Need), min(ArrS, min(ArrA, ArrB)));
    }
    float Ramp = EvaluateSegmentDistance(P, float2(-0.74, 0.18), float2(0.68, 0.68)) - W * 0.90;
    float2 R   = P - float2(0.02, 0.14);
    float2 Cr  = float2(R.x * 0.94 + R.y * 0.34, -R.x * 0.34 + R.y * 0.94);
    float CarB = abs(EvaluateRoundedBoxDistance(Cr, float2(0.38, 0.13), 0.06)) - W * 0.80;
    float CarT = abs(EvaluateRoundedBoxDistance(Cr - float2(0.0, -0.16), float2(0.22, 0.10), 0.05)) - W * 0.75;
    float DialH = EvaluateArcStrokeDistance(P - float2(-0.46, -0.44), 0.24, -1.5708, 2.10, W * 0.75);
    return min(min(Ramp, DialH), min(CarB, CarT));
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
        // 0: RoundedBox (fill + gradient + border + halo + optional 45-deg chamfer & LED dot-matrix interior)
        float CornerRadius   = Entry.ShapeParameters0.z;
        float BorderWidth    = Entry.ShapeParameters0.w;
        float GradientMode   = Entry.ShapeParameters1.x;
        float HaloRadiusPx   = Entry.ShapeParameters1.y;
        float DotMatrixPitch = Entry.ShapeParameters1.z;
        float ChamferMode    = Entry.ShapeParameters1.w;

        float SignedDist = 0.0;
        if (ChamferMode >= 0.5)
        {
            float  ClampedChamfer = min(CornerRadius, min(HalfExtent.x, HalfExtent.y));
            float2 AbsPos         = abs(LocalPos);
            float  BoxDist        = max(AbsPos.x - HalfExtent.x, AbsPos.y - HalfExtent.y);
            float  BevelDist      = ((AbsPos.x - HalfExtent.x) + (AbsPos.y - HalfExtent.y) + ClampedChamfer) * 0.70710678;
            SignedDist            = (ClampedChamfer > 0.01) ? max(BoxDist, BevelDist) : BoxDist;
        }
        else
        {
            SignedDist = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerRadius);
        }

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

        float4 InteriorColor = (BorderWidth > 0.05)
            ? Entry.PrimaryRgba
            : lerp(Entry.PrimaryRgba, Entry.SecondaryRgba, GradientFactor);

        if (DotMatrixPitch > 1.25)
        {
            float2 GridCell = frac((In.SurfacePixelPos + float2(512.0, 512.0)) / DotMatrixPitch) - float2(0.5, 0.5);
            float  DotDist  = length(GridCell) * DotMatrixPitch - (DotMatrixPitch * 0.28);
            float  DotMask  = saturate(0.5 - DotDist / 0.80);
            float4 BaseDark = float4(InteriorColor.rgb * 0.14, InteriorColor.a * 0.92);
            InteriorColor   = lerp(BaseDark, InteriorColor, DotMask);
        }

        float4 FillColor = InteriorColor;
        if (BorderWidth > 0.05)
        {
            float InnerDist   = SignedDist + BorderWidth;
            float BorderMix   = saturate(0.5 + InnerDist / AaWidth);
            FillColor         = lerp(InteriorColor, Entry.SecondaryRgba, BorderMix);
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
        // 1: SweptCircularArc (analytical polar ring sector + angular color ramp + halo + optional horological filigree)
        float FiligreeMode  = Entry.ShapeParameters0.y;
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

        if (FiligreeMode >= 0.5)
        {
            float DiamondPip = 0.0;
            float Filigree   = EvaluateMandalaFiligreeLineMask(LocalPos, InnerRadius, OuterRadius, DiamondPip);
            if (FiligreeMode < 1.5)
            {
                // Unlit midnight-sapphire embossed guilloche + warm bronze-gold rim diamond pips
                float EndFade    = smoothstep(0.0, 0.13, min(ArcProgress, 1.0 - ArcProgress));
                float3 BaseDark  = float3(0.032, 0.038, 0.056);
                float3 LineTint  = lerp(Entry.PrimaryRgba.rgb, Entry.SecondaryRgba.rgb, Filigree);
                float3 PipGold   = float3(0.74, 0.59, 0.38);
                float3 MixedRgb  = lerp(BaseDark, LineTint, Filigree * 0.92);
                MixedRgb         = lerp(MixedRgb, PipGold, DiamondPip * 0.90);
                ResolvedRgba     = float4(MixedRgb, CoreOpacity * EndFade * Entry.PrimaryRgba.a);
            }
            else
            {
                // Lit 18k champagne-gold guilloche brightening toward the diamond-white needle
                float StartFade  = smoothstep(0.0, 0.16, ArcProgress * max(abs(SweepAngleRad) / 4.468, 0.20));
                float NeedleGlow = pow(ArcProgress, 2.2);
                float3 DarkVoid  = float3(0.045, 0.036, 0.030) + float3(0.10, 0.07, 0.04) * NeedleGlow;
                float3 GoldStroke= lerp(Entry.PrimaryRgba.rgb, Entry.SecondaryRgba.rgb, saturate(0.25 + 0.75 * NeedleGlow));
                float3 PipBright = float3(1.0, 0.95, 0.84);
                float3 MixedRgb  = lerp(DarkVoid, GoldStroke, Filigree);
                MixedRgb         = lerp(MixedRgb, PipBright, DiamondPip);
                ResolvedRgba     = float4(MixedRgb, CoreOpacity * StartFade * Entry.PrimaryRgba.a);
            }
        }
        else
        {
            float HaloOpacity = 0.0;
            if (HaloRadiusPx > 0.25 && SignedDist > 0.0)
            {
                HaloOpacity = exp(-SignedDist / max(HaloRadiusPx * 0.42, 0.5)) * 0.42 * ArcColor.a;
            }
            float CombinedAlpha = saturate(ArcColor.a * CoreOpacity + HaloOpacity);
            ResolvedRgba = float4(ArcColor.rgb, CombinedAlpha);
        }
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

        float  CoreAlpha    = Entry.PrimaryRgba.a * CharOpacity;
        float  HaloOpacity  = 0.0;
        if (HaloStrength > 0.01 && ScreenPxDist < 0.5)
        {
            HaloOpacity = exp(min(ScreenPxDist, 0.0) * 0.42) * HaloStrength * Entry.SecondaryRgba.a * (1.0 - CharOpacity);
        }
        float  OutAlpha     = saturate(CoreAlpha + HaloOpacity);
        float3 OutRgb       = (HaloOpacity > 1.0e-4)
            ? (Entry.PrimaryRgba.rgb * CoreAlpha + Entry.SecondaryRgba.rgb * HaloOpacity) / max(CoreAlpha + HaloOpacity, 1.0e-4)
            : Entry.PrimaryRgba.rgb;
        ResolvedRgba        = float4(OutRgb, OutAlpha);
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
        // 10: AuxiliaryCameraRegion (zero-readback GPU FBO surround camera or 3D ControlVehicle studio viewport)
        float CornerRadius     = Entry.ShapeParameters0.z;
        float VignetteGain     = Entry.ShapeParameters0.w;
        float TransparentStage = Entry.ShapeParameters1.x;
        float PreserveHorizUv  = Entry.ShapeParameters1.y;
        float SignedDist       = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerRadius);
        float AaWidth          = max(fwidth(SignedDist), 0.75);
        float MaskOpacity      = saturate(0.5 - SignedDist / AaWidth);

        float2 FeedUv          = saturate((LocalPos + HalfExtent) / max(2.0 * HalfExtent, float2(1.0, 1.0)));
        float  SampleU         = (PreserveHorizUv > 0.5) ? FeedUv.x : (1.0 - FeedUv.x);
        float4 FeedTexel       = AuxiliaryCameraTexture.Sample(float2(SampleU, 1.0 - FeedUv.y));
        if (TransparentStage > 0.5)
        {
            float2 EdgeUv      = abs(FeedUv - float2(0.5, 0.5)) * 2.0;
            float  StageFeather= (1.0 - smoothstep(0.76, 0.99, EdgeUv.x)) * (1.0 - smoothstep(0.74, 0.99, EdgeUv.y));
            float3 StraightRgb = (FeedTexel.a > 1.0e-3) ? min(FeedTexel.rgb / FeedTexel.a, float3(1.0, 1.0, 1.0)) : float3(0.0, 0.0, 0.0);
            ResolvedRgba       = float4(StraightRgb * Entry.PrimaryRgba.rgb, MaskOpacity * Entry.PrimaryRgba.a * FeedTexel.a * StageFeather);
        }
        else
        {
            float2 CenteredUv  = FeedUv * 2.0 - 1.0;
            float  Vignette    = 1.0 - VignetteGain * dot(CenteredUv, CenteredUv) * 0.28;
            ResolvedRgba       = float4(FeedTexel.rgb * Vignette * Entry.PrimaryRgba.rgb, MaskOpacity * Entry.PrimaryRgba.a);
        }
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
    else if (CategoryCode == 12u)
    {
        // 12: ComplicationGlyph — Sub-pixel analytic Watch-Ultra & Bento dashboard complication SDFs
        uint  Variant = uint(Entry.ShapeParameters0.z + 0.5);
        float ParamA  = Entry.ShapeParameters0.w;
        float ParamB  = Entry.ShapeParameters1.x;
        float ParamC  = Entry.ShapeParameters1.y;
        float Rad     = max(min(HalfExtent.x, HalfExtent.y), 1.0);
        float AaPx    = 1.05;

        if (Variant == 0u)
        {
            // True flat-sided rounded regular SOS Octagon (outer vermilion rim + recessed deep-crimson core)
            float CornerR   = Rad * 0.14;
            float OuterDist = EvaluateRegularOctagonDistance(LocalPos, Rad * 0.92 - CornerR) - CornerR;
            float InnerDist = EvaluateRegularOctagonDistance(LocalPos, Rad * 0.72 - CornerR * 0.8) - CornerR * 0.8;
            float OuterMask = saturate(0.5 - OuterDist / AaPx);
            float InnerMask = saturate(0.5 - InnerDist / AaPx);
            float BevelRim  = saturate(1.0 - abs(InnerDist) / 1.6) * 0.25;
            float3 Col      = lerp(Entry.PrimaryRgba.rgb, Entry.SecondaryRgba.rgb, InnerMask);
            Col            += float3(BevelRim, BevelRim * 0.6, BevelRim * 0.5);
            ResolvedRgba    = float4(Col, OuterMask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 1u)
        {
            // Multi-layer 3D sloshing liquid sphere complication (1.2L / 42.2L fuel/fluid gauge)
            float SphereDist = length(LocalPos) - Rad * 0.96;
            float SphereMask = saturate(0.5 - SphereDist / AaPx);
            float2 NormP     = LocalPos / (Rad * 0.96);
            float  Fill01    = clamp(ParamA, 0.04, 0.96);
            float  Phase     = ParamB;
            float  BaseY     = (0.86 - 1.72 * Fill01) * (Rad * 0.96);
            float  WaveBack  = BaseY + sin(NormP.x * 3.4 - Phase * 1.15 + 0.9) * (Rad * 0.055);
            float  WaveFront = BaseY + sin(NormP.x * 3.1 + Phase) * (Rad * 0.065);

            float3 GlassCol  = lerp(float3(0.075, 0.105, 0.145), float3(0.115, 0.160, 0.215), saturate(0.5 - 0.5 * NormP.y));
            float  BackMask  = saturate(0.5 + (LocalPos.y - WaveBack) / 1.3);
            float  FrontMask = saturate(0.5 + (LocalPos.y - WaveFront) / 1.3);
            float  DepthT    = saturate((LocalPos.y - WaveFront) / max(Rad * 1.1, 1.0));

            float3 BackCol   = float3(0.28, 0.68, 0.88);
            float3 FrontCol  = lerp(float3(0.15, 0.50, 0.72), float3(0.06, 0.20, 0.32), DepthT);
            float3 Col       = lerp(GlassCol, BackCol, BackMask * 0.58);
            Col              = lerp(Col, FrontCol, FrontMask * 0.92);

            float Meniscus   = exp(-abs(LocalPos.y - WaveFront) * 0.65) * 0.42;
            float RimSpec    = saturate(1.0 - abs(SphereDist + 1.1) / 1.6) * (0.22 + 0.14 * max(0.0, -NormP.y));
            Col             += float3(0.45, 0.85, 1.0) * Meniscus + float3(0.55, 0.75, 0.92) * RimSpec;
            ResolvedRgba     = float4(Col, SphereMask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 2u)
        {
            // Sculpted smooth teardrop silhouette (pointing UP at LocalPos.y < 0, round bulb at LocalPos.y > 0)
            float2 Shifted  = LocalPos - float2(0.0, Rad * 0.24);
            float  DropDist = EvaluateUnevenDropDistance(Shifted, Rad * 0.48, Rad * 0.055, Rad * 0.84);
            float  Mask     = saturate(0.5 - DropDist / AaPx);
            float  Spec     = saturate(1.0 - length((LocalPos - float2(-Rad * 0.14, Rad * 0.20)) / (Rad * 0.22))) * 0.22;
            ResolvedRgba    = float4(saturate(Entry.PrimaryRgba.rgb + Spec), Mask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 3u)
        {
            // Bottom-origin LiDAR / Radar complication (Image 1 row 2 col 1: bottom emitter + 3 range arcs + 64 deg fan)
            float DialDist  = length(LocalPos) - Rad * 0.96;
            float DialMask  = saturate(0.5 - DialDist / AaPx);
            float2 Origin   = float2(0.0, Rad * 0.48);
            float2 Rel      = LocalPos - Origin;
            float  DistO    = length(Rel);
            float  SweepOff = ParamA;
            float  Ang      = WrapSignedAngle(atan2(Rel.x, -Rel.y) - SweepOff);
            float  HalfBeam = 0.56;

            float3 Col      = float3(0.082, 0.096, 0.110);
            float  RingD1   = abs(DistO - Rad * 0.46);
            float  RingD2   = abs(DistO - Rad * 0.88);
            float  RingD3   = abs(DistO - Rad * 1.30);
            float  RingMask = max(max(saturate(1.15 - RingD1), saturate(1.15 - RingD2)), saturate(1.15 - RingD3));
            Col             = lerp(Col, float3(0.19, 0.22, 0.25), RingMask * step(Rad * 0.20, DistO));

            float FanAngMask = saturate((HalfBeam - abs(Ang)) / 0.055);
            float FanRadMask = saturate((DistO - Rad * 0.16) / (Rad * 0.08)) * saturate((Rad * 1.34 - DistO) / (Rad * 0.08));
            float FanMask    = FanAngMask * FanRadMask;
            float RadFalloff = lerp(0.32, 0.78, saturate(DistO / (Rad * 1.28)));
            float3 GreenGlow = float3(0.22, 0.86, 0.36);
            Col              = lerp(Col, GreenGlow * RadFalloff, FanMask * 0.62);
            Col             += GreenGlow * (RingMask * FanMask * 0.52);

            if (ParamB > 0.5)
            {
                float2 BlipPos = Origin + float2(sin(SweepOff + 0.12), -cos(SweepOff + 0.12)) * (Rad * 0.88);
                float  BlipD   = length(LocalPos - BlipPos) - Rad * 0.075;
                Col            = lerp(Col, float3(0.75, 1.0, 0.80), saturate(0.5 - BlipD / AaPx));
            }

            // Emitter bullseye at Origin (outer green ring + dark gap + solid green core)
            float BullOuter = saturate(0.5 - (abs(DistO - Rad * 0.125) - Rad * 0.022) / AaPx);
            float BullGap   = saturate(0.5 - (DistO - Rad * 0.10) / AaPx);
            float BullCore  = saturate(0.5 - (DistO - Rad * 0.055) / AaPx);
            Col             = lerp(Col, float3(0.06, 0.08, 0.09), BullGap);
            Col             = lerp(Col, float3(0.34, 0.94, 0.46), max(BullOuter, BullCore));
            float RimBorder = saturate(1.0 - abs(DialDist + 0.8) / 1.4) * 0.18;
            Col            += float3(RimBorder, RimBorder, RimBorder);
            ResolvedRgba    = float4(Col, DialMask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 4u)
        {
            // Royal-Cobalt Speech Bubble Complication (Image 3 top-left: azure ring + cobalt well + white squircle bubble + carved +/wave)
            float OuterD    = length(LocalPos) - Rad * 0.96;
            float WellD     = length(LocalPos) - Rad * 0.80;
            float OuterMask = saturate(0.5 - OuterD / AaPx);
            float WellMask  = saturate(0.5 - WellD / AaPx);

            float3 RingCol  = float3(0.11, 0.63, 1.00);
            float  WellVig  = saturate(length(LocalPos) / (Rad * 0.80));
            float3 WellCol  = lerp(float3(0.04, 0.43, 0.90), float3(0.02, 0.30, 0.72), WellVig * WellVig);
            float3 Col      = lerp(RingCol, WellCol, WellMask);

            float2 BubPos   = LocalPos - float2(0.0, -Rad * 0.04);
            float  BodyD    = EvaluateRoundedBoxDistance(BubPos, float2(Rad * 0.43, Rad * 0.33), Rad * 0.14);
            // Smooth bottom-left speech tail
            float2 TailPos  = LocalPos - float2(-Rad * 0.18, Rad * 0.28);
            float  TailSeg  = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.15, Rad * 0.20), float2(-Rad * 0.25, Rad * 0.40)) - Rad * 0.065;
            float  BubbleD  = min(BodyD, TailSeg);

            float CarveD = 1.0e4;
            if (ParamA < 0.5)
            {
                float PlusH = EvaluateSegmentDistance(BubPos, float2(-Rad * 0.15, 0.0), float2(Rad * 0.15, 0.0)) - Rad * 0.046;
                float PlusV = EvaluateSegmentDistance(BubPos, float2(0.0, -Rad * 0.15), float2(0.0, Rad * 0.15)) - Rad * 0.046;
                CarveD      = min(PlusH, PlusV);
            }
            else
            {
                float W1 = EvaluateSegmentDistance(BubPos, float2(-Rad * 0.16, -Rad * 0.09), float2(-Rad * 0.16, Rad * 0.09)) - Rad * 0.036;
                float W2 = EvaluateSegmentDistance(BubPos, float2( 0.0,        -Rad * 0.16), float2( 0.0,        Rad * 0.16)) - Rad * 0.036;
                float W3 = EvaluateSegmentDistance(BubPos, float2( Rad * 0.16, -Rad * 0.11), float2( Rad * 0.16, Rad * 0.11)) - Rad * 0.036;
                CarveD   = min(min(W1, W2), W3);
            }

            float FinalBubD = max(BubbleD, -CarveD);
            float BubMask   = saturate(0.5 - FinalBubD / AaPx);
            Col             = lerp(Col, float3(0.98, 0.99, 1.00), BubMask);
            ResolvedRgba    = float4(Col, OuterMask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 5u)
        {
            // Crimson Sensor Lens + Overlapping White '!' Warning Triangle (Image 3 top-right)
            float OuterD    = length(LocalPos) - Rad * 0.96;
            float InnerD    = length(LocalPos) - Rad * 0.81;
            float OuterMask = saturate(0.5 - OuterD / AaPx);
            float InnerMask = saturate(0.5 - InnerD / AaPx);

            float3 RingCol  = float3(0.98, 0.18, 0.18);
            float3 CoreCol  = lerp(float3(0.28, 0.07, 0.08), float3(0.11, 0.03, 0.04), saturate(length(LocalPos) / (Rad * 0.81)));
            float3 Col      = lerp(RingCol, CoreCol, InnerMask);

            // Warning triangle at bottom-right
            float2 TriPos   = LocalPos - float2(Rad * 0.24, Rad * 0.24);
            float  TriD     = EvaluateEquilateralTriangleUpDistance(TriPos, Rad * 0.27) - Rad * 0.048;

            // Concentric sensor camera at upper-left, masked around triangle moat
            float2 CamPos   = LocalPos - float2(-Rad * 0.10, -Rad * 0.08);
            float  CamLen   = length(CamPos);
            float  LensRing = abs(CamLen - Rad * 0.31) - Rad * 0.052;
            float  LensCore = CamLen - Rad * 0.135;
            float  StemD    = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.10, Rad * 0.23), float2(-Rad * 0.10, Rad * 0.39)) - Rad * 0.042;
            float  FootD    = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.28, Rad * 0.39), float2(Rad * 0.06, Rad * 0.39)) - Rad * 0.042;
            float  SensorD  = max(min(min(LensRing, LensCore), min(StemD, FootD)), -(TriD - Rad * 0.065));
            Col             = lerp(Col, float3(0.76, 0.78, 0.82), saturate(0.5 - SensorD / AaPx));

            // Carve '!' inside white triangle
            float BangStem  = EvaluateSegmentDistance(TriPos, float2(0.0, -Rad * 0.11), float2(0.0, Rad * 0.04)) - Rad * 0.028;
            float BangDot   = length(TriPos - float2(0.0, Rad * 0.125)) - Rad * 0.030;
            float FinalTriD = max(TriD, -min(BangStem, BangDot));
            Col             = lerp(Col, float3(0.99, 0.99, 1.00), saturate(0.5 - FinalTriD / AaPx));
            ResolvedRgba    = float4(Col, OuterMask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 6u)
        {
            // Planar Two-Tone Faceted Golden Lightning Bolt + Zero-Edge Radial Radiance (Image 4 bottom-right)
            float2 NormP    = LocalPos / Rad;
            float  PolyD    = EvaluateLightningPolygonDistance(NormP) * Rad - Rad * 0.022;
            float  Mask     = saturate(0.5 - PolyD / AaPx);
            float  EdgeFade = smoothstep(0.98, 0.35, length(NormP));
            float  Radiance = exp(-length(NormP - float2(0.04, 0.08)) * 2.1) * 0.38 * EdgeFade;

            // Two-facet split matching Image 4: smoky warm-bronze upper triangle + luminous golden-amber lower sweep
            float  FacetSplit = saturate((NormP.y + NormP.x * 0.18 + 0.02) * 14.0);
            float3 UpperFacet = float3(0.46, 0.34, 0.23);
            float3 LowerFacet = lerp(float3(1.00, 0.72, 0.20), float3(0.95, 0.48, 0.08), saturate((NormP.y + 0.1) * 0.95));
            float3 BoltCol    = lerp(UpperFacet, LowerFacet, FacetSplit);

            float  OutAlpha   = saturate(max(Mask, Radiance));
            float3 OutCol     = lerp(float3(0.95, 0.56, 0.14), BoltCol, Mask);
            ResolvedRgba      = float4(OutCol, OutAlpha * Entry.PrimaryRgba.a);
        }
        else if (Variant == 7u)
        {
            // Sloped Tapered Rounded-Trapezoid Risk Wedge (Image 4 Fatigue/Traction Risk bar)
            float LeftHalfH  = max(2.0, ParamA);
            float RightHalfH = max(2.0, ParamB);
            float NormX      = saturate((LocalPos.x + HalfExtent.x) / max(2.0 * HalfExtent.x, 1.0));
            float CurHalfH   = lerp(LeftHalfH, RightHalfH, NormX);
            float CornerR    = min(min(LeftHalfH, RightHalfH) * 0.55, 5.5);
            // Bottom-aligned sloped top edge: shift center downward for shorter left end
            float MaxHalfH   = max(LeftHalfH, RightHalfH);
            float ShiftY     = MaxHalfH - CurHalfH;
            float2 AdjP      = float2(abs(LocalPos.x) - (HalfExtent.x - CornerR), abs(LocalPos.y - ShiftY) - (CurHalfH - CornerR));
            float  TrapD     = length(max(AdjP, float2(0.0, 0.0))) + min(max(AdjP.x, AdjP.y), 0.0) - CornerR;
            float  Mask      = saturate(0.5 - TrapD / AaPx);
            float3 Col       = lerp(Entry.PrimaryRgba.rgb, Entry.SecondaryRgba.rgb, NormX);
            ResolvedRgba     = float4(Col, Mask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 8u)
        {
            // Bento Pill Track: ParamB < 0.5 => Diagonal-hatched violet zone + ring marker; ParamB >= 0.5 => Cyan-Emerald gradient bar
            float CornerR   = HalfExtent.y;
            float TrackD    = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerR);
            float TrackMask = saturate(0.5 - TrackD / AaPx);
            float NormX     = saturate((LocalPos.x + HalfExtent.x) / max(2.0 * HalfExtent.x, 1.0));
            float Fill01    = clamp(ParamA, 0.04, 0.96);
            float3 Col      = float3(0.165, 0.165, 0.205);

            if (ParamB < 0.5)
            {
                float ZoneMask  = smoothstep(0.44, 0.46, NormX) * (1.0 - smoothstep(0.93, 0.95, NormX));
                float Stripe    = smoothstep(0.15, 0.55, sin((LocalPos.x + LocalPos.y) * 1.15));
                Col             = lerp(Col, float3(0.32, 0.27, 0.46), ZoneMask * Stripe * 0.85);
                float2 KnobPos  = float2(lerp(-HalfExtent.x + CornerR, HalfExtent.x - CornerR, Fill01), 0.0);
                float  KnobDist = length(LocalPos - KnobPos);
                float  Halo     = exp(-KnobDist * 0.22) * 0.55;
                float  RingM    = saturate(0.5 - (abs(KnobDist - CornerR * 0.68) - 1.6) / AaPx);
                float  CoreM    = saturate(0.5 - (KnobDist - CornerR * 0.42) / AaPx);
                Col            += float3(0.58, 0.46, 0.95) * Halo;
                Col             = lerp(Col, float3(0.12, 0.11, 0.16), CoreM);
                Col             = lerp(Col, float3(0.95, 0.92, 1.00), RingM);
            }
            else
            {
                float FillHalfW = max(CornerR, HalfExtent.x * Fill01);
                float2 FillPos  = LocalPos - float2(-HalfExtent.x + FillHalfW, 0.0);
                float  FillD    = EvaluateRoundedBoxDistance(FillPos, float2(FillHalfW, HalfExtent.y), CornerR);
                float  FillMask = saturate(0.5 - FillD / AaPx);
                float  GradT    = saturate(NormX / max(Fill01, 0.05));
                float3 GradCol  = (GradT < 0.5)
                    ? lerp(float3(0.16, 0.64, 0.98), float3(0.18, 0.86, 0.78), GradT * 2.0)
                    : lerp(float3(0.18, 0.86, 0.78), float3(0.34, 0.92, 0.62), (GradT - 0.5) * 2.0);
                Col             = lerp(Col, GradCol, FillMask);
            }
            ResolvedRgba = float4(Col, TrackMask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 9u)
        {
            // 3 Delicate Sinusoidal Heat-Wave Filaments ('SSS' under 20 deg / 91 deg in Image 1 row 2 col 2)
            float2 NormP = LocalPos / Rad;
            float  MinD  = 1.0e4;
            if (abs(NormP.y) <= 0.78)
            {
                for (int K = -1; K <= 1; ++K)
                {
                    float WaveX = float(K) * 0.42 + sin(NormP.y * 4.2 + 0.4) * 0.11;
                    float Dx    = abs(NormP.x - WaveX) * Rad / 1.12;
                    MinD        = min(MinD, Dx - Rad * 0.075);
                }
            }
            else
            {
                float CapY = clamp(NormP.y, -0.78, 0.78);
                for (int K = -1; K <= 1; ++K)
                {
                    float WaveX = float(K) * 0.42 + sin(CapY * 4.2 + 0.4) * 0.11;
                    MinD        = min(MinD, length(LocalPos - float2(WaveX, CapY) * Rad) - Rad * 0.075);
                }
            }
            ResolvedRgba = float4(Entry.PrimaryRgba.rgb, saturate(0.5 - MinD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 10u)
        {
            // Mini Speedometer Dial Icon (Image 4 Reaction Time prefix icon)
            float RingD   = abs(length(LocalPos) - Rad * 0.78) - Rad * 0.11;
            float NeedleD = EvaluateSegmentDistance(LocalPos, float2(0.0, Rad * 0.08), float2(-Rad * 0.42, -Rad * 0.36)) - Rad * 0.10;
            float PivotD    = length(LocalPos - float2(0.0, Rad * 0.08)) - Rad * 0.16;
            float Mask    = saturate(0.5 - min(min(RingD, NeedleD), PivotD) / AaPx);
            ResolvedRgba  = float4(Entry.PrimaryRgba.rgb, Mask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 11u)
        {
            // Teal Quatrefoil Recovery Diamond Emblem (Image 4 Recovery prefix icon)
            float2 RotP   = float2(LocalPos.x + LocalPos.y, LocalPos.y - LocalPos.x) * 0.70710678;
            float  DiamD  = abs(EvaluateRoundedBoxDistance(RotP, float2(Rad * 0.56, Rad * 0.56), Rad * 0.18)) - Rad * 0.095;
            float  CoreD  = length(LocalPos) - Rad * 0.17;
            float  NodeL  = length(abs(LocalPos) - float2(Rad * 0.72, 0.0)) - Rad * 0.10;
            float  NodeV  = length(abs(LocalPos) - float2(0.0, Rad * 0.72)) - Rad * 0.10;
            float  Mask   = saturate(0.5 - min(min(DiamD, CoreD), min(NodeL, NodeV)) / AaPx);
            ResolvedRgba  = float4(Entry.PrimaryRgba.rgb, Mask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 12u)
        {
            // Amber Vector Aircraft / GT Telemetry Silhouette (Image 3 top-center compass centerpiece)
            float2 P      = LocalPos;
            float  FuseD  = EvaluateSegmentDistance(P, float2(0.0, -Rad * 0.68), float2(0.0, Rad * 0.62)) - Rad * 0.11;
            float  WingL  = EvaluateSegmentDistance(P, float2(0.0, -Rad * 0.12), float2(-Rad * 0.64, Rad * 0.20)) - Rad * 0.085;
            float  WingR  = EvaluateSegmentDistance(P, float2(0.0, -Rad * 0.12), float2( Rad * 0.64, Rad * 0.20)) - Rad * 0.085;
            float  TailL  = EvaluateSegmentDistance(P, float2(0.0,  Rad * 0.46), float2(-Rad * 0.30, Rad * 0.64)) - Rad * 0.075;
            float  TailR  = EvaluateSegmentDistance(P, float2(0.0,  Rad * 0.46), float2( Rad * 0.30, Rad * 0.64)) - Rad * 0.075;
            float  ShapeD = min(FuseD, min(min(WingL, WingR), min(TailL, TailR)));
            float  StrokeD= abs(ShapeD) - Rad * 0.038;
            float  Mask   = (ParamA > 0.5) ? saturate(0.5 - ShapeD / AaPx) : saturate(0.5 - StrokeD / AaPx);
            ResolvedRgba  = float4(Entry.PrimaryRgba.rgb, Mask * Entry.PrimaryRgba.a);
        }
        else if (Variant == 13u)
        {
            // Bottom-Dock Minimalist 'Home' Pentagon House Outline + Threshold Bar (Image 4 dock col 1)
            float RoofL = EvaluateSegmentDistance(LocalPos, float2(0.0, -Rad * 0.72), float2(-Rad * 0.68, -Rad * 0.12)) - Rad * 0.068;
            float RoofR = EvaluateSegmentDistance(LocalPos, float2(0.0, -Rad * 0.72), float2( Rad * 0.68, -Rad * 0.12)) - Rad * 0.068;
            float WallL = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.68, -Rad * 0.12), float2(-Rad * 0.68, Rad * 0.68)) - Rad * 0.068;
            float WallR = EvaluateSegmentDistance(LocalPos, float2( Rad * 0.68, -Rad * 0.12), float2( Rad * 0.68, Rad * 0.68)) - Rad * 0.068;
            float Base  = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.68, Rad * 0.68), float2( Rad * 0.68, Rad * 0.68)) - Rad * 0.068;
            float Sill  = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.24, Rad * 0.40), float2( Rad * 0.24, Rad * 0.40)) - Rad * 0.068;
            float MinD  = min(min(min(RoofL, RoofR), min(WallL, WallR)), min(Base, Sill));
            ResolvedRgba= float4(Entry.PrimaryRgba.rgb, saturate(0.5 - MinD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 14u)
        {
            // Bottom-Dock 'Stats' Solid Squircle with 3 Carved Equalizer Bars (Image 4 dock col 2)
            float BoxD  = EvaluateRoundedBoxDistance(LocalPos, float2(Rad * 0.74, Rad * 0.74), Rad * 0.28);
            float B1    = EvaluateSegmentDistance(LocalPos, float2(-Rad * 0.30,  Rad * 0.04), float2(-Rad * 0.30, Rad * 0.34)) - Rad * 0.072;
            float B2    = EvaluateSegmentDistance(LocalPos, float2( 0.0,        -Rad * 0.28), float2( 0.0,        Rad * 0.34)) - Rad * 0.072;
            float B3    = EvaluateSegmentDistance(LocalPos, float2( Rad * 0.30, -Rad * 0.08), float2( Rad * 0.30, Rad * 0.34)) - Rad * 0.072;
            float FinalD= max(BoxD, -min(min(B1, B2), B3));
            ResolvedRgba= float4(Entry.PrimaryRgba.rgb, saturate(0.5 - FinalD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 15u)
        {
            // Bottom-Dock Glowing 3D Purple-Violet-Coral Pill Orb + White Crescent Moon (Image 4 dock col 3)
            float2 PillHalf = HalfExtent * 0.80;
            float  PillR    = PillHalf.y;
            float  PillD    = EvaluateRoundedBoxDistance(LocalPos, PillHalf, PillR);
            float  PillMask = saturate(0.5 - PillD / AaPx);

            float  OuterRadiance = exp(-max(0.0, PillD) * 0.16) * 0.48;
            float2 NormP      = LocalPos / max(PillHalf, float2(1.0, 1.0));
            float3 TopLilac   = float3(0.68, 0.52, 1.00);
            float3 MidViolet  = float3(0.48, 0.26, 0.96);
            float3 BotCoral   = float3(0.94, 0.44, 0.56);
            float3 OrbCol     = (NormP.y < 0.15)
                ? lerp(TopLilac, MidViolet, saturate((NormP.y + 1.0) / 1.15))
                : lerp(MidViolet, BotCoral, saturate((NormP.y - 0.15) / 0.85));
            float  RimSpec    = saturate(1.0 - abs(PillD + 1.0) / 1.5) * lerp(0.55, 0.18, saturate(NormP.y * 0.5 + 0.5));
            OrbCol           += float3(0.85, 0.78, 1.00) * RimSpec;

            // Crisp crescent moon at center
            float MoonOuter = length(LocalPos - float2(-PillR * 0.04, 0.0)) - PillR * 0.38;
            float MoonCut   = length(LocalPos - float2( PillR * 0.16, -PillR * 0.12)) - PillR * 0.33;
            float MoonMask  = saturate(0.5 - max(MoonOuter, -MoonCut) / AaPx);
            OrbCol          = lerp(OrbCol, float3(1.0, 1.0, 1.0), MoonMask);

            float3 RadianceCol = lerp(float3(0.55, 0.32, 0.98), float3(0.96, 0.46, 0.42), saturate(NormP.y * 0.5 + 0.5));
            float  OutAlpha = saturate(max(PillMask, OuterRadiance));
            ResolvedRgba    = float4(lerp(RadianceCol, OrbCol, PillMask), OutAlpha * Entry.PrimaryRgba.a);
        }
        else if (Variant == 16u)
        {
            // Bottom-Dock Minimalist 'Profile / Driver' Circle + Head & Shoulders Outline (Image 4 dock col 4)
            float OuterRing = abs(length(LocalPos) - Rad * 0.74) - Rad * 0.062;
            float HeadRing  = abs(length(LocalPos - float2(0.0, -Rad * 0.16)) - Rad * 0.21) - Rad * 0.058;
            float Shoulders = abs(length(LocalPos - float2(0.0,  Rad * 0.68)) - Rad * 0.46) - Rad * 0.058;
            Shoulders       = max(Shoulders, length(LocalPos) - Rad * 0.74);
            float MinD      = min(min(OuterRing, HeadRing), Shoulders);
            ResolvedRgba    = float4(Entry.PrimaryRgba.rgb, saturate(0.5 - MinD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 17u)
        {
            // 5G / V2X Symmetric Concentric Signal Waves (Image 2 row 2 col 2: center cyan dot + 4 left/right capsule arcs)
            float  DotD     = length(LocalPos) - Rad * 0.095;
            float3 Col      = Entry.PrimaryRgba.rgb;
            float  OutAlpha = saturate(0.5 - DotD / AaPx);

            float2 AbsP     = abs(LocalPos);
            float  PixR     = length(LocalPos);
            float  AngFromX = atan2(AbsP.y, max(AbsP.x, 1.0e-4));
            for (int K = 1; K <= 4; ++K)
            {
                float WaveR    = Rad * (0.22 * float(K));
                float MaxAng   = 0.54 + 0.045 * float(K);
                float ArcDist  = (AngFromX <= MaxAng)
                    ? abs(PixR - WaveR)
                    : length(AbsP - float2(cos(MaxAng), sin(MaxAng)) * WaveR);
                float ArcMask  = saturate(0.5 - (ArcDist - Rad * 0.056) / AaPx);
                float Fade     = lerp(1.0, 0.32, float(K - 1) / 3.0);
                OutAlpha       = max(OutAlpha, ArcMask * Fade);
            }
            ResolvedRgba = float4(Col, OutAlpha * Entry.PrimaryRgba.a);
        }
        else if (Variant == 18u)
        {
            // Driver Biometric Heart-Rate Complication: ParamA < 0.5 => warm crimson radial glow dial; ParamA >= 0.5 => analytic outlined heart
            if (ParamA < 0.5)
            {
                float DialD = length(LocalPos) - Rad * 0.96;
                float2 GlowOffset = (LocalPos - float2(0.0, Rad * 0.34)) / max(Rad, 1.0);
                float  GlowT      = exp(-dot(GlowOffset, GlowOffset) * 1.65);
                float3 BaseDark   = float3(0.028, 0.020, 0.024);
                float3 WarmHeart  = float3(0.38,  0.068, 0.074);
                float3 Col        = lerp(BaseDark, WarmHeart, GlowT);
                ResolvedRgba      = float4(Col, saturate(0.5 - DialD / AaPx) * GlowT * Entry.PrimaryRgba.a);
            }
            else
            {
                float ScaleR = Rad * 1.28;
                float2 P     = float2(abs(LocalPos.x) / ScaleR, -LocalPos.y / ScaleR + 0.50);
                float HeartD = 0.0;
                if (P.y + P.x > 1.0)
                {
                    float2 Dp = P - float2(0.25, 0.75);
                    HeartD = (sqrt(dot(Dp, Dp)) - 0.35355339) * ScaleR;
                }
                else
                {
                    float2 Dp1 = P - float2(0.0, 1.0);
                    float  M   = 0.5 * max(P.x + P.y, 0.0);
                    float2 Dp2 = P - float2(M, M);
                    float  Pol = (P.x - P.y >= 0.0) ? 1.0 : -1.0;
                    HeartD = sqrt(min(dot(Dp1, Dp1), dot(Dp2, Dp2))) * Pol * ScaleR;
                }
                float StrokeD = abs(HeartD + Rad * 0.04) - Rad * 0.088;
                ResolvedRgba  = float4(Entry.PrimaryRgba.rgb, saturate(0.5 - StrokeD / AaPx) * Entry.PrimaryRgba.a);
            }
        }
        else if (Variant == 19u)
        {
            // Electric-Violet Outer Ring + Dark Moat + Swept Sector Pie Timer (R2C3)
            float OuterRingD = abs(length(LocalPos) - Rad * 0.94) - Rad * 0.032;
            float DiscD      = length(LocalPos) - Rad * 0.84;
            float CwAng      = atan2(LocalPos.x, -LocalPos.y);
            if (CwAng < 0.0) CwAng += 6.283185307;
            float SweepRad   = clamp(ParamA, 0.05, 0.98) * 6.283185307;

            float Seg0     = EvaluateSegmentDistance(LocalPos, float2(0.0, 0.0), float2(0.0, -Rad * 0.84));
            float Seg1     = EvaluateSegmentDistance(LocalPos, float2(0.0, 0.0), float2(sin(SweepRad), -cos(SweepRad)) * (Rad * 0.84));
            float EdgeDist = min(Seg0, Seg1);
            float SectorSd = max(DiscD, (CwAng <= SweepRad) ? -EdgeDist : EdgeDist);

            float3 Col      = float3(0.055, 0.034, 0.110);
            float  AngT     = saturate(CwAng / max(SweepRad, 0.01));
            float  RadT     = saturate(length(LocalPos) / max(Rad * 0.84, 1.0));
            float3 PieCol   = lerp(float3(0.70, 0.54, 1.00), float3(0.35, 0.19, 0.72), saturate(AngT * 0.72 + RadT * 0.28));
            float  EdgeLine = saturate(1.2 - Seg0) * step(LocalPos.y, 0.0) * 0.35;
            PieCol         += float3(0.28, 0.22, 0.40) * EdgeLine;

            float DiscMask  = saturate(0.5 - DiscD / AaPx);
            float PieMask   = saturate(0.5 - SectorSd / AaPx);
            float RingMask  = saturate(0.5 - OuterRingD / AaPx);
            Col             = lerp(Col, PieCol, PieMask);
            Col             = lerp(Col, float3(0.62, 0.38, 0.99), RingMask);
            float OutAlpha  = saturate(max(DiscMask, RingMask));
            ResolvedRgba    = float4(Col, OutAlpha * Entry.PrimaryRgba.a);
        }
        else if (Variant == 20u)
        {
            // Smooth 3-Stop Cyan -> Lilac -> Hot Coral-Rose Open C-Arc + Indicator Bead (R2C4: 10 C deg)
            float StartA = 2.4783675; // +142 deg
            float SweepA = 4.4680429; // +256 deg
            float InR    = Rad * 0.74;
            float OutR   = Rad * 0.94;
            float Prog   = 0.0;
            float ArcSd  = EvaluateSweptArcDistance(LocalPos, InR, OutR, StartA, SweepA, 1.0, Prog);

            float3 Stop0 = float3(0.20, 0.84, 0.97);
            float3 Stop1 = float3(0.74, 0.52, 0.88);
            float3 Stop2 = float3(0.98, 0.18, 0.35);
            float3 Col   = (Prog < 0.5) ? lerp(Stop0, Stop1, Prog * 2.0) : lerp(Stop1, Stop2, (Prog - 0.5) * 2.0);

            // Signature cyan indicator bead near 8 o'clock separated by dark collar
            float  MeanR  = 0.5 * (InR + OutR);
            float  HalfW  = 0.5 * (OutR - InR);
            float  DotAng = StartA + SweepA * clamp(ParamA, 0.04, 0.94);
            float2 DotPos = float2(cos(DotAng), sin(DotAng)) * MeanR;
            float  DotD   = length(LocalPos - DotPos);
            float  CollarD= DotD - (HalfW + 2.4);
            float  BeadD  = DotD - (HalfW * 0.92);
            float  Carved = max(ArcSd, -CollarD);
            float  FinalSd= min(Carved, BeadD);
            float  BeadM  = saturate(0.5 - BeadD / AaPx);
            Col           = lerp(Col, Stop0, BeadM * 0.65);
            ResolvedRgba  = float4(Col, saturate(0.5 - FinalSd / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 21u)
        {
            // Isometric 3D White Faceted Cube with Carved Y-Seams & Top Tape Stripe (R3C1)
            float  CubeR = Rad * 0.78;
            float  Apoth = CubeR * 0.8660254;
            float2 Q     = abs(LocalPos);
            float  HexD  = max(Q.x - Apoth, Q.x * 0.5 + Q.y * 0.8660254 - Apoth);

            float SeamW  = Rad * 0.055;
            float SeamB  = EvaluateSegmentDistance(LocalPos, float2(0.0, 0.0), float2(0.0, CubeR)) - SeamW;
            float SeamL  = EvaluateSegmentDistance(LocalPos, float2(0.0, 0.0), float2(-Apoth, -0.5 * CubeR)) - SeamW;
            float SeamR  = EvaluateSegmentDistance(LocalPos, float2(0.0, 0.0), float2( Apoth, -0.5 * CubeR)) - SeamW;
            float TapeT  = EvaluateSegmentDistance(LocalPos, float2(-0.48 * Apoth, -0.74 * CubeR), float2(0.48 * Apoth, -0.24 * CubeR)) - SeamW * 0.88;
            float TapeDrop = EvaluateSegmentDistance(LocalPos, float2(0.48 * Apoth, -0.24 * CubeR), float2(0.48 * Apoth, 0.02 * CubeR)) - SeamW * 0.85;
            float Seams  = min(min(SeamB, min(SeamL, SeamR)), min(TapeT, TapeDrop));
            float FinalD = max(HexD, -Seams);

            bool  TopFace = (LocalPos.y < -abs(LocalPos.x) * 0.57735);
            float3 Col    = TopFace ? float3(0.99, 0.99, 1.00) : ((LocalPos.x < 0.0) ? float3(0.94, 0.95, 0.99) : float3(0.85, 0.87, 0.93));
            ResolvedRgba  = float4(Col, saturate(0.5 - FinalD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 22u)
        {
            // Golden-Amber Horizon Half-Vessel (ParamA < 0.5) or Solid Person Silhouette (ParamA >= 0.5) (R3C2)
            if (ParamA < 0.5)
            {
                float CircD  = length(LocalPos - float2(0.0, -Rad * 0.04)) - Rad * 0.86;
                float BoxD   = EvaluateRoundedBoxDistance(LocalPos - float2(0.0, Rad * 0.38), float2(Rad * 0.88, Rad * 0.50), Rad * 0.22);
                float BowlD  = max(CircD, BoxD);
                float LipD   = EvaluateRoundedBoxDistance(LocalPos - float2(0.0, -Rad * 0.21), float2(Rad * 0.62, Rad * 0.028), Rad * 0.028);

                float  BowlM = saturate(0.5 - BowlD / AaPx);
                float  LipM  = saturate(0.5 - LipD / AaPx) * (1.0 - BowlM);
                float  GradY = saturate((LocalPos.y + Rad * 0.12) / max(Rad * 0.95, 1.0));
                float3 BowlC = lerp(float3(0.99, 0.66, 0.13), float3(0.86, 0.49, 0.04), GradY);
                float3 Col   = lerp(float3(0.56, 0.36, 0.08), BowlC, BowlM);
                ResolvedRgba = float4(Col, saturate(BowlM + LipM * 0.85) * Entry.PrimaryRgba.a);
            }
            else
            {
                float HeadD  = length(LocalPos - float2(0.0, -Rad * 0.34)) - Rad * 0.25;
                float BodyC  = length(LocalPos - float2(0.0,  Rad * 0.54)) - Rad * 0.52;
                float BodyB  = LocalPos.y - Rad * 0.52;
                float BodyD  = max(BodyC, BodyB);
                float MinD   = min(HeadD, BodyD);
                ResolvedRgba = float4(Entry.PrimaryRgba.rgb, saturate(0.5 - MinD / AaPx) * Entry.PrimaryRgba.a);
            }
        }
        else if (Variant == 23u)
        {
            // Dynamic Ice-Cyan & White Downhill Skier Silhouette (R3C3)
            float2 P      = LocalPos;
            float  Ski1   = EvaluateSegmentDistance(P, float2(-Rad * 0.62, -Rad * 0.08), float2(Rad * 0.20, Rad * 0.74)) - Rad * 0.045;
            float  Ski2   = EvaluateSegmentDistance(P, float2(-Rad * 0.72,  Rad * 0.06), float2(Rad * 0.08, Rad * 0.84)) - Rad * 0.042;
            float  Pole   = EvaluateSegmentDistance(P, float2( Rad * 0.46, -Rad * 0.14), float2(Rad * 0.46, Rad * 0.54)) - Rad * 0.038;
            float  Torso  = EvaluateSegmentDistance(P, float2(-Rad * 0.10, -Rad * 0.30), float2(Rad * 0.22, -Rad * 0.16)) - Rad * 0.095;
            float  Leg    = EvaluateSegmentDistance(P, float2(-Rad * 0.06, -Rad * 0.20), float2(-Rad * 0.18, Rad * 0.24)) - Rad * 0.075;
            float  Calf   = EvaluateSegmentDistance(P, float2(-Rad * 0.18,  Rad * 0.24), float2(Rad * 0.02, Rad * 0.46)) - Rad * 0.068;
            float  Arm    = EvaluateSegmentDistance(P, float2( Rad * 0.12, -Rad * 0.24), float2(Rad * 0.46, -Rad * 0.14)) - Rad * 0.055;
            float  Scarf  = EvaluateSegmentDistance(P, float2(-Rad * 0.10, -Rad * 0.32), float2(-Rad * 0.44, -Rad * 0.34)) - Rad * 0.050;
            float  Head   = length(P - float2(Rad * 0.24, -Rad * 0.44)) - Rad * 0.125;

            float  EquipD = min(min(Ski1, Ski2), Pole);
            float  BodyD  = min(min(min(Torso, Leg), min(Calf, Arm)), min(Scarf, Head));
            float  EquipM = saturate(0.5 - EquipD / AaPx);
            float  BodyM  = saturate(0.5 - BodyD / AaPx);
            float3 Col    = lerp(float3(0.36, 0.86, 0.98), float3(0.92, 0.98, 1.00), BodyM);
            ResolvedRgba  = float4(Col, saturate(max(EquipM, BodyM)) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 24u)
        {
            // Crimson 3D Perspective Wireframe Hemisphere Bowl + Luminous Red Plasma Core (R3C4: 18%)
            float2 RimOrigin = float2(0.0, -Rad * 0.04);
            float2 RelP      = LocalPos - RimOrigin;
            float  Rx        = Rad * 0.84;
            float  RyTop     = Rad * 0.15;

            // Radial plasma core hovering at rim center
            float2 GlowNorm  = (LocalPos - float2(0.0, -Rad * 0.10)) / float2(Rad * 0.44, Rad * 0.34);
            float  EdgeFade  = smoothstep(0.98, 0.32, length(LocalPos) / max(Rad, 1.0));
            float  CoreGlow  = exp(-dot(GlowNorm, GlowNorm) * 1.15) * EdgeFade;

            // Bowl silhouette & nested latitude ellipses
            float  SphereD   = length(RelP) - Rx;
            float  InBowl    = saturate(0.5 - max(SphereD, -RelP.y - RyTop * 0.2) / AaPx);
            float  OuterArc  = saturate(0.5 - (abs(SphereD) - Rad * 0.032) / AaPx) * step(0.0, RelP.y);

            float  TopEllip  = abs(length(RelP / float2(Rx, RyTop)) - 1.0) * RyTop * 1.35 - Rad * 0.030;
            float  TopRimM   = saturate(0.5 - TopEllip / AaPx);

            float  Lat1Ellip = abs(length(RelP / float2(Rx * 0.96, Rx * 0.46)) - 1.0) * (Rx * 0.46) - Rad * 0.024;
            float  Lat2Ellip = abs(length(RelP / float2(Rx * 0.88, Rx * 0.72)) - 1.0) * (Rx * 0.72) - Rad * 0.024;
            float  LatM      = max(saturate(0.5 - Lat1Ellip / AaPx), saturate(0.5 - Lat2Ellip / AaPx)) * step(0.0, RelP.y) * InBowl;

            float3 Col       = float3(0.24, 0.03, 0.06) * InBowl;
            Col             += lerp(float3(0.68, 0.10, 0.18), float3(1.00, 0.38, 0.48), CoreGlow) * CoreGlow * 0.92;
            float3 WireTint  = (RelP.y >= 0.0) ? float3(0.86, 0.22, 0.28) : float3(0.52, 0.12, 0.16);
            float  WireM     = max(TopRimM, max(OuterArc * 0.85, LatM * 0.65));
            Col              = lerp(Col, WireTint + float3(0.14, 0.12, 0.12) * CoreGlow, WireM);
            float  OutAlpha  = saturate(max(max(InBowl * 0.78, WireM), CoreGlow * 0.90));
            ResolvedRgba     = float4(Col, OutAlpha * Entry.PrimaryRgba.a);
        }
        else if (Variant == 25u)
        {
            // Smooth Rounded Golden-Yellow Warning Triangle with Carved Black '!' (R4C1: 90dB)
            float2 TriP   = LocalPos - float2(0.0, Rad * 0.22);
            float  TriD   = EvaluateEquilateralTriangleUpDistance(TriP, Rad * 0.68) - Rad * 0.13;
            float  StemD  = EvaluateSegmentDistance(TriP, float2(0.0, -Rad * 0.30), float2(0.0, Rad * 0.06)) - Rad * 0.068;
            float  DotD   = length(TriP - float2(0.0, Rad * 0.26)) - Rad * 0.074;
            float  FinalD = max(TriD, -min(StemD, DotD));
            ResolvedRgba  = float4(Entry.PrimaryRgba.rgb, saturate(0.5 - FinalD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 26u)
        {
            // Solid Emerald Circle Plaque with Carved Directional Up-Arrow (R4C4: 36% H)
            float CircD  = length(LocalPos) - Rad * 0.86;
            float StemD  = EvaluateSegmentDistance(LocalPos, float2(0.0, -Rad * 0.42), float2(0.0, Rad * 0.44)) - Rad * 0.105;
            float WingL  = EvaluateSegmentDistance(LocalPos, float2(0.0, -Rad * 0.44), float2(-Rad * 0.36, -Rad * 0.06)) - Rad * 0.105;
            float WingR  = EvaluateSegmentDistance(LocalPos, float2(0.0, -Rad * 0.44), float2( Rad * 0.36, -Rad * 0.06)) - Rad * 0.105;
            float FinalD = max(CircD, -min(StemD, min(WingL, WingR)));
            ResolvedRgba = float4(Entry.PrimaryRgba.rgb, saturate(0.5 - FinalD / AaPx) * Entry.PrimaryRgba.a);
        }
        else if (Variant == 27u)
        {
            // Cropped Right-Side Liquid-Wave Lightning Charge Card (EVEREST 85% & 52% Charged)
            float  CornerR  = (ParamC > 0.5) ? ParamC : (min(HalfExtent.x, HalfExtent.y) * 0.24);
            float  CardSd   = EvaluateRoundedBoxDistance(LocalPos, HalfExtent, CornerR);
            float  CardMask = saturate(0.5 - CardSd / AaPx);
            if (CardMask > 0.0)
            {
                float3 Col      = Entry.SecondaryRgba.rgb;
                if (Entry.SecondaryRgba.a > 0.5)
                {
                    float GridStep = max(HalfExtent.y * 0.38, 12.0);
                    float GridLine = abs(frac((LocalPos.y + HalfExtent.y) / GridStep + 0.5) - 0.5) * GridStep;
                    Col           += float3(0.025, 0.028, 0.030) * saturate(1.1 - GridLine);
                }

                float Charge01 = clamp(ParamA, 0.04, 0.98);
                float WaveBase = lerp(0.68, -0.66, Charge01) * HalfExtent.y;
                float WaveY    = WaveBase + sin(LocalPos.x / max(HalfExtent.x * 0.28, 1.0) + ParamB) * (HalfExtent.y * 0.088);
                float BoltSd   = EvaluateCroppedLightningBoltDistance(LocalPos, HalfExtent);
                float BoltMask = saturate(0.5 - BoltSd / AaPx);
                float LiqMask  = saturate(0.5 - (WaveY - LocalPos.y) / max(AaPx * 1.1, 1.0));

                float3 DarkBolt = float3(0.25, 0.26, 0.28) * (0.92 + 0.08 * saturate(-LocalPos.y / max(HalfExtent.y, 1.0)));
                float3 LitBolt  = Entry.PrimaryRgba.rgb;
                float  Crest    = exp(-abs(LocalPos.y - WaveY) / max(HalfExtent.y * 0.035, 1.0));
                LitBolt         = lerp(LitBolt, min(LitBolt + float3(0.20, 0.20, 0.18), float3(1.0, 1.0, 1.0)), Crest * 0.42);
                float3 BoltCol  = lerp(DarkBolt, LitBolt, LiqMask);

                float  ChargeZone = smoothstep(WaveY - HalfExtent.y * 0.14, WaveY + HalfExtent.y * 0.22, LocalPos.y);
                float  Ambient    = exp(-max(BoltSd, 0.0) / max(HalfExtent.x * 0.22, 1.0)) * ChargeZone * 0.28;
                Col              += Entry.PrimaryRgba.rgb * Ambient * (1.0 - BoltMask);
                Col               = lerp(Col, BoltCol, BoltMask);

                float RimMask = saturate(0.5 - (abs(CardSd + 0.75) - 0.75) / AaPx);
                Col          += float3(0.08, 0.09, 0.10) * RimMask * 0.55;
                ResolvedRgba  = float4(Col, CardMask * Entry.PrimaryRgba.a);
            }
        }
        else if (Variant == 28u)
        {
            // Analytical ISO Automotive Informational Telltale with Radial Neon Radiance
            uint   PictogramKind = uint(clamp(round(ParamB), 0.0, 24.0));
            float  ScalePx       = max(Rad * 0.62, 1.0);
            float2 NormPos       = LocalPos / ScalePx;
            float  SdPx          = EvaluateTelltalePictogramDistance(PictogramKind, NormPos, ParamC) * ScalePx;
            float  CoreMask      = saturate(0.5 - SdPx / AaPx);
            float  GlowIntensity = clamp(ParamA, 0.0, 1.30);
            float  QuadAtten     = smoothstep(0.98, 0.34, length(LocalPos) / max(Rad, 1.0));
            float  HaloAlpha     = exp(-max(SdPx, 0.0) / max(Rad * 0.25, 1.0)) * 0.70 * GlowIntensity * QuadAtten;
            float3 CoreCol       = lerp(Entry.PrimaryRgba.rgb, float3(1.0, 0.98, 0.94), CoreMask * saturate(GlowIntensity) * 0.30);
            float  FinalAlpha    = saturate(max(CoreMask, HaloAlpha)) * Entry.PrimaryRgba.a;
            ResolvedRgba         = float4(CoreCol, FinalAlpha);
        }
    }

    ResolvedRgba.a *= ScissorWeight;
    return ResolvedRgba;
}
