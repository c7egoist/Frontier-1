/*============================================================================================================================================
                                                    WORLDVIEWPORTRADIOMETRICCOMPUTE.SLANG
============================================================================================================================================*/
// 🧩 6-Engine Unified GPU Compute Shader:
// 0=MatCap, 1=OpenPbrDirect, 2=RealTimeGiGtxLowEnd, 3=RealTimeGiHighEnd, 4=PathTracerGameRealtime, 5=PathTracerSceneFinalRender

#define FRONTIER_ATMOSPHERE_EMBEDDED 1
#include "../Shared/ShaderMathConstants.slang"
#include "TinyBvh8Traversal.slang"
[[vk::binding(20, 0)]] StructuredBuffer<uint> PlanetaryCloudNoise;
#include "../Atmosphere/SkyViewTransmittanceCompute.slang"
#include "../Atmosphere/VolumetricCloudCompute.slang"
#include "../Atmosphere/VolumetricFogCompute.slang"
#include "../Atmosphere/CelestialDiscStarCompute.slang"
#include "../Atmosphere/LensFlareCompute.slang"
[[vk::binding(21, 0)]] StructuredBuffer<GpuRawCatalogStar> RawCatalogStars;

struct GpuAreaQuadLight
{
    float4 CenterHalfWidth; // xyz = CenterWorld, w = HalfWidthMeters
    float4 RightHalfHeight; // xyz = RightTangent, w = HalfHeightMeters
    float4 UpTwoSided;      // xyz = UpBitangent, w = TwoSidedRadiance (1.0 / 0.0)
    float4 RadiancePacked;  // xyz = EmittedRadiance, w = Pad
};

struct GpuGlassSphere
{
    float4 CenterRadiusPacked; // xyz = CenterWorld, w = RadiusMeters
    float4 OpticsSlotPacked;   // x = DielectricIOR, y = AbbeDispersion, z = MaterialSlot, w = Roughness
};

struct GpuCockpitDisplaySurface
{
    float4 OriginGain; // xyz = World bottom-left corner, w = LuminanceGain
    float4 RightWidth; // xyz = Unit U-axis, w = WidthMeters
    float4 UpHeight;   // xyz = Unit V-axis, w = HeightMeters
    uint4  AtlasMeta;  // x = WidthPx, y = HeightPx, z = TexelOffset, w = Flags (bit0=Enabled, bit1=AdditiveOptical)
};

struct WorldViewportUniformBlock
{
    float4 CameraOriginTanX;         // xyz = CameraOrigin, w = TanHalfFovX
    float4 CameraRightTanY;          // xyz = CameraRight,  w = TanHalfFovY
    float4 CameraUpWidth;            // xyz = CameraUp,     w = ViewportWidth
    float4 CameraForwardHeight;      // xyz = CameraForward,w = ViewportHeight
    float4 SunDirConeTan;            // xyz = SunDirection, w = TanHalfSolarCone
    float4 SolarIrradiancePad;       // xyz = SolarIrradiance, w = Reserved
    float4 SkyRadianceBvhCount;      // xyz = SkyRadiance,  w = BvhEntryCount
    uint4  LightGlassMaterialDebug;  // x = AreaLightCount, y = GlassSphereCount, z = MaterialCount, w = DebugChannel
    uint4  EngineShadowReflPad;      // x = EngineMode (0..1), y = ShadowAlg (0..4), z = ReflSource (0..1), w = FrameIndex
    float4 SunCascadeCenterSpan;     // xyz = CenterWorld,  w = HalfSpanMeters
    float4 SunCascadeRightRes;       // xyz = LightRight,   w = ResolutionTexels
    float4 SunCascadeUpDepth;        // xyz = LightUp,      w = DepthExtentMeters
    float4 SunCascadeForwardPad;     // xyz = LightForward, w = Reserved
    float4 FineCascadeCenterSpan;    // xyz = FineCenter,   w = FineHalfSpanMeters
    float4 FineCascadeParams;        // x = FineRes, y = FineDepthExtent, z = CoarseOffsetTexels, w = Reserved
    uint4  DenoiseStepParams;        // x = StridePx, y = Flags (bit0=FinalComposite, bit1=SpatialDenoise), z = Reserved, w = FrameSequence
    GpuAreaQuadLight AreaLights[4];
    GpuGlassSphere   GlassSpheres[4];
    uint4                       AtmosphereMaskPad; // x = AtmosphereEnabled (0/1), y = SkyViewW, z = SkyViewH, w = FlagBits
    VolumetricCloudUniformBlock CloudParams;
    VolumetricFogUniformBlock   FogParams;
    CelestialFieldUniformBlock  CelestialParams;
    LensFlareUniformBlock       LensFlareParams;
    float4                      GlobalDistanceFineCenterSpan;     // xyz = FineCenterWorld,   w = FineHalfSpanMeters
    float4                      GlobalDistanceCoarseCenterSpan;   // xyz = CoarseCenterWorld, w = CoarseHalfSpanMeters
    uint4                       GlobalDistanceBakeControl;        // x = BakePhase, y = CascadeIdx, z = GdfReadyMask, w = XeGTAO (bit0 enable, bits 8..15 strength)
    int4                        GlobalDistanceFineToroidalCell;   // xyz = FineMinCellWorld,   w = Reserved
    int4                        GlobalDistanceCoarseToroidalCell; // xyz = CoarseMinCellWorld, w = Reserved
    uint4                       GlobalDistanceSlabBounds;         // xyz = (SlabMin | (SlabMax << 16)), w = SlabActiveFlag
    uint4                       SelectionOutlineSpan;             // x = FirstClusterOrd, y = ClusterCount, z = SdfShadowMarchSteps [16..96], w = Reserved
    float4                      SelectionOutlineColorWidth;       // xyz = LinearOutlineRGB, w = WidthPx
    float4                      PostProcessParams;                // x = ExposureGain, y = Saturation, z = Contrast, w = Vignette
    float4                      MotionBlurParams0;                // x = Enabled(0/1), y = ShutterScale*Intensity, z = SampleCount, w = MaxBlurRadiusPx
    float4                      MotionBlurParams1;                // x = VelocityOverrideU, y = VelocityOverrideV, z = Style(0=Cam,1=Dir,2=Radial), w = DirAngleOrSpin
    float4                      PrevCameraOriginTanX;             // xyz = PrevOrigin, w = PrevTanHalfFovX
    float4                      PrevCameraForwardValid;           // xyz = PrevForward, w = PrevValid(0/1)
    float4                      PrevCameraRightTanY;              // xyz = PrevRight, w = PrevTanHalfFovY
    float4                      PrevCameraUpPad;                  // xyz = PrevUp, w = Reserved
    GpuCockpitDisplaySurface    CockpitDisplays[4];               // [0]=HMI, [1]=Cluster, [2]=WindshieldHUD, [3]=OnScreenHUD
    uint4                       GiPortalCounts;                   // x=EmissiveClusters, y=BoneCapsules, z=Surfels, w=Portals|(ClipRanges<<8)
    uint4                       SurfelStepControl;                // x=SurfelPhase(0/1), y=EmissiveTris, z=GiFeatureFlags, w=Reserved
    float4                      GlobalDistanceCascadeCenterSpan[4]; // [c]: xyz = CenterWorld, w = HalfSpanMeters (4m, 12m, 36m, 128m)
    int4                        GlobalDistanceCascadeMinCell[4];    // [c]: xyz = MinCellWorld (8-voxel brick aligned), w = Reserved
};

struct GpuEmissiveTriangle80
{
    float4 VertexAPad;
    float4 VertexBPad;
    float4 VertexCPad;
    float4 UnitNormalPad;
    float4 LinearRadiance;
};

struct GpuEmissiveCluster64
{
    float4 CenterRadius;
    float4 MeanNormalSphere;
    float4 MeanRadianceArea;
    uint4  TriRangeMask;
};

struct GpuBoneCapsule32
{
    float4 JointStartRadius;
    float4 JointEndRadius;
};

struct GpuSurfel96
{
    float4 PositionRadius;
    float4 NormalArea;
    float4 DiffuseAlbedoPad;
    float4 DirectExitance;
    float4 BounceExitance;
    float4 EmissiveSelfPad;
};

struct GpuPortalPair544
{
    float4 EntryCenterHalfW;
    float4 EntryRightHalfH;
    float4 EntryUpRimThick;
    float4 EntryNormalRegion;
    float4 EntryRimColorShape;

    float4 ExitCenterPolySides;
    float4 ExitRightVertCount;
    float4 ExitUpMask;
    float4 ExitNormalRegion;
    float4 ExitRimColorPad;

    float4 EntrySkyUpper;
    float4 EntrySkyLower;
    float4 EntrySunDirPad;
    float4 EntrySunRadPad;
    float4 ExitSkyUpper;
    float4 ExitSkyLower;
    float4 ExitSunDirPad;
    float4 ExitSunRadPad;

    float4 CustomPolyVerts[16];
};

struct GpuClipPlaneRange32
{
    uint4  ClusterRangePad;
    float4 ClipPlaneWorld;
};

struct GpuWideTreeEntry128
{
    float4 BranchBoundsMinX;
    float4 BranchBoundsMaxX;
    float4 BranchBoundsMinY;
    float4 BranchBoundsMaxY;
    float4 BranchBoundsMinZ;
    float4 BranchBoundsMaxZ;
    uint4  BranchReference;
    uint4  BranchPrimitiveCount;
};

struct GpuShadedTriangle96
{
    float4 Corner0Pad;
    float4 Edge01Pad;
    float4 Edge02Pad;
    float4 Normal0Pad;
    float4 Normal1Pad;
    float4 Normal2Slot; // xyz = SmoothNormal2, w = float(MaterialSlot)
};

struct GpuWorldMaterial80
{
    float4 DiffuseAlbedoRoughness; // xyz = EffectiveDiffuseAlbedo, w = DiffuseRoughness
    float4 SpecParams;             // x = SpecRoughness, y = Metalness, z = DielectricIOR, w = Anisotropy
    float4 EdgeTintCoatWeight;     // xyz = EdgeTintF82, w = CoatWeight
    float4 CoatRoughnessOptics;    // x = CoatRoughness, y = TransmissionWeight, z = AbbeDispersion, w = Pad
    float4 EmissiveRadiancePad;    // xyz = Planckian Blackbody Emissive RGB, w = Pad
};

struct GpuPhotometricLamp64
{
    float4 PositionRange;      // xyz = PositionWorld, w = RangeMeters
    float4 BeamAxisRadius;     // xyz = BeamAxis,      w = RadiusMeters
    float4 ZeroAzimuthProfile; // xyz = ZeroAzimuth,   w = float(ProfileOrdinal)
    float4 PeakIntensityPad;   // xyz = PeakIntensity, w = Reserved
};

struct GpuDynamicLocalSdfInstance144
{
    float4 WorldToLocalRow0;     // xyz = R^T row 0 / scale, w = -dot(row0, T)
    float4 WorldToLocalRow1;     // xyz = R^T row 1 / scale, w = -dot(row1, T)
    float4 WorldToLocalRow2;     // xyz = R^T row 2 / scale, w = -dot(row2, T)
    float4 LocalToWorldNormRow0; // xyz = R row 0,           w = UniformWorldScale
    float4 LocalToWorldNormRow1; // xyz = R row 1,           w = VoxelSpacing.z
    float4 LocalToWorldNormRow2; // xyz = R row 2,           w = Reserved
    float4 LocalMinPad;          // xyz = LocalMin,          w = VoxelSpacing.x
    float4 LocalMaxPad;          // xyz = LocalMax / HalfExt,w = VoxelSpacing.y
    uint4  ResolutionOffset;     // x = ResX|(ResY<<16), y = ResZ|(ShapeCode<<16), z = VoxelFloatOffset, w = MaterialSlot|(Active<<16)
};

[[vk::binding(0,  0)]] ConstantBuffer<WorldViewportUniformBlock>     WorldUniforms;
[[vk::binding(1,  0)]] StructuredBuffer<GpuWideTreeEntry128>         SceneBvhEntries;
[[vk::binding(2,  0)]] StructuredBuffer<GpuShadedTriangle96>         SceneTriangles;
[[vk::binding(3,  0)]] StructuredBuffer<GpuWorldMaterial80>          MaterialEntries;
[[vk::binding(4,  0)]] RWStructuredBuffer<uint>                      OutDisplayRgba8;
[[vk::binding(5,  0)]] RWStructuredBuffer<float>                     SolarShadowDepthBuffer;
[[vk::binding(6,  0)]] RWStructuredBuffer<float4>                    AccumulationHdrBuffer;
[[vk::binding(7,  0)]] StructuredBuffer<float4>                      AtmosphericSkyViewLut;
[[vk::binding(8,  0)]] StructuredBuffer<uint>                        LunarSurfaceAtlasTexels;
[[vk::binding(9,  0)]] StructuredBuffer<uint>                        BakedLensFlareAtlasTexels;
[[vk::binding(10, 0)]] RWStructuredBuffer<float4>                    GBufPosMask;
[[vk::binding(11, 0)]] RWStructuredBuffer<float4>                    GBufNormAo;
[[vk::binding(12, 0)]] RWStructuredBuffer<float4>                    GBufDirectBase;
[[vk::binding(13, 0)]] RWStructuredBuffer<float4>                    GBufSunContrib;
[[vk::binding(14, 0)]] RWStructuredBuffer<float4>                    GBufAlbedo;
[[vk::binding(15, 0)]] RWStructuredBuffer<float4>                    PingShadowAo;
[[vk::binding(16, 0)]] RWStructuredBuffer<float4>                    PongShadowAo;
[[vk::binding(17, 0)]] RWStructuredBuffer<float4>                    CloudRadiometricBuffer;
[[vk::binding(18, 0)]] StructuredBuffer<GpuProjectedStar>            ProjectedCatalogStars;
[[vk::binding(19, 0)]] StructuredBuffer<uint>                        StellarTileBins;
[[vk::binding(22, 0)]] StructuredBuffer<float>                       PhotometricProfileTables;
[[vk::binding(23, 0)]] StructuredBuffer<GpuPhotometricLamp64>        PhotometricLampEntries;
[[vk::binding(24, 0)]] RWStructuredBuffer<float>                     GlobalDistanceFieldBuffer;
[[vk::binding(25, 0)]] RWStructuredBuffer<uint2>                     GlobalRadiosityFieldBuffer;
[[vk::binding(26, 0)]] RWStructuredBuffer<float4>                    PingIndirectIrradiance;
[[vk::binding(27, 0)]] RWStructuredBuffer<float4>                    PongIndirectIrradiance;
[[vk::binding(28, 0)]] RWStructuredBuffer<uint2>                     GlobalSurfaceShellBuffer;
[[vk::binding(29, 0)]] StructuredBuffer<float>                       LocalAssetSdfVoxelBuffer;
[[vk::binding(30, 0)]] StructuredBuffer<GpuDynamicLocalSdfInstance144> DynamicLocalSdfInstanceBuffer;
[[vk::binding(31, 0)]] StructuredBuffer<uint>                        ActiveClusterBitmask;
[[vk::binding(32, 0)]] Sampler3D<float>                              GdfFineTex3D;
[[vk::binding(33, 0)]] Sampler3D<float>                              GdfCoarseTex3D;
[[vk::binding(34, 0)]] Sampler3D<float4>                             RadiosityMip0Tex3D;
[[vk::binding(35, 0)]] Sampler3D<float4>                             RadiosityCoarseTex3D;
[[vk::image_format("r16f")]]    [[vk::binding(36, 0)]] RWTexture3D<float>  GdfBakeTargetImg3D;
[[vk::image_format("rgba16f")]] [[vk::binding(37, 0)]] RWTexture3D<float4> RadiosityBakeDstImg3D;
[[vk::image_format("r32ui")]]   [[vk::binding(38, 0)]] RWTexture2D<uint>   PrimaryVisImg2D;
[[vk::binding(39, 0)]] StructuredBuffer<uint>                    CockpitDisplayAtlasRgba8;
[[vk::binding(40, 0)]] StructuredBuffer<GpuEmissiveTriangle80>   EmissiveTriangleBuffer;
[[vk::binding(41, 0)]] StructuredBuffer<GpuEmissiveCluster64>    EmissiveClusterBuffer;
[[vk::binding(42, 0)]] StructuredBuffer<GpuBoneCapsule32>        DeformingBoneCapsuleBuffer;
[[vk::binding(43, 0)]] RWStructuredBuffer<GpuSurfel96>           SurfelRadiosityBuffer;
[[vk::binding(44, 0)]] StructuredBuffer<GpuPortalPair544>        PortalPairBuffer;
[[vk::binding(45, 0)]] StructuredBuffer<GpuClipPlaneRange32>     ClipInstanceRangeBuffer;
[[vk::binding(46, 0)]] RWStructuredBuffer<float4>                PingDirectDiffuse;
[[vk::binding(47, 0)]] RWStructuredBuffer<float4>                PongDirectDiffuse;
[[vk::binding(48, 0)]] Sampler3D<float>                          GdfCascade2Tex3D;
[[vk::binding(49, 0)]] Sampler3D<float>                          GdfCascade3Tex3D;
[[vk::binding(50, 0)]] Sampler3D<float>                          GdfBrickMin0Tex3D;
[[vk::binding(51, 0)]] Sampler3D<float>                          GdfBrickMin1Tex3D;
struct GpuCascade0BrickBucket144
{
    uint4 PackedHeader; // x=PackedCoord, y=CulledInstCnt(<=16), z=CulledCapCnt(<=16), w=Reserved
    uint  InstanceIndices[16];
    uint  CapsuleIndices[16];
};

[[vk::binding(52, 0)]] Sampler3D<float>                          GdfBrickMin2Tex3D;
[[vk::binding(53, 0)]] Sampler3D<float>                          GdfBrickMin3Tex3D;
[[vk::binding(54, 0)]] StructuredBuffer<GpuCascade0BrickBucket144> Cascade0BrickBuckets;
[[vk::binding(55, 0)]] Sampler2D<float>                          PrimaryVisDepthTex2D;
[[vk::binding(56, 0)]] StructuredBuffer<float4>                  CwbvhNodes;
[[vk::binding(57, 0)]] StructuredBuffer<float4>                  CwbvhTris;
[[vk::binding(58, 0)]] StructuredBuffer<GpuCwbvhTriShading64>    CwbvhTriShading;
[[vk::binding(59, 0)]] StructuredBuffer<GpuCwbvhTlasNode32>      CwbvhTlasNodes;
[[vk::binding(60, 0)]] StructuredBuffer<GpuCwbvhTlasInstance128> CwbvhTlasInstances;
[[vk::binding(61, 0)]] StructuredBuffer<uint>                    CwbvhTlasPrimIndices;

struct GpuClusterTriAttrib32
{
    uint PackedNormal0;   // SNORM16x2 octahedral local normal 0
    uint PackedNormal1;   // SNORM16x2 octahedral local normal 1
    uint PackedNormal2;   // SNORM16x2 octahedral local normal 2
    uint PackedMetaMat;   // bits 0..15 = MaterialSlot (0 = inherit instance), bits 16..23 = SeamEdgeMask
    uint PackedUv0;       // f16x2(UV0.u, UV0.v)
    uint PackedUv1;       // f16x2(UV1.u, UV1.v)
    uint PackedUv2;       // f16x2(UV2.u, UV2.v)
    uint SourceFaceIndex; // Originating PolygonNetwork face index
};

struct GpuClusterHeader128
{
    float4 SphereCenterRadius;
    float4 BoundsMinTriStart;
    float4 BoundsMaxMeta;
    float4 NormalConeSinCutoff;
    float4 SelfLodSphere;
    float4 CoarserLodSphere;
    float4 ErrorsAndGroups;
    uint4  PoolOffsets;
};

struct GpuClusterInstance128
{
    float4 LocalToWorldRow0;
    float4 LocalToWorldRow1;
    float4 LocalToWorldRow2;
    float4 NormalToWorldRow0;
    float4 NormalToWorldRow1;
    float4 NormalToWorldRow2;
    uint4  ClusterSpanMeta;
    float4 PrevTranslationPad;
};

[[vk::binding(62, 0)]] StructuredBuffer<float4>                  ClusterVertexPool;
[[vk::binding(63, 0)]] StructuredBuffer<uint>                    ClusterIndexPool;
[[vk::binding(64, 0)]] StructuredBuffer<GpuClusterTriAttrib32>   ClusterTriAttribPool;
[[vk::binding(65, 0)]] StructuredBuffer<GpuClusterHeader128>     ClusterHeaderPool;
[[vk::binding(66, 0)]] StructuredBuffer<GpuClusterInstance128>   ClusterInstanceTable;
[[vk::binding(67, 0)]] StructuredBuffer<uint4>                   VisibleClusterDrawTable;
[[vk::binding(68, 0)]] StructuredBuffer<float4>                  PrevTemporalIndirect; // xyz = PrevAccumIndirectRgb, w = PrevHistoryLen
[[vk::binding(69, 0)]] RWStructuredBuffer<float4>                CurrTemporalIndirect; // xyz = CurrAccumIndirectRgb, w = CurrHistoryLen
[[vk::binding(70, 0)]] StructuredBuffer<float4>                  PrevTemporalMoments;  // x = MeanLum, y = MeanLumSq, z = asfloat(PackOctN), w = LinearCamDist
[[vk::binding(71, 0)]] RWStructuredBuffer<float4>                CurrTemporalMoments;  // x = MeanLum, y = MeanLumSq, z = asfloat(PackOctN), w = LinearCamDist

float4 UnpackCockpitAtlasTexelLinear(uint PackedRgba8)
{
    float R = float(PackedRgba8 & 0xFFu) * (1.0 / 255.0);
    float G = float((PackedRgba8 >> 8u) & 0xFFu) * (1.0 / 255.0);
    float B = float((PackedRgba8 >> 16u) & 0xFFu) * (1.0 / 255.0);
    float A = float((PackedRgba8 >> 24u) & 0xFFu) * (1.0 / 255.0);
    return float4(pow(max(R, 0.0), 2.2), pow(max(G, 0.0), 2.2), pow(max(B, 0.0), 2.2), A);
}

float4 SampleCockpitAtlasBilinear(uint WidthPx, uint HeightPx, uint TexelOffset, float2 Uv)
{
    if (WidthPx == 0u || HeightPx == 0u)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float2 ClampedUv = saturate(Uv);
    float  Fx = ClampedUv.x * float(WidthPx - 1u);
    float  Fy = ClampedUv.y * float(HeightPx - 1u);
    uint   X0 = uint(floor(Fx));
    uint   Y0 = uint(floor(Fy));
    uint   X1 = min(X0 + 1u, WidthPx - 1u);
    uint   Y1 = min(Y0 + 1u, HeightPx - 1u);
    float  Tx = Fx - float(X0);
    float  Ty = Fy - float(Y0);

    float4 C00 = UnpackCockpitAtlasTexelLinear(CockpitDisplayAtlasRgba8[TexelOffset + Y0 * WidthPx + X0]);
    float4 C10 = UnpackCockpitAtlasTexelLinear(CockpitDisplayAtlasRgba8[TexelOffset + Y0 * WidthPx + X1]);
    float4 C01 = UnpackCockpitAtlasTexelLinear(CockpitDisplayAtlasRgba8[TexelOffset + Y1 * WidthPx + X0]);
    float4 C11 = UnpackCockpitAtlasTexelLinear(CockpitDisplayAtlasRgba8[TexelOffset + Y1 * WidthPx + X1]);
    return lerp(lerp(C00, C10, Tx), lerp(C01, C11, Tx), Ty);
}

float3 EvaluateCockpitDisplayEmission(uint DisplaySlot, float3 HitPosWorld)
{
    if (DisplaySlot == 0u || DisplaySlot > 2u)
    {
        return float3(0.0, 0.0, 0.0);
    }
    GpuCockpitDisplaySurface Disp = WorldUniforms.CockpitDisplays[DisplaySlot - 1u];
    if ((Disp.AtlasMeta.w & 1u) == 0u)
    {
        return float3(0.0, 0.0, 0.0);
    }
    float3 Rel = HitPosWorld - Disp.OriginGain.xyz;
    float  U   = dot(Rel, Disp.RightWidth.xyz) / max(1.0e-3, Disp.RightWidth.w);
    float  V   = dot(Rel, Disp.UpHeight.xyz) / max(1.0e-3, Disp.UpHeight.w);
    if (U < -0.02 || U > 1.02 || V < -0.02 || V > 1.02)
    {
        return float3(0.0, 0.0, 0.0);
    }
    float4 Sampled = SampleCockpitAtlasBilinear(Disp.AtlasMeta.x, Disp.AtlasMeta.y, Disp.AtlasMeta.z, float2(U, 1.0 - V));
    return Sampled.xyz * max(0.1, Disp.OriginGain.w);
}

float4 EvaluateOpticalWindshieldHud(float3 RayOrigin, float3 RayDir, float MaxHitDist)
{
    GpuCockpitDisplaySurface Disp = WorldUniforms.CockpitDisplays[2u];
    if ((Disp.AtlasMeta.w & 1u) == 0u)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float3 PlaneN = normalize(cross(Disp.RightWidth.xyz, Disp.UpHeight.xyz));
    float  Denom  = dot(RayDir, PlaneN);
    if (abs(Denom) < 1.0e-4)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float T = dot(Disp.OriginGain.xyz - RayOrigin, PlaneN) / Denom;
    if (T <= 0.04 || T >= MaxHitDist)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float3 HitPos = RayOrigin + RayDir * T;
    float3 Rel    = HitPos - Disp.OriginGain.xyz;
    float  U      = dot(Rel, Disp.RightWidth.xyz) / max(1.0e-3, Disp.RightWidth.w);
    float  V      = dot(Rel, Disp.UpHeight.xyz) / max(1.0e-3, Disp.UpHeight.w);
    if (U < 0.0 || U > 1.0 || V < 0.0 || V > 1.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float4 Sampled = SampleCockpitAtlasBilinear(Disp.AtlasMeta.x, Disp.AtlasMeta.y, Disp.AtlasMeta.z, float2(U, 1.0 - V));
    return float4(Sampled.xyz * Sampled.w * max(0.1, Disp.OriginGain.w), Sampled.w);
}

float3 CompositeOnScreenHudOverlay(float3 DisplayLinear, float2 PixelUv)
{
    GpuCockpitDisplaySurface Disp = WorldUniforms.CockpitDisplays[3u];
    if ((Disp.AtlasMeta.w & 1u) == 0u)
    {
        return DisplayLinear;
    }
    float4 Hud = SampleCockpitAtlasBilinear(Disp.AtlasMeta.x, Disp.AtlasMeta.y, Disp.AtlasMeta.z, PixelUv);
    if (Hud.w <= 1.0e-4)
    {
        return DisplayLinear;
    }
    return lerp(DisplayLinear, Hud.xyz, saturate(Hud.w));
}

bool QueryClusterBitActive(uint ClusterOrdinal)
{
    uint WordIdx = ClusterOrdinal >> 5u;
    uint BitMask = 1u << (ClusterOrdinal & 31u);
    return (ActiveClusterBitmask[WordIdx] & BitMask) != 0u;
}

static const uint  GdfGridRes       = 128u;
static const uint  RadiosityGridRes = 64u;
static const uint  RadMip0Off       = 0u;
static const uint  RadMip1Off       = 262144u; // + 64^3
static const uint  RadMip2Off       = 294912u; // + 32^3 (32,768)
static const uint  RadMip3Off       = 299008u; // + 16^3 (4,096) (+ 8^3 = 299,520 total)

struct RayHitReading
{
    bool   Hit;
    float  Distance;
    float3 Position;
    float3 ShadingNormal;
    float3 GeomNormal;
    uint   MaterialSlot;
    uint   LodLevel;        // Nanite pyramid level of the hit triangle
    uint   MaxLodLevel;     // Coarsest pyramid level of the hit asset
    uint   ClusterOrdinal;  // Global cluster ordinal
    uint   GroupOrdinal;    // Simplification group ordinal
    uint   TriangleOrdinal; // Global triangle ordinal
    uint   SeamEdgeMask;    // 3-bit mask of open/material/UV seam edges
    float  SelfErrorMeters; // World-space simplification error of producing group
    float  EdgeDistMeters;  // Analytical world distance to nearest triangle edge
    float  SeamDistMeters;  // Analytical world distance to nearest seam edge
    float2 SurfaceUv;       // Interpolated parameterized UV coordinate
};

uint PcgNext(inout uint SeedVal)
{
    SeedVal = SeedVal * 747796405u + 2891336453u;
    uint Word = ((SeedVal >> ((SeedVal >> 28u) + 4u)) ^ SeedVal) * 277803737u;
    return (Word >> 22u) ^ Word;
}

float PcgFloat01(inout uint SeedVal)
{
    return float(PcgNext(SeedVal) & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

uint QueryRawFrameSeq()
{
    return WorldUniforms.DenoiseStepParams.w & 0xFFFFu;
}

uint QueryTemporalFrameSeq()
{
    return (WorldUniforms.DenoiseStepParams.w >> 16u) & 1023u;
}

float2 PixelR2(uint2 PixelXY)
{
    uint   Tick = WorldUniforms.DenoiseStepParams.w & 63u;
    uint   Rng  = (PixelXY.x * 1973u + PixelXY.y * 9277u + Tick * 26699u + 911u) | 1u;
    float  U1   = PcgFloat01(Rng);
    float  U2   = PcgFloat01(Rng);
    return float2(U1, U2);
}

uint2 PackHalf4(float4 V)
{
    float4 Scaled = V * float4(2047.96875, 2047.96875, 2047.96875, 65535.0) + 0.5;
    uint4  Q      = uint4(clamp(Scaled, float4(0.0), float4(65535.0)));
    return uint2(Q.x | (Q.y << 16u), Q.z | (Q.w << 16u));
}

float4 UnpackHalf4(uint2 P)
{
    uint4 Q = uint4(P.x & 0xFFFFu, P.x >> 16u, P.y & 0xFFFFu, P.y >> 16u);
    return float4(Q) * float4(1.0 / 2047.96875, 1.0 / 2047.96875, 1.0 / 2047.96875, 1.0 / 65535.0);
}

uint PackOctNormal32(float3 N)
{
    float  InvL1 = 1.0 / max(1.0e-6, abs(N.x) + abs(N.y) + abs(N.z));
    float2 Oct   = N.xy * InvL1;
    if (N.z < 0.0)
    {
        float2 SignXY = select(Oct >= float2(0.0), float2(1.0), float2(-1.0));
        Oct = (float2(1.0) - abs(Oct.yx)) * SignXY;
    }
    int2 Quant = int2(clamp(round(Oct * 32767.0), float2(-32767.0), float2(32767.0)));
    return (uint(Quant.x) & 0xFFFFu) | ((uint(Quant.y) & 0xFFFFu) << 16u);
}

float3 UnpackOctNormal32(uint Packed)
{
    int  QX = int(Packed << 16u) >> 16;
    int  QY = int(Packed) >> 16;
    float2 F = clamp(float2(float(QX), float(QY)) / 32767.0, float2(-1.0), float2(1.0));
    float3 N = float3(F.x, F.y, 1.0 - abs(F.x) - abs(F.y));
    float  T = max(-N.z, 0.0);
    N.x += (N.x >= 0.0) ? -T : T;
    N.y += (N.y >= 0.0) ? -T : T;
    return normalize(N);
}

bool IsReflectionsEnabled()      { return (WorldUniforms.AtmosphereMaskPad.w & 2u) == 0u; }
bool IsRaytracingEnabled()       { return (WorldUniforms.AtmosphereMaskPad.w & 8u) == 0u; }
bool IsPrimaryVisBufferActive()    { return (WorldUniforms.AtmosphereMaskPad.w & (1u << 24u)) != 0u; }
bool IsHalfResIndirectActive()     { return (WorldUniforms.AtmosphereMaskPad.w & (1u << 25u)) != 0u; }
bool IsInstancedClusterVisActive() { return (WorldUniforms.AtmosphereMaskPad.w & (1u << 28u)) != 0u; }
bool IsTemporalSvgfActive()        { return (WorldUniforms.AtmosphereMaskPad.w & (1u << 29u)) != 0u; }

float3 EvaluateSkyDome(float3 Dir)
{
    if ((WorldUniforms.AtmosphereMaskPad.x & 1u) != 0u)
    {
        float PlanetRadiusM = max(500000.0, WorldUniforms.CelestialParams.SolarOpticsParams.w);
        float ObsAltM       = WorldUniforms.CelestialParams.SolarOpticsParams.z;
        return EvaluateSkyViewLutSample(
            AtmosphericSkyViewLut,
            WorldUniforms.AtmosphereMaskPad.y,
            WorldUniforms.AtmosphereMaskPad.z,
            Dir,
            PlanetRadiusM,
            ObsAltM);
    }
    float Up = saturate(Dir.z * 0.5 + 0.5);
    return WorldUniforms.SkyRadianceBvhCount.xyz * (0.65 + 0.70 * Up);
}

float4 SampleCloudBufferBilinear(float2 PixelUv, out float OutCloudTrans)
{
    uint CW = uint(WorldUniforms.CloudParams.CloudPassControl.x + 0.5);
    uint CH = uint(WorldUniforms.CloudParams.CloudPassControl.y + 0.5);
    if (CW == 0u || CH == 0u)
    {
        OutCloudTrans = 1.0;
        return float4(0.0, 0.0, 0.0, 1.0);
    }
    float FX = clamp(PixelUv.x * float(CW) - 0.5, 0.0, max(0.0, float(CW) - 1.0));
    float FY = clamp(PixelUv.y * float(CH) - 0.5, 0.0, max(0.0, float(CH) - 1.0));
    int   IX = int(floor(FX));
    int   IY = int(floor(FY));
    float TX = FX - float(IX);
    float TY = FY - float(IY);

    uint FullW = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    if (CW >= FullW || CW < 4u || CH < 4u)
    {
        uint X0 = uint(clamp(IX, 0, int(CW) - 1));
        uint Y0 = uint(clamp(IY, 0, int(CH) - 1));
        uint X1 = min(CW - 1u, X0 + 1u);
        uint Y1 = min(CH - 1u, Y0 + 1u);
        float4 C00 = CloudRadiometricBuffer[Y0 * CW + X0];
        float4 C10 = CloudRadiometricBuffer[Y0 * CW + X1];
        float4 C01 = CloudRadiometricBuffer[Y1 * CW + X0];
        float4 C11 = CloudRadiometricBuffer[Y1 * CW + X1];
        float4 Res = lerp(lerp(C00, C10, TX), lerp(C01, C11, TX), TY);
        OutCloudTrans = clamp(Res.w, 0.0, 1.0);
        return Res;
    }

    float OmX = 1.0 - TX;
    float TX2 = TX * TX;
    float TX3 = TX2 * TX;
    float WX[4] = {
        (OmX * OmX * OmX) * (1.0 / 6.0),
        (3.0 * TX3 - 6.0 * TX2 + 4.0) * (1.0 / 6.0),
        (-3.0 * TX3 + 3.0 * TX2 + 3.0 * TX + 1.0) * (1.0 / 6.0),
        TX3 * (1.0 / 6.0)
    };
    float OmY = 1.0 - TY;
    float TY2 = TY * TY;
    float TY3 = TY2 * TY;
    float WY[4] = {
        (OmY * OmY * OmY) * (1.0 / 6.0),
        (3.0 * TY3 - 6.0 * TY2 + 4.0) * (1.0 / 6.0),
        (-3.0 * TY3 + 3.0 * TY2 + 3.0 * TY + 1.0) * (1.0 / 6.0),
        TY3 * (1.0 / 6.0)
    };

    float4 Res = float4(0.0, 0.0, 0.0, 0.0);
    int MaxX = int(CW) - 1;
    int MaxY = int(CH) - 1;
    [loop]
    for (int DY = 0; DY < 4; ++DY)
    {
        uint SY = uint(clamp(IY + DY - 1, 0, MaxY));
        float4 Row = float4(0.0, 0.0, 0.0, 0.0);
        [loop]
        for (int DX = 0; DX < 4; ++DX)
        {
            uint SX = uint(clamp(IX + DX - 1, 0, MaxX));
            Row += CloudRadiometricBuffer[SY * CW + SX] * WX[DX];
        }
        Res += Row * WY[DY];
    }

    OutCloudTrans = clamp(Res.w, 0.0, 1.0);
    return max(float4(0.0, 0.0, 0.0, 0.0), Res);
}

float3 EvaluateLiveHemisphericalSkyAmbientGpu()
{
    if ((WorldUniforms.AtmosphereMaskPad.x & 1u) == 0u)
    {
        return max(float3(0.0), WorldUniforms.CloudParams.CloudSkyAmbient.xyz);
    }
    float3 SunDir   = normalize(WorldUniforms.SunDirConeTan.xyz);
    float2 SunHoriz = SunDir.xy;
    float  HNorm    = length(SunHoriz);
    float2 HDir     = (HNorm > 1.0e-4) ? (SunHoriz / HNorm) : float2(1.0, 0.0);

    float3 Overhead = EvaluateSkyDome(float3(0.0, 0.0, 1.0));
    float3 SunSide  = EvaluateSkyDome(normalize(float3(HDir.x, HDir.y, 0.08)));
    float3 OppSide  = EvaluateSkyDome(normalize(float3(-HDir.x, -HDir.y, 0.08)));
    return max(float3(0.0), Overhead * 0.40 + SunSide * 0.35 + OppSide * 0.25);
}

float3 EvaluateLowBandSkyGlowGpu(float3 RayDir)
{
    if ((WorldUniforms.AtmosphereMaskPad.x & 1u) == 0u)
    {
        return max(float3(0.0), WorldUniforms.CloudParams.CloudSkyAmbient.xyz);
    }
    float2 Horiz = RayDir.xy;
    float  HLen  = length(Horiz);
    float2 HDir  = (HLen > 1.0e-4) ? (Horiz / HLen) : float2(1.0, 0.0);
    return max(float3(0.0), EvaluateSkyDome(normalize(float3(HDir.x, HDir.y, 0.025))));
}

float3 EvaluateCloudDeckReflectionGpu(float3 RayDir, out float OutCloudTrans)
{
    OutCloudTrans = 1.0;
    VolumetricCloudUniformBlock C = WorldUniforms.CloudParams;
    if (C.SunAxisToggle.w < 0.5 || RayDir.z <= 0.015 || C.DeckGeometry.z <= 0.01 || C.DeckGeometry.w <= 0.01)
    {
        return float3(0.0, 0.0, 0.0);
    }
    float3 SkyAmb = EvaluateLiveHemisphericalSkyAmbientGpu();
    CloudSpecification Spec = BuildCloudSpecificationGpu(C, SkyAmb);
    Spec.Steps      = 16u;
    Spec.LightSteps = 3u;
    float  ObsAltM  = max(0.0, C.WindForceMeta.w);
    float3 Origin   = float3(C.OriginTimeVector.x, C.OriginTimeVector.y, Spec.RadiusM + ObsAltM + C.OriginTimeVector.z);
    CloudTransportIntegral Integral = TracePlanetaryClouds(Spec, Origin, RayDir, float2(0.5, 0.5), 60000.0);
    OutCloudTrans   = clamp(Integral.Transmittance, 0.0, 1.0);
    return max(float3(0.0), Integral.Radiance);
}

float OrbitalGlobeFbmGpu3(float3 P)
{
    float  Sum = 0.0;
    float  Amp = 0.52;
    float3 Q   = P;
    for (uint Oct = 0u; Oct < 5u; ++Oct)
    {
        Sum += Amp * CloudLatticeNoise(Q);
        Q = float3(
             0.80 * Q.x - 0.48 * Q.y + 0.36 * Q.z,
             0.48 * Q.x + 0.86 * Q.y + 0.16 * Q.z,
            -0.36 * Q.x + 0.04 * Q.y + 0.93 * Q.z) * 2.05 + float3(13.7, -7.3, 4.1);
        Amp *= 0.48;
    }
    return Sum;
}

[noinline]
float3 EvaluateOrbitalSpaceGpu(
    float3     RayOrigin,
    float3     RayDir,
    float3     SunDir,
    float2     PixelCoord,
    out bool   OutHitsPlanet,
    out float3 OutSpaceTrans)
{
    VolumetricCloudUniformBlock C = WorldUniforms.CloudParams;
    float PlanetR = max(500000.0, C.SolarIrradianceExt.w);
    float AtmoThk = max(20000.0, C.CloudAtmoStrengths.w > 100.0 ? C.CloudAtmoStrengths.w : 100000.0);
    float ObsAlt  = max(AtmoThk + 5000.0, C.WindForceMeta.w);
    float3 CamPos = float3(RayOrigin.x, RayOrigin.y, PlanetR + ObsAlt + RayOrigin.z);

    float GroundM = PlanetCloudGroundDistance(CamPos, RayDir, PlanetR);
    OutHitsPlanet = (GroundM < 1.0e8);

    uint DeckFormation = uint(C.FormationOptics.x + 0.5);
    CloudSpecification OrbSpec = BuildCloudSpecificationGpu(C, C.CloudSkyAmbient.xyz, (DeckFormation == 2u) ? 12u : DeckFormation);
    OrbSpec.Steps      = clamp(OrbSpec.Steps, 24u, 64u);
    OrbSpec.LightSteps = clamp(OrbSpec.LightSteps, 3u, 5u);

    CloudTransportIntegral Cloud = TracePlanetaryClouds(OrbSpec, CamPos, RayDir, PixelCoord, GroundM);
    CloudAirSegment Air = IntegrateCloudAir(OrbSpec, CamPos, RayDir, GroundM, 24u, false);

    float3 Behind = Air.Radiance;
    if (OutHitsPlanet)
    {
        float3 HitP = CamPos + RayDir * GroundM;
        float3 N    = normalize(HitP);
        float  NdotLRaw = dot(N, SunDir);
        float  SunM     = max(0.0, NdotLRaw);
        float  Cont     = OrbitalGlobeFbmGpu3(N * 3.1 + float3(4.1, -1.8, 0.9));
        float  PolarIce = smoothstep(0.83 + 0.06 * Cont, 0.92 + 0.06 * Cont, abs(N.z));
        float  LandMask = smoothstep(0.47, 0.515, Cont);
        float  Shelf    = smoothstep(0.415, 0.48, Cont) * (1.0 - LandMask);
        float  Moist    = OrbitalGlobeFbmGpu3(N * 7.5 + float3(-2.3, 5.1, 0.0));
        float  Elev     = saturate((Cont - 0.49) / 0.24);
        float3 LandCol  = lerp(float3(0.055, 0.145, 0.048), float3(0.350, 0.265, 0.165), saturate((Moist - 0.44) / 0.24)) * (0.85 + 0.35 * Elev);
        float3 OceanCol = float3(0.012 + 0.018 * Shelf, 0.042 + 0.058 * Shelf, 0.135 + 0.055 * Shelf);
        float3 Alb      = lerp(OceanCol, LandCol, LandMask);
        Alb             = lerp(Alb, float3(0.72, 0.76, 0.82), PolarIce);

        float3 HVec      = normalize(SunDir - RayDir);
        float  OceanSpec = (1.0 - LandMask) * (1.0 - PolarIce) * pow(max(0.0, dot(N, HVec)), 42.0) * 0.45 * (0.2 + 0.8 * SunM);
        float  TermWarm  = exp(-abs(NdotLRaw) * 14.0) * saturate((NdotLRaw + 0.08) / 0.16);
        float  SVBase    = 0.35 + 0.65 * saturate((NdotLRaw + 0.04) / 0.25);
        float3 SunVisC   = float3(SVBase * (1.0 + 0.65 * TermWarm), SVBase * (1.0 + 0.22 * TermWarm), SVBase * (1.0 - 0.10 * TermWarm));

        float FootprintM = max(1.0, GroundM * OrbSpec.PixelAngle);
        float CldShad    = (C.SunAxisToggle.w > 0.5)
            ? exp(-CloudSolarOpticalDepth(OrbSpec, HitP, 8u, FootprintM))
            : 1.0;
        float3 Surf = (Alb * SunM * CldShad + float3(OceanSpec)) * SunVisC * 0.28;

        float NightMask = saturate((-NdotLRaw - 0.04) / 0.14) * LandMask * (1.0 - PolarIce);
        if (NightMask > 0.01)
        {
            float City = saturate((OrbitalGlobeFbmGpu3(N * 16.0) - 0.60) / 0.12) * NightMask * (0.35 + 0.65 * CldShad);
            Surf += float3(City * 0.38, City * 0.22, City * 0.06);
        }
        Behind        = Air.Radiance + Air.Transmittance * Surf;
        OutSpaceTrans = float3(0.0, 0.0, 0.0);
    }
    else
    {
        OutSpaceTrans = Air.Transmittance * Cloud.Transmittance;
    }

    float3 Radiance = Behind * Cloud.Transmittance + CloudRadianceThroughAir(OrbSpec, CamPos, RayDir, Cloud, 16u);
    return max(float3(0.0, 0.0, 0.0), Radiance);
}

[noinline]
float3 EvaluateBackgroundSkyCloudsGpu(float3 RayDir, float2 PixelCoord)
{
    float2 SubPix    = PixelCoord + float2(0.5, 0.5);
    float2 VpDims    = max(float2(1.0, 1.0), float2(WorldUniforms.CameraUpWidth.w, WorldUniforms.CameraForwardHeight.w));
    float2 PrimUv    = SubPix / VpDims;
    float3 PrimDir   = normalize(WorldUniforms.CameraForwardHeight.xyz
                               + WorldUniforms.CameraRightTanY.xyz * ((PrimUv.x * 2.0 - 1.0) * WorldUniforms.CameraOriginTanX.w)
                               + WorldUniforms.CameraUpWidth.xyz   * ((1.0 - PrimUv.y * 2.0) * WorldUniforms.CameraRightTanY.w));
    bool   UseTiled  = (dot(normalize(RayDir), PrimDir) > 0.999);

    int AtmoFlags = int(round(max(0.0, WorldUniforms.CelestialParams.AtmoMediumPack.w)));
    bool IsOrbital = (AtmoFlags & 2) != 0;
    if (!IsOrbital && WorldUniforms.AtmosphereMaskPad.x == 0u)
    {
        return EvaluateSkyDome(RayDir);
    }

    float3 BaseSky    = float3(0.0, 0.0, 0.0);
    float3 SpaceTrans = float3(1.0, 1.0, 1.0);
    if (IsOrbital)
    {
        bool HitsPlanet = false;
        BaseSky = EvaluateOrbitalSpaceGpu(
            WorldUniforms.CameraOriginTanX.xyz, RayDir, normalize(WorldUniforms.SunDirConeTan.xyz), SubPix, HitsPlanet, SpaceTrans);
        if (HitsPlanet)
        {
            return BaseSky;
        }
    }
    else
    {
        BaseSky = EvaluateSkyDome(RayDir);
    }

    float3 CelestialRad = EvaluateCelestialBodiesUnifiedGpu(
        WorldUniforms.CelestialParams,
        AtmosphericSkyViewLut,
        WorldUniforms.CloudParams.CloudAtmoStrengths.w,
        LunarSurfaceAtlasTexels,
        ProjectedCatalogStars,
        StellarTileBins,
        RawCatalogStars,
        SubPix,
        RayDir,
        UseTiled);
    if (IsOrbital)
    {
        return BaseSky + CelestialRad * SpaceTrans;
    }

    float3 SkyRad = BaseSky;
    if (WorldUniforms.CloudParams.SunAxisToggle.w < 0.5)
    {
        return SkyRad + CelestialRad;
    }

    float  CloudTrans = 1.0;
    float3 CloudRad   = float3(0.0, 0.0, 0.0);
    uint   CW         = uint(WorldUniforms.CloudParams.CloudPassControl.x + 0.5);
    uint   CH         = uint(WorldUniforms.CloudParams.CloudPassControl.y + 0.5);
    float  FwdProj    = dot(RayDir, WorldUniforms.CameraForwardHeight.xyz);
    if (CW > 0u && CH > 0u && FwdProj > 0.05)
    {
        float NdcX = dot(RayDir, WorldUniforms.CameraRightTanY.xyz) / (FwdProj * max(1.0e-4, WorldUniforms.CameraOriginTanX.w));
        float NdcY = dot(RayDir, WorldUniforms.CameraUpWidth.xyz)   / (FwdProj * max(1.0e-4, WorldUniforms.CameraRightTanY.w));
        if (abs(NdcX) <= 1.001 && abs(NdcY) <= 1.001)
        {
            float2 Uv = float2(NdcX * 0.5 + 0.5, 0.5 - NdcY * 0.5);
            CloudRad  = SampleCloudBufferBilinear(Uv, CloudTrans).xyz;
            return (SkyRad + CelestialRad) * CloudTrans + CloudRad;
        }
    }

    CloudRad = EvaluateCloudDeckReflectionGpu(RayDir, CloudTrans);
    return (SkyRad + CelestialRad) * CloudTrans + CloudRad;
}

float EvaluateSolarCloudTransmittanceGpu(float3 WorldPos, float3 SunDir)
{
    if (WorldUniforms.AtmosphereMaskPad.x == 0u || SunDir.z <= 0.01)
    {
        return 1.0;
    }
    VolumetricCloudUniformBlock C = WorldUniforms.CloudParams;
    float Trans = 1.0;
    if (C.SunAxisToggle.w >= 0.5 && C.WindVectorOcclude.z >= 0.5)
    {
        CloudSpecification Spec = BuildCloudSpecificationGpu(C, C.CloudSkyAmbient.xyz);
        Spec.SunDirection       = SunDir;
        float  ObsAltM          = max(0.0, C.WindForceMeta.w);
        float3 PlanetP          = float3(WorldPos.x, WorldPos.y, Spec.RadiusM + ObsAltM + WorldPos.z);
        float  Tau              = CloudSolarOpticalDepth(Spec, PlanetP, 4u, 20.0);
        float  Strength         = saturate(C.WindVectorOcclude.w);
        Trans *= lerp(1.0, exp(-Tau), Strength);
    }

    uint VolCnt = min(8u, uint(C.FormationOptics.w + 0.5));
    if (VolCnt > 0u)
    {
        float  TimeSec = C.OriginTimeVector.w;
        float  SigA    = max(0.0, C.CloudPhaseAbsorbPowder.z);
        float3 InvSun  = 1.0 / select(abs(SunDir) > float3(1.0e-6), SunDir, float3(1.0e-6));
        for (uint VIdx = 0u; VIdx < VolCnt; ++VIdx)
        {
            GpuLocalCloudVolume Vol = C.LocalClouds[VIdx];
            if (Vol.DensityCovScaleSides.x <= 1.0e-4 || Vol.DensityCovScaleSides.y <= 1.0e-4) continue;
            float3 Center  = Vol.CenterShape.xyz;
            float3 HalfExt = Vol.HalfExtentYaw.xyz;
            float  MaxXY   = max(HalfExt.x, HalfExt.y) * 1.45;
            float3 T0      = (Center - float3(MaxXY, MaxXY, HalfExt.z) - WorldPos) * InvSun;
            float3 T1      = (Center + float3(MaxXY, MaxXY, HalfExt.z) - WorldPos) * InvSun;
            float  TEn     = max(0.0, max(min(T0.x, T1.x), max(min(T0.y, T1.y), min(T0.z, T1.z))));
            float  TEx     = min(max(T0.x, T1.x), min(max(T0.y, T1.y), max(T0.z, T1.z)));
            if (TEx > TEn)
            {
                float Dt = (TEx - TEn) * 0.25;
                float Od = 0.0;
                [loop]
                for (uint K = 0u; K < 4u; ++K)
                {
                    float  Hn = 0.5;
                    float3 SP = WorldPos + SunDir * (TEn + (float(K) + 0.5) * Dt);
                    Od += EvaluateSingleLocalCloudDensityGpu(Vol, SP, TimeSec, false, Hn) * (1.0 + SigA) * Dt;
                }
                Trans *= exp(-Od);
            }
        }
    }
    return clamp(Trans, 0.26, 1.0);
}

float EvaluateUnifiedLocalShadowGpu(
    VolumetricFogUniformBlock   Fog,
    VolumetricCloudUniformBlock Cloud,
    float3                      PointWorld,
    float3                      SunDir,
    float                       TimeSec,
    float                       StepScaleM)
{
    uint  FogCount   = min(8u, uint(Fog.FogMeta.x + 0.5));
    uint  CloudCount = min(8u, uint(Cloud.FormationOptics.w + 0.5));
    float Od         = 0.0;
    float St         = max(0.5, StepScaleM);

    [loop]
    for (uint K = 1u; K <= 4u; ++K)
    {
        float  FK     = float(K);
        float  D      = St * FK * FK * 0.14;
        float3 SP     = PointWorld + SunDir * D;
        float  RhoSum = 0.0;

        for (uint I = 0u; I < FogCount; ++I)
        {
            if (Fog.LocalFogs[I].DensityCovScaleSides.x <= 1.0e-4) continue;
            float Hn = 0.5;
            float R  = EvaluateSingleLocalFogDensityGpu(Fog, Fog.LocalFogs[I], SP, TimeSec, Hn);
            RhoSum  += R * (1.0 + max(0.0, Fog.LocalFogs[I].AbsorbShadowFalloffSteps.x));
        }
        for (uint J = 0u; J < CloudCount; ++J)
        {
            if (Cloud.LocalClouds[J].DensityCovScaleSides.x <= 1.0e-4) continue;
            float Hn = 0.5;
            float R  = EvaluateSingleLocalCloudDensityGpu(Cloud.LocalClouds[J], SP, TimeSec, false, Hn);
            RhoSum  += R * (1.0 + max(0.0, Cloud.CloudPhaseAbsorbPowder.z));
        }

        Od += RhoSum * D * 0.70;
        if (Od > 10.0) break;
    }

    return exp(-Od);
}

[noinline]
float4 EvaluateUnifiedLocalMediaGpu(
    float3 RayOrigin,
    float3 RayDir,
    float  MaxDistanceM,
    float3 SunDir,
    float3 SolarIrrad,
    float3 SkyAmbient,
    float3 LowBandGlow,
    float2 PixelCoord)
{
    VolumetricFogUniformBlock   Fog        = WorldUniforms.FogParams;
    VolumetricCloudUniformBlock Cloud      = WorldUniforms.CloudParams;
    uint                        FogCount   = min(8u, uint(Fog.FogMeta.x + 0.5));
    uint                        CloudCount = min(8u, uint(Cloud.FormationOptics.w + 0.5));
    if ((FogCount == 0u && CloudCount == 0u) || MaxDistanceM <= 0.05)
    {
        return float4(0.0, 0.0, 0.0, 1.0);
    }

    float3 InvD   = 1.0 / select(abs(RayDir) > float3(1.0e-6), RayDir, float3(1.0e-6));
    float  TMin   = 1.0e9;
    float  TMax   = 0.0;
    uint   Steps  = 24u;
    float  MaxRad = 4.0;

    for (uint I = 0u; I < FogCount; ++I)
    {
        GpuLocalFogVolume Vol = Fog.LocalFogs[I];
        if (Vol.DensityCovScaleSides.x <= 1.0e-4) continue;
        float3 Center = Vol.CenterShape.xyz;
        float3 HalfE  = Vol.HalfExtentYaw.xyz;
        float  MaxXY  = max(HalfE.x, HalfE.y) * 1.45;
        uint   ShapeI = uint(Vol.CenterShape.w + 0.5);
        float  MinZ   = (ShapeI == 7u) ? (0.14 * HalfE.z) : HalfE.z;
        float3 BMin   = Center - float3(MaxXY, MaxXY, MinZ);
        float3 BMax   = Center + float3(MaxXY, MaxXY, HalfE.z);
        float3 T0     = (BMin - RayOrigin) * InvD;
        float3 T1     = (BMax - RayOrigin) * InvD;
        float  TE     = max(0.05, max(min(T0.x, T1.x), max(min(T0.y, T1.y), min(T0.z, T1.z))));
        float  TX     = min(MaxDistanceM, min(max(T0.x, T1.x), min(max(T0.y, T1.y), max(T0.z, T1.z))));
        if (TX > TE)
        {
            TMin   = min(TMin, TE);
            TMax   = max(TMax, TX);
            Steps  = max(Steps, clamp(uint(Vol.AbsorbShadowFalloffSteps.w + 0.5), 16u, 48u));
            MaxRad = max(MaxRad, max(HalfE.x, max(HalfE.y, HalfE.z)));
        }
    }

    for (uint J = 0u; J < CloudCount; ++J)
    {
        GpuLocalCloudVolume Vol = Cloud.LocalClouds[J];
        if (Vol.DensityCovScaleSides.x <= 1.0e-4 || Vol.DensityCovScaleSides.y <= 1.0e-4) continue;
        float3 Center = Vol.CenterShape.xyz;
        float3 HalfE  = Vol.HalfExtentYaw.xyz;
        float  MaxXY  = max(HalfE.x, HalfE.y) * 1.45;
        uint   ShapeI = uint(Vol.CenterShape.w + 0.5);
        float  MinZ   = (ShapeI == 7u) ? (0.14 * HalfE.z) : HalfE.z;
        float3 BMin   = Center - float3(MaxXY, MaxXY, MinZ);
        float3 BMax   = Center + float3(MaxXY, MaxXY, HalfE.z);
        float3 T0     = (BMin - RayOrigin) * InvD;
        float3 T1     = (BMax - RayOrigin) * InvD;
        float  TE     = max(0.05, max(min(T0.x, T1.x), max(min(T0.y, T1.y), min(T0.z, T1.z))));
        float  TX     = min(MaxDistanceM, min(max(T0.x, T1.x), min(max(T0.y, T1.y), max(T0.z, T1.z))));
        if (TX > TE)
        {
            TMin   = min(TMin, TE);
            TMax   = max(TMax, TX);
            Steps  = max(Steps, clamp(uint(Vol.FormErosionAnisoSteps.w + 0.5), 16u, 48u));
            MaxRad = max(MaxRad, max(HalfE.x, max(HalfE.y, HalfE.z)));
        }
    }

    if (TMax <= TMin)
    {
        return float4(0.0, 0.0, 0.0, 1.0);
    }

    float  TimeSec    = Fog.FogWindClock.w;
    float  Dt         = (TMax - TMin) / float(Steps);
    float  Jitter     = CloudBlueJitter(PixelCoord);
    float  T          = TMin + Dt * Jitter;
    float  CosS       = dot(RayDir, SunDir);
    float  SunUp      = saturate(SunDir.z * 4.0 + 0.15);
    float3 SunL       = SolarIrrad * SunUp;
    float  BackG      = clamp(Cloud.CloudPhaseAbsorbPowder.x, 0.0, 0.90);
    float  PhaseMix   = clamp(Cloud.CloudPhaseAbsorbPowder.y, 0.0, 1.0);
    float  CloudSigA  = max(0.0, Cloud.CloudPhaseAbsorbPowder.z);
    float  PowderK    = saturate(Cloud.CloudPhaseAbsorbPowder.w);
    float  AmbGain    = max(0.0, Cloud.CloudAirScalesCyclone.w);
    float3 ClAlbedo   = max(float3(0.0), Cloud.CloudAlbedoErosion.xyz);
    float  ShScale    = clamp(MaxRad * 0.45, 0.8, 35.0);
    uint   LampCount  = min(WorldUniforms.DenoiseStepParams.z & 0xFFFFu, 12u);
    uint   AreaCount  = min(WorldUniforms.LightGlassMaterialDebug.x, 4u);

    float3 Acc   = float3(0.0, 0.0, 0.0);
    float  Trans = 1.0;

    for (uint S = 0u; S < 48u; ++S)
    {
        if (S >= Steps || Trans < 0.015) break;
        float3 P = RayOrigin + RayDir * T;

        float FogRhos[8];
        float FogHns[8];
        bool  ShadowRequired = false;
        for (uint I = 0u; I < FogCount; ++I)
        {
            float Hn = 0.5;
            float R  = EvaluateSingleLocalFogDensityGpu(Fog, Fog.LocalFogs[I], P, TimeSec, Hn);
            FogRhos[I] = R;
            FogHns[I]  = Hn;
            if (R > 1.0e-5 && Fog.LocalFogs[I].AbsorbShadowFalloffSteps.y > 0.5) ShadowRequired = true;
        }

        float CloudRhos[8];
        float CloudHns[8];
        for (uint J = 0u; J < CloudCount; ++J)
        {
            float Hn = 0.5;
            float R  = EvaluateSingleLocalCloudDensityGpu(Cloud.LocalClouds[J], P, TimeSec, true, Hn);
            CloudRhos[J] = R;
            CloudHns[J]  = Hn;
            if (R > 1.0e-5) ShadowRequired = true;
        }

        float SharedSh = ShadowRequired ? EvaluateUnifiedLocalShadowGpu(Fog, Cloud, P, SunDir, TimeSec, ShScale) : 1.0;

        float  FogSigT   = 0.0;
        float  CloudSigT = 0.0;
        float3 FogSc     = float3(0.0, 0.0, 0.0);
        float3 CloudSc   = float3(0.0, 0.0, 0.0);

        for (uint I = 0u; I < FogCount; ++I)
        {
            float Rho = FogRhos[I];
            if (Rho <= 1.0e-5) continue;

            GpuLocalFogVolume Vol = Fog.LocalFogs[I];
            float  Sh    = (Vol.AbsorbShadowFalloffSteps.y > 0.5) ? SharedSh : 1.0;
            float  Ph    = min(CelestialPhaseHG(CosS, Vol.TintAniso.w) * (4.0 * FrontierPi), 6.5);
            float  Ms    = Sh + 0.35 * sqrt(Sh);
            float3 Li    = SunL * (Ph * Ms * 0.22) + SkyAmbient * (0.38 + 0.22 * FogHns[I]) + LowBandGlow * 0.12;

            // Photometric point/spot lamp volumetric scattering inside local fog
            for (uint LIdx = 0u; LIdx < LampCount; ++LIdx)
            {
                GpuPhotometricLamp64 Lamp = PhotometricLampEntries[LIdx];
                float3 LVec  = Lamp.PositionRange.xyz - P;
                float  Dist2 = dot(LVec, LVec);
                float  Reach = max(2.0, Lamp.PositionRange.w);
                if (Dist2 < Reach * Reach && Dist2 > 1.0e-4)
                {
                    float  Dist   = sqrt(Dist2);
                    float3 LDir   = LVec / Dist;
                    float  RangeF = saturate(1.0 - Dist / Reach);
                    float  Atten  = (RangeF * RangeF) / max(0.35, Dist2);
                    float  LPh    = CelestialPhaseHG(dot(RayDir, LDir), Vol.TintAniso.w) * (4.0 * FrontierPi);
                    Li += Lamp.PeakIntensityPad.xyz * (Atten * LPh * 0.08);
                }
            }
            for (uint AIdx = 0u; AIdx < AreaCount; ++AIdx)
            {
                GpuAreaQuadLight AL = WorldUniforms.AreaLights[AIdx];
                float3 LVec  = AL.CenterHalfWidth.xyz - P;
                float  Dist2 = dot(LVec, LVec);
                if (Dist2 > 1.0e-4 && Dist2 < 1600.0)
                {
                    float  Dist  = sqrt(Dist2);
                    float3 LDir  = LVec / Dist;
                    float  Area  = 4.0 * max(0.05, AL.CenterHalfWidth.w) * max(0.05, AL.RightHalfHeight.w);
                    float  Atten = Area / max(0.5, Dist2);
                    float  LPh   = CelestialPhaseHG(dot(RayDir, LDir), Vol.TintAniso.w) * (4.0 * FrontierPi);
                    Li += AL.RadiancePacked.xyz * (Atten * LPh * 0.12);
                }
            }

            float SigA = max(0.0, Vol.AbsorbShadowFalloffSteps.x);
            FogSigT += Rho * (1.0 + SigA);
            FogSc   += Li * Vol.TintAniso.xyz * Rho;
        }

        for (uint J = 0u; J < CloudCount; ++J)
        {
            float Rho = CloudRhos[J];
            if (Rho <= 1.0e-5) continue;

            GpuLocalCloudVolume Vol = Cloud.LocalClouds[J];
            float  G1     = clamp(Vol.FormErosionAnisoSteps.z, 0.0, 0.95);
            float  Ph     = min(lerp(CelestialPhaseHG(CosS, G1), CelestialPhaseHG(CosS, -BackG), PhaseMix) * (4.0 * FrontierPi), 10.0);
            float  Ms     = SharedSh + 0.45 * sqrt(SharedSh) + 0.22 * pow(max(1.0e-6, SharedSh), 0.25);
            float  Powder = 1.0 - PowderK * exp(-Rho * Dt * 2.5 * (1.0 + CloudSigA)) * (1.0 - 0.5 * saturate(CosS));
            float3 Li     = SunL * (Ph * Ms * Powder * 0.55) + SkyAmbient * AmbGain * lerp(0.28, 0.68, CloudHns[J]);

            CloudSigT += Rho * (1.0 + CloudSigA);
            CloudSc   += Li * ClAlbedo * Rho;
        }

        float TotalSigT = FogSigT + CloudSigT;
        if (TotalSigT > 1.0e-5)
        {
            float  Ts    = exp(-TotalSigT * Dt);
            float3 SumSc = FogSc + CloudSc;
            Acc   += Trans * (SumSc - SumSc * Ts) / max(TotalSigT, 1.0e-6);
            Trans *= Ts;
        }

        T += Dt;
    }

    return float4(max(float3(0.0), Acc), clamp(Trans, 0.0, 1.0));
}

//------------------------------------------------------------------------------------------------------------------------
//                                           WIDE TREE (BVH4) RAY INTERSECTION
//------------------------------------------------------------------------------------------------------------------------

float3 IntersectTriangleMT(float3 Origin, float3 Dir, float MinT, float MaxT, uint TriIndex)
{
    float3 Edge01  = SceneTriangles[TriIndex].Edge01Pad.xyz;
    float3 Edge02  = SceneTriangles[TriIndex].Edge02Pad.xyz;
    float3 PVec    = cross(Dir, Edge02);
    float  Det     = dot(Edge01, PVec);
    float  AbsDet  = abs(Det);
    if (AbsDet <= 1.0e-8) return float3(-1.0, 0.0, 0.0);

    float  SignDet = (Det >= 0.0) ? 1.0 : -1.0;
    float3 Corner0 = SceneTriangles[TriIndex].Corner0Pad.xyz;
    float3 TVec    = Origin - Corner0;
    float  UDet    = dot(TVec, PVec) * SignDet;
    if (UDet < 0.0 || UDet > AbsDet) return float3(-1.0, 0.0, 0.0);

    float3 QVec  = cross(TVec, Edge01);
    float  VDet  = dot(Dir, QVec) * SignDet;
    if (VDet < 0.0 || (UDet + VDet) > AbsDet) return float3(-1.0, 0.0, 0.0);

    float  TDet  = dot(Edge02, QVec) * SignDet;
    if (TDet < MinT * AbsDet || TDet > MaxT * AbsDet) return float3(-1.0, 0.0, 0.0);

    float  InvAbsDet = 1.0 / AbsDet;
    return float3(TDet * InvAbsDet, UDet * InvAbsDet, VDet * InvAbsDet);
}

uint UnpackTriangleMaterialSlot(float EncodedSlot)
{
    return (EncodedSlot < 0.0) ? uint(-EncodedSlot - 0.5) : uint(EncodedSlot + 0.5);
}

bool IntersectTriangleShadowMT(float3 Origin, float3 Dir, float MinT, float MaxT, uint TriIndex)
{
    if (SceneTriangles[TriIndex].Normal2Slot.w < 0.0) return false;

    float3 Edge01  = SceneTriangles[TriIndex].Edge01Pad.xyz;
    float3 Edge02  = SceneTriangles[TriIndex].Edge02Pad.xyz;
    float3 PVec    = cross(Dir, Edge02);
    float  Det     = dot(Edge01, PVec);
    float  AbsDet  = abs(Det);
    if (AbsDet <= 1.0e-8) return false;

    float  SignDet = (Det >= 0.0) ? 1.0 : -1.0;
    float3 Corner0 = SceneTriangles[TriIndex].Corner0Pad.xyz;
    float3 TVec    = Origin - Corner0;
    float  UDet    = dot(TVec, PVec) * SignDet;
    if (UDet < 0.0 || UDet > AbsDet) return false;

    float3 QVec  = cross(TVec, Edge01);
    float  VDet  = dot(Dir, QVec) * SignDet;
    if (VDet < 0.0 || (UDet + VDet) > AbsDet) return false;

    float  TDet  = dot(Edge02, QVec) * SignDet;
    return (TDet >= MinT * AbsDet && TDet <= MaxT * AbsDet);
}

float4 IntersectFourBoxes(float3 Origin, float3 InvDir, float MinT, float MaxT, uint EntryIndex)
{
    float4 TX0 = (SceneBvhEntries[EntryIndex].BranchBoundsMinX - Origin.xxxx) * InvDir.xxxx;
    float4 TX1 = (SceneBvhEntries[EntryIndex].BranchBoundsMaxX - Origin.xxxx) * InvDir.xxxx;
    float4 TY0 = (SceneBvhEntries[EntryIndex].BranchBoundsMinY - Origin.yyyy) * InvDir.yyyy;
    float4 TY1 = (SceneBvhEntries[EntryIndex].BranchBoundsMaxY - Origin.yyyy) * InvDir.yyyy;
    float4 TZ0 = (SceneBvhEntries[EntryIndex].BranchBoundsMinZ - Origin.zzzz) * InvDir.zzzz;
    float4 TZ1 = (SceneBvhEntries[EntryIndex].BranchBoundsMaxZ - Origin.zzzz) * InvDir.zzzz;

    float4 NearT = max(max(min(TX0, TX1), min(TY0, TY1)), max(min(TZ0, TZ1), float4(MinT)));
    float4 FarT  = min(min(max(TX0, TX1), max(TY0, TY1)), min(max(TZ0, TZ1), float4(MaxT)));
    return select(NearT <= FarT, NearT, float4(1.0e30));
}

[noinline]
RayHitReading ReconstructPrimaryHitFromTriangle(float3 Origin, float3 Dir, float MinT, float MaxT, uint TriIdx)
{
    RayHitReading Res;
    Res.Hit             = false;
    Res.Distance        = MaxT;
    Res.Position        = Origin;
    Res.ShadingNormal   = float3(0.0, 0.0, 1.0);
    Res.GeomNormal      = float3(0.0, 0.0, 1.0);
    Res.MaterialSlot    = 0u;
    Res.LodLevel        = 0u;
    Res.MaxLodLevel     = 0u;
    Res.ClusterOrdinal  = 0u;
    Res.GroupOrdinal    = 0u;
    Res.TriangleOrdinal = TriIdx;
    Res.SeamEdgeMask    = 0u;
    Res.SelfErrorMeters = 0.0;
    Res.EdgeDistMeters  = 1.0e9;
    Res.SeamDistMeters  = 1.0e9;
    Res.SurfaceUv       = float2(0.0, 0.0);

    GpuShadedTriangle96 Tri = SceneTriangles[TriIdx];
    float3 Corner0 = Tri.Corner0Pad.xyz;
    float3 Edge01  = Tri.Edge01Pad.xyz;
    float3 Edge02  = Tri.Edge02Pad.xyz;
    float3 PVec    = cross(Dir, Edge02);
    float  Det     = dot(Edge01, PVec);
    if (abs(Det) <= 1.0e-11)
    {
        return Res;
    }

    float  InvDet = 1.0 / Det;
    float3 TVec   = Origin - Corner0;
    float  U      = dot(TVec, PVec) * InvDet;
    float3 QVec   = cross(TVec, Edge01);
    float  V      = dot(Dir, QVec) * InvDet;
    float  HitT   = dot(Edge02, QVec) * InvDet;
    if (HitT < MinT || HitT > MaxT)
    {
        return Res;
    }

    // Clamp grazing rasterized edge barycentrics onto the triangle simplex so sub-pixel edges stay exact
    U = saturate(U);
    V = saturate(V);
    float UVSum = U + V;
    if (UVSum > 1.0)
    {
        float InvSum = 1.0 / UVSum;
        U *= InvSum;
        V *= InvSum;
    }
    float W0 = max(0.0, 1.0 - U - V);

    float4 N2Slot   = Tri.Normal2Slot;
    float3 RawCross = cross(Edge01, Edge02);
    float  Area2    = length(RawCross);
    float3 RawGeom  = (Area2 > 1.0e-12) ? (RawCross / Area2) : float3(0.0, 0.0, 1.0);
    float3 SmoothN  = normalize(
        Tri.Normal0Pad.xyz * W0 +
        Tri.Normal1Pad.xyz * U +
        N2Slot.xyz * V);
    if (dot(RawGeom, Dir) > 0.0)
    {
        RawGeom = -RawGeom;
        SmoothN = -SmoothN;
    }
    if (dot(SmoothN, -Dir) < 0.0)
    {
        SmoothN = normalize(SmoothN - Dir * (dot(SmoothN, -Dir) - 0.02));
    }

    uint   MetaWord = asuint(Tri.Corner0Pad.w) & 0x3FFFFFFFu;
    uint   UvWordA  = asuint(Tri.Normal0Pad.w) & 0x3FFFFFFFu;
    uint   UvWordB  = asuint(Tri.Normal1Pad.w) & 0x3FFFFFFFu;
    float2 Uv0      = float2(float(UvWordA & 0x3FFu), float((UvWordA >> 10u) & 0x3FFu)) * (4.0 / 1023.0);
    float2 Uv1      = float2(float((UvWordA >> 20u) & 0x3FFu), float(UvWordB & 0x3FFu)) * (4.0 / 1023.0);
    float2 Uv2      = float2(float((UvWordB >> 10u) & 0x3FFu), float((UvWordB >> 20u) & 0x3FFu)) * (4.0 / 1023.0);

    float  DistE01  = V * Area2 / max(1.0e-6, length(Edge01));
    float  DistE12  = W0 * Area2 / max(1.0e-6, length(Edge02 - Edge01));
    float  DistE20  = U * Area2 / max(1.0e-6, length(Edge02));
    uint   SeamMask = (MetaWord >> 8u) & 0x7u;
    float  SeamDist = 1.0e9;
    if ((SeamMask & 1u) != 0u) SeamDist = min(SeamDist, DistE01);
    if ((SeamMask & 2u) != 0u) SeamDist = min(SeamDist, DistE12);
    if ((SeamMask & 4u) != 0u) SeamDist = min(SeamDist, DistE20);

    Res.Hit             = true;
    Res.Distance        = HitT;
    Res.Position        = Corner0 + Edge01 * U + Edge02 * V;
    Res.GeomNormal      = RawGeom;
    Res.ShadingNormal   = SmoothN;
    Res.MaterialSlot    = UnpackTriangleMaterialSlot(N2Slot.w);
    Res.LodLevel        = MetaWord & 0xFu;
    Res.MaxLodLevel     = (MetaWord >> 4u) & 0xFu;
    Res.SeamEdgeMask    = SeamMask;
    Res.GroupOrdinal    = (MetaWord >> 11u) & 0x7FFFFu;
    Res.ClusterOrdinal  = uint(Tri.Edge01Pad.w + 0.5);
    Res.TriangleOrdinal = TriIdx;
    Res.SelfErrorMeters = max(0.0, Tri.Edge02Pad.w);
    Res.EdgeDistMeters  = min(DistE01, min(DistE12, DistE20));
    Res.SeamDistMeters  = SeamDist;
    Res.SurfaceUv       = Uv0 * W0 + Uv1 * U + Uv2 * V;
    return Res;
}

float3 UnpackClusterOctahedralNormal(uint PackedWord, float3 FallbackN)
{
    // Note: 0x00000000u is the exact octahedral encoding of unit +Z (0, 0, +1) — match UnpackOctahedralDirection32 1:1!
    int Lo = int(PackedWord << 16u) >> 16;
    int Hi = int(PackedWord) >> 16;
    float2 Oct = clamp(float2(float(Lo), float(Hi)) * (1.0 / 32767.0), -1.0, 1.0);
    float  Z   = 1.0 - abs(Oct.x) - abs(Oct.y);
    if (Z < 0.0)
    {
        float2 Prev = Oct;
        Oct.x = (1.0 - abs(Prev.y)) * ((Prev.x >= 0.0) ? 1.0 : -1.0);
        Oct.y = (1.0 - abs(Prev.x)) * ((Prev.y >= 0.0) ? 1.0 : -1.0);
    }
    float3 V  = float3(Oct.x, Oct.y, Z);
    float  L2 = dot(V, V);
    return (L2 > 1.0e-8) ? (V * rsqrt(L2)) : FallbackN;
}

float UnpackClusterHalf16ToFloat(uint H)
{
    uint Sign = (H & 0x8000u) << 16u;
    uint Exp  = (H >> 10u) & 0x1Fu;
    uint Mant = H & 0x03FFu;
    if (Exp == 0u)
    {
        if (Mant == 0u)
        {
            return asfloat(Sign);
        }
        // Subnormal half -> normal float
        float Sub = float(Mant) * 5.960464477539063e-8; // 2^-24
        return (Sign != 0u) ? -Sub : Sub;
    }
    if (Exp == 31u)
    {
        return asfloat(Sign | 0x7F800000u | (Mant << 13u));
    }
    uint FloatBits = Sign | ((Exp + 112u) << 23u) | (Mant << 13u);
    return asfloat(FloatBits);
}

float2 UnpackClusterHalf2Uv(uint PackedWord)
{
    return float2(
        UnpackClusterHalf16ToFloat(PackedWord & 0xFFFFu),
        UnpackClusterHalf16ToFloat(PackedWord >> 16u));
}

[noinline]
RayHitReading ReconstructPrimaryHitFromInstancedVis(float3 Origin, float3 Dir, float MinT, float MaxT, uint VisToken)
{
    RayHitReading Res;
    Res.Hit             = false;
    Res.Distance        = MaxT;
    Res.Position        = Origin;
    Res.ShadingNormal   = float3(0.0, 0.0, 1.0);
    Res.GeomNormal      = float3(0.0, 0.0, 1.0);
    Res.MaterialSlot    = 0u;
    Res.LodLevel        = 0u;
    Res.MaxLodLevel     = 0u;
    Res.ClusterOrdinal  = 0u;
    Res.GroupOrdinal    = 0u;
    Res.TriangleOrdinal = 0u;
    Res.SeamEdgeMask    = 0u;
    Res.SelfErrorMeters = 0.0;
    Res.EdgeDistMeters  = 1.0e9;
    Res.SeamDistMeters  = 1.0e9;
    Res.SurfaceUv       = float2(0.0, 0.0);

    uint Payload     = VisToken - 1u;
    uint DrawSlot    = Payload >> 7u;
    uint LocalTriIdx = Payload & 0x7Fu;

    uint4 DrawRec              = VisibleClusterDrawTable[DrawSlot];
    GpuClusterInstance128 Inst = ClusterInstanceTable[DrawRec.x];
    GpuClusterHeader128   Cl   = ClusterHeaderPool[DrawRec.y];

    uint MetaWord       = asuint(Cl.BoundsMaxMeta.w);
    uint TriCount       = MetaWord & 0xFFFFu;
    if (LocalTriIdx >= TriCount)
    {
        return Res;
    }

    uint GlobalTriIdx = asuint(Cl.BoundsMinTriStart.w) + LocalTriIdx;
    uint MeshVertBase = Cl.PoolOffsets.x;

    uint I0 = MeshVertBase + ClusterIndexPool[GlobalTriIdx * 3u + 0u];
    uint I1 = MeshVertBase + ClusterIndexPool[GlobalTriIdx * 3u + 1u];
    uint I2 = MeshVertBase + ClusterIndexPool[GlobalTriIdx * 3u + 2u];

    float3 LP0 = ClusterVertexPool[I0].xyz;
    float3 LP1 = ClusterVertexPool[I1].xyz;
    float3 LP2 = ClusterVertexPool[I2].xyz;

    float3 P0 = float3(
        dot(Inst.LocalToWorldRow0.xyz, LP0) + Inst.LocalToWorldRow0.w,
        dot(Inst.LocalToWorldRow1.xyz, LP0) + Inst.LocalToWorldRow1.w,
        dot(Inst.LocalToWorldRow2.xyz, LP0) + Inst.LocalToWorldRow2.w);
    float3 P1 = float3(
        dot(Inst.LocalToWorldRow0.xyz, LP1) + Inst.LocalToWorldRow0.w,
        dot(Inst.LocalToWorldRow1.xyz, LP1) + Inst.LocalToWorldRow1.w,
        dot(Inst.LocalToWorldRow2.xyz, LP1) + Inst.LocalToWorldRow2.w);
    float3 P2 = float3(
        dot(Inst.LocalToWorldRow0.xyz, LP2) + Inst.LocalToWorldRow0.w,
        dot(Inst.LocalToWorldRow1.xyz, LP2) + Inst.LocalToWorldRow1.w,
        dot(Inst.LocalToWorldRow2.xyz, LP2) + Inst.LocalToWorldRow2.w);

    float3 Edge01 = P1 - P0;
    float3 Edge02 = P2 - P0;
    float3 PVec   = cross(Dir, Edge02);
    float  Det    = dot(Edge01, PVec);
    if (abs(Det) <= 1.0e-11)
    {
        return Res;
    }

    float  InvDet = 1.0 / Det;
    float3 TVec   = Origin - P0;
    float  U      = dot(TVec, PVec) * InvDet;
    float3 QVec   = cross(TVec, Edge01);
    float  V      = dot(Dir, QVec) * InvDet;
    float  HitT   = dot(Edge02, QVec) * InvDet;
    if (HitT < MinT || HitT > MaxT)
    {
        return Res;
    }

    U = saturate(U);
    V = saturate(V);
    float UVSum = U + V;
    if (UVSum > 1.0)
    {
        float InvSum = 1.0 / UVSum;
        U *= InvSum;
        V *= InvSum;
    }
    float W0 = max(0.0, 1.0 - U - V);

    float3 RawCross = cross(Edge01, Edge02);
    float  Area2    = length(RawCross);
    float3 RawGeom  = (Area2 > 1.0e-12) ? (RawCross / Area2) : float3(0.0, 0.0, 1.0);

    float3 LocalCross = cross(LP1 - LP0, LP2 - LP0);
    float  LocalArea2 = length(LocalCross);
    float3 LocalFlatN = (LocalArea2 > 1.0e-12) ? (LocalCross / LocalArea2) : float3(0.0, 0.0, 1.0);

    GpuClusterTriAttrib32 Attr = ClusterTriAttribPool[GlobalTriIdx];
    float3 LN0 = UnpackClusterOctahedralNormal(Attr.PackedNormal0, LocalFlatN);
    float3 LN1 = UnpackClusterOctahedralNormal(Attr.PackedNormal1, LocalFlatN);
    float3 LN2 = UnpackClusterOctahedralNormal(Attr.PackedNormal2, LocalFlatN);

    float3 WN0 = float3(dot(Inst.NormalToWorldRow0.xyz, LN0), dot(Inst.NormalToWorldRow1.xyz, LN0), dot(Inst.NormalToWorldRow2.xyz, LN0));
    float3 WN1 = float3(dot(Inst.NormalToWorldRow0.xyz, LN1), dot(Inst.NormalToWorldRow1.xyz, LN1), dot(Inst.NormalToWorldRow2.xyz, LN1));
    float3 WN2 = float3(dot(Inst.NormalToWorldRow0.xyz, LN2), dot(Inst.NormalToWorldRow1.xyz, LN2), dot(Inst.NormalToWorldRow2.xyz, LN2));
    WN0 = (dot(WN0, WN0) > 1.0e-10) ? normalize(WN0) : RawGeom;
    WN1 = (dot(WN1, WN1) > 1.0e-10) ? normalize(WN1) : RawGeom;
    WN2 = (dot(WN2, WN2) > 1.0e-10) ? normalize(WN2) : RawGeom;

    float3 BlendedN = WN0 * W0 + WN1 * U + WN2 * V;
    float3 SmoothN  = (dot(BlendedN, BlendedN) > 1.0e-10) ? normalize(BlendedN) : RawGeom;
    if (dot(RawGeom, Dir) > 0.0)
    {
        RawGeom = -RawGeom;
        SmoothN = -SmoothN;
    }
    if (dot(SmoothN, -Dir) < 0.0)
    {
        SmoothN = normalize(SmoothN - Dir * (dot(SmoothN, -Dir) - 0.02));
    }

    float2 Uv0 = UnpackClusterHalf2Uv(Attr.PackedUv0);
    float2 Uv1 = UnpackClusterHalf2Uv(Attr.PackedUv1);
    float2 Uv2 = UnpackClusterHalf2Uv(Attr.PackedUv2);

    float  DistE01  = V * Area2 / max(1.0e-6, length(Edge01));
    float  DistE12  = W0 * Area2 / max(1.0e-6, length(Edge02 - Edge01));
    float  DistE20  = U * Area2 / max(1.0e-6, length(Edge02));
    uint   SeamMask = (Attr.PackedMetaMat >> 16u) & 0x7u;
    float  SeamDist = 1.0e9;
    if ((SeamMask & 1u) != 0u) SeamDist = min(SeamDist, DistE01);
    if ((SeamMask & 2u) != 0u) SeamDist = min(SeamDist, DistE12);
    if ((SeamMask & 4u) != 0u) SeamDist = min(SeamDist, DistE20);

    uint LocalMat    = Attr.PackedMetaMat & 0xFFFFu;
    uint InstMatSlot = asuint(Inst.NormalToWorldRow2.w);
    uint FinalMat    = (LocalMat != 0u) ? LocalMat : InstMatSlot;

    Res.Hit             = true;
    Res.Distance        = HitT;
    Res.Position        = P0 + Edge01 * U + Edge02 * V;
    Res.GeomNormal      = RawGeom;
    Res.ShadingNormal   = SmoothN;
    Res.MaterialSlot    = FinalMat;
    Res.LodLevel        = (MetaWord >> 16u) & 0xFFu;
    Res.MaxLodLevel     = Cl.PoolOffsets.y;
    Res.SeamEdgeMask    = SeamMask;
    Res.GroupOrdinal    = Inst.ClusterSpanMeta.z + asuint(Cl.ErrorsAndGroups.z);
    Res.ClusterOrdinal  = DrawRec.z;
    Res.TriangleOrdinal = GlobalTriIdx;
    Res.SelfErrorMeters = max(0.0, Cl.ErrorsAndGroups.x * max(1.0e-4, Inst.NormalToWorldRow0.w));
    Res.EdgeDistMeters  = min(DistE01, min(DistE12, DistE20));
    Res.SeamDistMeters  = SeamDist;
    Res.SurfaceUv       = Uv0 * W0 + Uv1 * U + Uv2 * V;
    return Res;
}

bool CheckInstanceClipPlaneRejected(float3 WorldPos, uint ClusterOrd)
{
    uint ClipCount = min(64u, (WorldUniforms.GiPortalCounts.w >> 8u) & 0xFFu);
    bool Rejected  = false;
    for (uint C = 0u; C < ClipCount; ++C)
    {
        uint4  Rg = ClipInstanceRangeBuffer[C].ClusterRangePad;
        float4 Pl = ClipInstanceRangeBuffer[C].ClipPlaneWorld;
        bool   InRange = (Rg.z != 0u) && (ClusterOrd >= Rg.x) && (ClusterOrd < Rg.y);
        if (InRange && (dot(WorldPos, Pl.xyz) + Pl.w < 0.0))
        {
            Rejected = true;
        }
    }
    return Rejected;
}

float IntersectTlasAabbMinT(float3 Origin, float3 InvDir, float3 BoxMin, float3 BoxMax, float MinT, float MaxT)
{
    float3 T0 = (BoxMin - Origin) * InvDir;
    float3 T1 = (BoxMax - Origin) * InvDir;
    float3 TMin = min(T0, T1);
    float3 TMax = max(T0, T1);
    float NearT = max(max(TMin.x, TMin.y), max(TMin.z, MinT));
    float FarT  = min(min(TMax.x, TMax.y), min(TMax.z, MaxT));
    return (NearT <= FarT) ? NearT : 1.0e30;
}

[noinline]
RayHitReading TraceSceneClosestCwbvh8(float3 Origin, float3 Dir, float MinT, float MaxT, uint TlasNodeCount)
{
    RayHitReading Res;
    Res.Hit             = false;
    Res.Distance        = MaxT;
    Res.Position        = Origin;
    Res.ShadingNormal   = float3(0.0, 0.0, 1.0);
    Res.GeomNormal      = float3(0.0, 0.0, 1.0);
    Res.MaterialSlot    = 0u;
    Res.LodLevel        = 0u;
    Res.MaxLodLevel     = 0u;
    Res.ClusterOrdinal  = 0u;
    Res.GroupOrdinal    = 0u;
    Res.TriangleOrdinal = 0u;
    Res.SeamEdgeMask    = 0u;
    Res.SelfErrorMeters = 0.0;
    Res.EdgeDistMeters  = 1.0e9;
    Res.SeamDistMeters  = 1.0e9;
    Res.SurfaceUv       = float2(0.0, 0.0);

    float3 SafeDir = select(abs(Dir) > float3(1.0e-8), Dir, float3(1.0e-8));
    float3 InvDir  = 1.0 / SafeDir;

    float  BestT          = MaxT;
    float2 BestUV         = float2(0.0, 0.0);
    uint   BestLocalTri   = 0u;
    uint   BestInstIdx    = 0xFFFFFFFFu;
    float3 BestLocalGeomN = float3(0.0, 0.0, 1.0);

    // Quick root AABB rejection
    GpuCwbvhTlasNode32 RootNode = CwbvhTlasNodes[0u];
    if (IntersectTlasAabbMinT(Origin, InvDir, RootNode.BoundsMinLeftFirst.xyz, RootNode.BoundsMaxCount.xyz, MinT, BestT) >= BestT)
    {
        return Res;
    }

    uint TlasStack[24];
    TlasStack[0]  = 0u;
    uint StackPtr = 0u;
    uint NodeIdx  = 0u;

    [loop]
    for (;;)
    {
        if (NodeIdx >= TlasNodeCount)
        {
            if (StackPtr == 0u) break;
            NodeIdx = TlasStack[--StackPtr];
            continue;
        }

        GpuCwbvhTlasNode32 Node = CwbvhTlasNodes[NodeIdx];
        uint PrimCnt   = asuint(Node.BoundsMaxCount.w);
        uint LeftFirst = asuint(Node.BoundsMinLeftFirst.w);
        if (PrimCnt > 0u)
        {
            for (uint I = 0u; I < PrimCnt; ++I)
            {
                uint InstIdx = CwbvhTlasPrimIndices[LeftFirst + I];
                GpuCwbvhTlasInstance128 Inst = CwbvhTlasInstances[InstIdx];
                if ((Inst.InstanceFlags.x & kCwbvhInstanceFlagVisible) == 0u)
                {
                    continue;
                }

                // Non-normalized object-space direction preserves exact world-meter ray t!
                float3 LocalO = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Origin) + Inst.WorldToLocalRow0.w,
                    dot(Inst.WorldToLocalRow1.xyz, Origin) + Inst.WorldToLocalRow1.w,
                    dot(Inst.WorldToLocalRow2.xyz, Origin) + Inst.WorldToLocalRow2.w);
                float3 LocalD = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Dir),
                    dot(Inst.WorldToLocalRow1.xyz, Dir),
                    dot(Inst.WorldToLocalRow2.xyz, Dir));

                float2 CandUV    = float2(0.0, 0.0);
                uint   CandPrim  = 0u;
                float3 CandGeomN = float3(0.0, 0.0, 1.0);
                if (TraverseSingleBlasCwbvh8(
                        CwbvhNodes,
                        CwbvhTris,
                        Inst.BlasOffsets.x,
                        Inst.BlasOffsets.y,
                        LocalO,
                        LocalD,
                        MinT,
                        BestT,
                        false,
                        CandUV,
                        CandPrim,
                        CandGeomN))
                {
                    BestUV         = CandUV;
                    BestLocalTri   = CandPrim;
                    BestInstIdx    = InstIdx;
                    BestLocalGeomN = CandGeomN;
                }
            }
            if (StackPtr == 0u) break;
            NodeIdx = TlasStack[--StackPtr];
        }
        else
        {
            uint LeftIdx  = LeftFirst;
            uint RightIdx = LeftFirst + 1u;
            GpuCwbvhTlasNode32 LeftNode  = CwbvhTlasNodes[LeftIdx];
            GpuCwbvhTlasNode32 RightNode = CwbvhTlasNodes[RightIdx];
            float DistL = IntersectTlasAabbMinT(Origin, InvDir, LeftNode.BoundsMinLeftFirst.xyz,  LeftNode.BoundsMaxCount.xyz,  MinT, BestT);
            float DistR = IntersectTlasAabbMinT(Origin, InvDir, RightNode.BoundsMinLeftFirst.xyz, RightNode.BoundsMaxCount.xyz, MinT, BestT);
            if (DistL > DistR)
            {
                float TmpD = DistL; DistL = DistR; DistR = TmpD;
                uint  TmpI = LeftIdx; LeftIdx = RightIdx; RightIdx = TmpI;
            }
            if (DistL >= BestT)
            {
                if (StackPtr == 0u) break;
                NodeIdx = TlasStack[--StackPtr];
            }
            else
            {
                NodeIdx = LeftIdx;
                if (DistR < BestT && StackPtr < 24u)
                {
                    TlasStack[StackPtr++] = RightIdx;
                }
            }
        }
    }

    if (BestInstIdx == 0xFFFFFFFFu)
    {
        return Res;
    }

    // Load shading attributes ONCE for the single winning hit (zero shading memory touched during traversal!)
    GpuCwbvhTlasInstance128 WinInst = CwbvhTlasInstances[BestInstIdx];
    GpuCwbvhTriShading64    Sh      = CwbvhTriShading[WinInst.BlasOffsets.z + BestLocalTri];

    float  W0 = max(0.0, 1.0 - BestUV.x - BestUV.y);
    float3 LocalSmoothN = Sh.Normal0AndMeta.xyz * W0 + Sh.Normal1AndUvA.xyz * BestUV.x + Sh.Normal2AndUvB.xyz * BestUV.y;

    // Exact inverse-transpose normal transform (WorldToLocal^T * LocalN) handles arbitrary rotation & non-uniform scale!
    float3 WorldGeomRaw = float3(
        WinInst.WorldToLocalRow0.x * BestLocalGeomN.x + WinInst.WorldToLocalRow1.x * BestLocalGeomN.y + WinInst.WorldToLocalRow2.x * BestLocalGeomN.z,
        WinInst.WorldToLocalRow0.y * BestLocalGeomN.x + WinInst.WorldToLocalRow1.y * BestLocalGeomN.y + WinInst.WorldToLocalRow2.y * BestLocalGeomN.z,
        WinInst.WorldToLocalRow0.z * BestLocalGeomN.x + WinInst.WorldToLocalRow1.z * BestLocalGeomN.y + WinInst.WorldToLocalRow2.z * BestLocalGeomN.z);
    float3 WorldSmoothRaw = float3(
        WinInst.WorldToLocalRow0.x * LocalSmoothN.x + WinInst.WorldToLocalRow1.x * LocalSmoothN.y + WinInst.WorldToLocalRow2.x * LocalSmoothN.z,
        WinInst.WorldToLocalRow0.y * LocalSmoothN.x + WinInst.WorldToLocalRow1.y * LocalSmoothN.y + WinInst.WorldToLocalRow2.y * LocalSmoothN.z,
        WinInst.WorldToLocalRow0.z * LocalSmoothN.x + WinInst.WorldToLocalRow1.z * LocalSmoothN.y + WinInst.WorldToLocalRow2.z * LocalSmoothN.z);

    float  GeomLen   = length(WorldGeomRaw);
    float3 RawGeom   = (GeomLen > 1.0e-10) ? (WorldGeomRaw / GeomLen) : float3(0.0, 0.0, 1.0);
    float  SmoothLen = length(WorldSmoothRaw);
    float3 SmoothN   = (SmoothLen > 1.0e-10) ? (WorldSmoothRaw / SmoothLen) : RawGeom;

    if (dot(RawGeom, Dir) > 0.0)
    {
        RawGeom = -RawGeom;
        SmoothN = -SmoothN;
    }
    if (dot(SmoothN, -Dir) < 0.0)
    {
        SmoothN = normalize(SmoothN - Dir * (dot(SmoothN, -Dir) - 0.02));
    }

    uint   MetaWord = asuint(Sh.Normal0AndMeta.w) & 0x3FFFFFFFu;
    uint   UvWordA  = asuint(Sh.Normal1AndUvA.w)  & 0x3FFFFFFFu;
    uint   UvWordB  = asuint(Sh.Normal2AndUvB.w)  & 0x3FFFFFFFu;
    float2 Uv0      = float2(float(UvWordA & 0x3FFu), float((UvWordA >> 10u) & 0x3FFu)) * (4.0 / 1023.0);
    float2 Uv1      = float2(float((UvWordA >> 20u) & 0x3FFu), float(UvWordB & 0x3FFu)) * (4.0 / 1023.0);
    float2 Uv2      = float2(float((UvWordB >> 10u) & 0x3FFu), float((UvWordB >> 20u) & 0x3FFu)) * (4.0 / 1023.0);

    Res.Hit             = true;
    Res.Distance        = BestT;
    Res.Position        = Origin + Dir * BestT;
    Res.GeomNormal      = RawGeom;
    Res.ShadingNormal   = SmoothN;
    uint LocalTriMat    = Sh.MaterialClusterPack.x & 0xFFFFu;
    Res.MaterialSlot    = (((WinInst.InstanceFlags.x & kCwbvhInstanceFlagOverrideMaterial) != 0u) || (LocalTriMat == 0u))
                            ? WinInst.InstanceFlags.y
                            : LocalTriMat;
    Res.LodLevel        = MetaWord & 0xFu;
    Res.MaxLodLevel     = (MetaWord >> 4u) & 0xFu;
    Res.SeamEdgeMask    = (MetaWord >> 8u) & 0x7u;
    Res.GroupOrdinal    = (MetaWord >> 11u) & 0x7FFFFu;
    Res.ClusterOrdinal  = WinInst.BlasOffsets.w + Sh.MaterialClusterPack.y;
    Res.TriangleOrdinal = WinInst.BlasOffsets.z + BestLocalTri;
    Res.SelfErrorMeters = max(0.0, asfloat(Sh.MaterialClusterPack.w));
    Res.SurfaceUv       = Uv0 * W0 + Uv1 * BestUV.x + Uv2 * BestUV.y;
    return Res;
}

[noinline]
bool TraceSceneAnyHitCwbvh8(float3 Origin, float3 Dir, float MinT, float MaxT, uint TlasNodeCount)
{
    float3 SafeDir = select(abs(Dir) > float3(1.0e-8), Dir, float3(1.0e-8));
    float3 InvDir  = 1.0 / SafeDir;

    GpuCwbvhTlasNode32 RootNode = CwbvhTlasNodes[0u];
    if (IntersectTlasAabbMinT(Origin, InvDir, RootNode.BoundsMinLeftFirst.xyz, RootNode.BoundsMaxCount.xyz, MinT, MaxT) >= MaxT)
    {
        return false;
    }

    uint TlasStack[24];
    TlasStack[0]  = 0u;
    uint StackPtr = 0u;
    uint NodeIdx  = 0u;

    [loop]
    for (;;)
    {
        if (NodeIdx >= TlasNodeCount)
        {
            if (StackPtr == 0u) break;
            NodeIdx = TlasStack[--StackPtr];
            continue;
        }

        GpuCwbvhTlasNode32 Node = CwbvhTlasNodes[NodeIdx];
        uint PrimCnt   = asuint(Node.BoundsMaxCount.w);
        uint LeftFirst = asuint(Node.BoundsMinLeftFirst.w);
        if (PrimCnt > 0u)
        {
            for (uint I = 0u; I < PrimCnt; ++I)
            {
                uint InstIdx = CwbvhTlasPrimIndices[LeftFirst + I];
                GpuCwbvhTlasInstance128 Inst = CwbvhTlasInstances[InstIdx];
                // Require both Visible (bit 0) AND CastShadows (bit 1)
                if ((Inst.InstanceFlags.x & (kCwbvhInstanceFlagVisible | kCwbvhInstanceFlagCastShadows))
                    != (kCwbvhInstanceFlagVisible | kCwbvhInstanceFlagCastShadows))
                {
                    continue;
                }

                float3 LocalO = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Origin) + Inst.WorldToLocalRow0.w,
                    dot(Inst.WorldToLocalRow1.xyz, Origin) + Inst.WorldToLocalRow1.w,
                    dot(Inst.WorldToLocalRow2.xyz, Origin) + Inst.WorldToLocalRow2.w);
                float3 LocalD = float3(
                    dot(Inst.WorldToLocalRow0.xyz, Dir),
                    dot(Inst.WorldToLocalRow1.xyz, Dir),
                    dot(Inst.WorldToLocalRow2.xyz, Dir));

                float  AnyMaxT   = MaxT;
                float2 IgnUV     = float2(0.0, 0.0);
                uint   IgnPrim   = 0u;
                float3 IgnGeomN  = float3(0.0, 0.0, 1.0);
                if (TraverseSingleBlasCwbvh8(
                        CwbvhNodes,
                        CwbvhTris,
                        Inst.BlasOffsets.x,
                        Inst.BlasOffsets.y,
                        LocalO,
                        LocalD,
                        MinT,
                        AnyMaxT,
                        true,
                        IgnUV,
                        IgnPrim,
                        IgnGeomN))
                {
                    return true;
                }
            }
            if (StackPtr == 0u) break;
            NodeIdx = TlasStack[--StackPtr];
        }
        else
        {
            uint LeftIdx  = LeftFirst;
            uint RightIdx = LeftFirst + 1u;
            GpuCwbvhTlasNode32 LeftNode  = CwbvhTlasNodes[LeftIdx];
            GpuCwbvhTlasNode32 RightNode = CwbvhTlasNodes[RightIdx];
            float DistL = IntersectTlasAabbMinT(Origin, InvDir, LeftNode.BoundsMinLeftFirst.xyz,  LeftNode.BoundsMaxCount.xyz,  MinT, MaxT);
            float DistR = IntersectTlasAabbMinT(Origin, InvDir, RightNode.BoundsMinLeftFirst.xyz, RightNode.BoundsMaxCount.xyz, MinT, MaxT);
            if (DistL > DistR)
            {
                float TmpD = DistL; DistL = DistR; DistR = TmpD;
                uint  TmpI = LeftIdx; LeftIdx = RightIdx; RightIdx = TmpI;
            }
            if (DistL >= MaxT)
            {
                if (StackPtr == 0u) break;
                NodeIdx = TlasStack[--StackPtr];
            }
            else
            {
                NodeIdx = LeftIdx;
                if (DistR < MaxT && StackPtr < 24u)
                {
                    TlasStack[StackPtr++] = RightIdx;
                }
            }
        }
    }
    return false;
}

[noinline]
RayHitReading TraceSceneClosest(float3 Origin, float3 Dir, float MinT, float MaxT)
{
    uint CwbvhTlasCount = WorldUniforms.SurfelStepControl.w;
    uint ActiveClips    = (WorldUniforms.GiPortalCounts.w >> 8u) & 0xFFu;
    if (CwbvhTlasCount > 0u && ActiveClips == 0u)
    {
        return TraceSceneClosestCwbvh8(Origin, Dir, MinT, MaxT, CwbvhTlasCount);
    }

    RayHitReading Res;
    Res.Hit           = false;
    Res.Distance      = MaxT;
    Res.Position      = Origin;
    Res.ShadingNormal = float3(0.0, 0.0, 1.0);
    Res.GeomNormal    = float3(0.0, 0.0, 1.0);
    Res.MaterialSlot  = 0u;
    Res.LodLevel      = 0u;
    Res.ClusterOrdinal = 0u;

    uint EntryCount = uint(WorldUniforms.SkyRadianceBvhCount.w + 0.5);
    if (EntryCount == 0u) return Res;

    float3 SafeDir = select(abs(Dir) > float3(1.0e-8), Dir, float3(1.0e-8));
    float3 InvDir  = 1.0 / SafeDir;

    uint Stack[32];
    int  StackTop = 0;
    Stack[0]      = 0u;

    while (StackTop >= 0)
    {
        uint CurIdx = Stack[StackTop--];
        if (CurIdx >= EntryCount) continue;

        float4 BoxT = IntersectFourBoxes(Origin, InvDir, MinT, Res.Distance, CurIdx);
        uint4  Refs = SceneBvhEntries[CurIdx].BranchReference;
        uint4  Cnts = SceneBvhEntries[CurIdx].BranchPrimitiveCount;

        uint4 Order = uint4(0u, 1u, 2u, 3u);
        if (BoxT[Order.x] < BoxT[Order.y]) { uint Tmp = Order.x; Order.x = Order.y; Order.y = Tmp; }
        if (BoxT[Order.z] < BoxT[Order.w]) { uint Tmp = Order.z; Order.z = Order.w; Order.w = Tmp; }
        if (BoxT[Order.x] < BoxT[Order.z]) { uint Tmp = Order.x; Order.x = Order.z; Order.z = Tmp; }
        if (BoxT[Order.y] < BoxT[Order.w]) { uint Tmp = Order.y; Order.y = Order.w; Order.w = Tmp; }
        if (BoxT[Order.y] < BoxT[Order.z]) { uint Tmp = Order.y; Order.y = Order.z; Order.z = Tmp; }

        for (int LaneIdx = 0; LaneIdx < 4; ++LaneIdx)
        {
            uint Lane = Order[LaneIdx];
            if (BoxT[Lane] >= Res.Distance) continue;

            uint Ref = Refs[Lane];
            uint Cnt = Cnts[Lane];
            if (Ref == 0xFFFFFFFFu) continue;

            uint GatePlusOne = Cnt >> 4u;
            if (GatePlusOne != 0u && !QueryClusterBitActive(GatePlusOne - 1u)) continue;

            uint TriCnt = Cnt & 0xFu;
            if (TriCnt > 0u)
            {
                uint Start = Ref & 0x7FFFFFFFu;
                for (uint P = 0u; P < TriCnt; ++P)
                {
                    uint   TriIdx = Start + P;
                    float3 HitRes = IntersectTriangleMT(Origin, Dir, MinT, Res.Distance, TriIdx);
                    float  HitT   = HitRes.x;
                    float2 BaryUV = HitRes.yz;
                    if (HitT > 0.0)
                    {
                        float3 HitWorldPos = Origin + Dir * HitT;
                        uint   TriClustOrd = uint(SceneTriangles[TriIdx].Edge01Pad.w + 0.5);
                        if (!CheckInstanceClipPlaneRejected(HitWorldPos, TriClustOrd))
                        {
                            Res.Hit        = true;
                            Res.Distance   = HitT;
                            Res.Position   = HitWorldPos;
                            float  W0      = 1.0 - BaryUV.x - BaryUV.y;
                            float3 Edge01  = SceneTriangles[TriIdx].Edge01Pad.xyz;
                            float3 Edge02  = SceneTriangles[TriIdx].Edge02Pad.xyz;
                            float4 N2Slot  = SceneTriangles[TriIdx].Normal2Slot;
                            float3 RawCross = cross(Edge01, Edge02);
                            float  Area2    = length(RawCross);
                            float3 RawGeom  = (Area2 > 1.0e-12) ? (RawCross / Area2) : float3(0.0, 0.0, 1.0);
                            float3 SmoothN  = normalize(
                                SceneTriangles[TriIdx].Normal0Pad.xyz * W0 +
                                SceneTriangles[TriIdx].Normal1Pad.xyz * BaryUV.x +
                                N2Slot.xyz * BaryUV.y);
                            if (dot(RawGeom, Dir) > 0.0)
                            {
                                RawGeom = -RawGeom;
                                SmoothN = -SmoothN;
                            }
                            if (dot(SmoothN, -Dir) < 0.0)
                            {
                                // Grazing silhouette normal guard (GeometryCompiler ViewportRasterization.js parity)
                                SmoothN = normalize(SmoothN - Dir * (dot(SmoothN, -Dir) - 0.02));
                            }

                            uint   MetaWord = asuint(SceneTriangles[TriIdx].Corner0Pad.w) & 0x3FFFFFFFu;
                            uint   UvWordA  = asuint(SceneTriangles[TriIdx].Normal0Pad.w) & 0x3FFFFFFFu;
                            uint   UvWordB  = asuint(SceneTriangles[TriIdx].Normal1Pad.w) & 0x3FFFFFFFu;
                            float2 Uv0      = float2(float(UvWordA & 0x3FFu), float((UvWordA >> 10u) & 0x3FFu)) * (4.0 / 1023.0);
                            float2 Uv1      = float2(float((UvWordA >> 20u) & 0x3FFu), float(UvWordB & 0x3FFu)) * (4.0 / 1023.0);
                            float2 Uv2      = float2(float((UvWordB >> 10u) & 0x3FFu), float((UvWordB >> 20u) & 0x3FFu)) * (4.0 / 1023.0);

                            float  DistE01  = BaryUV.y * Area2 / max(1.0e-6, length(Edge01));
                            float  DistE12  = W0 * Area2 / max(1.0e-6, length(Edge02 - Edge01));
                            float  DistE20  = BaryUV.x * Area2 / max(1.0e-6, length(Edge02));
                            uint   SeamMask = (MetaWord >> 8u) & 0x7u;
                            float  SeamDist = 1.0e9;
                            if ((SeamMask & 1u) != 0u) SeamDist = min(SeamDist, DistE01);
                            if ((SeamMask & 2u) != 0u) SeamDist = min(SeamDist, DistE12);
                            if ((SeamMask & 4u) != 0u) SeamDist = min(SeamDist, DistE20);

                            Res.GeomNormal      = RawGeom;
                            Res.ShadingNormal   = SmoothN;
                            Res.MaterialSlot    = UnpackTriangleMaterialSlot(N2Slot.w);
                            Res.LodLevel        = MetaWord & 0xFu;
                            Res.MaxLodLevel     = (MetaWord >> 4u) & 0xFu;
                            Res.SeamEdgeMask    = SeamMask;
                            Res.GroupOrdinal    = (MetaWord >> 11u) & 0x7FFFFu;
                            Res.ClusterOrdinal  = TriClustOrd;
                            Res.TriangleOrdinal = TriIdx;
                            Res.SelfErrorMeters = max(0.0, SceneTriangles[TriIdx].Edge02Pad.w);
                            Res.EdgeDistMeters  = min(DistE01, min(DistE12, DistE20));
                            Res.SeamDistMeters  = SeamDist;
                            Res.SurfaceUv       = Uv0 * W0 + Uv1 * BaryUV.x + Uv2 * BaryUV.y;
                        }
                    }
                }
            }
            else if (StackTop < 28)
            {
                Stack[++StackTop] = Ref;
            }
        }
    }
    return Res;
}

[noinline]
bool TraceSceneAnyHit(float3 Origin, float3 Dir, float MinT, float MaxT)
{
    uint CwbvhTlasCount = WorldUniforms.SurfelStepControl.w;
    uint ActiveClips    = (WorldUniforms.GiPortalCounts.w >> 8u) & 0xFFu;
    if (CwbvhTlasCount > 0u && ActiveClips == 0u)
    {
        return TraceSceneAnyHitCwbvh8(Origin, Dir, MinT, MaxT, CwbvhTlasCount);
    }

    uint EntryCount = uint(WorldUniforms.SkyRadianceBvhCount.w + 0.5);
    if (EntryCount == 0u) return false;

    float3 SafeDir = select(abs(Dir) > float3(1.0e-8), Dir, float3(1.0e-8));
    float3 InvDir  = 1.0 / SafeDir;

    uint Stack[32];
    int  StackTop = 0;
    Stack[0]      = 0u;

    while (StackTop >= 0)
    {
        uint CurIdx = Stack[StackTop--];
        if (CurIdx >= EntryCount) continue;

        float4 BoxT = IntersectFourBoxes(Origin, InvDir, MinT, MaxT, CurIdx);
        uint4  Refs = SceneBvhEntries[CurIdx].BranchReference;
        uint4  Cnts = SceneBvhEntries[CurIdx].BranchPrimitiveCount;

        for (uint Lane = 0u; Lane < 4u; ++Lane)
        {
            if (BoxT[Lane] >= MaxT) continue;
            uint Ref = Refs[Lane];
            uint Cnt = Cnts[Lane];
            if (Ref == 0xFFFFFFFFu) continue;

            uint GatePlusOne = Cnt >> 4u;
            if (GatePlusOne != 0u && !QueryClusterBitActive(GatePlusOne - 1u)) continue;

            uint TriCnt = Cnt & 0xFu;
            if (TriCnt > 0u)
            {
                uint Start = Ref & 0x7FFFFFFFu;
                for (uint P = 0u; P < TriCnt; ++P)
                {
                    if (IntersectTriangleShadowMT(Origin, Dir, MinT, MaxT, Start + P))
                    {
                        return true;
                    }
                }
            }
            else if (StackTop < 28)
            {
                Stack[++StackTop] = Ref;
            }
        }
    }
    return false;
}

//------------------------------------------------------------------------------------------------------------------------
//                  BAKED GLOBAL DISTANCE FIELD (2-CASCADE 96^3 SIGNED SDF) & 2-BOUNCE 3D RADIOSITY PYRAMID
//------------------------------------------------------------------------------------------------------------------------

bool IsGlobalDistanceFieldReady()
{
#ifdef FRONTIER_DISABLE_GDF_SHADOWS
    return false;
#else
    return (WorldUniforms.GlobalDistanceBakeControl.z != 0u) &&
           (WorldUniforms.GlobalDistanceFineCenterSpan.w > 0.05);
#endif
}

uint QuerySdfShadowMarchSteps()
{
    uint Steps = WorldUniforms.SelectionOutlineSpan.z;
    return (Steps >= 8u && Steps <= 128u) ? Steps : 32u;
}

uint3 WrapGdfToroidalCoord(int3 WorldCell)
{
    return uint3(WorldCell & int3(GdfGridRes - 1u));
}

float QueryFineGdfVoxelSize()
{
    return (2.0 * max(0.25, WorldUniforms.GlobalDistanceCascadeCenterSpan[0].w)) / float(GdfGridRes);
}

float SampleLocalAssetSignedSdf(
    uint   VoxelFloatOffset,
    uint3  Res,
    float3 LocalMin,
    float3 LocalMax,
    float3 LocalP)
{
    float3 Span     = max(float3(1.0e-5), LocalMax - LocalMin);
    float3 ClampedP = clamp(LocalP, LocalMin, LocalMax);
    float3 Outside  = LocalP - ClampedP;
    float  OutDist  = length(Outside);

    float3 MaxIdxF = float3(max(uint3(1u), Res) - 1u);
    float3 GridF   = saturate((ClampedP - LocalMin) / Span) * MaxIdxF;
    uint3  Idx0    = min(uint3(floor(GridF)), max(uint3(1u), Res) - 1u);
    uint3  Idx1    = min(Idx0 + 1u, max(uint3(1u), Res) - 1u);
    float3 Frac    = GridF - float3(Idx0);

    uint StrideY   = Res.x;
    uint StrideZ   = Res.x * Res.y;
    uint Origin000 = VoxelFloatOffset + Idx0.z * StrideZ + Idx0.y * StrideY + Idx0.x;
    uint OffX      = Idx1.x - Idx0.x;
    uint OffY      = (Idx1.y - Idx0.y) * StrideY;
    uint OffZ      = (Idx1.z - Idx0.z) * StrideZ;

    float C000 = LocalAssetSdfVoxelBuffer[Origin000];
    float C100 = LocalAssetSdfVoxelBuffer[Origin000 + OffX];
    float C010 = LocalAssetSdfVoxelBuffer[Origin000 + OffY];
    float C110 = LocalAssetSdfVoxelBuffer[Origin000 + OffX + OffY];
    float C001 = LocalAssetSdfVoxelBuffer[Origin000 + OffZ];
    float C101 = LocalAssetSdfVoxelBuffer[Origin000 + OffX + OffZ];
    float C011 = LocalAssetSdfVoxelBuffer[Origin000 + OffY + OffZ];
    float C111 = LocalAssetSdfVoxelBuffer[Origin000 + OffX + OffY + OffZ];

    float C00 = lerp(C000, C100, Frac.x);
    float C10 = lerp(C010, C110, Frac.x);
    float C01 = lerp(C001, C101, Frac.x);
    float C11 = lerp(C011, C111, Frac.x);
    float C0  = lerp(C00, C10, Frac.y);
    float C1  = lerp(C01, C11, Frac.y);
    float GridDist = lerp(C0, C1, Frac.z);
    return (OutDist > 1.0e-5) ? sqrt(max(0.0, GridDist) * max(0.0, GridDist) + OutDist * OutDist) : GridDist;
}

float EvaluateAnalyticalPrimitiveLocalSdf(uint ShapeCode, float3 HalfExt, float3 P)
{
    if (ShapeCode == 2u) // Sphere
    {
        float R = max(1.0e-4, max(HalfExt.x, max(HalfExt.y, HalfExt.z)));
        return length(P) - R;
    }
    if (ShapeCode == 3u) // Cylinder (Z-axis)
    {
        float Rad = max(1.0e-4, max(HalfExt.x, HalfExt.y));
        float Hz  = max(1.0e-4, HalfExt.z);
        float2 D  = float2(length(P.xy) - Rad, abs(P.z) - Hz);
        return min(max(D.x, D.y), 0.0) + length(max(D, float2(0.0)));
    }
    if (ShapeCode == 4u) // Cone (Z-axis, tip at +Hz, foot radius Rad at -Hz)
    {
        float Rad = max(1.0e-4, max(HalfExt.x, HalfExt.y));
        float Hz  = max(1.0e-4, HalfExt.z);
        float H2  = 2.0 * Hz;
        float2 Q  = float2(length(P.xy), P.z - Hz);
        float2 K1 = float2(0.0, 0.0);
        float2 K2 = float2(-Rad, H2);
        float2 Ca = float2(Q.x - min(Q.x, (Q.y < 0.0) ? 0.0 : Rad), abs(Q.y + Hz) - Hz);
        float2 Cb = Q - K1 + K2 * saturate(dot(K1 - Q, K2) / max(1.0e-8, dot(K2, K2)));
        float  S  = (Cb.x < 0.0 && Ca.y < 0.0) ? -1.0 : 1.0;
        return S * sqrt(max(0.0, min(dot(Ca, Ca), dot(Cb, Cb))));
    }
    if (ShapeCode == 5u) // Torus (XY-plane)
    {
        float MinorR = max(1.0e-4, HalfExt.z);
        float MajorR = max(MinorR, max(HalfExt.x, HalfExt.y) - MinorR);
        float2 Q = float2(length(P.xy) - MajorR, P.z);
        return length(Q) - MinorR;
    }
    // Default ShapeCode == 1u: Box
    float3 Q = abs(P) - HalfExt;
    return length(max(Q, float3(0.0))) + min(max(Q.x, max(Q.y, Q.z)), 0.0);
}

float EvaluateInstanceLocalSdf(GpuDynamicLocalSdfInstance144 Inst, uint ShapeCode, uint3 Res, float3 LocalP)
{
    if (ShapeCode == 0u)
    {
        return SampleLocalAssetSignedSdf(
            Inst.ResolutionOffset.z,
            Res,
            Inst.LocalMinPad.xyz,
            Inst.LocalMaxPad.xyz,
            LocalP);
    }
    float3 BoxCenter = 0.5 * (Inst.LocalMinPad.xyz + Inst.LocalMaxPad.xyz);
    float3 BoxHalf   = max(float3(1.0e-4), 0.5 * (Inst.LocalMaxPad.xyz - Inst.LocalMinPad.xyz));
    return EvaluateAnalyticalPrimitiveLocalSdf(ShapeCode, BoxHalf, LocalP - BoxCenter);
}

float2 SampleGlobalDistanceCascade(uint CascadeIdx, float3 WorldPos)
{
    float4 CenterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[CascadeIdx];
    float  HalfSpan   = CenterSpan.w;
    if (HalfSpan <= 0.01)
    {
        return float2(10.0, 0.0);
    }

    float3 LogicalNorm = (WorldPos - CenterSpan.xyz) / (2.0 * HalfSpan) + 0.5;
    float  Margin      = 1.25 / float(GdfGridRes);
    if (any(LogicalNorm < float3(Margin)) || any(LogicalNorm > float3(1.0 - Margin)))
    {
        return float2(HalfSpan, 0.0);
    }

    int3   MinCell     = WorldUniforms.GlobalDistanceCascadeMinCell[CascadeIdx].xyz;
    float3 ToroidalUvw = LogicalNorm + float3(WrapGdfToroidalCoord(MinCell)) * (1.0 / float(GdfGridRes));
    float  Dist        = HalfSpan;
    if (CascadeIdx == 0u)      Dist = GdfFineTex3D.SampleLevel(ToroidalUvw, 0.0);
    else if (CascadeIdx == 1u) Dist = GdfCoarseTex3D.SampleLevel(ToroidalUvw, 0.0);
    else if (CascadeIdx == 2u) Dist = GdfCascade2Tex3D.SampleLevel(ToroidalUvw, 0.0);
    else                       Dist = GdfCascade3Tex3D.SampleLevel(ToroidalUvw, 0.0);
    return float2(Dist, 1.0);
}

float SampleGlobalDistanceBrickMin(uint CascadeIdx, float3 WorldPos)
{
    float4 CenterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[CascadeIdx];
    float  HalfSpan   = CenterSpan.w;
    if (HalfSpan <= 0.01)
    {
        return 0.0;
    }

    float3 LogicalNorm = (WorldPos - CenterSpan.xyz) / (2.0 * HalfSpan) + 0.5;
    if (any(LogicalNorm < float3(0.02)) || any(LogicalNorm > float3(0.98)))
    {
        return 0.0;
    }

    int3  MinBrick  = WorldUniforms.GlobalDistanceCascadeMinCell[CascadeIdx].xyz >> int3(3);
    int3  LocalB    = clamp(int3(floor(LogicalNorm * 16.0)), int3(0), int3(15));
    int3  PhysB     = (MinBrick + LocalB) & int3(15);
    if (CascadeIdx == 0u)      return GdfBrickMin0Tex3D.Load(int4(PhysB, 0));
    else if (CascadeIdx == 1u) return GdfBrickMin1Tex3D.Load(int4(PhysB, 0));
    else if (CascadeIdx == 2u) return GdfBrickMin2Tex3D.Load(int4(PhysB, 0));
    return GdfBrickMin3Tex3D.Load(int4(PhysB, 0));
}

//------------------------------------------------------------------------------------------------------------------------
//                                        SDF CLIPMAP & BILATERAL AO CONSTANTS
//------------------------------------------------------------------------------------------------------------------------

static const float UdfTruncationVoxelMultiple     = 12.0;       // [count] - UE5 GDF truncation ceiling in local voxel multiples (0.75m fine on 128^3)
static const float CascadeBorderInnerMargin       = 0.0;        // [-]     - Outer normalized margin where cascade fades out
static const float CascadeBorderOuterMargin       = 0.10;       // [-]     - Inner normalized margin where cascade reaches 1
static const float FineCascadeFullWeightThreshold = 0.999;      // [-]     - Weight threshold skipping coarse cascade blend
static const float FineCascadeMinHalfSpanMeters   = 0.1;        // [m]     - Safety floor on fine clipmap half-extent
static const float CoarseCascadeMinHalfSpanMeters = 0.5;        // [m]     - Safety floor on coarse clipmap half-extent
static const float ValidAnalyticGroundFloorZ      = -1.0e8;     // [m]     - Lower validity floor for analytic ground datum
static const float CoarseAoOuterFadeRatio         = 0.98;       // [-]     - Normalized coarse radius where SDF AO fades to 1
static const float CoarseAoInnerFadeRatio         = 0.76;       // [-]     - Normalized coarse radius of full SDF AO weight
static const float GoldenAngleRadians             = 2.39996323; // [rad]   - Fibonacci hemisphere golden angle pi*(3-sqrt(5))
static const float IgnSpatialScaleX               = 0.06711056; // [-]     - Jimenez interleaved gradient noise X frequency
static const float IgnSpatialScaleY               = 0.00583715; // [-]     - Jimenez interleaved gradient noise Y frequency
static const float IgnOuterMultiplier             = 52.9829189; // [-]     - Jimenez interleaved gradient noise outer scale
static const uint  UdfAoRayCount                  = 8u;         // [count] - Cosine-hemisphere signed SDF sphere-trace rays/pixel
static const uint  UdfAoMaxMarchSteps             = 16u;        // [count] - Maximum sphere-tracing steps along each AO ray
static const float UdfAoTraceRadiusMeters         = 1.15;       // [m]     - Physical ambient occlusion reach in world space
static const float UdfAoSurfaceBiasMeters         = 0.014;      // [m]     - Minimum normal lift preventing receiver self-hit
static const float UdfAoCellLiftScale             = 0.28;       // [-]     - Origin normal lift in fine clipmap voxel units (~2.5 cm on 96^3)
static const float UdfAoGeomLiftBlend             = 0.60;       // [-]     - Geometric normal weight in ray origin lift axis
static const float UdfAoShadingLiftBlend          = 0.40;       // [-]     - Shading normal weight in ray origin lift axis
static const float UdfAoMinGeomCosine             = 0.05;       // [-]     - Grazing clamp lifting rays above triangle plane
static const float UdfAoGroundRaySlopeFloor       = 1.0e-4;     // [-]     - Downward Z slope threshold for exact floor hit
static const float UdfAoDirectHitOcclusion        = 1.0;        // [-]     - Full ray occlusion assigned on direct SDF hit
static const float UdfAoInitialPreviousDist       = 1.0e5;      // [m]     - Uninitialized previous-step distance floor
static const float UdfAoHitCellScale              = 0.14;       // [-]     - Direct surface hit threshold in local voxels (~1.2 cm)
static const float UdfAoMinApproachCellScale      = 0.08;       // [-]     - Step denominator floor for approach gradient
static const float UdfAoNearCellScale             = 0.65;       // [-]     - Near-surface cone floor in local voxel units
static const float UdfAoNearConeExpansion         = 1.05;       // [-]     - Cone aperture growth per meter of march travel
static const float UdfAoProximityStrength         = 0.88;       // [-]     - Soft proximity occlusion gain on approaching rays
static const float UdfAoUnderRelaxation           = 0.82;       // [-]     - Signed SDF sphere-trace step relaxation factor
static const float UdfAoMaxStepMeters             = 0.90;       // [m]     - Upper clamp on single SDF sphere-trace advance
static const float UdfAoMinimumStepFloor          = 1.0e-5;     // [m]     - Step termination floor avoiding thin-wall skips
static const uint  DenoiseFinalToneStackBit       = 1u;         // [mask]  - Final step tone-stack & display output bit
static const uint  DenoiseSpatialAoBit            = 2u;         // [mask]  - Joint-bilateral UDF AO spatial filter bit
static const uint  DenoiseSpatialSunBit           = 4u;         // [mask]  - Joint-bilateral solar shadow spatial filter bit
static const uint  DenoiseHalfResIndirectBit      = 8u;         // [mask]  - 2x2 joint-bilateral upsample of half-res AO/GI from PongIndirectIrradiance
static const uint  DenoiseTemporalSvgfBit         = 16u;        // [mask]  - SVGF temporal reprojection + variance-guided À-Trous filter bit
static const float DenoiseAoWorldFloorSq          = 0.004;      // [m^2]   - Minimum world-distance variance in AO kernel
static const float DenoiseAoWorldDistScale        = 0.006;      // [m]     - Distance-scaled world variance per camera meter
static const float DenoiseAoNormalPower           = 16.0;       // [-]     - Normal cosine exponent in bilateral AO filter
static const float DenoiseGiNormalPower           = 12.0;       // [-]     - Normal cosine exponent in bilateral GI filter
static const float DenoiseGiPlaneDecay            = 38.0;       // [1/m]   - Coplanar tangent-plane decay in GI filter
static const uint  DebugChannelFilteredAo         = 9u;         // [id]    - Bilaterally denoised UDF ambient occlusion view
static const uint  DebugChannelRawUdfAo           = 15u;        // [id]    - Unfiltered 12-ray UDF ambient occlusion view
static const uint  XeGtaoActiveBit                = 1u;         // [mask]  - Enable bit for Direct PBR screen-space GTAO
static const uint  InstanceSlotMask16             = 0xFFFFu;    // [mask]  - 16-bit mask unpacking material slot & counts
static const uint  InstanceActiveBitShift         = 16u;        // [idx]   - Bit shift marking active GDF instance entry
static const uint  InstanceGroundSlabBit          = 1u << 17u;  // [mask]  - Bit flag marking analytic horizontal ground slab
static const float SurfaceBandVoxelScale          = 1.45;       // [-]     - Fine cascade normal capture band in voxels
static const float RadiometricSurfaceBandScale    = 0.92;       // [-]     - Fine cascade radiosity band thickness in voxels
static const float MinimumBoxHalfExtentMeters     = 1.0e-4;     // [m]     - Safety floor on analytical primitive half-extent

float QueryGlobalDistanceAnalyticGroundZ()
{
    return asfloat(uint(WorldUniforms.GlobalDistanceFineToroidalCell.w));
}

uint QueryGlobalDistanceAnalyticGroundMaterialSlot()
{
    uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    return min(uint(WorldUniforms.GlobalDistanceCoarseToroidalCell.w), MatCount - 1u);
}

float EvaluateCascadeBorderWeight(float3 NormalizedOffsetAbs)
{
    float3 BorderMargin = 0.5 - NormalizedOffsetAbs * 0.5;
    float  ClosestEdge  = min(BorderMargin.x, min(BorderMargin.y, BorderMargin.z));
    return smoothstep(CascadeBorderInnerMargin, CascadeBorderOuterMargin, ClosestEdge);
}

float2 SampleGlobalDistanceVolumes(float3 WorldPosition)
{
    for (uint CascadeIdx = 0u; CascadeIdx < 4u; ++CascadeIdx)
    {
        float2 Res = SampleGlobalDistanceCascade(CascadeIdx, WorldPosition);
        if (Res.y > 0.5)
        {
            float  HalfSpan = max(FineCascadeMinHalfSpanMeters, WorldUniforms.GlobalDistanceCascadeCenterSpan[CascadeIdx].w);
            float  VoxSize  = (2.0 * HalfSpan) / float(GdfGridRes);
            float3 RelAbs   = abs(WorldPosition - WorldUniforms.GlobalDistanceCascadeCenterSpan[CascadeIdx].xyz) / HalfSpan;
            float  BorderW  = EvaluateCascadeBorderWeight(RelAbs);
            if (BorderW < FineCascadeFullWeightThreshold)
            {
                if (CascadeIdx < 3u)
                {
                    float2 NextRes = SampleGlobalDistanceCascade(CascadeIdx + 1u, WorldPosition);
                    if (NextRes.y > 0.5)
                    {
                        float NextHalf = max(CoarseCascadeMinHalfSpanMeters, WorldUniforms.GlobalDistanceCascadeCenterSpan[CascadeIdx + 1u].w);
                        float NextVox  = (2.0 * NextHalf) / float(GdfGridRes);
                        return float2(lerp(NextRes.x, Res.x, BorderW), lerp(NextVox, VoxSize, BorderW));
                    }
                }
                else
                {
                    float MaxTrunc = VoxSize * UdfTruncationVoxelMultiple;
                    return float2(lerp(MaxTrunc, Res.x, BorderW), VoxSize);
                }
            }
            return float2(Res.x, VoxSize);
        }
    }

    float OuterHalf = max(CoarseCascadeMinHalfSpanMeters, WorldUniforms.GlobalDistanceCascadeCenterSpan[3].w);
    float OuterVox  = (2.0 * OuterHalf) / float(GdfGridRes);
    return float2(OuterVox * UdfTruncationVoxelMultiple, OuterVox);
}

// Strict O(1) brick-level empty-space lower bound at WorldPosition (0 loops, 1 texel load)
float SampleGlobalDistanceEmptyJump(float3 WorldPosition)
{
    for (uint CascadeIdx = 0u; CascadeIdx < 4u; ++CascadeIdx)
    {
        float4 CenterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[CascadeIdx];
        if (CenterSpan.w > 0.01)
        {
            float3 RelAbs = abs(WorldPosition - CenterSpan.xyz) / CenterSpan.w;
            if (max(RelAbs.x, max(RelAbs.y, RelAbs.z)) < 0.90)
            {
                return SampleGlobalDistanceBrickMin(CascadeIdx, WorldPosition);
            }
        }
    }
    return 0.0;
}

float2 SampleGlobalDistanceWorld(float3 WorldPosition)
{
    float2 Vol          = SampleGlobalDistanceVolumes(WorldPosition);
    float  GroundPlaneZ = QueryGlobalDistanceAnalyticGroundZ();
    if (GroundPlaneZ > ValidAnalyticGroundFloorZ)
    {
        Vol.x = min(Vol.x, WorldPosition.z - GroundPlaneZ);
    }
    return Vol;
}

float EvaluateInterleavedGradientNoise01(uint2 PixelXY)
{
    return frac(IgnOuterMultiplier * frac(float(PixelXY.x) * IgnSpatialScaleX + float(PixelXY.y) * IgnSpatialScaleY));
}

float SmoothMinQuadratic(float A, float B, float K)
{
    if (K <= 1.0e-5)
    {
        return min(A, B);
    }
    float H = saturate(0.5 + 0.5 * (B - A) / K);
    return lerp(B, A, H) - K * H * (1.0 - H);
}

float EvaluateTaperedBoneCapsuleSdf(float3 P, GpuBoneCapsule32 Cap)
{
    float3 A  = Cap.JointStartRadius.xyz;
    float3 B  = Cap.JointEndRadius.xyz;
    float3 Pa = P - A;
    float3 Ba = B - A;
    float  LenSq = max(1.0e-6, dot(Ba, Ba));
    float  H  = saturate(dot(Pa, Ba) / LenSq);
    float  R  = lerp(Cap.JointStartRadius.w, Cap.JointEndRadius.w, H);
    return length(Pa - Ba * H) - R;
}

// Strict O(1) Global Distance Field query: ZERO per-ray instance loops and ZERO per-ray bone capsule loops!
// Every static mesh, dynamic moving instance, and deforming bone capsule is composited into the 4-cascade 128^3 GDF.
float2 SampleShadowSignedDistance(float3 WorldPosition)
{
    return SampleGlobalDistanceVolumes(WorldPosition);
}

// Closed-form 2D circle-strip coverage antiderivative for a thin rod/capsule crossing a circular light cone:
//   F(x) = (1/pi) * (x*sqrt(1 - x^2) + asin(x)) ~= 0.5 * x * (1.2732395 - 0.2732395 * x * x)  for x in [-1, 1]
// Exact at {-1, 0, +1} with exact derivative 2/pi at x=0 and < 0.015 max error (zero trig/sqrt!).
float EvaluateCircleStripAntiderivative(float X)
{
    float C = clamp(X, -1.0, 1.0);
    return 0.5 * C * (1.2732395 - 0.2732395 * C * C);
}

// Closed-form exact analytical ray-to-tapered-capsule cone visibility:
// Evaluates once per entered Cascade-0 brick (eliminating per-step capsule loops & 5 mm crawls!) and replaces
// the old smoothstep(-0.35, 1.05, d/ConeRad) threshold that mathematically prevented thin 1.5 cm tripod legs
// from ever casting a crisp dark umbra.
float EvaluateRayCapsuleConeVisibility(
    float3           RayOrigin,
    float3           RayDir,
    float3           SurfaceOrigin,
    float3           GeomN,
    float            TMin,
    float            TMax,
    float            EffTan,
    float            FixedLightRadius,
    float            LightDist,
    bool             PointHard,
    GpuBoneCapsule32 Cap)
{
    float3 A   = Cap.JointStartRadius.xyz;
    float3 B   = Cap.JointEndRadius.xyz;
    float3 U   = B - A;
    float3 W0  = RayOrigin - A;

    float UU   = dot(U, U);
    float DU   = dot(RayDir, U);
    float DW0  = dot(RayDir, W0);
    float UW0  = dot(U, W0);
    float Den  = max(1.0e-6, UU - DU * DU);

    float S = (UU > 1.0e-7) ? saturate((UW0 - DU * DW0) / Den) : 0.0;
    float T = clamp(S * DU - DW0, TMin, TMax);
    if (UU > 1.0e-7)
    {
        S = saturate((T * DU + UW0) / UU);
        T = clamp(S * DU - DW0, TMin, TMax);
    }

    float3 RayPt  = RayOrigin + RayDir * T;
    float3 CapPt  = A + U * S;
    float  H      = length(RayPt - CapPt);
    float  R      = max(0.004, lerp(Cap.JointStartRadius.w, Cap.JointEndRadius.w, S));

    float PlaneH = dot(RayPt - SurfaceOrigin, GeomN);
    float PlaneW = smoothstep(0.004, 0.016, PlaneH);
    if (PlaneW <= 1.0e-3)
    {
        return 1.0;
    }

    float RemSpan = max(1.0e-3, TMax - T);
    float ConeRad = PointHard
        ? 0.003
        : ((FixedLightRadius > 0.0)
            ? max(0.004, min(saturate(T / max(0.05, LightDist)) * FixedLightRadius, RemSpan * 0.65 + FixedLightRadius * 0.05))
            : max(0.004, min(T * EffTan, RemSpan * 0.55)));
    if (H >= R + ConeRad)
    {
        return 1.0;
    }

    float InvC     = 1.0 / max(1.0e-4, ConeRad);
    float StripA   = (H - R) * InvC;
    float StripB   = (H + R) * InvC;
    float Coverage = saturate(EvaluateCircleStripAntiderivative(StripB) - EvaluateCircleStripAntiderivative(StripA));
    if (H < R && ConeRad > R)
    {
        float CoreFrac = saturate(1.0 - H / R);
        Coverage = max(Coverage, saturate((1.45 * R / ConeRad) * (0.65 + 0.35 * CoreFrac)));
    }
    return 1.0 - Coverage * PlaneW;
}

// Evaluates Cascade-0 persistent brick exact analytical capsules ONCE per brick transition (O(1) brick cache)
// and returns exact analytical instance signed distance only when the brick actually contains non-ground analytical shapes.
float EvaluateCascade0BrickExactOccluders(
    float3     SampleP,
    float3     RayOrigin,
    float3     RayDir,
    float3     SurfaceOrigin,
    float3     GeomN,
    float      TMin,
    float      TMax,
    float      EffTan,
    float      FixedLightRadius,
    float      LightDist,
    bool       PointHard,
    inout uint CachedBrickIdx,
    inout bool CachedBrickHasInst,
    inout float InOutCapsuleVis)
{
    float4 Cas0Span = WorldUniforms.GlobalDistanceCascadeCenterSpan[0];
    if (Cas0Span.w <= 0.05)
    {
        return 1.0e5;
    }
    float3 RelAbs = abs(SampleP - Cas0Span.xyz) / Cas0Span.w;
    if (max(RelAbs.x, max(RelAbs.y, RelAbs.z)) >= 0.96)
    {
        return 1.0e5;
    }

    float Vox0      = (2.0 * Cas0Span.w) / float(GdfGridRes);
    int3  WorldCell = int3(floor(SampleP / Vox0));
    uint3 PhysBrick = uint3((WorldCell >> int3(3)) & int3(15));
    uint  BrickIdx  = PhysBrick.z * 256u + PhysBrick.y * 16u + PhysBrick.x;

    uint InstCnt = 0u;
    if (BrickIdx != CachedBrickIdx)
    {
        // New brick entered: load 16-byte header once, analytically intersect every capsule in this brick once!
        uint4 Header = Cascade0BrickBuckets[BrickIdx].PackedHeader;
        InstCnt      = min(16u, Header.y);
        uint CapCnt  = min(16u, Header.z);
        CachedBrickIdx     = BrickIdx;
        CachedBrickHasInst = (InstCnt > 0u);

        uint TotalCaps = min(512u, WorldUniforms.GiPortalCounts.y);
        for (uint C = 0u; C < CapCnt; ++C)
        {
            uint CapIdx = Cascade0BrickBuckets[BrickIdx].CapsuleIndices[C];
            if (CapIdx < TotalCaps)
            {
                float CapV = EvaluateRayCapsuleConeVisibility(
                    RayOrigin,
                    RayDir,
                    SurfaceOrigin,
                    GeomN,
                    TMin,
                    TMax,
                    EffTan,
                    FixedLightRadius,
                    LightDist,
                    PointHard,
                    DeformingBoneCapsuleBuffer[CapIdx]);
                InOutCapsuleVis = min(InOutCapsuleVis, CapV);
                if (InOutCapsuleVis <= 0.005)
                {
                    return 1.0e5;
                }
            }
        }
    }
    else if (!CachedBrickHasInst)
    {
        return 1.0e5;
    }
    else
    {
        InstCnt = min(16u, Cascade0BrickBuckets[BrickIdx].PackedHeader.y);
    }

    if (InstCnt == 0u)
    {
        return 1.0e5;
    }

    float BestD = 1.0e5;
    uint TotalInsts = WorldUniforms.GlobalDistanceBakeControl.w;
    for (uint I = 0u; I < InstCnt; ++I)
    {
        uint InstIdx = Cascade0BrickBuckets[BrickIdx].InstanceIndices[I];
        if (InstIdx >= TotalInsts)
        {
            continue;
        }
        GpuDynamicLocalSdfInstance144 Inst = DynamicLocalSdfInstanceBuffer[InstIdx];
        uint ShapeCode = Inst.ResolutionOffset.y >> 16u;
        uint ActiveBit = (Inst.ResolutionOffset.w >> InstanceActiveBitShift) & 1u;
        uint GroundBit = Inst.ResolutionOffset.w & InstanceGroundSlabBit;
        if (ShapeCode == 0u || ActiveBit == 0u || GroundBit != 0u)
        {
            continue;
        }
        float3 LocalP = float3(
            dot(Inst.WorldToLocalRow0.xyz, SampleP) + Inst.WorldToLocalRow0.w,
            dot(Inst.WorldToLocalRow1.xyz, SampleP) + Inst.WorldToLocalRow1.w,
            dot(Inst.WorldToLocalRow2.xyz, SampleP) + Inst.WorldToLocalRow2.w);
        float3 BoxCenter = 0.5 * (Inst.LocalMinPad.xyz + Inst.LocalMaxPad.xyz);
        float3 BoxHalf   = max(float3(1.0e-4), 0.5 * (Inst.LocalMaxPad.xyz - Inst.LocalMinPad.xyz));
        float  LocalD    = EvaluateAnalyticalPrimitiveLocalSdf(ShapeCode, BoxHalf, LocalP - BoxCenter);
        float  WorldD    = LocalD * max(1.0e-4, Inst.LocalToWorldNormRow0.w);
        BestD            = min(BestD, WorldD);
    }
    return BestD;
}

// 6-tap Reversed-Z Screen-Space Contact Shadow (0.015 .. 0.18 m): catches sub-centimeter feet & screws
// directly from PrimaryVisDepthTex2D with ZERO BVH rays. Automatically inactive during offscreen GI/surfel passes.
[noinline]
float TraceScreenSpaceContactShadow(
    float3 Origin,
    float3 GeomN,
    float3 LightDir,
    float  MaxDist,
    float  Jitter01)
{
    if ((WorldUniforms.AtmosphereMaskPad.w & (1u << 24u)) == 0u)
    {
        return 1.0;
    }
    float NdotL = dot(GeomN, LightDir);
    float GrazingFade = smoothstep(0.02, 0.14, NdotL);
    if (GrazingFade <= 1.0e-3)
    {
        return 1.0;
    }

    float MaxContactT = min(0.18, MaxDist - 0.03);
    if (MaxContactT <= 0.025)
    {
        return 1.0;
    }

    float3 CamO   = WorldUniforms.CameraOriginTanX.xyz;
    float3 CamR   = WorldUniforms.CameraRightTanY.xyz;
    float3 CamU   = WorldUniforms.CameraUpWidth.xyz;
    float3 CamF   = WorldUniforms.CameraForwardHeight.xyz;
    float  TanX   = max(1.0e-5, WorldUniforms.CameraOriginTanX.w);
    float  TanY   = max(1.0e-5, WorldUniforms.CameraRightTanY.w);
    float  ZNear  = 0.08;
    float  ZFar   = max(120.0, WorldUniforms.SolarIrradiancePad.w);

    float3 StartP = Origin + GeomN * 0.008;
    float  StepT  = MaxContactT * (1.0 / 6.0);
    float  Occl   = 0.0;

    [loop]
    for (uint S = 0u; S < 6u; ++S)
    {
        float  T       = (float(S) + 0.25 + 0.70 * Jitter01) * StepT;
        float3 SampleP = StartP + LightDir * T;
        float3 Rel     = SampleP - CamO;
        float  Vz      = dot(Rel, CamF);
        if (Vz <= ZNear + 0.01 || Vz >= ZFar)
        {
            continue;
        }
        float  NdcX =  dot(Rel, CamR) / (Vz * TanX);
        float  NdcY = -dot(Rel, CamU) / (Vz * TanY);
        float2 Uv   = float2(0.5 + 0.5 * NdcX, 0.5 + 0.5 * NdcY);
        if (Uv.x <= 0.004 || Uv.x >= 0.996 || Uv.y <= 0.004 || Uv.y >= 0.996)
        {
            continue;
        }

        float DepthZ = PrimaryVisDepthTex2D.SampleLevel(Uv, 0.0);
        if (DepthZ <= 1.0e-6)
        {
            continue;
        }
        float SampledVz = (ZNear * ZFar) / (ZNear + DepthZ * (ZFar - ZNear));
        float DepthDiff = Vz - SampledVz;
        float Thickness = clamp(0.032 + 0.004 * Vz, 0.032, 0.13);
        if (DepthDiff > 0.006 && DepthDiff < Thickness)
        {
            float EdgeFade = saturate(min(min(Uv.x, 1.0 - Uv.x), min(Uv.y, 1.0 - Uv.y)) * 35.0);
            float DistFade = smoothstep(MaxContactT, MaxContactT * 0.68, T);
            float ThickFade = smoothstep(Thickness, Thickness * 0.55, DepthDiff);
            Occl = max(Occl, EdgeFade * DistFade * ThickFade);
            if (Occl >= 0.98)
            {
                break;
            }
        }
    }

    return 1.0 - Occl * GrazingFade;
}

// Pure 0-BVH, O(1)-per-step 4-cascade Global Distance Field cone march with brick-transition analytical ray-capsule
// coverage (crisp 1.5 cm tripod legs without 5 mm crawls!), brick-min empty-space leap, and Reversed-Z contact shadow.
[noinline]
float TraceGlobalDistanceConeOnly(
    float3 Origin,
    float3 GeomN,
    float3 Dir,
    float  MaxDist,
    float  ConeTan,
    bool   PointHard,
    uint   MaxSteps,
    float  StartJitter01 = 0.5)
{
    if (MaxDist <= 0.04 || !IsGlobalDistanceFieldReady())
    {
        return 1.0;
    }

    float4 OuterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[3];
    float  OuterHalf = max(CoarseCascadeMinHalfSpanMeters, OuterSpan.w);
    float3 OuterRel  = abs(Origin - OuterSpan.xyz) / OuterHalf;
    if (max(OuterRel.x, max(OuterRel.y, OuterRel.z)) >= 0.98)
    {
        return 1.0;
    }

    float  Vox0         = QueryFineGdfVoxelSize();
    float  BrickMaxStep = Vox0 * 5.5; // < 8*Vox0 brick width so Cascade-0 march visits every brick along ray
    float3 RayOrigin    = Origin + GeomN * max(0.012, Vox0 * 0.22);
    float  EndMargin    = max(0.035, Vox0 * 0.60);
    float  SafeMax      = MaxDist - EndMargin;
    float  EffTan       = max(0.010, ConeTan);
    float  StartT       = max(0.024, Vox0 * 0.42);
    float  T            = max(0.020, StartT + (StartJitter01 - 0.5) * (Vox0 * 0.22));
    if (SafeMax <= T + 0.01)
    {
        return 1.0;
    }

    float GroundPlaneZ = QueryGlobalDistanceAnalyticGroundZ();
    bool  CheckGround  = (GroundPlaneZ > ValidAnalyticGroundFloorZ) && (Dir.z < -1.0e-4);

    float MinRatio           = 2.0;
    float CapsuleVis         = 1.0;
    float PrevD              = 1.0e5;
    float PrevT              = T;
    bool  HasPrev            = false;
    uint  CachedBrickIdx     = 0xFFFFFFFFu;
    bool  CachedBrickHasInst = false;

    [loop]
    for (uint Step = 0u; Step < MaxSteps; ++Step)
    {
        if (T >= SafeMax)
        {
            break;
        }

        float3 SampleP   = RayOrigin + Dir * T;
        float2 SdfSample = SampleGlobalDistanceVolumes(SampleP);
        float  Dist      = SdfSample.x;
        float  LocalVox  = SdfSample.y;
        if (CheckGround)
        {
            Dist = min(Dist, SampleP.z - GroundPlaneZ);
        }

        // Exact analytical ray-capsule coverage evaluated ONCE per entered Cascade-0 brick!
        float ExactInstDist = EvaluateCascade0BrickExactOccluders(
            SampleP,
            RayOrigin,
            Dir,
            Origin,
            GeomN,
            0.010,
            SafeMax,
            EffTan,
            0.0,
            SafeMax,
            PointHard,
            CachedBrickIdx,
            CachedBrickHasInst,
            CapsuleVis);
        if (CapsuleVis <= 0.005)
        {
            return 0.0;
        }

        float PlaneHeight    = dot(SampleP - Origin, GeomN);
        float PlaneFade      = smoothstep(0.014, max(0.075, LocalVox * 1.35), PlaneHeight);
        float ExactPlaneFade = smoothstep(0.004, 0.018, PlaneHeight);

        // Closest-approach refinement along [PrevT, T] eliminates step-phase banding in penumbrae
        float EvalDist = Dist;
        float EvalT    = T;
        if (HasPrev && Dist > 0.0 && PrevD > 0.0)
        {
            float StepH = T - PrevT;
            if (StepH > 1.0e-4 && abs(PrevD - Dist) < StepH && (PrevD + Dist) > StepH)
            {
                float ProjX = (StepH * StepH + PrevD * PrevD - Dist * Dist) / (2.0 * StepH);
                if (ProjX > 0.0 && ProjX < StepH)
                {
                    float PerpD = sqrt(max(0.0, PrevD * PrevD - ProjX * ProjX));
                    if (PerpD < EvalDist)
                    {
                        EvalDist = PerpD;
                        EvalT    = PrevT + ProjX;
                    }
                }
            }
        }

        if (PlaneFade > 1.0e-3)
        {
            float RemSpan = max(1.0e-3, SafeMax - EvalT);
            float ConeRad = PointHard
                ? max(0.010, LocalVox * 0.30)
                : max(max(0.018, LocalVox * 0.35), min(EvalT * EffTan, RemSpan * 0.55));
            float Ratio   = EvalDist / ConeRad;
            float GatedR  = lerp(2.0, Ratio, PlaneFade);
            MinRatio      = SmoothMinQuadratic(MinRatio, GatedR, PointHard ? 0.02 : 0.10);
        }

        if (ExactInstDist < 1.0e4 && ExactPlaneFade > 1.0e-3)
        {
            float ExactRemSpan = max(1.0e-3, SafeMax - T);
            float ExactConeRad = PointHard
                ? 0.004
                : max(0.004, min(T * EffTan, ExactRemSpan * 0.55));
            float ExactRatio   = ExactInstDist / ExactConeRad;
            MinRatio           = min(MinRatio, lerp(2.0, ExactRatio, ExactPlaneFade));
        }

        if (MinRatio <= -0.35)
        {
            return 0.0;
        }

        // Full-speed sphere-march + brick-min empty-space leap (ZERO 5 mm capsule crawl!)
        float SafeDist = min(max(0.0, Dist), max(0.0, ExactInstDist));
        float StepDist = SafeDist;
        if (ExactInstDist > 0.30 && SafeDist > LocalVox * 3.5 && !CheckGround)
        {
            float BrickMinD = SampleGlobalDistanceEmptyJump(SampleP);
            if (BrickMinD > SafeDist)
            {
                StepDist = max(SafeDist, BrickMinD * 0.85);
            }
        }

        float MinStep = max(0.018, LocalVox * 0.32);
        float StepAdv = max(
            MinStep,
            min(StepDist * 0.85, max(0.09, T * EffTan * 0.95)));
        if (ExactInstDist > 0.25 && StepDist > max(0.18, T * EffTan * 1.6))
        {
            StepAdv = max(StepAdv, StepDist * 0.90);
        }
        // Keep step below Cascade-0 brick width while inside Cascade 0 so zero capsule bricks are skipped
        if (LocalVox <= Vox0 * 1.25)
        {
            StepAdv = min(StepAdv, BrickMaxStep);
        }

        PrevD   = Dist;
        PrevT   = T;
        HasPrev = true;
        T      += StepAdv;
    }

    float SdfVis = PointHard
        ? smoothstep(-0.15, 0.35, MinRatio)
        : smoothstep(-0.35, 1.05, MinRatio);
    SdfVis = min(SdfVis, CapsuleVis);
    if (SdfVis > 0.06)
    {
        float ContactVis = TraceScreenSpaceContactShadow(Origin, GeomN, Dir, MaxDist, StartJitter01);
        SdfVis = min(SdfVis, ContactVis);
    }
    return SdfVis;
}

// Unified pure-SDF emissive area/sphere cone penumbra + Cascade-0 analytical ray-capsule coverage + contact shadow:
// Renders razor-crisp grounded shadows even from 1.5 cm tripod legs under nearby dynamic emissive orbs, with ZERO BVH rays!
[noinline]
float TraceGlobalDistanceEmissivePenumbra(
    float3 Origin,
    float3 GeomN,
    float3 LightCenter,
    float  LightRadius,
    uint   MaxSteps,
    bool   EnableContactShadow = true,
    float  StartJitter01 = 0.5)
{
    if (!IsGlobalDistanceFieldReady())
    {
        return 1.0;
    }

    float3 ToLight   = LightCenter - Origin;
    float  Dist      = length(ToLight);
    if (Dist <= max(0.05, LightRadius * 0.95))
    {
        return 1.0;
    }

    float  EffRad = max(0.04, LightRadius);
    float  Height = dot(ToLight, GeomN);
    if (Height <= -EffRad)
    {
        return 0.0;
    }

    // Horizon-lifted aim point matching the true unclipped visible hemisphere of the emitter
    float3 ConeTarget = LightCenter;
    if (Height < EffRad)
    {
        float LiftAmount = 0.5 * (EffRad - Height);
        ConeTarget       = LightCenter + GeomN * LiftAmount;
    }

    float3 ConeVec  = ConeTarget - Origin;
    float  ConeDist = length(ConeVec);
    if (ConeDist <= 0.04)
    {
        return 1.0;
    }
    float3 ConeDir   = ConeVec / ConeDist;
    float  MaxMarchT = max(0.04, ConeDist - EffRad * 1.04);

    float  Vox0               = QueryFineGdfVoxelSize();
    float  BrickMaxStep       = Vox0 * 5.5;
    float3 RayOrigin          = Origin + GeomN * max(0.012, Vox0 * 0.22);
    float  StartT             = max(0.022, Vox0 * 0.38);
    float  T                  = max(0.018, StartT + (StartJitter01 - 0.5) * (Vox0 * 0.22));
    if (MaxMarchT <= T + 0.01)
    {
        return 1.0;
    }
    float  MinRatio           = 2.0;
    float  CapsuleVis         = 1.0;
    float  PrevD              = 1.0e5;
    float  PrevT              = T;
    bool   HasPrev            = false;
    uint   CachedBrickIdx     = 0xFFFFFFFFu;
    bool   CachedBrickHasInst = false;

    [loop]
    for (uint Step = 0u; Step < MaxSteps; ++Step)
    {
        if (T >= MaxMarchT)
        {
            break;
        }

        float3 SampleP   = RayOrigin + ConeDir * T;
        float2 SdfSample = SampleGlobalDistanceVolumes(SampleP);
        float  DistSdf   = SdfSample.x;
        float  LocalVox  = SdfSample.y;
        float  ExactInstDist = EvaluateCascade0BrickExactOccluders(
            SampleP,
            RayOrigin,
            ConeDir,
            Origin,
            GeomN,
            0.010,
            MaxMarchT,
            EffRad / max(0.05, ConeDist),
            EffRad,
            ConeDist,
            false,
            CachedBrickIdx,
            CachedBrickHasInst,
            CapsuleVis);
        if (CapsuleVis <= 0.005)
        {
            return 0.0;
        }

        // Closest-approach refinement along [PrevT, T] eliminates step-phase banding in emissive penumbrae
        float EvalDist = DistSdf;
        float EvalT    = T;
        if (HasPrev && DistSdf > 0.0 && PrevD > 0.0)
        {
            float StepH = T - PrevT;
            if (StepH > 1.0e-4 && abs(PrevD - DistSdf) < StepH && (PrevD + DistSdf) > StepH)
            {
                float ProjX = (StepH * StepH + PrevD * PrevD - DistSdf * DistSdf) / (2.0 * StepH);
                if (ProjX > 0.0 && ProjX < StepH)
                {
                    float PerpD = sqrt(max(0.0, PrevD * PrevD - ProjX * ProjX));
                    if (PerpD < EvalDist)
                    {
                        EvalDist = PerpD;
                        EvalT    = PrevT + ProjX;
                    }
                }
            }
        }

        float  PlaneH         = dot(SampleP - Origin, GeomN);
        float  PlaneFade      = smoothstep(0.014, max(0.065, LocalVox * 1.15), PlaneH);
        float  ExactPlaneFade = smoothstep(0.004, 0.018, PlaneH);
        float  Frac           = saturate(EvalT / max(0.05, ConeDist));
        // Exact spherical-emitter cone aperture from receiver point (r=0 at receiver, r=EffRad at emitter)
        float  ConeRad        = max(0.010, min(Frac * EffRad, (MaxMarchT - EvalT) * 0.70 + EffRad * 0.15));

        if (PlaneFade > 1.0e-3)
        {
            float Ratio = EvalDist / ConeRad;
            MinRatio    = SmoothMinQuadratic(MinRatio, lerp(2.0, Ratio, PlaneFade), 0.10);
        }

        if (ExactInstDist < 1.0e4 && ExactPlaneFade > 1.0e-3)
        {
            float ExactFrac    = saturate(T / max(0.05, ConeDist));
            float ExactConeRad = max(0.004, min(ExactFrac * EffRad, (MaxMarchT - T) * 0.70 + EffRad * 0.06));
            float ExactRatio   = ExactInstDist / ExactConeRad;
            MinRatio           = min(MinRatio, lerp(2.0, ExactRatio, ExactPlaneFade));
        }

        if (MinRatio <= -0.95)
        {
            return 0.0;
        }

        float SafeD = min(max(0.0, DistSdf), max(0.0, ExactInstDist));
        float StepD = SafeD;
        if (ExactInstDist > 0.30 && SafeD > LocalVox * 3.5)
        {
            float BrickMinD = SampleGlobalDistanceEmptyJump(SampleP);
            if (BrickMinD > SafeD)
            {
                StepD = max(SafeD, BrickMinD * 0.85);
            }
        }
        float MinStep = max(0.018, LocalVox * 0.30);
        float StepAdv = max(MinStep, min(StepD * 0.85, max(0.07, ConeRad * 0.95)));
        if (LocalVox <= Vox0 * 1.25)
        {
            StepAdv = min(StepAdv, BrickMaxStep);
        }
        PrevD   = DistSdf;
        PrevT   = T;
        HasPrev = true;
        T      += StepAdv;
    }

    float SdfVis = min(smoothstep(-0.95, 0.95, MinRatio), CapsuleVis);
    if (EnableContactShadow && SdfVis > 0.06)
    {
        float ContactVis = TraceScreenSpaceContactShadow(Origin, GeomN, ConeDir, MaxMarchT, StartJitter01);
        SdfVis = min(SdfVis, ContactVis);
    }
    return SdfVis;
}

float TraceGlobalDistanceConeVisibility(
    float3 Origin,
    float3 GeomN,
    float3 Dir,
    float  MaxDist,
    float  ConeTan,
    bool   PointHard,
    uint   MaxSteps,
    float  StartJitter01 = 0.5)
{
    if (MaxDist <= 0.05)
    {
        return 1.0;
    }

    bool GdfReady  = IsGlobalDistanceFieldReady();
    uint EngMode   = WorldUniforms.EngineShadowReflPad.x;
    bool InOuter   = false;
    if (GdfReady)
    {
        float4 OuterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[3];
        float  OuterHalf = max(CoarseCascadeMinHalfSpanMeters, OuterSpan.w);
        float3 OuterRel  = abs(Origin - OuterSpan.xyz) / OuterHalf;
        InOuter          = max(OuterRel.x, max(OuterRel.y, OuterRel.z)) < 0.98;
    }

    // Low-End GTX (EngMode <= 2): 100% pure O(1) 4-cascade Global Distance Field cone march, ZERO BVH4 rays!
    if (InOuter && EngMode <= 2u)
    {
        return TraceGlobalDistanceConeOnly(Origin, GeomN, Dir, MaxDist, ConeTan, PointHard, MaxSteps, StartJitter01);
    }

    // High-End GTX / fallback when outside outer 256 m GDF span
    if (!InOuter)
    {
        if (dot(GeomN, Dir) > -0.02 && TraceSceneAnyHit(Origin + GeomN * 0.014, Dir, 0.014, max(0.03, MaxDist - 0.03)))
        {
            return 0.0;
        }
        return 1.0;
    }

    return TraceGlobalDistanceConeOnly(Origin, GeomN, Dir, MaxDist, ConeTan, PointHard, MaxSteps, StartJitter01);
}

//------------------------------------------------------------------------------------------------------------------------
//                      UNREAL ENGINE ANALYTICAL 9-CONE DISTANCE FIELD AMBIENT OCCLUSION + BENT NORMAL
//------------------------------------------------------------------------------------------------------------------------
// Deterministic, noise-free, O(1)-per-step 9-cone hemisphere integration against the single 4-cascade 128^3 GDF
// plus analytic ground plane. Produces both sky visibility [0..1] and bent normal with ZERO per-object loops.

static const float kDfaoConeSinElevation = 0.70710678; // sin(45 deg)
static const float kDfaoConeCosElevation = 0.70710678; // cos(45 deg)
static const float kDfaoConeHalfTan      = 0.40000000; // tan(21.8 deg): stays strictly below Cascade-0 12-voxel truncation ceiling
static const float kDfaoStepDistances[6] = { 0.08, 0.18, 0.34, 0.56, 0.85, 1.20 };
static const float kDfaoMaxDistanceM     = 1.25;

[noinline]
void EvaluateDistanceFieldConeOcclusion(
    float3     SurfacePosition,
    float3     ShadingNormal,
    float3     GeometricNormal,
    float3     TangentAxis,
    float3     BitangentAxis,
    out float  OutSkyVisibility,
    out float3 OutBentNormal,
    uint2      PixelSeed = uint2(0u, 0u))
{
    OutSkyVisibility = 1.0;
    OutBentNormal    = ShadingNormal;
    if (!IsGlobalDistanceFieldReady())
    {
        return;
    }

    float4 OuterSpan   = WorldUniforms.GlobalDistanceCascadeCenterSpan[3];
    float  OuterHalf   = max(CoarseCascadeMinHalfSpanMeters, OuterSpan.w);
    float3 OuterOffset = abs(SurfacePosition - OuterSpan.xyz) / OuterHalf;
    float  CascadeW    = smoothstep(0.98, 0.84, max(OuterOffset.x, max(OuterOffset.y, OuterOffset.z)));
    if (CascadeW <= 1.0e-3)
    {
        return;
    }

    float  GroundPlaneZ = QueryGlobalDistanceAnalyticGroundZ();
    bool   HasGround    = (GroundPlaneZ > ValidAnalyticGroundFloorZ) && (SurfacePosition.z > GroundPlaneZ + 0.008);
    float3 LiftDir      = normalize(GeometricNormal * 0.65 + ShadingNormal * 0.35);
    float  OriginVox    = SampleGlobalDistanceVolumes(SurfacePosition).y;
    float3 OriginPos    = SurfacePosition + LiftDir * max(0.030, OriginVox * 0.48);

    // Quick empty-space early-out when completely isolated in open air
    float2 OriginSample = SampleGlobalDistanceVolumes(OriginPos);
    bool   NearGround   = HasGround && ((SurfacePosition.z - GroundPlaneZ) < kDfaoMaxDistanceM);
    if (!NearGround && OriginSample.x >= min(kDfaoMaxDistanceM, OriginSample.y * 10.5))
    {
        return;
    }

    float  VisWeightSum = 0.0;
    float  TotalWeight  = 0.0;
    float3 BentAccum    = float3(0.0, 0.0, 0.0);
    // Subtle per-pixel azimuth jitter breaks up 8-petal angular banding while staying noise-free
    float  AzimuthPhase = (EvaluateInterleavedGradientNoise01(PixelSeed) - 0.5) * (FrontierTau * 0.04375);

    // 9 stratified cones: cone 0 = zenith along ShadingNormal, cones 1..8 = 8 azimuths at 45 deg
    for (uint ConeIdx = 0u; ConeIdx < 9u; ++ConeIdx)
    {
        float3 ConeDir;
        float  CosWeight;
        if (ConeIdx == 0u)
        {
            ConeDir   = ShadingNormal;
            CosWeight = 1.0;
        }
        else
        {
            float Azimuth = AzimuthPhase + (float(ConeIdx - 1u) + 0.5) * (FrontierTau * 0.125);
            ConeDir = normalize(
                (TangentAxis * cos(Azimuth) + BitangentAxis * sin(Azimuth)) * kDfaoConeCosElevation +
                ShadingNormal * kDfaoConeSinElevation);
            CosWeight = kDfaoConeSinElevation;
        }

        // Guard bent cone direction above geometric surface plane so normal-mapped surfaces never self-occlude
        float GeomCos = dot(ConeDir, GeometricNormal);
        if (GeomCos < 0.18)
        {
            ConeDir = normalize(ConeDir + GeometricNormal * (0.18 - GeomCos));
        }

        float ConeVis = 1.0;
        for (uint StepIdx = 0u; StepIdx < 6u; ++StepIdx)
        {
            float  StepT     = kDfaoStepDistances[StepIdx];
            float3 SampleP   = OriginPos + ConeDir * StepT;
            float2 SdfStep   = SampleGlobalDistanceVolumes(SampleP);
            float  DistSdf   = SdfStep.x;
            float  TruncCeil = SdfStep.y * 10.5;
            if (HasGround)
            {
                DistSdf = min(DistSdf, SampleP.z - GroundPlaneZ);
            }
            float ConeRad  = max(0.045, StepT * kDfaoConeHalfTan);
            // Never falsely darken open air when the signed distance hits the cascade's truncation ceiling
            float StepVis  = (DistSdf >= TruncCeil)
                ? 1.0
                : saturate((DistSdf + ConeRad * 0.14) / (ConeRad * 1.14));
            float DistFade = 1.0 - saturate(StepT / kDfaoMaxDistanceM) * 0.45;
            ConeVis        = min(ConeVis, lerp(1.0, StepVis, DistFade));
        }

        VisWeightSum += ConeVis * CosWeight;
        TotalWeight  += CosWeight;
        BentAccum    += ConeDir * (ConeVis * CosWeight);
    }

    float RawVis     = saturate(VisWeightSum / max(1.0e-4, TotalWeight));
    float ShapedVis  = saturate(pow(RawVis, 1.08));
    OutSkyVisibility = lerp(1.0, ShapedVis, CascadeW);

    float BentLenSq = dot(BentAccum, BentAccum);
    if (BentLenSq > 1.0e-6)
    {
        float3 CandidateBent = BentAccum * rsqrt(BentLenSq);
        OutBentNormal = normalize(lerp(ShadingNormal, CandidateBent, CascadeW * 0.85));
    }
}

float EvaluateGlobalDistanceAmbientOcclusion(
    float3 SurfacePosition,
    float3 ShadingNormal,
    float3 GeometricNormal,
    float3 TangentAxis,
    float3 BitangentAxis,
    uint2  PixelCoordinates)
{
    float  SkyVis;
    float3 BentN;
    EvaluateDistanceFieldConeOcclusion(
        SurfacePosition,
        ShadingNormal,
        GeometricNormal,
        TangentAxis,
        BitangentAxis,
        SkyVis,
        BentN,
        PixelCoordinates);
    return SkyVis;
}

// Combined 128^3 Signed GDF + analytic ground half-space
float2 SampleDebugSignedDistanceWorld(float3 WorldPosition)
{
    float2 S = SampleGlobalDistanceVolumes(WorldPosition);
    float  GroundPlaneZ = QueryGlobalDistanceAnalyticGroundZ();
    if (GroundPlaneZ > ValidAnalyticGroundFloorZ)
    {
        S.x = min(S.x, WorldPosition.z - GroundPlaneZ);
    }
    return S;
}

// Central-difference gradient of the 4-cascade 128^3 Signed Global Distance Field at the surface zero-crossing.
float3 EvaluateGlobalDistanceGradientNormal(float3 Pos, float3 FallbackNormal)
{
    if (!IsGlobalDistanceFieldReady())
    {
        return FallbackNormal;
    }
    float  OriginVox = SampleDebugSignedDistanceWorld(Pos).y;
    float  Eps       = max(0.012, OriginVox * 0.55);
    float3 Center    = Pos + FallbackNormal * (OriginVox * 0.12);
    float3 Gradient  = float3(0.0, 0.0, 0.0);
    [loop]
    for (int Axis = 0; Axis < 3; ++Axis)
    {
        float3 Step = float3(Axis == 0 ? Eps : 0.0, Axis == 1 ? Eps : 0.0, Axis == 2 ? Eps : 0.0);
        float  Diff = SampleDebugSignedDistanceWorld(Center + Step).x - SampleDebugSignedDistanceWorld(Center - Step).x;
        if (Axis == 0) Gradient.x = Diff;
        else if (Axis == 1) Gradient.y = Diff;
        else Gradient.z = Diff;
    }
    float GradLen = length(Gradient);
    return (GradLen > 1.0e-6) ? (Gradient / GradLen) : FallbackNormal;
}

// 0..3 = Cascade 0..3, 4 = outside all cascades (for the SDF Cascade debug view)
uint QueryGlobalDistanceCascadeIndex(float3 Pos)
{
    for (uint C = 0u; C < 4u; ++C)
    {
        if (SampleGlobalDistanceCascade(C, Pos).y > 0.5) return C;
    }
    return 4u;
}

float3 EvaluateSdfDistanceHeatColor(float SignedDistanceMeters, float VoxelMeters)
{
    float T = clamp(SignedDistanceMeters / max(0.85, VoxelMeters * 2.0), -1.0, 1.0);
    float3 InsideColor  = float3(0.85, 0.15, 0.10);
    float3 SurfaceColor = float3(0.15, 0.95, 0.35);
    float3 OutsideColor = float3(0.10, 0.30, 0.95);
    return (T < 0.0) ? lerp(SurfaceColor, InsideColor, -T) : lerp(SurfaceColor, OutsideColor, T);
}

uint3 WrapRadiosityToroidalCoord(int3 RadCell)
{
    return uint3(RadCell & int3(RadiosityGridRes - 1u));
}

void QueryRadiosityMipLayout(uint MipIdx, out uint OutRes, out uint OutOffset)
{
    if (MipIdx == 0u)      { OutRes = 64u; OutOffset = RadMip0Off; }
    else if (MipIdx == 1u) { OutRes = 32u; OutOffset = RadMip1Off; }
    else if (MipIdx == 2u) { OutRes = 16u; OutOffset = RadMip2Off; }
    else                   { OutRes = 8u;  OutOffset = RadMip3Off; }
}

float4 SampleRadiosityMipTrilinear(uint MipIdx, float3 WorldPos, out bool OutInBounds)
{
    float4 CenterSpan = WorldUniforms.GlobalDistanceFineCenterSpan;
    float  HalfSpan   = CenterSpan.w;
    if (HalfSpan <= 0.01)
    {
        OutInBounds = false;
        return float4(0.0);
    }

    float3 NormCoord = (WorldPos - CenterSpan.xyz) / (2.0 * HalfSpan) + 0.5;
    if (any(NormCoord <= float3(0.005)) || any(NormCoord >= float3(0.995)))
    {
        OutInBounds = false;
        return float4(0.0);
    }
    OutInBounds = true;

    if (MipIdx == 0u)
    {
        float  HalfTexel   = 0.5 / float(RadiosityGridRes);
        float3 ClampedNorm = clamp(NormCoord, float3(HalfTexel), float3(1.0 - HalfTexel));
        int3   RadMinCell  = WorldUniforms.GlobalDistanceFineToroidalCell.xyz >> int3(1);
        float3 ToroidalUvw = ClampedNorm + float3(WrapRadiosityToroidalCoord(RadMinCell)) * (1.0 / float(RadiosityGridRes));
        return RadiosityMip0Tex3D.SampleLevel(ToroidalUvw, 0.0);
    }
    return RadiosityCoarseTex3D.SampleLevel(NormCoord, float(min(MipIdx, 3u) - 1u));
}

float4 SampleRadiosityPyramidMip(float3 WorldPos, float MipLevel, out bool OutInBounds)
{
    float ClampedMip = clamp(MipLevel, 0.0, 3.0);
    if (ClampedMip >= 1.0)
    {
        float4 CenterSpan = WorldUniforms.GlobalDistanceFineCenterSpan;
        float  HalfSpan   = max(0.25, CenterSpan.w);
        float3 NormCoord  = (WorldPos - CenterSpan.xyz) / (2.0 * HalfSpan) + 0.5;
        if (any(NormCoord <= float3(0.005)) || any(NormCoord >= float3(0.995)))
        {
            OutInBounds = false;
            return float4(0.0);
        }
        OutInBounds = true;
        return RadiosityCoarseTex3D.SampleLevel(NormCoord, ClampedMip - 1.0);
    }

    bool   In0 = false;
    float4 V0  = SampleRadiosityMipTrilinear(0u, WorldPos, In0);
    if (!In0 || ClampedMip <= 1.0e-3)
    {
        OutInBounds = In0;
        return V0;
    }
    bool   In1 = false;
    float4 V1  = SampleRadiosityMipTrilinear(1u, WorldPos, In1);
    OutInBounds = In0 && In1;
    return In1 ? lerp(V0, V1, ClampedMip) : V0;
}

float ComputeRadiosityVolumeFade(float3 WorldPos)
{
    float4 CenterSpan = WorldUniforms.GlobalDistanceFineCenterSpan;
    if (CenterSpan.w <= 0.05)
    {
        return 0.0;
    }
    float3 Rel    = abs(WorldPos - CenterSpan.xyz) / CenterSpan.w;
    float  MaxRel = max(Rel.x, max(Rel.y, Rel.z));
    float  Radial = length(Rel) * 0.82;
    return smoothstep(0.98, 0.62, max(MaxRel, Radial));
}

[noinline]
float3 TraceSingleRadiosityCone(
    float3 Origin,
    float3 GeomN,
    float3 StartP,
    float3 ConeDir,
    float  TanHalfAngle,
    uint   MaxSteps,
    float  SkyFallbackScale,
    bool   GlossyReflection)
{
    float4 CenterSpan = WorldUniforms.GlobalDistanceFineCenterSpan;
    float  HalfSpan   = CenterSpan.w;
    if (HalfSpan <= 0.05)
    {
        return EvaluateSkyDome(ConeDir) * SkyFallbackScale;
    }

    float OriginFade = GlossyReflection ? 1.0 : ComputeRadiosityVolumeFade(Origin);
    if (!GlossyReflection && OriginFade <= 1.0e-3)
    {
        return EvaluateSkyDome(ConeDir) * SkyFallbackScale;
    }

    float Vox0     = QueryFineGdfVoxelSize();
    float MaxTrace = max(1.2, HalfSpan * (GlossyReflection ? 3.25 : 2.15));
    float T        = Vox0 * 1.10;

    if (GlossyReflection)
    {
        // Allow foreground receivers just outside Cascade 0 to trace cleanly into the volume
        // without clipmap-edge fade-in/out, while early-outing rays that miss Cascade 0.
        float3 BoxMin  = CenterSpan.xyz - float3(HalfSpan * 0.985);
        float3 BoxMax  = CenterSpan.xyz + float3(HalfSpan * 0.985);
        float3 SafeDir = float3(
            (abs(ConeDir.x) > 1.0e-5) ? ConeDir.x : ((ConeDir.x >= 0.0) ? 1.0e-5 : -1.0e-5),
            (abs(ConeDir.y) > 1.0e-5) ? ConeDir.y : ((ConeDir.y >= 0.0) ? 1.0e-5 : -1.0e-5),
            (abs(ConeDir.z) > 1.0e-5) ? ConeDir.z : ((ConeDir.z >= 0.0) ? 1.0e-5 : -1.0e-5));
        float3 InvDir = 1.0 / SafeDir;
        float3 T0     = (BoxMin - StartP) * InvDir;
        float3 T1     = (BoxMax - StartP) * InvDir;
        float3 TSmall = min(T0, T1);
        float3 TLarge = max(T0, T1);
        float  TEnter = max(TSmall.x, max(TSmall.y, TSmall.z));
        float  TExit  = min(TLarge.x, min(TLarge.y, TLarge.z));
        if (TExit <= T || TEnter >= min(MaxTrace, TExit))
        {
            return EvaluateSkyDome(ConeDir) * SkyFallbackScale;
        }
        T        = max(T, TEnter + Vox0 * 0.25);
        MaxTrace = min(MaxTrace, TExit);
    }

    float GroundZ          = QueryGlobalDistanceAnalyticGroundZ();
    bool  IsGroundReceiver = (GroundZ > ValidAnalyticGroundFloorZ) &&
                             (abs(Origin.z - GroundZ) < Vox0 * 0.90) &&
                             (GeomN.z > 0.85);
    bool  HitsAnalyticGround = false;
    float TGroundHit         = 1.0e6;
    if (!IsGroundReceiver && GroundZ > ValidAnalyticGroundFloorZ && ConeDir.z < -1.0e-3 && StartP.z > GroundZ)
    {
        float TGround = (GroundZ - StartP.z) / ConeDir.z;
        if (TGround > 0.0 && TGround < MaxTrace * 1.5)
        {
            HitsAnalyticGround = true;
            TGroundHit         = TGround;
            MaxTrace           = min(MaxTrace, TGround);
        }
    }

    float3 AccumRad = float3(0.0);
    float  AccumOcc = 0.0;

    [loop]
    for (uint S = 0u; S < MaxSteps; ++S)
    {
        if (T >= MaxTrace || AccumOcc >= 0.96) break;
        float3 SampleP    = StartP + ConeDir * T;
        float  SampleFade = ComputeRadiosityVolumeFade(SampleP);
        if (SampleFade <= 1.0e-3)
        {
            break;
        }
        float  Diameter = max(Vox0, 2.0 * TanHalfAngle * T);
        uint   MipIdx   = min(3u, uint(clamp(log2(max(1.0, Diameter / Vox0)) + 0.45, 0.0, 3.0)));
        bool   InBounds = false;
        float4 VoxPrem  = SampleRadiosityMipTrilinear(MipIdx, SampleP, InBounds);
        if (!InBounds)
        {
            break;
        }

        float2 SdfC           = SampleGlobalDistanceCascade(0u, SampleP);
        bool   InSdf          = (SdfC.y > 0.5);
        float  SdfD           = max(0.0, SdfC.x);
        float MipVox          = Vox0 * exp2(float(MipIdx));
        float ConeRadius      = 0.5 * Diameter;
        float PlaneClearance  = dot(SampleP - Origin, GeomN);
        // Reject coplanar receiver self-bleed from 2x2x2 mip dilation on non-ground walls/roofs;
        // AnalyticGroundSlab is excluded from RadiosityMip0..3 so open floor has zero floor-mip self-bleed.
        float HeightClear     = smoothstep(MipVox * 0.85, MipVox * 1.75, PlaneClearance);
        float SdfProximity    = InSdf ? smoothstep(ConeRadius + Vox0 * 0.85, ConeRadius + Vox0 * 0.10, SdfD) : 0.0;
        float CloserThanPlane = InSdf ? smoothstep(Vox0 * 0.30, Vox0 * 0.95, PlaneClearance - SdfD) : 0.0;
        float AboveReceiver   = smoothstep(Vox0 * 0.55, Vox0 * 1.15, PlaneClearance);
        float OtherGeomWeight = SdfProximity * CloserThanPlane * AboveReceiver;
        float SelfRejection   = IsGroundReceiver ? SdfProximity : max(HeightClear, OtherGeomWeight);

        float Weight = OriginFade * SampleFade * SelfRejection;

        float Trans = 1.0 - AccumOcc;
        AccumRad   += Trans * (VoxPrem.rgb * Weight);
        AccumOcc    = saturate(AccumOcc + Trans * saturate(VoxPrem.a * Weight));

        float StepAdv = max(Diameter * 0.72, InSdf ? max(Vox0 * 0.85, SdfD * 0.62) : Diameter);
        T += StepAdv;
    }

    if (AccumOcc < 0.99)
    {
        if (HitsAnalyticGround)
        {
            float3 GroundP     = StartP + ConeDir * TGroundHit;
            float3 GroundN     = float3(0.0, 0.0, 1.0);
            GpuWorldMaterial80 GroundMat = MaterialEntries[QueryGlobalDistanceAnalyticGroundMaterialSlot()];
            float3 GroundAlb   = GroundMat.DiffuseAlbedoRoughness.xyz * (1.0 - saturate(GroundMat.SpecParams.y));
            float3 SunDir      = WorldUniforms.SunDirConeTan.xyz;
            float  SunVis      = SampleCascadedSunShadowFast(GroundP, GroundN, GroundN, SunDir);
            float3 GroundRad   = GroundAlb * (FrontierInvPi * max(0.0, SunDir.z) * SunVis) * WorldUniforms.SolarIrradiancePad.xyz
                               + GroundAlb * (0.28 * EvaluateSkyDome(GroundN));
            uint AreaLightCnt  = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
            for (uint ALIdx = 0u; ALIdx < AreaLightCnt; ++ALIdx)
            {
                GpuAreaQuadLight AL = WorldUniforms.AreaLights[ALIdx];
                float3 ToAl         = AL.CenterHalfWidth.xyz - GroundP;
                float  DistSqAl     = max(0.35, dot(ToAl, ToAl));
                float  CosGround    = max(0.0, ToAl.z * rsqrt(DistSqAl));
                float  QuadArea     = 4.0 * AL.CenterHalfWidth.w * AL.RightHalfHeight.w;
                float  FormFactor   = saturate(QuadArea / (FrontierPi * DistSqAl + QuadArea));
                GroundRad          += GroundAlb * AL.RadiancePacked.xyz * (CosGround * FormFactor * 0.55);
            }
            AccumRad += (1.0 - AccumOcc) * GroundRad * SkyFallbackScale;
        }
        else
        {
            AccumRad += (1.0 - AccumOcc) * EvaluateSkyDome(ConeDir) * SkyFallbackScale;
        }
    }
    return AccumRad;
}

float3 EvaluateHemisphereSkyGi(float3 N, float3 TAxis, float3 BAxis)
{
    const float CosTilt = 0.6427876; // cos(50 deg)
    const float SinTilt = 0.7660444; // sin(50 deg)
    float3 SkyIrr = EvaluateSkyDome(N) * 0.28;
    SkyIrr += EvaluateSkyDome(normalize(N * CosTilt + TAxis * SinTilt)) * 0.18;
    SkyIrr += EvaluateSkyDome(normalize(N * CosTilt - TAxis * SinTilt)) * 0.18;
    SkyIrr += EvaluateSkyDome(normalize(N * CosTilt + BAxis * SinTilt)) * 0.18;
    SkyIrr += EvaluateSkyDome(normalize(N * CosTilt - BAxis * SinTilt)) * 0.18;
    return max(float3(0.0), SkyIrr * 0.34);
}

[noinline]
float3 EvaluateGdfVoxelConeGi(
    float3 Pos,
    float3 N,
    float3 GeomN,
    float3 TAxis,
    float3 BAxis,
    uint2  PixelCoord = uint2(0u, 0u))
{
    if (!IsGlobalDistanceFieldReady())
    {
        return EvaluateHemisphereSkyGi(N, TAxis, BAxis);
    }

    float OriginFade = ComputeRadiosityVolumeFade(Pos);
    if (OriginFade <= 1.0e-3)
    {
        return EvaluateHemisphereSkyGi(N, TAxis, BAxis);
    }

    float2 FineGdf   = SampleGlobalDistanceCascade(0u, Pos);
    if (FineGdf.y > 0.5 && FineGdf.x >= WorldUniforms.GlobalDistanceFineCenterSpan.w * 0.90)
    {
        return EvaluateHemisphereSkyGi(N, TAxis, BAxis);
    }

    float  Vox0   = QueryFineGdfVoxelSize();
    float3 StartP = Pos + GeomN * (Vox0 * 0.88) + N * (Vox0 * 0.35);

    // 5-cone hemisphere (1 zenith + 4 tilted every 90 deg) with Jimenez IGN azimuthal rotation
    // eliminates axis-aligned '+' cross lobes while cutting cone-marching texture bandwidth ~30%.
    float  IgnPhase   = frac(IgnOuterMultiplier * frac(float(PixelCoord.x) * IgnSpatialScaleX + float(PixelCoord.y) * IgnSpatialScaleY));
    float  StartAzim   = IgnPhase * (FrontierPi * 0.5);
    const float CosTilt = 0.6156615; // cos(52 deg)
    const float SinTilt = 0.7880108; // sin(52 deg)
    float3 GiIrr = float3(0.0);

    [loop]
    for (uint ConeIdx = 0u; ConeIdx < 5u; ++ConeIdx)
    {
        float  Azim    = StartAzim + float(ConeIdx - 1u) * (FrontierPi * 0.5);
        float3 ConeDir = (ConeIdx == 0u)
            ? N
            : normalize(N * CosTilt + (TAxis * cos(Azim) + BAxis * sin(Azim)) * SinTilt);
        float  Weight  = (ConeIdx == 0u) ? 0.28 : 0.18;
        uint   Steps   = (ConeIdx == 0u) ? 5u : 4u;
        GiIrr += Weight * TraceSingleRadiosityCone(Pos, GeomN, StartP, ConeDir, 0.60, Steps, 0.34, false);
    }
    return max(float3(0.0), GiIrr);
}

float3 EvaluateGdfGlossyCone(float3 Pos, float3 GeomN, float3 ReflDir, float Roughness)
{
    if (!IsGlobalDistanceFieldReady())
    {
        return EvaluateSkyDome(ReflDir);
    }
    float  Vox0    = QueryFineGdfVoxelSize();
    float3 StartP  = Pos + GeomN * (Vox0 * 0.90);
    float  ConeTan = clamp(Roughness * Roughness * 0.85 + 0.045, 0.045, 0.65);
    return TraceSingleRadiosityCone(Pos, GeomN, StartP, ReflDir, ConeTan, 6u, 1.0, true);
}

//------------------------------------------------------------------------------------------------------------------------
//                                      OPENPBR BRDF & LINEAR COSINE AREA LIGHTS
//------------------------------------------------------------------------------------------------------------------------

void ConstructOrthonormalBasis(float3 N, out float3 T, out float3 B)
{
    float SignZ = (N.z >= 0.0) ? 1.0 : -1.0;
    float A     = -1.0 / (SignZ + N.z);
    float D     = N.x * N.y * A;
    T = float3(1.0 + SignZ * N.x * N.x * A, SignZ * D, -SignZ * N.x);
    B = float3(D, SignZ + N.y * N.y * A, -N.y);
}

float IntegrateSphericalEdgeZ(float3 V1, float3 V2)
{
    float X    = clamp(dot(V1, V2), -0.99999, 0.99999);
    float AbsX = abs(X);
    float A    = 5.42031 + (3.12829 + 0.0902326 * AbsX) * AbsX;
    float B    = 3.45068 + (4.18814 + AbsX) * AbsX;
    float ThetaOverSin = A / B;
    if (X < 0.0)
    {
        float SinTheta = sqrt(max(1.0e-8, 1.0 - X * X));
        ThetaOverSin   = FrontierPi / SinTheta - ThetaOverSin;
    }
    return (V1.x * V2.y - V1.y * V2.x) * ThetaOverSin;
}

[noinline]
float3 EvaluateSurfaceBrdf(GpuWorldMaterial80 Mat, float3 N, float3 V, float3 L)
{
    float NdotL = max(0.0, dot(N, L));
    float NdotV = max(1.0e-4, dot(N, V));
    if (NdotL <= 1.0e-5) return float3(0.0);

    float3 Albedo    = Mat.DiffuseAlbedoRoughness.xyz;
    float  DiffRough = Mat.DiffuseAlbedoRoughness.w;
    float  SpecRough = clamp(Mat.SpecParams.x, 0.025, 1.0);
    float  Metalness = saturate(Mat.SpecParams.y);
    float  Ior       = max(1.02, Mat.SpecParams.z);
    float3 EdgeF82   = Mat.EdgeTintCoatWeight.xyz;
    float  CoatW     = saturate(Mat.EdgeTintCoatWeight.w);
    float  CoatRough = clamp(Mat.CoatRoughnessOptics.x, 0.025, 1.0);
    float  TransW    = saturate(Mat.CoatRoughnessOptics.y);

    float CoeffA  = 1.0 / (1.0 + DiffRough * 0.2877934);
    float CoeffB  = DiffRough * CoeffA;
    float SVal    = dot(V, L) - NdotV * NdotL;
    float InvMax  = (SVal > 0.0) ? (1.0 / max(1.0e-4, max(NdotV, NdotL))) : 1.0;
    float3 Diff   = Albedo * (FrontierInvPi * (CoeffA + CoeffB * SVal * InvMax)) * (1.0 - Metalness) * (1.0 - TransW);

    float3 H       = normalize(V + L);
    float  NdotH   = max(0.0, dot(N, H));
    float  VdotH   = saturate(dot(V, H));
    float  Alpha   = SpecRough * SpecRough;
    float  Alpha2  = Alpha * Alpha;
    float  Denom   = NdotH * NdotH * (Alpha2 - 1.0) + 1.0;
    float  D_GGX   = Alpha2 / max(1.0e-6, FrontierPi * Denom * Denom);
    float  KVis    = 0.5 * Alpha;
    float  Vis     = 0.25 / max(1.0e-4, (NdotV * (1.0 - KVis) + KVis) * (NdotL * (1.0 - KVis) + KVis));
    float  F0Diel  = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
    float3 F0      = lerp(float3(F0Diel), Albedo, Metalness);
    float  Schlick = pow(1.0 - VdotH, 5.0);
    float3 Fresnel = F0 + (float3(1.0) - F0) * Schlick;
    if (Metalness > 0.5)
    {
        float Lazanyi = VdotH * pow(1.0 - VdotH, 6.0);
        Fresnel -= (float3(1.0) - EdgeF82) * F0 * Lazanyi * 4.5;
    }
    float3 Spec = max(float3(0.0), Fresnel * (D_GGX * Vis));

    if (CoatW > 0.01)
    {
        float CA   = CoatRough * CoatRough;
        float CA2  = CA * CA;
        float CDen = NdotH * NdotH * (CA2 - 1.0) + 1.0;
        float CD   = CA2 / max(1.0e-6, FrontierPi * CDen * CDen);
        float CF   = 0.04 + 0.96 * Schlick;
        Spec      += float3(CoatW * CF * CD * 0.25);
        Diff      *= (1.0 - CoatW * CF);
    }

    return (Diff + Spec) * NdotL;
}

float IntegrateClippedQuadFormFactor(float3 LocalQ[4])
{
    float3 Clipped[8];
    uint   ClipCount = 0u;
    for (uint I = 0u; I < 4u; ++I)
    {
        float3 Cur  = LocalQ[I];
        float3 Next = LocalQ[(I + 1u) & 3u];
        bool   CurA = (Cur.z >= 0.0);
        bool   NxtA = (Next.z >= 0.0);
        if (CurA) Clipped[ClipCount++] = Cur;
        if (CurA != NxtA)
        {
            float Alpha = Cur.z / (Cur.z - Next.z);
            float3 Hit  = Cur + (Next - Cur) * Alpha;
            Hit.z       = 0.0;
            Clipped[ClipCount++] = Hit;
        }
    }
    if (ClipCount < 3u) return 0.0;

    for (uint I = 0u; I < ClipCount; ++I)
    {
        Clipped[I] = normalize(Clipped[I]);
    }
    float ContourSum = 0.0;
    for (uint I = 0u; I < ClipCount; ++I)
    {
        ContourSum += IntegrateSphericalEdgeZ(Clipped[I], Clipped[(I + 1u) % ClipCount]);
    }
    return saturate(abs(ContourSum) / FrontierTau);
}

uint HashPositionSeed(float3 Pos, uint Salt)
{
    int3 Quant = int3(floor(Pos * 2048.0));
    uint Seed  = (uint(Quant.x) * 73856093u) ^ (uint(Quant.y) * 19349663u) ^ (uint(Quant.z) * 83492791u) ^ (Salt * 2654435761u);
    return Seed | 1u;
}

[noinline]
void EvaluateAreaQuadBrdfSplit(
    GpuAreaQuadLight   Quad,
    float3             Pos,
    float3             N,
    float3             V,
    GpuWorldMaterial80 Mat,
    out float3         OutDiffIrrad,
    out float3         OutSpecHdr)
{
    OutDiffIrrad = float3(0.0);
    OutSpecHdr   = float3(0.0);

    float3 RightT = Quad.RightHalfHeight.xyz;
    float3 UpB    = Quad.UpTwoSided.xyz;
    float3 Center = Quad.CenterHalfWidth.xyz;
    float3 HalfU  = RightT * Quad.CenterHalfWidth.w;
    float3 HalfV  = UpB * Quad.RightHalfHeight.w;

    float  NdotV = clamp(dot(N, V), 1.0e-4, 1.0);
    float3 T1    = V - N * NdotV;
    float  T1Len = dot(T1, T1);
    if (T1Len <= 1.0e-6)
    {
        float3 FallbackB;
        ConstructOrthonormalBasis(N, T1, FallbackB);
    }
    else
    {
        T1 = T1 * rsqrt(T1Len);
    }
    float3 T2 = normalize(cross(N, T1));

    float3 WorldC[4] = {
        Center - HalfU - HalfV,
        Center + HalfU - HalfV,
        Center + HalfU + HalfV,
        Center - HalfU + HalfV
    };
    float3 DiffLocal[4];
    for (uint I = 0u; I < 4u; ++I)
    {
        float3 Rel   = WorldC[I] - Pos;
        DiffLocal[I] = float3(dot(Rel, T1), dot(Rel, T2), dot(Rel, N));
    }
    float DiffFormFactor = IntegrateClippedQuadFormFactor(DiffLocal);

    // Dominant-lobe GGX LTC transform aligned strictly to mirror reflection R = (-SinV, 0, +NdotV)
    // blended smoothly toward N as Alpha -> 1, clipping to upper hemisphere Z >= 0 first!
    float  Roughness = clamp(Mat.SpecParams.x, 0.025, 1.0);
    float  Alpha     = clamp(Roughness * Roughness, 0.004, 1.0);
    float  SinV      = sqrt(max(0.0, 1.0 - NdotV * NdotV));
    float  DomBlend  = (1.0 - Alpha) * (sqrt(max(0.0, 1.0 - Alpha)) + Alpha);
    float3 LobeZ     = normalize(float3(-SinV * DomBlend, 0.0, lerp(1.0, NdotV, DomBlend)));
    float3 LobeX     = float3(LobeZ.z, 0.0, -LobeZ.x);
    float  InvScaleX = 1.0 / max(0.03, Alpha * (1.15 + 0.45 * NdotV));
    float  InvScaleY = 1.0 / max(0.03, Alpha * (1.35 + 0.25 * NdotV));

    float3 HorizonPoly[8];
    uint   HorizonCount = 0u;
    for (uint I = 0u; I < 4u; ++I)
    {
        float3 Cur  = DiffLocal[I];
        float3 Next = DiffLocal[(I + 1u) & 3u];
        bool   CurA = (Cur.z >= 0.0);
        bool   NxtA = (Next.z >= 0.0);
        if (CurA) HorizonPoly[HorizonCount++] = Cur;
        if (CurA != NxtA)
        {
            float  T   = Cur.z / (Cur.z - Next.z);
            float3 Hit = Cur + (Next - Cur) * T;
            Hit.z      = 0.0;
            HorizonPoly[HorizonCount++] = Hit;
        }
    }

    float SpecFormFactor = 0.0;
    if (HorizonCount >= 3u)
    {
        float3 SpecClipped[8];
        uint   SpecCount = 0u;
        [loop]
        for (uint I = 0u; I < HorizonCount; ++I)
        {
            float3 D0 = HorizonPoly[I];
            float3 D1 = HorizonPoly[(I + 1u < HorizonCount) ? (I + 1u) : 0u];
            float3 C0 = float3(dot(D0, LobeX) * InvScaleX, D0.y * InvScaleY, dot(D0, LobeZ));
            float3 C1 = float3(dot(D1, LobeX) * InvScaleX, D1.y * InvScaleY, dot(D1, LobeZ));
            bool   A0 = (C0.z >= 0.0);
            bool   A1 = (C1.z >= 0.0);
            if (A0) SpecClipped[SpecCount++] = C0;
            if (A0 != A1)
            {
                float  T   = C0.z / (C0.z - C1.z);
                float3 Hit = C0 + (C1 - C0) * T;
                Hit.z      = 0.0;
                SpecClipped[SpecCount++] = Hit;
            }
        }
        if (SpecCount >= 3u)
        {
            [loop]
            for (uint I = 0u; I < SpecCount; ++I)
            {
                SpecClipped[I] = normalize(SpecClipped[I]);
            }
            float ContourSum = 0.0;
            [loop]
            for (uint I = 0u; I < SpecCount; ++I)
            {
                ContourSum += IntegrateSphericalEdgeZ(SpecClipped[I], SpecClipped[(I + 1u < SpecCount) ? (I + 1u) : 0u]);
            }
            SpecFormFactor = saturate(abs(ContourSum) / FrontierTau);
        }
    }

    float3 Albedo    = Mat.DiffuseAlbedoRoughness.xyz;
    float  Metalness = saturate(Mat.SpecParams.y);
    float  Ior       = max(1.02, Mat.SpecParams.z);
    float  DielF0    = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
    float3 SpecF0    = lerp(float3(DielF0), Albedo, Metalness);
    float  Schlick   = pow(1.0 - NdotV, 5.0);
    float3 SpecAlb   = SpecF0 + (float3(1.0) - SpecF0) * (Schlick * saturate(1.0 - Roughness * 0.65));
    float  CoatW     = saturate(Mat.EdgeTintCoatWeight.w);
    if (CoatW > 0.05 && Metalness < 0.25)
    {
        SpecAlb += float3((0.04 + 0.96 * Schlick) * CoatW * 0.65);
    }

    OutDiffIrrad = Quad.RadiancePacked.xyz * (DiffFormFactor * (1.0 - 0.14 * CoatW));
    OutSpecHdr   = Quad.RadiancePacked.xyz * (SpecAlb * SpecFormFactor);
}

float3 EvaluateAreaQuadBrdfAnalytic(GpuAreaQuadLight Quad, float3 Pos, float3 N, float3 V, GpuWorldMaterial80 Mat)
{
    float3 DiffIrrad, SpecHdr;
    EvaluateAreaQuadBrdfSplit(Quad, Pos, N, V, Mat, DiffIrrad, SpecHdr);
    float  Metalness = saturate(Mat.SpecParams.y);
    float  TransW    = saturate(Mat.CoatRoughnessOptics.y);
    float3 DiffAlb   = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metalness) * (1.0 - TransW);
    return DiffAlb * DiffIrrad + SpecHdr;
}

float3 EvaluateAreaQuadLightGdfFast(GpuAreaQuadLight Quad, float3 Pos, float3 GeomN, float3 N, float3 V, GpuWorldMaterial80 Mat)
{
    float3 RightT = Quad.RightHalfHeight.xyz;
    float3 UpB    = Quad.UpTwoSided.xyz;
    float3 QuadN  = normalize(cross(RightT, UpB));
    float3 Center = Quad.CenterHalfWidth.xyz;
    if (Quad.UpTwoSided.w < 0.5 && dot(Pos - Center, QuadN) <= 1.0e-4)
    {
        return float3(0.0);
    }

    float3 ToL  = Center - Pos;
    float  Dist = length(ToL);
    if (Dist <= 1.0e-4) return float3(0.0);
    float3 DirL = ToL / Dist;
    if (dot(N, DirL) <= -0.15) return float3(0.0);

    float VisFactor = 1.0;
    if (IsGlobalDistanceFieldReady() && Dist > 0.45)
    {
        float2 MidSdf = SampleGlobalDistanceVolumes(Pos + DirL * min(Dist * 0.50, 2.0));
        VisFactor     = saturate((MidSdf.x + 0.12) / 0.45);
    }

    if (VisFactor <= 1.0e-4) return float3(0.0);
    return EvaluateAreaQuadBrdfAnalytic(Quad, Pos, N, V, Mat) * VisFactor;
}

[noinline]
void EvaluateAreaQuadLightSplit(
    GpuAreaQuadLight   Quad,
    float3             Pos,
    float3             GeomN,
    float3             N,
    float3             V,
    GpuWorldMaterial80 Mat,
    uint               RngSalt,
    float              ShadowJitter01,
    out float3         OutDiffIrrad,
    out float3         OutSpecHdr)
{
    OutDiffIrrad = float3(0.0);
    OutSpecHdr   = float3(0.0);

    float3 RightT = Quad.RightHalfHeight.xyz;
    float3 UpB    = Quad.UpTwoSided.xyz;
    float3 QuadN  = normalize(cross(RightT, UpB));
    float3 Center = Quad.CenterHalfWidth.xyz;
    if (Quad.UpTwoSided.w < 0.5 && dot(Pos - Center, QuadN) <= 1.0e-4)
    {
        return;
    }

    float3 HalfU        = RightT * Quad.CenterHalfWidth.w;
    float3 HalfV        = UpB * Quad.RightHalfHeight.w;
    uint   EngineMode   = WorldUniforms.EngineShadowReflPad.x;
    uint   PenumbraMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;
    bool   UseGdf       = (EngineMode <= 2u) && IsGlobalDistanceFieldReady();
    if (UseGdf)
    {
        float4 OuterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[3];
        float  OuterHalf = max(CoarseCascadeMinHalfSpanMeters, OuterSpan.w);
        float3 OuterRel  = abs(Pos - OuterSpan.xyz) / OuterHalf;
        if (max(OuterRel.x, max(OuterRel.y, OuterRel.z)) >= 0.98)
        {
            UseGdf = false;
        }
    }

    float3 ToCenter   = Center - Pos;
    float  CenterDist = length(ToCenter);
    if (CenterDist <= 1.0e-4) return;
    float3 CenterDir  = ToCenter / CenterDist;

    // Single deterministic O(1) 4-cascade GDF cone penumbra shared across Low-End GTX (0 BVH rays!)
    float GdfVis = 1.0;
    bool  UseGdfConeOnly = UseGdf && (PenumbraMode <= 3u);
    float DiffVis = 1.0;
    bool  NeedRayTrace = true;
    if (UseGdf && PenumbraMode <= 4u)
    {
        float EffRadius = max(0.035, (PenumbraMode == 4u ? 0.78 : 0.72) * (Quad.CenterHalfWidth.w + Quad.RightHalfHeight.w));
        float ConeTan   = clamp(EffRadius / CenterDist, 0.025, 0.65);
        if (PenumbraMode == 1u) ConeTan *= 0.85;
        uint  Steps     = (PenumbraMode == 4u) ? max(16u, QuerySdfShadowMarchSteps() / 2u) : QuerySdfShadowMarchSteps();
        GdfVis = TraceGlobalDistanceConeOnly(Pos, GeomN, CenterDir, CenterDist, ConeTan, PenumbraMode == 0u, Steps, ShadowJitter01);
        if (UseGdfConeOnly)
        {
            if (GdfVis <= 1.0e-4)
            {
                return;
            }
            DiffVis      = GdfVis;
            NeedRayTrace = false;
        }
        else if (PenumbraMode == 4u)
        {
            if (GdfVis >= 0.985)
            {
                DiffVis      = 1.0;
                NeedRayTrace = false;
            }
            else if (GdfVis <= 0.015)
            {
                return;
            }
        }
        else if (GdfVis <= 1.0e-4)
        {
            return;
        }
    }

    if (NeedRayTrace)
    {
        // R2-stratified temporal-jittered quad taps denoised across full 5-step SVGF / À-Trous filter:
        // 2 antipodal rotated taps in HighEnd CWBVH8 GI (~289 effective samples post 5-step SVGF), 6 taps in MC ref.
        uint   TapCount = (PenumbraMode == 0u) ? 1u : ((PenumbraMode >= 5u) ? 6u : 2u);
        uint   TempSeq  = QueryTemporalFrameSeq();
        float  RotAng   = frac(ShadowJitter01 + float(TempSeq) * 0.6180339887) * FrontierTau;
        float  Ca       = cos(RotAng);
        float  Sa       = sin(RotAng);
        float2 R2Quad   = float2(
            frac(float(RngSalt & 0xFFFFu) * 0.7548776662 + ShadowJitter01 + float(TempSeq) * 0.7548776662),
            frac(float((RngSalt >> 8u) & 0xFFFFu) * 0.5698402910 + ShadowJitter01 * 0.61803399 + float(TempSeq) * 0.5698402910));
        float3 RayOrig  = Pos + GeomN * 0.014;
        uint   VisCnt   = 0u;
        uint   ValidCnt = 0u;
        [loop]
        for (uint S = 0u; S < TapCount; ++S)
        {
            float3 Target = Center;
            if (TapCount == 2u)
            {
                float  Sign = (S == 0u) ? 1.0 : -1.0;
                float2 JUv  = (R2Quad - float2(0.5)) * 0.90;
                float2 Base = float2(Sign * 0.42 + JUv.x, Sign * 0.36 + JUv.y);
                float2 Rot  = clamp(float2(Base.x * Ca - Base.y * Sa, Base.x * Sa + Base.y * Ca), float2(-0.92), float2(0.92));
                Target = Center + HalfU * Rot.x + HalfV * Rot.y;
            }
            else if (TapCount > 2u)
            {
                float Rad = sqrt((float(S) + R2Quad.x) / float(TapCount)) * 0.92;
                float Ang = float(S) * 2.39996323 + RotAng;
                Target = Center + HalfU * (Rad * cos(Ang)) + HalfV * (Rad * sin(Ang));
            }
            float3 ToL  = Target - RayOrig;
            float  Dist = length(ToL);
            if (Dist <= 1.0e-4) continue;
            float3 DirL = ToL / Dist;
            if (dot(N, DirL) <= 0.0) continue;
            ++ValidCnt;
            if (!TraceSceneAnyHit(RayOrig, DirL, 0.024, max(0.040, Dist - 0.035)))
            {
                ++VisCnt;
            }
        }
        DiffVis = (ValidCnt > 0u) ? (float(VisCnt) / float(ValidCnt)) : 1.0;
    }

    if (DiffVis <= 1.0e-4 && (!UseGdf || GdfVis <= 1.0e-4))
    {
        return;
    }

    float3 RawDiffIrrad, RawSpecHdr;
    EvaluateAreaQuadBrdfSplit(Quad, Pos, N, V, Mat, RawDiffIrrad, RawSpecHdr);
    OutDiffIrrad = RawDiffIrrad * DiffVis;
    OutSpecHdr   = RawSpecHdr   * (UseGdf ? GdfVis : DiffVis);
}

float3 EvaluateAreaQuadLight(GpuAreaQuadLight Quad, float3 Pos, float3 GeomN, float3 N, float3 V, GpuWorldMaterial80 Mat, uint RngSalt, float ShadowJitter01 = 0.5)
{
    float3 DiffIrrad, SpecHdr;
    EvaluateAreaQuadLightSplit(Quad, Pos, GeomN, N, V, Mat, RngSalt, ShadowJitter01, DiffIrrad, SpecHdr);
    float  Metalness = saturate(Mat.SpecParams.y);
    float  TransW    = saturate(Mat.CoatRoughnessOptics.y);
    float3 DiffAlb   = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metalness) * (1.0 - TransW);
    return DiffAlb * DiffIrrad + SpecHdr;
}

float EvaluatePhotometricProfile128x32(
    uint   ProfileOrdinal,
    float3 TowardSurface,
    float3 BeamAxis,
    float3 ZeroAzimuth)
{
    float  CosTheta    = clamp(dot(BeamAxis, TowardSurface), -1.0, 1.0);
    float  VerticalPos = acos(CosTheta) * (127.0 / FrontierPi);
    float3 OrthoBit    = cross(BeamAxis, ZeroAzimuth);
    float  HorizPos    = atan2(dot(TowardSurface, OrthoBit), dot(TowardSurface, ZeroAzimuth)) * (32.0 / FrontierTau);
    if (HorizPos < 0.0)
    {
        HorizPos += 32.0;
    }

    uint  V0   = min(uint(VerticalPos), 126u);
    float Vt   = saturate(VerticalPos - float(V0));
    uint  H0   = min(uint(HorizPos), 31u);
    float Ht   = saturate(HorizPos - float(H0));
    uint  H1   = (H0 + 1u) & 31u;
    uint  Base = ProfileOrdinal * 4096u;
    uint  I00  = Base + H0 * 128u + V0;
    uint  I10  = Base + H1 * 128u + V0;

    float NearRow = lerp(PhotometricProfileTables[I00], PhotometricProfileTables[I00 + 1u], Vt);
    float FarRow  = lerp(PhotometricProfileTables[I10], PhotometricProfileTables[I10 + 1u], Vt);
    return lerp(NearRow, FarRow, Ht);
}

[noinline]
float3 EvaluatePhotometricLampGpu(
    GpuPhotometricLamp64 Lamp,
    uint                 ProfileCount,
    float3               SafePos,
    float3               N,
    float3               V,
    GpuWorldMaterial80   Mat,
    bool                 UseFastGdfVis)
{
    uint ProfileOrd = uint(Lamp.ZeroAzimuthProfile.w + 0.5);
    if (ProfileOrd >= ProfileCount)
    {
        return float3(0.0);
    }

    float3 Delta = Lamp.PositionRange.xyz - SafePos;
    float  Dist2 = dot(Delta, Delta);
    float  Dist  = sqrt(max(1.0e-5, Dist2));
    float  Range = Lamp.PositionRange.w;
    if (Dist >= Range)
    {
        return float3(0.0);
    }

    float3 LDir  = Delta / Dist;
    float  NdotL = dot(N, LDir);
    if (NdotL <= 1.0e-4)
    {
        return float3(0.0);
    }

    float ProfileGain = EvaluatePhotometricProfile128x32(
        ProfileOrd,
        -LDir,
        normalize(Lamp.BeamAxisRadius.xyz),
        normalize(Lamp.ZeroAzimuthProfile.xyz));
    if (ProfileGain <= 1.0e-5)
    {
        return float3(0.0);
    }

    float Radius  = max(0.025, Lamp.BeamAxisRadius.w);
    uint  EngMode = WorldUniforms.EngineShadowReflPad.x;
    uint  PenMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;
    float LampVis = 1.0;
    if ((UseFastGdfVis || (EngMode == 2u && PenMode < 5u)) && IsGlobalDistanceFieldReady())
    {
        float ConeTan = clamp(Radius / max(0.25, Dist), 0.012, 0.18);
        LampVis = TraceGlobalDistanceConeOnly(
            SafePos, N, LDir, max(0.04, Dist - Radius), ConeTan, PenMode == 0u, QuerySdfShadowMarchSteps(), 0.5);
    }
    else
    {
        LampVis = TraceSceneAnyHit(SafePos, LDir, 0.006, max(0.02, Dist - Radius)) ? 0.0 : 1.0;
    }
    if (LampVis <= 1.0e-3)
    {
        return float3(0.0);
    }

    float Ratio  = saturate(Dist / max(0.5, Range));
    float Ratio2 = Ratio * Ratio;
    float Window = max(0.0, 1.0 - Ratio2 * Ratio2);
    float Atten  = (ProfileGain * Window * Window) / max(0.01, Dist2 + Radius * Radius);
    return EvaluateSurfaceBrdf(Mat, N, V, LDir) * Lamp.PeakIntensityPad.xyz * (Atten * LampVis);
}

//------------------------------------------------------------------------------------------------------------------------
//                      SHADOW LAB ALGORITHMS (depth32float Sun Cascades + BVH4 Ray Queries)
//------------------------------------------------------------------------------------------------------------------------

bool ProjectCascadeLevel(
    float3     WorldPos,
    float3     CenterWorld,
    float      HalfSpan,
    float3     RightAxis,
    float3     UpAxis,
    float3     FwdAxis,
    float      DepthExtent,
    uint       Res,
    out float2 OutTexelXY,
    out float  OutRecD,
    out float  OutTexelM)
{
    OutTexelXY = float2(0.0);
    OutRecD    = 0.0;
    OutTexelM  = 0.015;
    if (Res < 4u || HalfSpan <= 1.0e-4) return false;

    float3 Rel    = WorldPos - CenterWorld;
    float  LocalU = dot(Rel, RightAxis);
    float  LocalV = dot(Rel, UpAxis);
    float  LocalZ = dot(Rel, FwdAxis);
    float  Margin = HalfSpan * 0.94;
    if (abs(LocalU) > Margin || abs(LocalV) > Margin) return false;

    float ResF     = float(Res);
    float InvSpan2 = 1.0 / (2.0 * HalfSpan);
    OutTexelXY.x   = ((LocalU + HalfSpan) * InvSpan2) * ResF;
    OutTexelXY.y   = ((HalfSpan - LocalV) * InvSpan2) * ResF;
    OutRecD        = LocalZ + DepthExtent;
    OutTexelM      = (2.0 * HalfSpan) / ResF;
    return true;
}

bool ProjectBestSunCascade(
    float3     WorldPos,
    out float2 OutTexelXY,
    out float  OutRecD,
    out float  OutTexelM,
    out uint   OutRes,
    out uint   OutBufferOffset)
{
    uint FineRes    = uint(WorldUniforms.FineCascadeParams.x + 0.5);
    uint CoarseOffs = uint(WorldUniforms.FineCascadeParams.z + 0.5);
    if (FineRes >= 4u && CoarseOffs >= FineRes * FineRes)
    {
        if (ProjectCascadeLevel(
                WorldPos,
                WorldUniforms.FineCascadeCenterSpan.xyz,
                WorldUniforms.FineCascadeCenterSpan.w,
                WorldUniforms.SunCascadeRightRes.xyz,
                WorldUniforms.SunCascadeUpDepth.xyz,
                WorldUniforms.SunCascadeForwardPad.xyz,
                WorldUniforms.FineCascadeParams.y,
                FineRes,
                OutTexelXY,
                OutRecD,
                OutTexelM))
        {
            OutRes          = FineRes;
            OutBufferOffset = 0u;
            return true;
        }
    }

    OutRes          = uint(WorldUniforms.SunCascadeRightRes.w + 0.5);
    OutBufferOffset = CoarseOffs;
    return ProjectCascadeLevel(
        WorldPos,
        WorldUniforms.SunCascadeCenterSpan.xyz,
        WorldUniforms.SunCascadeCenterSpan.w,
        WorldUniforms.SunCascadeRightRes.xyz,
        WorldUniforms.SunCascadeUpDepth.xyz,
        WorldUniforms.SunCascadeForwardPad.xyz,
        WorldUniforms.SunCascadeUpDepth.w,
        OutRes,
        OutTexelXY,
        OutRecD,
        OutTexelM);
}

float SampleShadowVisBilinear(float2 TexelXY, float RecD, float Bias, uint Res, uint BufferOffset)
{
    int   MaxIdx = int(Res) - 1;
    float FX     = TexelXY.x - 0.5;
    float FY     = TexelXY.y - 0.5;
    int   X0     = clamp(int(floor(FX)), 0, MaxIdx);
    int   Y0     = clamp(int(floor(FY)), 0, MaxIdx);
    int   X1     = min(X0 + 1, MaxIdx);
    int   Y1     = min(Y0 + 1, MaxIdx);
    float TX     = saturate(FX - floor(FX));
    float TY     = saturate(FY - floor(FY));

    float V00 = ((RecD - SolarShadowDepthBuffer[BufferOffset + uint(Y0) * Res + uint(X0)]) <= Bias) ? 1.0 : 0.0;
    float V10 = ((RecD - SolarShadowDepthBuffer[BufferOffset + uint(Y0) * Res + uint(X1)]) <= Bias) ? 1.0 : 0.0;
    float V01 = ((RecD - SolarShadowDepthBuffer[BufferOffset + uint(Y1) * Res + uint(X0)]) <= Bias) ? 1.0 : 0.0;
    float V11 = ((RecD - SolarShadowDepthBuffer[BufferOffset + uint(Y1) * Res + uint(X1)]) <= Bias) ? 1.0 : 0.0;
    return lerp(lerp(V00, V10, TX), lerp(V01, V11, TX), TY);
}

// Chiang/Estevez smooth-normal shadow-terminator offset: lifts origins off tessellated curved surfaces
// proportionally to (1 - dot(GeomN, ShadingN)) so smooth-shaded triangles never self-occlude their own chord.
float3 ComputeSmoothSurfaceRayOrigin(float3 WorldPos, float3 GeomN, float3 ShadingN, float NominalBias)
{
    float CosDiff = saturate(dot(GeomN, ShadingN));
    float SinSq   = max(0.0, 1.0 - CosDiff * CosDiff);
    float CurvatureLift = 0.018 * SinSq;
    return WorldPos + GeomN * (NominalBias + CurvatureLift) + ShadingN * (0.35 * NominalBias);
}

float EvaluateSmoothTerminatorFade(float3 GeomN, float3 ShadingN, float3 LightDir)
{
    float NdotL = dot(ShadingN, LightDir);
    if (NdotL <= 0.0) return 0.0;
    float GdotL = dot(GeomN, LightDir);
    float GdotN = max(0.15, dot(GeomN, ShadingN));
    if (GdotL >= GdotN) return 1.0;
    float T = saturate((GdotL + 0.08) / max(0.08, GdotN + 0.08));
    return T * T * (3.0 - 2.0 * T);
}

float SampleCascadedSunShadowFast(float3 WorldPos, float3 GeomN, float3 N, float3 SunDir)
{
    float NdotL = dot(N, SunDir);
    if (NdotL <= 1.0e-5) return 0.0;
    float TermFade = EvaluateSmoothTerminatorFade(GeomN, N, SunDir);
    if (TermFade <= 1.0e-4) return 0.0;

    float2 CenterTXY;
    float  RecD, TexelM;
    uint   Res, BufOffs;
    float3 BiasedPos = ComputeSmoothSurfaceRayOrigin(WorldPos, GeomN, N, 0.008);
    if (ProjectBestSunCascade(BiasedPos, CenterTXY, RecD, TexelM, Res, BufOffs))
    {
        float EffNdotL   = max(0.18, min(NdotL, max(0.0, dot(GeomN, SunDir))));
        float SlopeScale = min(4.0, sqrt(max(0.0, 1.0 - EffNdotL * EffNdotL)) / EffNdotL);
        float Bias       = TexelM * (1.40 + 0.95 * SlopeScale);
        return SampleShadowVisBilinear(CenterTXY, RecD, Bias, Res, BufOffs) * TermFade;
    }
    if (IsGlobalDistanceFieldReady())
    {
        float2 MidSdf = SampleGlobalDistanceVolumes(BiasedPos + SunDir * 1.15);
        return saturate((MidSdf.x + 0.14) / 0.42) * TermFade;
    }
    return TermFade;
}

bool QueryCascadeCardinalOpen(float2 CenterTXY, float RadiusPx, float RecD, float Bias, uint Res, uint BufOffs)
{
    int MaxIdx = int(Res) - 1;
    int CX     = clamp(int(floor(CenterTXY.x)), 0, MaxIdx);
    int CY     = clamp(int(floor(CenterTXY.y)), 0, MaxIdx);
    if ((RecD - SolarShadowDepthBuffer[BufOffs + uint(CY) * Res + uint(CX)]) > Bias) return false;

    int RInt = max(1, int(ceil(RadiusPx)));
    int XMin = max(0, CX - RInt);
    int XMax = min(MaxIdx, CX + RInt);
    int YMin = max(0, CY - RInt);
    int YMax = min(MaxIdx, CY + RInt);
    if ((RecD - SolarShadowDepthBuffer[BufOffs + uint(CY)   * Res + uint(XMin)]) > Bias) return false;
    if ((RecD - SolarShadowDepthBuffer[BufOffs + uint(CY)   * Res + uint(XMax)]) > Bias) return false;
    if ((RecD - SolarShadowDepthBuffer[BufOffs + uint(YMin) * Res + uint(CX)])   > Bias) return false;
    if ((RecD - SolarShadowDepthBuffer[BufOffs + uint(YMax) * Res + uint(CX)])   > Bias) return false;
    return true;
}

[noinline]
float EvaluateSolarShadow(RayHitReading Hit, float3 SunDir, uint2 PixelXY, out float OutBlockerDist)
{
    OutBlockerDist  = 0.0;
    uint EngineMode = WorldUniforms.EngineShadowReflPad.x;
    uint ShadowAlg  = WorldUniforms.EngineShadowReflPad.y;
    float NdotL     = dot(Hit.ShadingNormal, SunDir);
    if (NdotL <= 1.0e-5) return 0.0;
    float TermFade  = EvaluateSmoothTerminatorFade(Hit.GeomNormal, Hit.ShadingNormal, SunDir);
    if (TermFade <= 1.0e-4) return 0.0;

    float  TanSun      = max(0.004, WorldUniforms.SunDirConeTan.w);
    float2 R2P         = PixelR2(PixelXY);
    float  RotPhi      = R2P.x * FrontierTau;
    float  SunJitter01 = EvaluateInterleavedGradientNoise01(PixelXY);
    float  GeomCosSun  = saturate(dot(Hit.GeomNormal, SunDir));
    float  SlopeLift   = 0.008 + 0.022 * (1.0 - GeomCosSun);
    float3 SmoothPos   = ComputeSmoothSurfaceRayOrigin(Hit.Position, Hit.GeomNormal, Hit.ShadingNormal, SlopeLift);

    // Low-End GTX (RealTimeGiGtxLowEnd, EngineMode == 2): pure O(1) 0-BVH 4-cascade Global Distance Field cone shadow!
    if (EngineMode == 2u && ShadowAlg == 0u && IsGlobalDistanceFieldReady())
    {
        float GdfSunVis = TraceGlobalDistanceConeOnly(
            Hit.Position,
            Hit.GeomNormal,
            SunDir,
            36.0,
            TanSun,
            false,
            QuerySdfShadowMarchSteps(),
            SunJitter01);
        OutBlockerDist = 0.0;
        return GdfSunVis * TermFade;
    }

    // Single BVH4 ray query path shared by WideTreeRayQuery (Alg 4), out-of-cascade fallback, and Alg 0 contact ray.
    float2 CenterTXY = float2(0.0, 0.0);
    float  RecD = 0.0, TexelM = 0.05;
    uint   Res = 1u, BufOffs = 0u;
    bool   CascadeProjected = (ShadowAlg != 4u) && ProjectBestSunCascade(SmoothPos, CenterTXY, RecD, TexelM, Res, BufOffs);

    bool   NeedSunBvh = (ShadowAlg == 4u) || !CascadeProjected;
    float3 SunBvhOrig = SmoothPos;
    float3 SunBvhDir  = SunDir;
    float  SunBvhMinT = 0.016;
    float  SunBvhMaxT = 120.0;
    float  Vis        = 1.0;

    if (ShadowAlg == 4u)
    {
        float3 T, B;
        ConstructOrthonormalBasis(SunDir, T, B);
        float  DiscR  = sqrt(saturate(R2P.x)) * TanSun;
        float  DiscPh = R2P.y * FrontierTau;
        SunBvhDir = normalize(SunDir + T * (DiscR * cos(DiscPh)) + B * (DiscR * sin(DiscPh)));
    }
    else if (!CascadeProjected)
    {
        SunBvhOrig = SmoothPos + Hit.GeomNormal * 0.008;
        SunBvhMinT = 0.016;
    }
    else
    {
        int   MaxIdx     = int(Res) - 1;
        float EffNdotL   = max(0.16, min(NdotL, max(0.0, dot(Hit.GeomNormal, SunDir))));
        float SlopeScale = min(4.2, sqrt(max(0.0, 1.0 - EffNdotL * EffNdotL)) / EffNdotL);
        float Bias       = TexelM * (1.40 + 0.95 * SlopeScale);

        // Algorithm 3: PcfBilinear (8-Tap Smooth Bilinear Vogel PCF with 5-Tap Lit Early-Out)
        if (ShadowAlg == 3u)
        {
            float RadiusPx = 1.85;
            if (QueryCascadeCardinalOpen(CenterTXY, RadiusPx, RecD, Bias, Res, BufOffs))
            {
                return TermFade;
            }
            Vis = 0.0;
            [loop]
            for (uint Tap = 0u; Tap < 8u; ++Tap)
            {
                float R   = sqrt((float(Tap) + 0.5) * 0.125) * RadiusPx;
                float Ang = float(Tap) * 2.39996323 + RotPhi;
                Vis += SampleShadowVisBilinear(CenterTXY + float2(cos(Ang), sin(Ang)) * R, RecD, Bias + TexelM * 0.12 * R, Res, BufOffs);
            }
            Vis *= 0.125;
            OutBlockerDist = (Vis > 0.01 && Vis < 0.99) ? 0.28 : 0.0;
            return Vis * TermFade;
        }

        // Algorithm 2: ShadowRayMarch (5-Tap Cardinal Early-Out + 4x10 Quadratic SMRT)
        if (ShadowAlg == 2u)
        {
            float MaxMarchM  = 6.50;
            float MaxStepPx  = clamp((MaxMarchM * TanSun) / TexelM, 2.5, 44.0);
            if (QueryCascadeCardinalOpen(CenterTXY, MaxStepPx * 0.85, RecD, Bias, Res, BufOffs))
            {
                return TermFade;
            }
            float ThicknessM = max(0.65, TexelM * 42.0);
            float Lit        = 0.0;
            float BlkDistSum = 0.0;
            uint  BlkHits    = 0u;
            [loop]
            for (uint R = 0u; R < 4u; ++R)
            {
                uint   StepRng = (PixelXY.x * 747796405u + PixelXY.y * 2891336453u + R * 277803737u) | 1u;
                float  StepJit = PcgFloat01(StepRng);
                float  Rad     = sqrt((float(R) + 0.5) * 0.25);
                float  Ang     = float(R) * 2.39996323 + RotPhi;
                float2 StepDir = float2(cos(Ang), sin(Ang)) * (Rad * MaxStepPx);
                bool   Occ     = false;
                float  PrevRayD = RecD;
                for (uint S = 1u; S <= 10u; ++S)
                {
                    float TNorm = (float(S) - 0.5 + StepJit) * 0.10;
                    float TQuad = TNorm * TNorm;
                    float RayD  = RecD - MaxMarchM * TQuad;
                    float2 SampleTXY = clamp(CenterTXY + StepDir * TQuad, float2(0.0), float2(float(MaxIdx)));
                    int TX0 = int(floor(SampleTXY.x));
                    int TY0 = int(floor(SampleTXY.y));
                    int TX1 = min(TX0 + 1, MaxIdx);
                    int TY1 = min(TY0 + 1, MaxIdx);
                    float D00 = SolarShadowDepthBuffer[BufOffs + uint(TY0) * Res + uint(TX0)];
                    float D10 = SolarShadowDepthBuffer[BufOffs + uint(TY0) * Res + uint(TX1)];
                    float D01 = SolarShadowDepthBuffer[BufOffs + uint(TY1) * Res + uint(TX0)];
                    float D11 = SolarShadowDepthBuffer[BufOffs + uint(TY1) * Res + uint(TX1)];
                    float CascadeD = min(min(D00, D10), min(D01, D11));
                    float DiffCurr = RayD - CascadeD;
                    float DiffPrev = PrevRayD - CascadeD;
                    if (DiffCurr > Bias && DiffPrev < ThicknessM)
                    {
                        Occ = true;
                        BlkDistSum += max(0.04, RecD - CascadeD);
                        ++BlkHits;
                        break;
                    }
                    PrevRayD = RayD;
                }
                if (!Occ) Lit += 0.25;
            }
            OutBlockerDist = (BlkHits > 0u) ? (BlkDistSum / float(BlkHits)) : 0.0;
            return Lit * TermFade;
        }

        // Algorithms 0 (ContactPcss) & 1 (PcssPlaneAware): 8-Tap Vogel Blocker Search + 12-Tap Bilinear Penumbra PCF
        float SearchRadPx  = clamp((TanSun * 4.5) / TexelM, 2.75, 24.0);
        float BlockerSum   = 0.0;
        uint  Blockers     = 0u;
        bool  OpenCorridor = QueryCascadeCardinalOpen(CenterTXY, SearchRadPx, RecD, Bias, Res, BufOffs);
        if (!OpenCorridor)
        {
            [loop]
            for (uint Tap = 0u; Tap < 8u; ++Tap)
            {
                float R   = sqrt((float(Tap) + 0.5) * 0.125) * SearchRadPx;
                float Ang = float(Tap) * 2.39996323 + RotPhi;
                float2 SXY = CenterTXY + float2(cos(Ang), sin(Ang)) * R;
                int TX = clamp(int(floor(SXY.x)), 0, MaxIdx);
                int TY = clamp(int(floor(SXY.y)), 0, MaxIdx);
                float D = SolarShadowDepthBuffer[BufOffs + uint(TY) * Res + uint(TX)];
                float Diff = RecD - D;
                if (Diff > Bias)
                {
                    BlockerSum += Diff;
                    ++Blockers;
                }
            }
        }

        if (Blockers > 0u)
        {
            float MeanBlocker = BlockerSum / float(Blockers);
            OutBlockerDist    = MeanBlocker;
            float FilterPx    = clamp((MeanBlocker * TanSun * 2.35) / TexelM, 2.25, 24.0);
            float LitSum      = 0.0;
            [loop]
            for (uint Tap = 0u; Tap < 12u; ++Tap)
            {
                float R   = sqrt((float(Tap) + 0.5) * (1.0 / 12.0)) * FilterPx;
                float Ang = float(Tap) * 2.39996323 + RotPhi + R2P.y * 1.9;
                float2 SampleCoord = CenterTXY + float2(cos(Ang), sin(Ang)) * R;
                LitSum += SampleShadowVisBilinear(SampleCoord, RecD, Bias + TexelM * 0.14 * R, Res, BufOffs);
            }
            Vis = LitSum * (1.0 / 12.0);
        }

        if (ShadowAlg == 0u)
        {
            if (EngineMode <= 2u && IsGlobalDistanceFieldReady())
            {
                float GdfGate = TraceGlobalDistanceConeOnly(SmoothPos, Hit.GeomNormal, SunDir, 0.34, TanSun * 1.25, false, 4u);
                Vis = min(Vis, lerp(0.03, 1.0, GdfGate));
            }
            else if (!OpenCorridor && Vis > 0.02 && dot(Hit.GeomNormal, SunDir) > 0.02)
            {
                NeedSunBvh = true;
                SunBvhOrig = SmoothPos + Hit.GeomNormal * 0.004;
                SunBvhMinT = 0.006;
                SunBvhMaxT = 0.24;
            }
        }
    }

    if (NeedSunBvh)
    {
        bool Occ = (dot(Hit.GeomNormal, SunBvhDir) <= 0.0) || TraceSceneAnyHit(SunBvhOrig, SunBvhDir, SunBvhMinT, SunBvhMaxT);
        if (ShadowAlg == 4u || !CascadeProjected)
        {
            OutBlockerDist = Occ ? 0.55 : 0.0;
            Vis = Occ ? 0.0 : 1.0;
        }
        else if (Occ)
        {
            Vis = min(Vis, 0.04);
        }
    }
    return Vis * TermFade;
}

//------------------------------------------------------------------------------------------------------------------------
//                           SPECULAR REFLECTIONS & O(1) RADIOSITY-SHADED SECONDARY BOUNCE
//------------------------------------------------------------------------------------------------------------------------

float3 EvaluatePhotometricLampSecondaryFast(
    GpuPhotometricLamp64 Lamp,
    uint                 ProfileCount,
    float3               SafePos,
    float3               N,
    float3               V,
    GpuWorldMaterial80   Mat)
{
    uint ProfileOrd = uint(Lamp.ZeroAzimuthProfile.w + 0.5);
    if (ProfileOrd >= ProfileCount)
    {
        return float3(0.0);
    }

    float3 Delta = Lamp.PositionRange.xyz - SafePos;
    float  Dist2 = dot(Delta, Delta);
    float  Dist  = sqrt(max(1.0e-5, Dist2));
    float  Range = Lamp.PositionRange.w;
    if (Dist >= Range)
    {
        return float3(0.0);
    }

    float3 LDir  = Delta / Dist;
    if (dot(N, LDir) <= 1.0e-4)
    {
        return float3(0.0);
    }

    float ProfileGain = EvaluatePhotometricProfile128x32(
        ProfileOrd,
        -LDir,
        normalize(Lamp.BeamAxisRadius.xyz),
        normalize(Lamp.ZeroAzimuthProfile.xyz));
    if (ProfileGain <= 1.0e-5)
    {
        return float3(0.0);
    }

    float Radius  = max(0.025, Lamp.BeamAxisRadius.w);
    float LampVis = 1.0;
    if (IsGlobalDistanceFieldReady() && Dist > 0.45)
    {
        float2 MidSdf = SampleGlobalDistanceVolumes(SafePos + LDir * min(Dist * 0.50, 2.0));
        LampVis       = saturate((MidSdf.x + 0.12) / 0.45);
        if (LampVis <= 1.0e-3) return float3(0.0);
    }

    float Ratio  = saturate(Dist / max(0.5, Range));
    float Ratio2 = Ratio * Ratio;
    float Window = max(0.0, 1.0 - Ratio2 * Ratio2);
    float Atten  = (ProfileGain * Window * Window) / max(0.01, Dist2 + Radius * Radius);
    return EvaluateSurfaceBrdf(Mat, N, V, LDir) * Lamp.PeakIntensityPad.xyz * (Atten * LampVis);
}

[noinline]
float3 ShadeSecondaryHitNoTrace(RayHitReading Hit, float3 RayDir, bool IncludeDirectEmissive = true)
{
    if (!Hit.Hit)
    {
        return EvaluateSkyDome(RayDir);
    }

    uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    GpuWorldMaterial80 Mat = MaterialEntries[min(Hit.MaterialSlot, MatCount - 1u)];
    float3 V      = -RayDir;
    float3 N      = Hit.ShadingNormal;
    float3 SunDir = WorldUniforms.SunDirConeTan.xyz;
    float3 SunIrr = WorldUniforms.SolarIrradiancePad.xyz;

    float3 SafeSecondaryPos = Hit.Position + Hit.GeomNormal * 0.012 + N * 0.006;
    float3 ColorHdr         = IncludeDirectEmissive ? Mat.EmissiveRadiancePad.xyz : float3(0.0);
    float  SunShadow        = SampleCascadedSunShadowFast(Hit.Position, Hit.GeomNormal, N, SunDir);
    if (SunShadow > 1.0e-3)
    {
        float TermGate = saturate(dot(Hit.GeomNormal, SunDir) * 6.0 + 0.35);
        ColorHdr += EvaluateSurfaceBrdf(Mat, N, V, SunDir) * SunIrr * (SunShadow * TermGate);
    }

    uint LightCnt = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
    [loop]
    for (uint L = 0u; L < LightCnt; ++L)
    {
        ColorHdr += EvaluateAreaQuadLightGdfFast(WorldUniforms.AreaLights[L], SafeSecondaryPos, Hit.GeomNormal, N, V, Mat);
    }

    uint PackedPhotoCounts = WorldUniforms.DenoiseStepParams.z;
    uint PhotoProfileCount = PackedPhotoCounts >> 16u;
    uint PhotoLampCount    = PackedPhotoCounts & 0xFFFFu;
    if (PhotoProfileCount > 0u && PhotoLampCount > 0u)
    {
        [loop]
        for (uint PL = 0u; PL < PhotoLampCount; ++PL)
        {
            ColorHdr += EvaluatePhotometricLampSecondaryFast(PhotometricLampEntries[PL], PhotoProfileCount, SafeSecondaryPos, N, V, Mat);
        }
    }

    float3 Albedo    = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - saturate(Mat.SpecParams.y)) * (1.0 - saturate(Mat.CoatRoughnessOptics.y));
    float3 SkyBounce = EvaluateSkyDome(N) * 0.22;
    if (IsGlobalDistanceFieldReady())
    {
        float  Vox0      = QueryFineGdfVoxelSize();
        float3 SamplePos = Hit.Position + Hit.GeomNormal * (Vox0 * 1.15);
        float  RadFade   = ComputeRadiosityVolumeFade(SamplePos);
        if (RadFade > 1.0e-3)
        {
            bool   InRad    = false;
            float4 RadFetch = SampleRadiosityPyramidMip(SamplePos, 1.0, InRad);
            if (InRad && RadFetch.a > 0.01)
            {
                float3 VoxelBounce = (RadFetch.rgb / max(0.22, RadFetch.a)) * 0.55;
                float  BlendW      = RadFade * smoothstep(0.01, 0.18, RadFetch.a);
                SkyBounce          = lerp(SkyBounce, VoxelBounce, BlendW);
            }
        }
    }
    ColorHdr += Albedo * SkyBounce;
    return ColorHdr;
}

float3 ShadeSecondaryBounce(float3 RayOrigin, float3 RayDir)
{
    uint ReflSource = WorldUniforms.EngineShadowReflPad.z;
    if (ReflSource == 1u || !IsRaytracingEnabled())
    {
        return EvaluateSkyDome(RayDir);
    }
    RayHitReading Hit = TraceSceneClosest(RayOrigin, RayDir, 2.0e-3, 120.0);
    return ShadeSecondaryHitNoTrace(Hit, RayDir);
}

// Ultra-fast single-tap 2x2 bilinear shadow-map lookup for MatCap / Phong (Engine 0):
// Zero SDF volume traversal, zero PCSS blocker search, zero Vogel filter loop, zero BVH4 shadow ray.
float SampleMatCapCheapShadow(float3 WorldPos, float3 GeomN, float3 ShadingN)
{
    if (max(WorldUniforms.SolarIrradiancePad.x, max(WorldUniforms.SolarIrradiancePad.y, WorldUniforms.SolarIrradiancePad.z)) <= 1.0e-4)
    {
        return 1.0;
    }
    float3 SunDir = normalize(WorldUniforms.SunDirConeTan.xyz);
    if (dot(ShadingN, SunDir) <= -0.04)
    {
        return 0.0;
    }
    float2 TexelXY   = float2(0.0);
    float  RecD      = 0.0;
    float  TexelM    = 0.0;
    uint   Res       = 0u;
    uint   BufOffset = 0u;
    float3 BiasedPos = WorldPos + GeomN * 0.008;
    if (!ProjectBestSunCascade(BiasedPos, TexelXY, RecD, TexelM, Res, BufOffset))
    {
        return 1.0;
    }
    float CosSlope = max(0.25, abs(dot(GeomN, SunDir)));
    float SlopeTan = min(2.5, sqrt(max(0.0, 1.0 - saturate(CosSlope * CosSlope))) / CosSlope);
    float Bias     = TexelM * (0.90 + 0.55 * SlopeTan);
    return SampleShadowVisBilinear(TexelXY, RecD, Bias, Res, BufOffset);
}

float3 EvaluateMatCapSurface(RayHitReading Hit)
{
    uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    GpuWorldMaterial80 Mat = MaterialEntries[min(Hit.MaterialSlot, MatCount - 1u)];
    float3 N      = Hit.ShadingNormal;
    float3 CamR   = WorldUniforms.CameraRightTanY.xyz;
    float3 CamU   = WorldUniforms.CameraUpWidth.xyz;
    float3 CamFwd = WorldUniforms.CameraForwardHeight.xyz;

    float3 Vn = normalize(float3(dot(N, CamR), dot(N, CamU), max(0.0, dot(N, -CamFwd))));
    float3 KeyDir  = normalize(float3(0.42, 0.62, 0.66));
    float3 FillDir = normalize(float3(-0.68, 0.25, 0.68));
    float3 RimDir  = normalize(float3(0.0, 0.85, 0.52));

    float SunVis   = SampleMatCapCheapShadow(Hit.Position, Hit.GeomNormal, N);
    float KeyDiff  = max(0.0, dot(Vn, KeyDir)) * (0.28 + 0.72 * SunVis);
    float FillDiff = max(0.0, dot(Vn, FillDir));
    float RimGlow  = pow(saturate(1.0 - Vn.z), 2.6) * (0.35 + 0.65 * max(0.0, dot(Vn, RimDir)));
    float SpecPow  = lerp(96.0, 6.0, clamp(Mat.SpecParams.x, 0.02, 1.0));
    float KeySpec  = pow(max(0.0, dot(Vn, normalize(KeyDir + float3(0.0, 0.0, 1.0)))), SpecPow) * (0.22 + 0.78 * SunVis);
    float SpecGain = lerp(1.45, 0.18, saturate(Mat.SpecParams.x));
    float Metal    = saturate(Mat.SpecParams.y);
    float StudioL  = 0.14 + 0.88 * KeyDiff + 0.34 * FillDiff;

    float3 Base = Mat.DiffuseAlbedoRoughness.xyz;
    return Base * (StudioL * (1.0 - Metal * 0.78) + KeySpec * SpecGain * Metal)
         + float3(KeySpec * SpecGain * (1.0 - Metal))
         + float3(0.26, 0.28, 0.32) * RimGlow
         + Mat.EmissiveRadiancePad.xyz;
}

//------------------------------------------------------------------------------------------------------------------------
//      EXACT STOKES / LAMBERT (1760) EMISSIVE LIGHTING + CANDIDATE 1 HYBRID SHADOWS + 2-BOUNCE SURFEL ALBEDO GI
//------------------------------------------------------------------------------------------------------------------------

float EvaluateClippedStokesTriangleFormFactorGpu(float3 Origin, float3 Normal, float3 V0, float3 V1, float3 V2)
{
    // Exact Sutherland-Hodgman clip of triangle (V0, V1, V2) against tangent plane dot(P - Origin, Normal) >= 0
    float3 InV[3]  = { V0 - Origin, V1 - Origin, V2 - Origin };
    float  InD[3]  = { dot(InV[0], Normal), dot(InV[1], Normal), dot(InV[2], Normal) };
    float3 Clipped[5];
    uint   ClipCount = 0u;

    for (uint E = 0u; E < 3u; ++E)
    {
        uint   NextE = (E + 1u) % 3u;
        float3 A     = InV[E];
        float3 B     = InV[NextE];
        float  DA    = InD[E];
        float  DB    = InD[NextE];
        bool   InA   = (DA >= 0.0);
        bool   InB   = (DB >= 0.0);
        if (InA)
        {
            if (ClipCount < 5u) Clipped[ClipCount++] = A;
        }
        if (InA != InB)
        {
            float T = DA / max(1.0e-7, abs(DA - DB)) * ((DA > DB) ? 1.0 : -1.0);
            T = saturate(DA / (DA - DB));
            if (ClipCount < 5u) Clipped[ClipCount++] = lerp(A, B, T);
        }
    }
    if (ClipCount < 3u)
    {
        return 0.0;
    }

    float3 ContourVec = float3(0.0);
    for (uint K = 0u; K < ClipCount; ++K)
    {
        uint   KN  = (K + 1u) % ClipCount;
        float3 U0  = normalize(Clipped[K]);
        float3 U1  = normalize(Clipped[KN]);
        float  C   = clamp(dot(U0, U1), -1.0, 1.0);
        float3 Cr  = cross(U0, U1);
        float  S   = length(Cr);
        if (S > 1.0e-6)
        {
            ContourVec += (acos(C) / S) * Cr;
        }
    }
    return abs(dot(ContourVec, Normal)) * (0.5 / FrontierPi);
}

[noinline]
float EvaluateExactEmissiveVisibility(
    float3 Origin,
    float3 GeomN,
    float3 TargetPos,
    float  LightRadius,
    bool   SphericalLuminaire,
    uint2  PixelXY,
    uint   ClusterOrdinal,
    bool   SingleRayMode)
{
    uint EngineMode   = WorldUniforms.EngineShadowReflPad.x;
    uint PenumbraMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;

    // Unified 4-cascade Global Distance Field emissive cone penumbra for BOTH Low-End GTX AND High-End GTX!
    // Zero 1-ray noisy BVH jitter, zero per-object loop, smooth analytical umbra-to-penumbra matching Proof 11.
    if (!SingleRayMode && EngineMode <= 3u && PenumbraMode < 5u && IsGlobalDistanceFieldReady())
    {
        float Jitter01 = EvaluateInterleavedGradientNoise01(PixelXY + uint2(ClusterOrdinal * 19u, ClusterOrdinal * 37u));
        return TraceGlobalDistanceEmissivePenumbra(
            Origin,
            GeomN,
            TargetPos,
            max(0.05, LightRadius),
            QuerySdfShadowMarchSteps(),
            true,
            Jitter01);
    }

    float3 RayOrig = Origin + GeomN * 0.014;
    float3 ToC     = TargetPos - RayOrig;
    float  DistC   = length(ToC);
    if (DistC <= 0.025)
    {
        return 1.0;
    }
    float3 DirC = ToC / DistC;

    bool UseJitter = !SingleRayMode && (LightRadius > 0.03);
    uint TapCount  = 1u;
    if (UseJitter && PenumbraMode >= 5u && EngineMode < 4u)
    {
        TapCount = SphericalLuminaire ? 6u : 4u;
    }
    else if (UseJitter && EngineMode == 3u)
    {
        TapCount = 2u;
    }

    float3 BasisT = float3(1.0, 0.0, 0.0);
    float3 BasisB = float3(0.0, 1.0, 0.0);
    float2 R2P    = float2(0.5, 0.5);
    float  DiskR  = 0.0;
    float  EffR   = max(0.04, LightRadius);
    float  CosThetaMax = 1.0;
    if (UseJitter)
    {
        ConstructOrthonormalBasis(DirC, BasisT, BasisB);
        uint   TempSeq = QueryTemporalFrameSeq();
        float2 BaseR2  = PixelR2(uint2(PixelXY.x + ClusterOrdinal * 37u, PixelXY.y + ClusterOrdinal * 71u));
        R2P = float2(
            frac(BaseR2.x + float(TempSeq) * 0.7548776662),
            frac(BaseR2.y + float(TempSeq) * 0.5698402910));
        DiskR = min(EffR * 0.45, DistC * 0.35);
        float SinThetaMax2 = saturate((EffR * EffR) / max(DistC * DistC, EffR * EffR * 1.02));
        CosThetaMax = sqrt(max(0.0, 1.0 - SinThetaMax2));
    }

    float VisSum = 0.0;
    [loop]
    for (uint S = 0u; S < TapCount; ++S)
    {
        float3 DirS = DirC;
        float  MaxT = SphericalLuminaire
            ? max(0.02, DistC - EffR * 1.02)
            : max(0.02, DistC - 0.035);
        bool TraceThisTap = true;
        if (UseJitter && SphericalLuminaire)
        {
            // Exact uniform solid-angle sampling over the visible spherical cap facing RayOrig (Shirley & Wang 1996)
            float U1       = saturate((float(S) + R2P.x) / float(TapCount));
            float CosTheta = lerp(1.0, CosThetaMax, U1);
            float SinTheta = sqrt(max(0.0, 1.0 - CosTheta * CosTheta));
            float Phi      = (float(S) * 2.39996323) + R2P.y * FrontierTau;
            DirS = normalize(BasisT * (SinTheta * cos(Phi)) + BasisB * (SinTheta * sin(Phi)) + DirC * CosTheta);
            // Analytic front-hemisphere ray-sphere entry distance so limb rays never self-occlude or overshoot
            float BProj = dot(ToC, DirS);
            float Disc  = max(0.0, BProj * BProj - (DistC * DistC - EffR * EffR));
            MaxT        = max(0.02, (BProj - sqrt(Disc)) - 0.015);
            if (dot(GeomN, DirS) <= -0.02)
            {
                TraceThisTap = false;
            }
        }
        else if (UseJitter)
        {
            float Frac = (float(S) + R2P.x) / float(TapCount);
            float Rad  = sqrt(saturate(Frac)) * DiskR;
            float Ang  = (float(S) * 2.39996323) + R2P.y * FrontierTau;
            float3 SamplePt = TargetPos + BasisT * (Rad * cos(Ang)) + BasisB * (Rad * sin(Ang));
            float3 ToS      = SamplePt - RayOrig;
            float  DistS    = length(ToS);
            if (DistS <= 0.02)
            {
                VisSum += 1.0;
                TraceThisTap = false;
            }
            else
            {
                DirS = ToS / DistS;
                MaxT = max(0.02, DistS - 0.035);
                if (dot(GeomN, DirS) <= -0.02)
                {
                    TraceThisTap = false;
                }
            }
        }
        else if (dot(GeomN, DirS) <= -0.02)
        {
            TraceThisTap = false;
        }

        if (TraceThisTap && !TraceSceneAnyHit(RayOrig, DirS, 0.014, MaxT))
        {
            VisSum += 1.0;
        }
    }
    return VisSum / float(TapCount);
}

[noinline]
void EvaluateStokesEmissiveDirectLightingSplit(
    float3             SurfacePos,
    float3             GeomN,
    float3             ShadingN,
    float3             ViewDir,
    GpuWorldMaterial80 Mat,
    uint2              PixelXY,
    bool               DiffuseOnlyMode,
    out float3         OutDiffIrrad,
    out float3         OutSpecHdr)
{
    OutDiffIrrad = float3(0.0);
    OutSpecHdr   = float3(0.0);

    uint ClusterCnt = min(32u, WorldUniforms.GiPortalCounts.x);
    if (ClusterCnt == 0u)
    {
        return;
    }

    float  Metal    = saturate(Mat.SpecParams.y);
    float  TransW   = saturate(Mat.CoatRoughnessOptics.y);
    float3 DiffAlb  = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metal) * (1.0 - TransW);

    // Lossless Top-K irradiance-sorted shadow selection for interactive viewports:
    // EngineMode <= 2 (GTX GDF GI) shadows the Top-2 brightest emissives (recovering close-up frame rate),
    // while EngineMode == 3 (HighEnd CWBVH8) shadows the Top-4 brightest emissives.
    uint EngModeCur      = WorldUniforms.EngineShadowReflPad.x;
    uint ShadowTopLimit  = (EngModeCur <= 2u) ? 2u : 4u;
    bool UseTopKShadow   = !DiffuseOnlyMode && (EngModeCur <= 3u) && (ClusterCnt > ShadowTopLimit);
    uint ShadowMaskBits  = 0xFFFFFFFFu;
    if (UseTopKShadow)
    {
        uint  TopIdx0 = 0xFFFFFFFFu, TopIdx1 = 0xFFFFFFFFu, TopIdx2 = 0xFFFFFFFFu, TopIdx3 = 0xFFFFFFFFu;
        float TopScore0 = 5.0e-4, TopScore1 = 5.0e-4, TopScore2 = 5.0e-4, TopScore3 = 5.0e-4;
        [loop]
        for (uint C = 0u; C < ClusterCnt; ++C)
        {
            GpuEmissiveCluster64 Cl = EmissiveClusterBuffer[C];
            float3 ToC    = Cl.CenterRadius.xyz - SurfacePos;
            float  DistSq = dot(ToC, ToC);
            float  BoundR = max(0.05, Cl.CenterRadius.w);
            bool   IsSphC = (((Cl.TriRangeMask.z & 1u) != 0u) | (Cl.MeanNormalSphere.w > 0.0));
            if (DistSq <= BoundR * BoundR * (IsSphC ? 0.55 : 0.85) || DistSq > 900.0) continue;
            float  Dist   = sqrt(DistSq);
            float  Hemi   = saturate((dot(ShadingN, ToC) + BoundR) / max(0.05, Dist + BoundR));
            if (Hemi <= 1.0e-3) continue;
            float  Lum    = dot(Cl.MeanRadianceArea.xyz, float3(0.2126, 0.7152, 0.0722));
            float  Score  = Lum * min(1.5, Cl.MeanRadianceArea.w / max(0.05, DistSq)) * Hemi;
            if (Score > TopScore3)
            {
                if (Score > TopScore0)
                {
                    TopScore3 = TopScore2; TopIdx3 = TopIdx2;
                    TopScore2 = TopScore1; TopIdx2 = TopIdx1;
                    TopScore1 = TopScore0; TopIdx1 = TopIdx0;
                    TopScore0 = Score;     TopIdx0 = C;
                }
                else if (Score > TopScore1)
                {
                    TopScore3 = TopScore2; TopIdx3 = TopIdx2;
                    TopScore2 = TopScore1; TopIdx2 = TopIdx1;
                    TopScore1 = Score;     TopIdx1 = C;
                }
                else if (Score > TopScore2)
                {
                    TopScore3 = TopScore2; TopIdx3 = TopIdx2;
                    TopScore2 = Score;     TopIdx2 = C;
                }
                else
                {
                    TopScore3 = Score;     TopIdx3 = C;
                }
            }
        }
        ShadowMaskBits = 0u;
        if (TopIdx0 < 32u) ShadowMaskBits |= (1u << TopIdx0);
        if (ShadowTopLimit > 1u && TopIdx1 < 32u) ShadowMaskBits |= (1u << TopIdx1);
        if (ShadowTopLimit > 2u && TopIdx2 < 32u) ShadowMaskBits |= (1u << TopIdx2);
        if (ShadowTopLimit > 3u && TopIdx3 < 32u) ShadowMaskBits |= (1u << TopIdx3);
    }

    [loop]
    for (uint C = 0u; C < ClusterCnt; ++C)
    {
        bool IsShadowedEmitter = !UseTopKShadow || ((ShadowMaskBits & (1u << C)) != 0u);
        GpuEmissiveCluster64 Cl = EmissiveClusterBuffer[C];
        float3 ToCenter = Cl.CenterRadius.xyz - SurfacePos;
        float  DistSq   = dot(ToCenter, ToCenter);
        float  BoundR   = max(0.05, Cl.CenterRadius.w);
        float  SphereR  = Cl.MeanNormalSphere.w;
        bool   IsSphere = (((Cl.TriRangeMask.z & 1u) != 0u) | (SphereR > 0.0));
        if (DistSq <= BoundR * BoundR * (IsSphere ? 0.55 : 0.85) || DistSq > 900.0)
        {
            continue;
        }
        // Fast radiometric importance cull (physical epsilon only — zero hard oval floor cutoff!)
        float FastMaxIrr = dot(Cl.MeanRadianceArea.xyz, float3(0.2126, 0.7152, 0.0722))
                         * min(1.5, Cl.MeanRadianceArea.w / max(0.05, DistSq));
        if (FastMaxIrr < (IsShadowedEmitter ? 1.0e-5 : 5.0e-4))
        {
            continue;
        }
        float  Dist = sqrt(DistSq);
        float3 LDir = ToCenter / Dist;
        float  NdotL = dot(ShadingN, LDir);

        float3 Irrad         = float3(0.0);
        float3 VisTargetPos  = Cl.CenterRadius.xyz;
        if (IsSphere)
        {
            float EffR = max(0.06, SphereR > 0.0 ? SphereR : BoundR);
            float SkyBandFrac = saturate((Dist * NdotL + EffR) / max(1.0e-4, 2.0 * EffR));
            if (SkyBandFrac <= 1.0e-4)
            {
                continue;
            }
            // Exact horizon-clipped spherical disk solid-angle irradiance (Lambert 1760)
            float SolidAngleFactor = (EffR * EffR) / max(DistSq, EffR * EffR * 1.08);
            float SunBandNdotL     = max(0.0, NdotL) + (1.0 - max(0.0, NdotL)) * 0.25 * SkyBandFrac * (EffR / max(Dist, EffR));
            Irrad = Cl.MeanRadianceArea.xyz * (FrontierPi * SolidAngleFactor * SkyBandFrac * saturate(SunBandNdotL * 1.15 + 0.05));
        }
        else
        {
            // Exact Stokes clipped polygonal contour integration across cluster triangles
            uint TriStart = Cl.TriRangeMask.x;
            uint TriCount = min(32u, Cl.TriRangeMask.y);
            if (TriCount == 0u || (NdotL * Dist + BoundR) <= 0.0)
            {
                continue;
            }
            float3 TargetAccum = float3(0.0);
            float  WeightAccum = 0.0;
            [loop]
            for (uint K = 0u; K < TriCount; ++K)
            {
                GpuEmissiveTriangle80 ET = EmissiveTriangleBuffer[TriStart + K];
                float3 Cent = (ET.VertexAPad.xyz + ET.VertexBPad.xyz + ET.VertexCPad.xyz) * (1.0 / 3.0);
                if (dot(SurfacePos - Cent, ET.UnitNormalPad.xyz) <= -0.02)
                {
                    continue;
                }
                float Ff = EvaluateClippedStokesTriangleFormFactorGpu(
                    SurfacePos, ShadingN, ET.VertexAPad.xyz, ET.VertexBPad.xyz, ET.VertexCPad.xyz);
                if (Ff > 1.0e-5)
                {
                    float3 TriIrr = ET.LinearRadiance.xyz * (FrontierPi * Ff);
                    Irrad += TriIrr;
                    float W = dot(TriIrr, float3(0.2126, 0.7152, 0.0722));
                    TargetAccum += Cent * W;
                    WeightAccum += W;
                }
            }
            if (WeightAccum > 1.0e-6)
            {
                VisTargetPos = TargetAccum / WeightAccum;
            }
        }

        if (dot(Irrad, float3(0.2126, 0.7152, 0.0722)) <= 1.0e-5)
        {
            continue;
        }

        float Vis = IsShadowedEmitter
            ? EvaluateExactEmissiveVisibility(
                SurfacePos,
                GeomN,
                VisTargetPos,
                IsSphere ? max(0.06, SphereR) : BoundR,
                IsSphere,
                PixelXY,
                C,
                DiffuseOnlyMode)
            : 0.85;

        if (DiffuseOnlyMode)
        {
            if (Vis > 1.0e-4)
            {
                OutDiffIrrad += Irrad * Vis;
            }
        }
        else
        {
            if (Vis > 1.0e-4)
            {
                OutDiffIrrad += (Irrad * (1.0 / FrontierPi)) * Vis;
            }

            // Karis (UE4/UE5 2013) Area-Normalized Spherical / Representative-Point GGX Specular:
            // Zero point-light oval floor stickers, smooth energy-conserving specular falloff across all roughnesses!
            float  SpecRough  = clamp(Mat.SpecParams.x, 0.025, 1.0);
            float  Alpha      = max(1.0e-3, SpecRough * SpecRough);
            float3 EvalDir    = LDir;
            float3 RawSpec    = float3(0.0);
            if (IsSphere)
            {
                float  EffR       = max(0.06, SphereR > 0.0 ? SphereR : BoundR);
                float3 ReflR      = reflect(-ViewDir, ShadingN);
                float3 LVec       = Cl.CenterRadius.xyz - SurfacePos;
                float3 CenterRay  = dot(LVec, ReflR) * ReflR - LVec;
                float  CenterDist = max(1.0e-4, length(CenterRay));
                float3 ClosestPt  = LVec + CenterRay * saturate(EffR / CenterDist);
                float  ClosestLen = max(0.02, length(ClosestPt));
                EvalDir           = ClosestPt / ClosestLen;
                float  NdotLSpec  = dot(ShadingN, EvalDir);
                float  NdotVSpec  = max(1.0e-3, dot(ShadingN, ViewDir));
                if (NdotLSpec > 1.0e-4)
                {
                    float  AlphaPrime = saturate(Alpha + EffR / (2.0 * max(Dist, EffR)));
                    float  AreaNorm   = (Alpha * Alpha) / max(1.0e-5, AlphaPrime * AlphaPrime);
                    float3 HVec       = normalize(ViewDir + EvalDir);
                    float  NdotH      = saturate(dot(ShadingN, HVec));
                    float  VdotH      = saturate(dot(ViewDir, HVec));
                    float  A2         = AlphaPrime * AlphaPrime;
                    float  DenD       = NdotH * NdotH * (A2 - 1.0) + 1.0;
                    float  Dggx       = A2 / max(1.0e-5, FrontierPi * DenD * DenD);
                    float  Kgeom      = (SpecRough + 1.0) * (SpecRough + 1.0) * 0.125;
                    float  Gv         = NdotVSpec / (NdotVSpec * (1.0 - Kgeom) + Kgeom);
                    float  Gl         = NdotLSpec / (NdotLSpec * (1.0 - Kgeom) + Kgeom);
                    float  Ior        = max(1.02, Mat.SpecParams.z);
                    float  F0Diel     = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
                    float3 F0         = lerp(float3(F0Diel), Mat.DiffuseAlbedoRoughness.xyz, Metal);
                    float3 Fsch       = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
                    float  SolidA     = FrontierPi * (EffR * EffR) / max(DistSq, EffR * EffR * 1.08);
                    RawSpec           = Cl.MeanRadianceArea.xyz * SolidA * AreaNorm
                                      * (Dggx * Gv * Gl * Fsch / max(1.0e-4, 4.0 * NdotVSpec))
                                      * NdotLSpec;
                }
            }
            else
            {
                float3 EvalVec   = VisTargetPos - SurfacePos;
                float  EvalDist  = max(0.02, length(EvalVec));
                EvalDir          = EvalVec / EvalDist;
                float  EvalNdotL = dot(ShadingN, EvalDir);
                if (EvalNdotL > 0.01)
                {
                    float3 FullBrdf = EvaluateSurfaceBrdf(Mat, ShadingN, ViewDir, EvalDir);
                    float3 PureDiff = DiffAlb * (EvalNdotL / FrontierPi);
                    RawSpec         = max(float3(0.0), FullBrdf - PureDiff) * (Irrad / max(0.08, EvalNdotL));
                }
            }

            if (dot(RawSpec, float3(0.2126, 0.7152, 0.0722)) > 1.0e-6)
            {
                OutSpecHdr += RawSpec * Vis;
            }
        }
    }
}

float3 EvaluateStokesEmissiveDirectLighting(
    float3             SurfacePos,
    float3             GeomN,
    float3             ShadingN,
    float3             ViewDir,
    GpuWorldMaterial80 Mat,
    uint2              PixelXY,
    bool               DiffuseOnlyMode)
{
    float3 DiffIrrad, SpecHdr;
    EvaluateStokesEmissiveDirectLightingSplit(
        SurfacePos, GeomN, ShadingN, ViewDir, Mat, PixelXY, DiffuseOnlyMode, DiffIrrad, SpecHdr);
    if (DiffuseOnlyMode)
    {
        return DiffIrrad;
    }
    float  Metal   = saturate(Mat.SpecParams.y);
    float  TransW  = saturate(Mat.CoatRoughnessOptics.y);
    float3 DiffAlb = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metal) * (1.0 - TransW);
    return DiffAlb * DiffIrrad + SpecHdr;
}

[noinline]
float3 EvaluateSurfelGiGatherGpu(float3 WorldPos, float3 ShadingN, float3 GeomN)
{
    uint SurfelCount = min(128u, WorldUniforms.GiPortalCounts.z);
    if (SurfelCount == 0u)
    {
        return float3(0.0);
    }

    float3 GatherIrr = float3(0.0);
    float3 OffsetPos = WorldPos + GeomN * 0.035;
    bool   GdfReady  = IsGlobalDistanceFieldReady();

    [loop]
    for (uint I = 0u; I < SurfelCount; ++I)
    {
        GpuSurfel96 S = SurfelRadiosityBuffer[I];
        float3 ExitRad = S.BounceExitance.xyz;
        if (dot(ExitRad, float3(1.0)) <= 1.0e-4)
        {
            continue;
        }
        float3 Delta = S.PositionRadius.xyz - OffsetPos;
        float  DistSq = dot(Delta, Delta);
        if (DistSq < 0.025 || DistSq > 81.0)
        {
            continue;
        }
        float  InvDist = rsqrt(DistSq);
        float3 Dir     = Delta * InvDist;
        float  CosRecv = dot(ShadingN, Dir);
        if (CosRecv <= 0.02)
        {
            continue;
        }
        float  CosSource = dot(S.NormalArea.xyz, -Dir);
        if (CosSource <= 0.02)
        {
            continue;
        }
        // Bunnell disk-to-point radiosity form factor (smooth, firefly-free, energy-conserving)
        float DiskArea = max(0.04, S.NormalArea.w);
        float FormF    = (CosRecv * CosSource * DiskArea) / (FrontierPi * DistSq + DiskArea * 1.15);
        if (FormF <= 0.0035)
        {
            continue;
        }

        // Single midpoint hardware trilinear 3D GDF occlusion fetch (~2x fewer texture reads, zero bleed under solids)
        float Vis = 1.0;
        if (DistSq > 0.12 && GdfReady)
        {
            float2 MidGdf = SampleGlobalDistanceVolumes(OffsetPos + Delta * 0.45);
            Vis = saturate((MidGdf.x + 0.02) / max(0.15, MidGdf.y * 1.85));
        }
        GatherIrr += ExitRad * (FrontierPi * FormF * Vis);
    }
    return min(GatherIrr, float3(12.0));
}

//------------------------------------------------------------------------------------------------------------------------
//      EXACT MULTI-WORLD 2D PLANAR PORTAL SYSTEM (RECTANGLE / CIRCLE / HEXAGON / N-GON / 32-VERT CUSTOM CUTOUT)
//------------------------------------------------------------------------------------------------------------------------

float2 QueryPortalCustomVert(uint PIdx, uint VIdx)
{
    uint   Pack = min(VIdx >> 1u, 15u);
    float4 Word = PortalPairBuffer[PIdx].CustomPolyVerts[Pack];
    return ((VIdx & 1u) == 0u) ? Word.xy : Word.zw;
}

float EvaluatePortalShapeSdf2D(uint PIdx, float LocalU, float LocalV)
{
    uint  ShapeCode = uint(PortalPairBuffer[PIdx].EntryRimColorShape.w + 0.5);
    float HalfW     = max(0.05, PortalPairBuffer[PIdx].EntryCenterHalfW.w);
    float HalfH     = max(0.05, PortalPairBuffer[PIdx].EntryRightHalfH.w);

    if (ShapeCode == 0u) // Rectangle / Quad Plane
    {
        float2 Q = abs(float2(LocalU, LocalV)) - float2(HalfW, HalfH);
        return length(max(Q, float2(0.0))) + min(max(Q.x, Q.y), 0.0);
    }
    if (ShapeCode == 1u) // Circle / Ellipse Disc
    {
        float2 S = float2(LocalU / HalfW, LocalV / HalfH);
        float  R = length(S);
        return (R - 1.0) * min(HalfW, HalfH);
    }
    if (ShapeCode == 2u || ShapeCode == 3u) // Regular Hexagon (2) or Regular N-gon (3)
    {
        uint  Sides  = (ShapeCode == 2u) ? 6u : max(3u, min(16u, uint(PortalPairBuffer[PIdx].ExitCenterPolySides.w + 0.5)));
        float Radius = min(HalfW, HalfH);
        float2 Pt    = float2(LocalU * (Radius / HalfW), LocalV * (Radius / HalfH));
        float Sector = FrontierTau / float(Sides);
        float Angle  = atan2(Pt.y, Pt.x);
        if (Angle < 0.0) Angle += FrontierTau;
        float LocalA = fmod(Angle, Sector) - 0.5 * Sector;
        float Apothem = Radius * cos(0.5 * Sector);
        return length(Pt) * cos(LocalA) - Apothem;
    }
    // ShapeCode == 4: Exact Arbitrary Concave/Convex Custom 2D Cutout Polygon (up to 32 vertices)
    uint VCount = min(32u, uint(PortalPairBuffer[PIdx].ExitRightVertCount.w + 0.5));
    if (VCount < 3u)
    {
        float2 Q = abs(float2(LocalU, LocalV)) - float2(HalfW, HalfH);
        return length(max(Q, float2(0.0))) + min(max(Q.x, Q.y), 0.0);
    }
    float2 Pt = float2(LocalU, LocalV);
    float  MinDistSq = 1.0e12;
    bool   Inside    = false;
    [loop]
    for (uint I = 0u; I < VCount; ++I)
    {
        uint   J = (I + 1u) % VCount;
        float2 A = QueryPortalCustomVert(PIdx, I);
        float2 B = QueryPortalCustomVert(PIdx, J);
        float2 E = B - A;
        float2 W = Pt - A;
        float  T = saturate(dot(W, E) / max(1.0e-7, dot(E, E)));
        float2 D = W - E * T;
        MinDistSq = min(MinDistSq, dot(D, D));
        bool CondY = (A.y > Pt.y) != (B.y > Pt.y);
        if (CondY)
        {
            float CrossX = A.x + (Pt.y - A.y) * (B.x - A.x) / (B.y - A.y);
            if (Pt.x < CrossX) Inside = !Inside;
        }
    }
    float Dist = sqrt(MinDistSq);
    return Inside ? -Dist : Dist;
}

float3 EvaluatePortalWorldSkyDome(float3 RayDir, float3 SkyUpper, float3 SkyLower, float3 SunDir, float3 SunRad)
{
    float  Elev = saturate(RayDir.z);
    float3 Sky  = lerp(SkyLower, SkyUpper, pow(Elev, 0.55));
    float  CosS = max(0.0, dot(RayDir, normalize(SunDir)));
    float  Disc = smoothstep(0.9990, 0.9997, CosS) * 14.0 + pow(CosS, 64.0) * 1.45;
    return Sky + SunRad * Disc;
}

struct PortalTraceReading
{
    RayHitReading Hit;
    float3        FinalRayO;
    float3        FinalRayD;
    bool          HitPortalRim;
    float3        PortalRimHdr;
    bool          CrossedPortal;
    float3        PortalSkyUpper;
    float3        PortalSkyLower;
    float3        PortalSunDir;
    float3        PortalSunRad;
};

[noinline]
bool CheckRayHitsAnyPortalAperture(
    float3 RayO,
    float3 RayD,
    float  MinT,
    float  MaxDist)
{
    uint PortalCount = min(8u, WorldUniforms.GiPortalCounts.w & 0xFFu);
    [loop]
    for (uint PIdx = 0u; PIdx < PortalCount; ++PIdx)
    {
        uint PortalMask = uint(PortalPairBuffer[PIdx].ExitUpMask.w + 0.5);
        if ((PortalMask & 1u) == 0u) continue;
        uint SideCnt = ((PortalMask & 2u) != 0u) ? 2u : 1u;
        [loop]
        for (uint Side = 0u; Side < SideCnt; ++Side)
        {
            float3 Center = (Side == 0u) ? PortalPairBuffer[PIdx].EntryCenterHalfW.xyz : PortalPairBuffer[PIdx].ExitCenterPolySides.xyz;
            float3 Right  = (Side == 0u) ? PortalPairBuffer[PIdx].EntryRightHalfH.xyz  : PortalPairBuffer[PIdx].ExitRightVertCount.xyz;
            float3 Up     = (Side == 0u) ? PortalPairBuffer[PIdx].EntryUpRimThick.xyz  : PortalPairBuffer[PIdx].ExitUpMask.xyz;
            float3 Normal = (Side == 0u) ? PortalPairBuffer[PIdx].EntryNormalRegion.xyz: PortalPairBuffer[PIdx].ExitNormalRegion.xyz;

            float Denom = dot(RayD, Normal);
            if (Denom >= -1.0e-4) continue;
            float T = dot(Center - RayO, Normal) / Denom;
            if (T <= MinT || T >= MaxDist) continue;

            float3 Rel = (RayO + RayD * T) - Center;
            float  LU  = dot(Rel, Right);
            float  LV  = dot(Rel, Up);
            float  Rim = max(0.02, PortalPairBuffer[PIdx].EntryUpRimThick.w);
            if (EvaluatePortalShapeSdf2D(PIdx, LU, LV) <= Rim)
            {
                return true;
            }
        }
    }
    return false;
}

PortalTraceReading TracePrimaryWithPortals(
    float3 InRayO,
    float3 InRayD,
    float  MinT,
    float  MaxT)
{
    PortalTraceReading Out = (PortalTraceReading)0;
    Out.Hit.Distance     = MaxT;
    Out.FinalRayO        = InRayO;
    Out.FinalRayD        = InRayD;
    Out.PortalSkyUpper  = float3(0.18, 0.34, 0.72);
    Out.PortalSkyLower = float3(0.60, 0.72, 0.88);
    Out.PortalSunDir     = WorldUniforms.SunDirConeTan.xyz;
    Out.PortalSunRad     = WorldUniforms.SolarIrradiancePad.xyz;

    uint  PortalCount = min(8u, WorldUniforms.GiPortalCounts.w & 0xFFu);
    float CurMinT     = MinT;
    float3 RayO       = InRayO;
    float3 RayD       = InRayD;

    [loop]
    for (uint Hop = 0u; Hop < 4u; ++Hop)
    {
        Out.Hit       = TraceSceneClosest(RayO, RayD, CurMinT, MaxT);
        Out.FinalRayO = RayO;
        Out.FinalRayD = RayD;
        if (PortalCount == 0u || Hop == 3u)
        {
            break;
        }

        float BestT      = Out.Hit.Hit ? Out.Hit.Distance : MaxT;
        int   HitPIdx    = -1;
        uint  HitSide    = 0u;
        float HitSdf     = 1.0e5;
        float HitLocalU  = 0.0;
        float HitLocalV  = 0.0;

        [loop]
        for (uint PIdx = 0u; PIdx < PortalCount; ++PIdx)
        {
            uint PortalMask = uint(PortalPairBuffer[PIdx].ExitUpMask.w + 0.5);
            if ((PortalMask & 1u) == 0u) continue;
            uint SideCnt = ((PortalMask & 2u) != 0u) ? 2u : 1u;
            [loop]
            for (uint Side = 0u; Side < SideCnt; ++Side)
            {
                float3 Center = (Side == 0u) ? PortalPairBuffer[PIdx].EntryCenterHalfW.xyz : PortalPairBuffer[PIdx].ExitCenterPolySides.xyz;
                float3 Right  = (Side == 0u) ? PortalPairBuffer[PIdx].EntryRightHalfH.xyz  : PortalPairBuffer[PIdx].ExitRightVertCount.xyz;
                float3 Up     = (Side == 0u) ? PortalPairBuffer[PIdx].EntryUpRimThick.xyz  : PortalPairBuffer[PIdx].ExitUpMask.xyz;
                float3 Normal = (Side == 0u) ? PortalPairBuffer[PIdx].EntryNormalRegion.xyz: PortalPairBuffer[PIdx].ExitNormalRegion.xyz;

                float Denom = dot(RayD, Normal);
                if (Denom >= -1.0e-4) continue;
                float T = dot(Center - RayO, Normal) / Denom;
                if (T <= CurMinT || T >= BestT) continue;

                float3 Rel = (RayO + RayD * T) - Center;
                float  LU  = dot(Rel, Right);
                float  LV  = dot(Rel, Up);
                float  Rim = max(0.02, PortalPairBuffer[PIdx].EntryUpRimThick.w);
                float  Sdf = EvaluatePortalShapeSdf2D(PIdx, LU, LV);
                if (Sdf <= Rim)
                {
                    BestT     = T;
                    HitPIdx   = int(PIdx);
                    HitSide   = Side;
                    HitSdf    = Sdf;
                    HitLocalU = LU;
                    HitLocalV = LV;
                }
            }
        }

        if (HitPIdx < 0)
        {
            break;
        }

        uint HitIdxU = uint(HitPIdx);
        if (HitSdf >= 0.0)
        {
            float  RimT  = max(0.02, PortalPairBuffer[HitIdxU].EntryUpRimThick.w);
            float  EdgeF = 1.0 - saturate(HitSdf / RimT);
            float3 RimCenterGlow = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].EntryRimColorShape.xyz : PortalPairBuffer[HitIdxU].ExitRimColorPad.xyz;
            Out.HitPortalRim = true;
            Out.PortalRimHdr = RimCenterGlow * (0.45 + 1.55 * EdgeF * EdgeF);
            return Out;
        }

        float3 SrcR = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].EntryRightHalfH.xyz  : PortalPairBuffer[HitIdxU].ExitRightVertCount.xyz;
        float3 SrcU = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].EntryUpRimThick.xyz  : PortalPairBuffer[HitIdxU].ExitUpMask.xyz;
        float3 SrcN = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].EntryNormalRegion.xyz: PortalPairBuffer[HitIdxU].ExitNormalRegion.xyz;

        float3 DstC = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitCenterPolySides.xyz : PortalPairBuffer[HitIdxU].EntryCenterHalfW.xyz;
        float3 DstR = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitRightVertCount.xyz  : PortalPairBuffer[HitIdxU].EntryRightHalfH.xyz;
        float3 DstU = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitUpMask.xyz         : PortalPairBuffer[HitIdxU].EntryUpRimThick.xyz;
        float3 DstN = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitNormalRegion.xyz    : PortalPairBuffer[HitIdxU].EntryNormalRegion.xyz;

        RayO    = DstC - DstR * HitLocalU + DstU * HitLocalV + DstN * 0.012;
        RayD    = normalize(-DstR * dot(RayD, SrcR) + DstU * dot(RayD, SrcU) - DstN * dot(RayD, SrcN));
        CurMinT = 0.008;
        Out.CrossedPortal    = true;
        Out.PortalSkyUpper  = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitSkyUpper.xyz  : PortalPairBuffer[HitIdxU].EntrySkyUpper.xyz;
        Out.PortalSkyLower = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitSkyLower.xyz : PortalPairBuffer[HitIdxU].EntrySkyLower.xyz;
        Out.PortalSunDir     = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitSunDirPad.xyz  : PortalPairBuffer[HitIdxU].EntrySunDirPad.xyz;
        Out.PortalSunRad     = (HitSide == 0u) ? PortalPairBuffer[HitIdxU].ExitSunRadPad.xyz  : PortalPairBuffer[HitIdxU].EntrySunRadPad.xyz;
    }
    return Out;
}

[noinline]
void ShadePrimarySurfaceDemod(
    RayHitReading Hit,
    float3        ViewDir,
    uint2         PixelXY,
    out float3    OutDirectBaseHdr,
    out float3    OutDirectDiffIrrad,
    out float3    OutSpecReflHdr,
    out float3    OutUnoccludedSunHdr,
    out float3    OutDiffuseAlbedoMatte,
    out float3    OutIndirectIrradiance,
    out bool      OutFilterIndirect,
    out float     OutSunVis,
    out float     OutBlockerDist,
    out float     OutDiffAo,
    out float     OutSpecRough,
    out float     OutSpecAo)
{
    uint   MatCount     = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    uint   EngineMode   = WorldUniforms.EngineShadowReflPad.x;
    uint   PenumbraMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;
    GpuWorldMaterial80 Mat = MaterialEntries[min(Hit.MaterialSlot, MatCount - 1u)];
    float3 N      = Hit.ShadingNormal;
    float3 SunDir = WorldUniforms.SunDirConeTan.xyz;
    float3 SunIrr = WorldUniforms.SolarIrradiancePad.xyz;

    // 1. Direct Solar Shadow (supports distinct portal World B sun direction, radiance & twilight sky fill)
    OutDirectBaseHdr      = Mat.EmissiveRadiancePad.xyz;
    OutDirectDiffIrrad    = float3(0.0);
    uint ActivePortalShade = min(8u, WorldUniforms.GiPortalCounts.w & 0xFFu);
    if (ActivePortalShade > 0u)
    {
        float3 D0 = Hit.Position - PortalPairBuffer[0].EntryCenterHalfW.xyz;
        float3 D1 = Hit.Position - PortalPairBuffer[0].ExitCenterPolySides.xyz;
        if (dot(D1, D1) < dot(D0, D0))
        {
            SunDir = normalize(PortalPairBuffer[0].ExitSunDirPad.xyz);
            SunIrr = PortalPairBuffer[0].ExitSunRadPad.xyz;
            float3 WorldBSkyFill = lerp(PortalPairBuffer[0].ExitSkyLower.xyz, PortalPairBuffer[0].ExitSkyUpper.xyz, saturate(N.z * 0.5 + 0.5)) * 0.28;
            float3 DiffAlbB      = max(Mat.DiffuseAlbedoRoughness.xyz * (1.0 - saturate(Mat.SpecParams.y)), float3(0.04));
            OutDirectBaseHdr    += (DiffAlbB * (1.0 / FrontierPi)) * WorldBSkyFill;
        }
    }
    uint DispSlot         = uint(Mat.EmissiveRadiancePad.w + 0.5);
    if (DispSlot > 0u)
    {
        OutDirectBaseHdr += EvaluateCockpitDisplayEmission(DispSlot, Hit.Position);
    }
    OutSpecReflHdr        = float3(0.0);
    OutUnoccludedSunHdr   = float3(0.0);
    OutIndirectIrradiance = float3(0.0);
    OutFilterIndirect     = false;
    OutSunVis             = 1.0;
    OutBlockerDist        = 0.0;
    float3 SafePrimaryPos = ComputeSmoothSurfaceRayOrigin(Hit.Position, Hit.GeomNormal, N, 0.012);
    float  NdotL          = dot(N, SunDir);
    if (NdotL > 1.0e-5)
    {
        float EnvSunTrans = EvaluateSolarCloudTransmittanceGpu(Hit.Position, SunDir);
        OutUnoccludedSunHdr = EvaluateSurfaceBrdf(Mat, N, ViewDir, SunDir) * SunIrr * EnvSunTrans;
        OutSunVis           = EvaluateSolarShadow(Hit, SunDir, PixelXY, OutBlockerDist);
    }
    else
    {
        OutSunVis = 0.0;
    }

    // 2. Upper-Hemisphere Clipped Polygonal LTC Quad Area Lights (split demodulated diffuse irradiance + crisp specular)
    uint LightCnt  = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
    uint PixelSalt = PixelXY.x * 1973u + PixelXY.y * 9277u + 1u;
    [loop]
    for (uint L = 0u; L < LightCnt; ++L)
    {
        float ShadowJitter01 = EvaluateInterleavedGradientNoise01(uint2(PixelXY.x + L * 17u, PixelXY.y + L * 31u));
        float3 AreaDiffIrrad, AreaSpecHdr;
        EvaluateAreaQuadLightSplit(
            WorldUniforms.AreaLights[L], SafePrimaryPos, Hit.GeomNormal, N, ViewDir, Mat, PixelSalt + L * 7919u, ShadowJitter01, AreaDiffIrrad, AreaSpecHdr);
        OutDirectDiffIrrad += AreaDiffIrrad;
        OutDirectBaseHdr   += AreaSpecHdr;
    }

    // 2b. ANSI/IESNA LM-63 Type C Photometric Point Luminaires
    uint PackedPhotoCounts = WorldUniforms.DenoiseStepParams.z;
    uint PhotoProfileCount = PackedPhotoCounts >> 16u;
    uint PhotoLampCount    = PackedPhotoCounts & 0xFFFFu;
    if (PhotoProfileCount > 0u && PhotoLampCount > 0u)
    {
        [loop]
        for (uint PL = 0u; PL < PhotoLampCount; ++PL)
        {
            OutDirectBaseHdr += EvaluatePhotometricLampGpu(PhotometricLampEntries[PL], PhotoProfileCount, SafePrimaryPos, N, ViewDir, Mat, false);
        }
    }

    // 2c. Exact Stokes / Lambert (1760) Clipped Polygonal & Spherical Emissive Lighting (headlights, taillights, laptop, orb)
    if (WorldUniforms.GiPortalCounts.x > 0u)
    {
        float3 EmDiffIrrad, EmSpecHdr;
        EvaluateStokesEmissiveDirectLightingSplit(SafePrimaryPos, Hit.GeomNormal, N, ViewDir, Mat, PixelXY, false, EmDiffIrrad, EmSpecHdr);
        OutDirectDiffIrrad += EmDiffIrrad;
        OutDirectBaseHdr   += EmSpecHdr;
    }

    // 3. Ambient Occlusion: Golden-angle cosine-hemisphere UDF Clipmap AO on GTX (Engines 1..2)
    //    Deferred to HalfResIndirectEntry (1/4 pixels + 2x2 joint bilateral upsample) when IsHalfResIndirectActive()
    float3 BasisT, BasisB;
    ConstructOrthonormalBasis(N, BasisT, BasisB);
    bool DeferIndirectToHalfRes = IsHalfResIndirectActive();
    OutDiffAo = (!DeferIndirectToHalfRes && IsGlobalDistanceFieldReady())
        ? EvaluateGlobalDistanceAmbientOcclusion(Hit.Position, N, Hit.GeomNormal, BasisT, BasisB, PixelXY)
        : 1.0;

    float NdotV  = max(1.0e-3, dot(N, ViewDir));
    OutSpecRough = clamp(Mat.SpecParams.x, 0.025, 1.0);
    OutSpecAo    = saturate(pow(NdotV + OutDiffAo, exp2(-16.0 * OutSpecRough - 1.0)) - 1.0 + OutDiffAo);

    // 4. Matte Diffuse Albedo
    float Metalness       = saturate(Mat.SpecParams.y);
    float TransW          = saturate(Mat.CoatRoughnessOptics.y);
    OutDiffuseAlbedoMatte = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metalness) * (1.0 - TransW);

    // 5. Secondary Specular Reflection (CWBVH8 mirror ray for sharp mirrors/metals/clearcoats; GGX-aligned GDF glossy cone for semi-gloss dielectrics; sky fallback for rough dielectrics)
    float CoatW = saturate(Mat.EdgeTintCoatWeight.w);
    if (IsReflectionsEnabled() && (Metalness > 0.18 || CoatW > 0.18 || OutSpecRough < 0.28 || EngineMode == 2u))
    {
        float  Ior      = max(1.02, Mat.SpecParams.z);
        float  F0Diel   = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
        float3 F0       = lerp(float3(F0Diel), Mat.DiffuseAlbedoRoughness.xyz, Metalness);
        float  Schlick  = pow(1.0 - NdotV, 5.0);
        float3 RoughMax = max(float3(1.0 - OutSpecRough), F0);
        float3 Fresnel  = F0 + (RoughMax - F0) * Schlick;
        float  Gloss    = saturate(1.0 - OutSpecRough * 0.85);
        if (CoatW > 0.15 && Metalness < 0.2)
        {
            Fresnel = max(Fresnel, float3((0.04 + 0.96 * Schlick) * CoatW));
            Gloss   = max(Gloss, 1.0 - Mat.CoatRoughnessOptics.x);
        }

        float3 ReflDir       = reflect(-ViewDir, N);
        float  Alpha         = max(1.0e-3, OutSpecRough * OutSpecRough);
        float3 DomDir        = normalize(lerp(N, ReflDir, (1.0 - Alpha) * (sqrt(max(0.0, 1.0 - Alpha)) + Alpha)));
        float3 TraceDir      = (OutSpecRough > 0.06 && dot(DomDir, Hit.GeomNormal) > 0.02) ? DomDir : ReflDir;
        float3 EnvRad        = float3(0.0);
        float  MaxFresnel    = max(Fresnel.x, max(Fresnel.y, Fresnel.z)) * Gloss;
        // Preserve 100% sharp mirror/chrome/clearcoat CWBVH8 reflections; route semi-gloss dielectrics (roughness 0.10..0.18)
        // through physically roughness-matched GGX GDF glossy cones on GTX GDF GI instead of unblurred mirror rays!
        bool   SharpSpecular = (OutSpecRough < 0.095)
                            || (Metalness > 0.18 && OutSpecRough < 0.18)
                            || (CoatW > 0.20 && Mat.CoatRoughnessOptics.x < 0.16)
                            || (EngineMode != 2u && OutSpecRough < 0.14 && MaxFresnel >= 0.03);

        if (SharpSpecular)
        {
            EnvRad = ShadeSecondaryBounce(Hit.Position + Hit.GeomNormal * 3.0e-3, ReflDir);
        }
        else
        {
            float3 SkyEnvRad       = EvaluateSkyDome(TraceDir);
            float  GdfGlossyWeight = (Metalness > 0.18 || CoatW > 0.18) ? 1.0 : smoothstep(0.42, 0.20, OutSpecRough);
            if (GdfGlossyWeight > 0.01 && IsGlobalDistanceFieldReady())
            {
                float3 GdfEnvRad = EvaluateGdfGlossyCone(Hit.Position, Hit.GeomNormal, TraceDir, OutSpecRough);
                EnvRad           = lerp(SkyEnvRad, GdfEnvRad, GdfGlossyWeight);
            }
            else
            {
                EnvRad = SkyEnvRad;
            }
        }

        if (OutSpecRough > 0.12)
        {
            float MaxSecondary = lerp(32.0, 3.5, saturate((OutSpecRough - 0.12) / 0.68));
            EnvRad = min(EnvRad, float3(MaxSecondary));
        }
        OutSpecReflHdr = EnvRad * Fresnel * Gloss;
    }

    // 6. Demodulated Indirect Diffuse GI (2-Bounce Surfel Albedo Color-Bleed GI + 3D GDF Radiosity Cones)
    //    Active ONLY for GI engines (EngineMode >= 2u); OpenPbrDirect (EngineMode == 1u) remains strictly Direct PBR!
    bool EnableIndirectGi = !DeferIndirectToHalfRes && (EngineMode >= 2u) && (PenumbraMode != 2u) && (dot(OutDiffuseAlbedoMatte, float3(1.0)) > 1.0e-4);
    if (EnableIndirectGi)
    {
        float3 SurfelGi = EvaluateSurfelGiGatherGpu(Hit.Position, N, Hit.GeomNormal);
        if (EngineMode == 2u && IsGlobalDistanceFieldReady())
        {
            float3 VoxelGi = EvaluateGdfVoxelConeGi(Hit.Position, N, Hit.GeomNormal, BasisT, BasisB);
            OutIndirectIrradiance = max(VoxelGi * 0.65, float3(0.0)) + SurfelGi * 0.85;
        }
        else
        {
            OutIndirectIrradiance = SurfelGi * 0.90;
        }
        OutFilterIndirect = false;
    }
}

bool IntersectGlassSphere(float3 Origin, float3 Dir, float3 Center, float Radius, out float TEnter, out float TExit)
{
    TEnter = -1.0;
    TExit  = -1.0;
    float3 Oc   = Origin - Center;
    float  B    = dot(Oc, Dir);
    float  C    = dot(Oc, Oc) - Radius * Radius;
    float  Disc = B * B - C;
    if (Disc <= 0.0) return false;
    float SqrtD = sqrt(Disc);
    TEnter      = -B - SqrtD;
    TExit       = -B + SqrtD;
    return TExit > 1.0e-3;
}

int FindClosestGlassSphere(float3 RayO, float3 RayD, float MinT, float MaxT, out float OutT)
{
    OutT = MaxT;
    int  BestIdx  = -1;
    uint GlassCnt = min(4u, WorldUniforms.LightGlassMaterialDebug.y);
    for (uint G = 0u; G < GlassCnt; ++G)
    {
        float TEn = 0.0, TEx = 0.0;
        if (IntersectGlassSphere(
                RayO,
                RayD,
                WorldUniforms.GlassSpheres[G].CenterRadiusPacked.xyz,
                WorldUniforms.GlassSpheres[G].CenterRadiusPacked.w,
                TEn,
                TEx))
        {
            float HitT = (TEn > MinT) ? TEn : TEx;
            if (HitT > MinT && HitT < OutT)
            {
                OutT    = HitT;
                BestIdx = int(G);
            }
        }
    }
    return BestIdx;
}

float3 TraceThroughGlassSphere(float3 EntryPos, float3 EntryNrm, float3 IncidentDir, float3 Center, float Radius, float IorChannel)
{
    float3 BounceOrig = EntryPos + EntryNrm * 2.5e-3;
    float3 BounceDir  = reflect(IncidentDir, EntryNrm);
    float3 InsideDir  = refract(IncidentDir, EntryNrm, 1.0 / IorChannel);
    if (dot(InsideDir, InsideDir) >= 1.0e-5)
    {
        float TIn = 0.0, TOut = 0.0;
        if (IntersectGlassSphere(EntryPos + InsideDir * 2.0e-3, InsideDir, Center, Radius, TIn, TOut) && TOut > 0.0)
        {
            float3 ExitPos = EntryPos + InsideDir * (2.0e-3 + TOut);
            float3 OutNrm  = normalize(ExitPos - Center);
            float3 ExitDir = refract(InsideDir, -OutNrm, IorChannel);
            if (dot(ExitDir, ExitDir) < 1.0e-5)
            {
                ExitDir = reflect(InsideDir, -OutNrm);
            }
            BounceOrig = ExitPos + OutNrm * 3.0e-3;
            BounceDir  = normalize(ExitDir);
        }
        else
        {
            BounceOrig = EntryPos + InsideDir * (Radius * 2.1);
            BounceDir  = InsideDir;
        }
    }
    return ShadeSecondaryBounce(BounceOrig, BounceDir);
}

float3 ApplyAcesFilmicGpu(float3 Hdr)
{
    float3 V = max(float3(0.0), Hdr * 0.85);
    return saturate((V * (2.51 * V + 0.03)) / (V * (2.43 * V + 0.59) + 0.14));
}

uint PackLinearToSrgb8Rgba(float3 LinearColor, uint2 PixelXY)
{
    float3 FiniteCol = select(isnan(LinearColor) | isinf(LinearColor), float3(0.0), LinearColor);
    float3 C         = saturate(FiniteCol);
    float3 Srgb      = select(C <= float3(0.0031308), C * 12.92, 1.055 * pow(max(C, float3(1.0e-6)), float3(1.0 / 2.4)) - 0.055);
    float  IgnA = frac(52.9829189 * frac(float(PixelXY.x) * 0.06711056 + float(PixelXY.y) * 0.00583715));
    float  IgnB = frac(52.9829189 * frac(float(PixelXY.x + 17u) * 0.06711056 + float(PixelXY.y + 31u) * 0.00583715));
    float  Tpdf = (IgnA + IgnB - 1.0) / 255.0;
    uint3  Byte = uint3(clamp(round((Srgb + float3(Tpdf)) * 255.0), float3(0.0), float3(255.0)));
    return Byte.x | (Byte.y << 8u) | (Byte.z << 16u) | (255u << 24u);
}

float3 EvaluateVolumetricGodRaysGpu(
    float3 RayOrigin,
    float3 RayDir,
    float  MaxDistM,
    float3 SunDir,
    float3 SolarIrrad,
    float2 PixelCoord)
{
    if (WorldUniforms.FogParams.GodRayParams0.x < 0.5 ||
        WorldUniforms.FogParams.GodRayParams0.y <= 1.0e-4 ||
        SunDir.z <= 0.005 ||
        MaxDistM <= 0.25)
    {
        return float3(0.0, 0.0, 0.0);
    }
    VolumetricFogUniformBlock Fog = WorldUniforms.FogParams;

    float  RangeM  = min(max(0.25, MaxDistM), max(10.0, Fog.GodRayParams1.x));
    uint   Steps   = clamp(uint(Fog.GodRayParams1.y + 0.5), 8u, 48u);
    float  Dt      = (RangeM - 0.15) / float(Steps);
    float  Ign     = frac(52.9829189 * frac(dot(PixelCoord, float2(0.06711056, 0.00583715))));
    float  Jitter  = 0.5 + 0.72 * (Ign - 0.5);

    float  CosTheta   = dot(RayDir, SunDir);
    float  G          = clamp(Fog.GodRayParams0.z, 0.0, 0.94);
    float  G2         = G * G;
    float  Den        = max(1.0e-3, 1.0 + G2 - 2.0 * G * CosTheta);
    float  MiePhase   = (1.0 - G2) / (4.0 * FrontierPi * pow(Den, 1.5));
    float  Phase      = 0.85 * MiePhase + 0.15 * (1.0 / (4.0 * FrontierPi));
    float  DecayScale = max(15.0, Fog.GodRayParams1.x * (1.35 - 0.85 * saturate(Fog.GodRayTint.w)));

    float3 Accum    = float3(0.0, 0.0, 0.0);
    float  CamTrans = 1.0;
    bool   DoClouds = (Fog.GodRayParams1.z > 0.5);
    bool   DoFog    = (Fog.GodRayParams1.w > 0.5);
    float  BaseDen  = max(0.0, Fog.GodRayParams0.w);

    for (uint S = 0u; S < Steps; ++S)
    {
        float  T = 0.15 + (float(S) + Jitter) * Dt;
        float3 P = RayOrigin + RayDir * T;

        if (TraceSceneAnyHit(P + SunDir * 0.02, SunDir, 0.02, 140.0))
        {
            continue;
        }
        float SceneVis = 1.0;
        float RawCloudVis = DoClouds ? EvaluateSolarCloudTransmittanceGpu(P, SunDir) : 1.0;
        float CloudVis    = DoClouds ? pow(saturate((RawCloudVis - 0.12) / 0.88), 2.35) : 1.0;

        float MediumSigma = 0.0048 * BaseDen;
        if (DoFog)
        {
            float FogRho = EvaluateFogMediumDensityAtPointGpu(Fog, P);
            MediumSigma += FogRho * 0.68 * max(0.1, BaseDen);
        }

        float DecayW = exp(-T / DecayScale);
        float StepWt = CamTrans * SceneVis * CloudVis * MediumSigma * Phase * Fog.GodRayParams0.y * DecayW * Dt * 0.72;
        Accum       += SolarIrrad * Fog.GodRayTint.xyz * StepWt;
        CamTrans    *= exp(-MediumSigma * Dt * 0.35);
        if (CamTrans < 0.02) break;
    }

    return Accum;
}

//------------------------------------------------------------------------------------------------------------------------
//                                           COMPUTE ENTRYPOINTS
//------------------------------------------------------------------------------------------------------------------------

float3 SampleAreaQuadLightStochasticPt(GpuAreaQuadLight Quad, float3 Pos, float3 GeomN, float3 N, float3 V, GpuWorldMaterial80 Mat, float2 XiL)
{
    float3 RightT = Quad.RightHalfHeight.xyz;
    float3 UpB    = Quad.UpTwoSided.xyz;
    float3 QuadN  = normalize(cross(RightT, UpB));
    float3 Center = Quad.CenterHalfWidth.xyz;
    if (Quad.UpTwoSided.w < 0.5 && dot(Pos - Center, QuadN) <= 1.0e-4)
    {
        return float3(0.0);
    }

    float3 HalfU   = RightT * Quad.CenterHalfWidth.w;
    float3 HalfV   = UpB * Quad.RightHalfHeight.w;
    float3 SampleP = Center + HalfU * (XiL.x * 2.0 - 1.0) + HalfV * (XiL.y * 2.0 - 1.0);
    float3 ToL     = SampleP - Pos;
    float  Dist    = length(ToL);
    if (Dist <= 1.0e-4) return float3(0.0);
    float3 DirL    = ToL / Dist;
    if (dot(N, DirL) <= 0.0) return float3(0.0);

    if (TraceSceneAnyHit(Pos + GeomN * 0.012, DirL, 0.025, max(0.035, Dist - 0.030)))
    {
        return float3(0.0);
    }
    return EvaluateAreaQuadBrdfAnalytic(Quad, Pos, N, V, Mat);
}

[noinline]
float3 EvaluateProgressiveViewportPath(float3 CamOrigin, float3 PrimaryDir, uint2 PixelXY, uint SampleIndex, uint EngineMode)
{
    uint   MaxBounces = (EngineMode == 5u) ? 4u : 3u;
    uint   MatCount   = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    float3 SunDir     = WorldUniforms.SunDirConeTan.xyz;
    float3 SunIrr     = WorldUniforms.SolarIrradiancePad.xyz;
    float  TanSun     = max(0.004, WorldUniforms.SunDirConeTan.w);
    uint   LightCnt   = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
    uint   PackedPhot = WorldUniforms.DenoiseStepParams.z;
    uint   PhotProfs  = PackedPhot >> 16u;
    uint   PhotLamps  = PackedPhot & 0xFFFFu;

    float2 BaseShift = (EngineMode == 4u)
        ? PixelR2(PixelXY)
        : float2(0.0, 0.0);

    float PrimaryMaxT = max(120.0, WorldUniforms.SolarIrradiancePad.w);

    // Primary intersection handled outside bounce loop to avoid duplicating sky/cloud/glass raymarchers
    RayHitReading CurHit = TraceSceneClosest(CamOrigin, PrimaryDir, 0.08, PrimaryMaxT);
    float         TriT0  = CurHit.Hit ? CurHit.Distance : PrimaryMaxT;
    float         GlsT0  = TriT0;
    int           GlsId0 = FindClosestGlassSphere(CamOrigin, PrimaryDir, 0.08, TriT0, GlsT0);
    if (GlsId0 >= 0)
    {
        GpuGlassSphere Glass  = WorldUniforms.GlassSpheres[GlsId0];
        float3         EntryP = CamOrigin + PrimaryDir * GlsT0;
        float3         EntryN = normalize(EntryP - Glass.CenterRadiusPacked.xyz);
        float          Ior    = max(1.03, Glass.OpticsSlotPacked.x);
        return min(TraceThroughGlassSphere(EntryP, EntryN, PrimaryDir, Glass.CenterRadiusPacked.xyz, Glass.CenterRadiusPacked.w, Ior), float3(32.0));
    }
    if (!CurHit.Hit)
    {
        return min(EvaluateBackgroundSkyCloudsGpu(PrimaryDir, float2(PixelXY)), float3(32.0));
    }

    float3 RayO       = CamOrigin;
    float3 RayD       = PrimaryDir;
    float3 Throughput = float3(1.0, 1.0, 1.0);
    float3 Radiance   = float3(0.0, 0.0, 0.0);
    bool   PrevDiffuseBounce = false;

    // Hoist Bounce==0 glass pass-through, cloud transmittance, and Stokes emissive NEE OUTSIDE the bounce loop
    // (100% mathematically identical while drastically cutting loop-carried VGPR pressure on GPU!)
    {
        GpuWorldMaterial80 Mat0 = MaterialEntries[min(CurHit.MaterialSlot, MatCount - 1u)];
        if (Mat0.CoatRoughnessOptics.y > 0.50 && Mat0.EmissiveRadiancePad.w < 0.5)
        {
            float3 N0      = CurHit.ShadingNormal;
            float  GlassCos = saturate(abs(dot(N0, -RayD)));
            float  GlassF   = 0.04 + 0.96 * pow(1.0 - GlassCos, 5.0);
            Radiance      += Throughput * EvaluateSkyDome(reflect(RayD, N0)) * (GlassF * 0.35);
            Throughput    *= lerp(float3(1.0), float3(0.92, 0.96, 0.95), saturate(Mat0.CoatRoughnessOptics.y));
            RayO           = CurHit.Position + RayD * 0.015;
            CurHit         = TraceSceneClosest(RayO, RayD, 0.005, 160.0);
            if (!CurHit.Hit)
            {
                return Radiance + Throughput * EvaluateSkyDome(RayD);
            }
            Mat0 = MaterialEntries[min(CurHit.MaterialSlot, MatCount - 1u)];
        }

        if (WorldUniforms.GiPortalCounts.x > 0u)
        {
            float3 N0       = CurHit.ShadingNormal;
            float3 SafePos0 = ComputeSmoothSurfaceRayOrigin(CurHit.Position, CurHit.GeomNormal, N0, 0.012);
            uint2  SamplePixelSalt = uint2(PixelXY.x + SampleIndex * 19u, PixelXY.y + SampleIndex * 31u);
            Radiance += Throughput * EvaluateStokesEmissiveDirectLighting(
                SafePos0, CurHit.GeomNormal, N0, -RayD, Mat0, SamplePixelSalt, false);
        }
    }
    float PrimaryCloudTr = (dot(CurHit.ShadingNormal, SunDir) > 1.0e-5)
        ? EvaluateSolarCloudTransmittanceGpu(CurHit.Position, SunDir)
        : 1.0;

    [loop]
    for (uint Bounce = 0u; Bounce < MaxBounces; ++Bounce)
    {
        if (Bounce > 0u)
        {
            CurHit = TraceSceneClosest(RayO, RayD, 0.003, 120.0);
            if (!CurHit.Hit)
            {
                Radiance += Throughput * EvaluateSkyDome(RayD);
                break;
            }
        }

        GpuWorldMaterial80 Mat = MaterialEntries[min(CurHit.MaterialSlot, MatCount - 1u)];
        float3 N        = CurHit.ShadingNormal;
        float3 V        = -RayD;
        float3 SafePos  = ComputeSmoothSurfaceRayOrigin(CurHit.Position, CurHit.GeomNormal, N, 0.012);
        float3 Emissive = Mat.EmissiveRadiancePad.xyz;
        uint   DispSlot = uint(Mat.EmissiveRadiancePad.w + 0.5);
        if (DispSlot > 0u)
        {
            Emissive += EvaluateCockpitDisplayEmission(DispSlot, CurHit.Position);
        }
        if (Bounce > 0u)
        {
            Emissive = min(Emissive, float3(18.0));
        }
        // Avoid double-counting diffuse bounce hits on emissives already evaluated via NEE at Bounce 0
        // while keeping full emissive radiance on primary hits & glossy specular reflections!
        bool SkipEmissiveDoubleCount = (Bounce == 1u) && PrevDiffuseBounce && (WorldUniforms.GiPortalCounts.x > 0u);
        if (!SkipEmissiveDoubleCount)
        {
            Radiance += Throughput * Emissive;
        }

        float2 Xi = frac(BaseShift + float2(
            frac(float(SampleIndex * 7u + Bounce * 3u + 1u) * 0.7548776662),
            frac(float(SampleIndex * 7u + Bounce * 3u + 1u) * 0.5698402910)));

        // Direct solar NEE with soft solar-disc jitter
        if (dot(N, SunDir) > 1.0e-5)
        {
            float3 SunT, SunB;
            ConstructOrthonormalBasis(SunDir, SunT, SunB);
            float  DiscR  = sqrt(Xi.x) * TanSun;
            float  DiscPh = FrontierTau * Xi.y;
            float3 JitSun = normalize(SunDir + SunT * (DiscR * cos(DiscPh)) + SunB * (DiscR * sin(DiscPh)));
            float  TermF  = EvaluateSmoothTerminatorFade(CurHit.GeomNormal, N, JitSun);
            if (TermF > 1.0e-4 && dot(N, JitSun) > 0.0 && !TraceSceneAnyHit(SafePos, JitSun, 0.025, 110.0))
            {
                float CloudTr = (Bounce == 0u) ? PrimaryCloudTr : 1.0;
                Radiance += Throughput * EvaluateSurfaceBrdf(Mat, N, V, JitSun) * SunIrr * CloudTr * TermF;
            }
        }

        // Direct area & photometric NEE (emissive-cluster NEE hoisted once at Bounce 0 above)
        [loop]
        for (uint L = 0u; L < LightCnt; ++L)
        {
            float2 XiL = frac(Xi + float2(float(L) * 0.3819660113, float(L) * 0.6180339887));
            Radiance += Throughput * SampleAreaQuadLightStochasticPt(
                WorldUniforms.AreaLights[L], SafePos, CurHit.GeomNormal, N, V, Mat, XiL);
        }
        if (PhotProfs > 0u && PhotLamps > 0u)
        {
            [loop]
            for (uint PL = 0u; PL < PhotLamps; ++PL)
            {
                Radiance += Throughput * EvaluatePhotometricLampGpu(PhotometricLampEntries[PL], PhotProfs, SafePos, N, V, Mat, false);
            }
        }

        // BSDF stochastic bounce selection (specular vs diffuse)
        float  Rough    = clamp(Mat.SpecParams.x, 0.025, 1.0);
        float  Metal    = saturate(Mat.SpecParams.y);
        float  TransW   = saturate(Mat.CoatRoughnessOptics.y);
        float  CoatW    = saturate(Mat.EdgeTintCoatWeight.w);
        float  NdotV    = max(1.0e-4, dot(N, V));
        float  Ior      = max(1.02, Mat.SpecParams.z);
        float  F0Scalar = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
        float3 F0       = lerp(float3(F0Scalar), Mat.DiffuseAlbedoRoughness.xyz, Metal);
        float3 Fresnel  = F0 + (float3(1.0) - F0) * pow(1.0 - NdotV, 5.0);
        if (CoatW > 0.15 && Metal < 0.2)
        {
            Fresnel = max(Fresnel, float3((0.04 + 0.96 * pow(1.0 - NdotV, 5.0)) * CoatW));
        }
        float3 DiffAlb  = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metal) * (1.0 - TransW);
        float  SpecLuma = dot(Fresnel, float3(0.2126, 0.7152, 0.0722));
        float  DiffLuma = dot(DiffAlb, float3(0.2126, 0.7152, 0.0722));
        float  SpecProb = clamp(SpecLuma / max(1.0e-4, SpecLuma + DiffLuma), 0.10, 0.92);

        float2 BounceXi = frac(BaseShift + float2(
            frac(float(SampleIndex * 11u + Bounce * 5u + 2u) * 0.6180339887),
            frac(float(SampleIndex * 11u + Bounce * 5u + 2u) * 0.3247179572)));
        float  LobeSel  = frac(BaseShift.x * 0.73 + BaseShift.y * 0.37 + float(SampleIndex * 3u + Bounce) * 0.41421356);

        float3 BasisT, BasisB;
        ConstructOrthonormalBasis(N, BasisT, BasisB);
        if (LobeSel < SpecProb)
        {
            float3 ViewLoc   = float3(dot(V, BasisT), dot(V, BasisB), max(1.0e-4, dot(V, N)));
            float  Alpha     = max(1.0e-3, Rough * Rough);
            float3 Stretched = normalize(float3(Alpha * ViewLoc.x, Alpha * ViewLoc.y, ViewLoc.z));
            float  LenSq     = Stretched.x * Stretched.x + Stretched.y * Stretched.y;
            float3 DiskT1    = (LenSq > 1.0e-10) ? (float3(-Stretched.y, Stretched.x, 0.0) * rsqrt(LenSq)) : float3(1.0, 0.0, 0.0);
            float3 DiskT2    = cross(Stretched, DiskT1);
            float  Rad       = sqrt(saturate(BounceXi.x));
            float  Phi       = FrontierTau * BounceXi.y;
            float  P1        = Rad * cos(Phi);
            float  P2        = Rad * sin(Phi);
            float  Blend     = 0.5 * (1.0 + Stretched.z);
            P2               = (1.0 - Blend) * sqrt(max(0.0, 1.0 - P1 * P1)) + Blend * P2;
            float3 Hemi      = P1 * DiskT1 + P2 * DiskT2 + sqrt(max(0.0, 1.0 - P1 * P1 - P2 * P2)) * Stretched;
            float3 HalfLoc   = normalize(float3(Alpha * Hemi.x, Alpha * Hemi.y, max(1.0e-5, Hemi.z)));
            float3 HalfWorld = normalize(BasisT * HalfLoc.x + BasisB * HalfLoc.y + N * HalfLoc.z);
            RayD             = reflect(-V, HalfWorld);
            if (dot(RayD, CurHit.GeomNormal) <= 0.0)
            {
                break;
            }
            Throughput       *= Fresnel / SpecProb;
            PrevDiffuseBounce = false;
        }
        else
        {
            float  SinT = sqrt(saturate(BounceXi.x));
            float  CosT = sqrt(max(0.0, 1.0 - BounceXi.x));
            float  Phi  = FrontierTau * BounceXi.y;
            RayD        = normalize(BasisT * (SinT * cos(Phi)) + BasisB * (SinT * sin(Phi)) + N * CosT);
            if (dot(RayD, CurHit.GeomNormal) <= 0.0)
            {
                break;
            }
            Throughput       *= DiffAlb / (1.0 - SpecProb);
            PrevDiffuseBounce = true;
        }
        RayO = CurHit.Position + CurHit.GeomNormal * 0.006;
    }
    return min(Radiance, float3(32.0));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void CloudComputeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint CW = uint(WorldUniforms.CloudParams.CloudPassControl.x + 0.5);
    uint CH = uint(WorldUniforms.CloudParams.CloudPassControl.y + 0.5);
    if (CW == 0u || CH == 0u || DispatchThreadID.x >= CW || DispatchThreadID.y >= CH)
    {
        return;
    }

    uint PIdx = DispatchThreadID.y * CW + DispatchThreadID.x;
    if (WorldUniforms.AtmosphereMaskPad.x == 0u || WorldUniforms.CloudParams.SunAxisToggle.w < 0.5)
    {
        CloudRadiometricBuffer[PIdx] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float2 PixelUv = (float2(DispatchThreadID.xy) + float2(0.5, 0.5)) / float2(float(CW), float(CH));
    float  NdcX    = PixelUv.x * 2.0 - 1.0;
    float  NdcY    = 1.0 - PixelUv.y * 2.0;
    float3 RayDir  = normalize(
        WorldUniforms.CameraForwardHeight.xyz +
        WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
        WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));

    float3 SkyAmbLive = EvaluateLiveHemisphericalSkyAmbientGpu();
    CloudRadiometricBuffer[PIdx] = EvaluatePlanetaryCloudsOnlyGpu(
        WorldUniforms.CloudParams,
        WorldUniforms.CameraOriginTanX.xyz,
        RayDir,
        float2(DispatchThreadID.xy),
        1.0e7,
        SkyAmbLive);
}

bool QueryNaniteWireframeEnabled()
{
    return (WorldUniforms.AtmosphereMaskPad.w & (1u << 22u)) != 0u;
}

// GeometryCompiler ViewportRasterization.js 5-stop blue -> cyan -> green -> amber -> red ramp (converted to linear RGB)
float3 EvaluateGeometryCompilerRamp(float Ratio)
{
    float T = saturate(Ratio) * 4.0;
    int   Idx = min(3, int(floor(T)));
    float Fr  = T - float(Idx);
    float3 Stops[5] = {
        float3(0.027, 0.147, 0.694), // sRGB (0.18, 0.42, 0.85)
        float3(0.020, 0.477, 0.448), // sRGB (0.15, 0.72, 0.70)
        float3(0.147, 0.571, 0.084), // sRGB (0.42, 0.78, 0.32)
        float3(0.831, 0.420, 0.027), // sRGB (0.92, 0.68, 0.18)
        float3(0.749, 0.047, 0.040), // sRGB (0.88, 0.24, 0.22)
    };
    return lerp(Stops[Idx], Stops[Idx + 1], Fr);
}

// GeometryCompiler ViewportRasterization.js golden-ratio HSL idColor(id) (s=0.58, l=0.56) in linear RGB
float3 EvaluateGeometryCompilerIdColor(uint Ordinal)
{
    float Hue = frac(float(Ordinal) * 0.61803398875);
    float Sat = 0.58;
    float Lit = 0.56;
    float Amp = Sat * min(Lit, 1.0 - Lit);
    float3 Srgb;
    float K0 = fmod(Hue * 12.0, 12.0);
    float K8 = fmod(8.0 + Hue * 12.0, 12.0);
    float K4 = fmod(4.0 + Hue * 12.0, 12.0);
    Srgb.x = Lit - Amp * max(-1.0, min(K0 - 3.0, min(9.0 - K0, 1.0)));
    Srgb.y = Lit - Amp * max(-1.0, min(K8 - 3.0, min(9.0 - K8, 1.0)));
    Srgb.z = Lit - Amp * max(-1.0, min(K4 - 3.0, min(9.0 - K4, 1.0)));
    return pow(saturate(Srgb), 2.2);
}

float EvaluateAnalyticalWireframeAlpha(RayHitReading Hit, float3 RayDir, float EdgeMeters)
{
    float TanHalfY   = max(1.0e-4, WorldUniforms.CameraRightTanY.w);
    float ViewHeight = max(1.0, WorldUniforms.CameraForwardHeight.w);
    float GrazingCos = max(0.28, abs(dot(Hit.GeomNormal, RayDir)));
    float PixelSpan  = Hit.Distance * (2.0 * TanHalfY / ViewHeight) / GrazingCos;
    float EdgeInPx   = EdgeMeters / max(1.0e-6, PixelSpan);
    return 1.0 - smoothstep(0.30, 1.35, EdgeInPx);
}

float3 EvaluateNaniteDebugChannelHdr(uint DebugMode, RayHitReading Hit, float3 RayDir)
{
    float3 KeyLightA = normalize(WorldUniforms.SunDirConeTan.xyz);
    float3 KeyLightB = normalize(float3(-KeyLightA.y, KeyLightA.x, 0.55));
    float3 ShadeNorm = (DebugMode == 20u) ? Hit.GeomNormal : Hit.ShadingNormal;
    float  StudioLit = 0.24 + 0.58 * max(0.0, dot(ShadeNorm, KeyLightA)) + 0.20 * max(0.0, dot(ShadeNorm, KeyLightB));

    float3 DebugTint = float3(0.5);
    if (DebugMode == 17u)
    {
        float Ratio = float(Hit.LodLevel) / float(max(1u, Hit.MaxLodLevel));
        DebugTint   = EvaluateGeometryCompilerRamp(Ratio);
    }
    else if (DebugMode == 18u)
    {
        DebugTint = EvaluateGeometryCompilerIdColor(Hit.ClusterOrdinal + 1u);
    }
    else if (DebugMode == 19u)
    {
        DebugTint = EvaluateGeometryCompilerIdColor(Hit.GroupOrdinal * 7u + 3u);
    }
    else if (DebugMode == 20u)
    {
        DebugTint = EvaluateGeometryCompilerIdColor(Hit.TriangleOrdinal + 1u);
    }
    else if (DebugMode == 21u)
    {
        float PixelsPerRadian = max(1.0, WorldUniforms.CameraForwardHeight.w / max(1.0e-5, 2.0 * WorldUniforms.CameraRightTanY.w));
        float BudgetPx        = max(0.10, WorldUniforms.SunCascadeForwardPad.w);
        float ProjErrPx       = (Hit.SelfErrorMeters * PixelsPerRadian) / max(1.0e-3, Hit.Distance);
        DebugTint             = EvaluateGeometryCompilerRamp(saturate(ProjErrPx / BudgetPx));
    }
    else if (DebugMode == 22u)
    {
        int   CellX   = int(floor(Hit.SurfaceUv.x * 16.0));
        int   CellY   = int(floor(Hit.SurfaceUv.y * 16.0));
        float Checker = (((CellX + CellY) & 1) != 0) ? 0.88 : 0.34;
        float2 TileUv = frac(Hit.SurfaceUv);
        DebugTint     = float3(0.18 + 0.72 * TileUv.x, 0.22 + 0.68 * TileUv.y, 0.58) * Checker;
    }

    float3 Result = DebugTint * StudioLit;
    if (DebugMode == 22u && Hit.SeamDistMeters < 1.0e8)
    {
        float SeamAlpha = EvaluateAnalyticalWireframeAlpha(Hit, RayDir, Hit.SeamDistMeters * 0.65);
        Result          = lerp(Result, float3(1.00, 0.62, 0.04), SeamAlpha * 0.92);
    }
    if (DebugMode == 20u || QueryNaniteWireframeEnabled())
    {
        float WireAlpha = EvaluateAnalyticalWireframeAlpha(Hit, RayDir, Hit.EdgeDistMeters);
        Result          = lerp(Result, Result * 0.14 + float3(0.012), WireAlpha * 0.78);
    }
    return Result;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ComputeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint   PixelIdx   = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint   EngineMode = WorldUniforms.EngineShadowReflPad.x;
    uint   DebugMode  = WorldUniforms.LightGlassMaterialDebug.w;
    float3 CamOrigin  = WorldUniforms.CameraOriginTanX.xyz;

    float2 PixelUv = (float2(DispatchThreadID.xy) + float2(0.5, 0.5)) / float2(float(Width), float(Height));
    float  NdcX    = PixelUv.x * 2.0 - 1.0;
    float  NdcY    = 1.0 - PixelUv.y * 2.0;
    float3 RayDir  = normalize(
        WorldUniforms.CameraForwardHeight.xyz +
        WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
        WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));

    float PrimaryMaxT = max(120.0, WorldUniforms.SolarIrradiancePad.w);
    RayHitReading PrimaryHit = (RayHitReading)0;
    bool   HitPortalRim     = false;
    float3 PortalRimHdr     = float3(0.0);
    bool   CrossedPortal    = false;
    float3 PortalSkyUpper  = float3(0.0);
    float3 PortalSkyLower = float3(0.0);
    float3 PortalSunDir     = WorldUniforms.SunDirConeTan.xyz;
    float3 PortalSunRad     = WorldUniforms.SolarIrradiancePad.xyz;

    bool NeedPortalTrace = !IsPrimaryVisBufferActive();
    if (!NeedPortalTrace)
    {
        uint VisTriPlus1 = PrimaryVisImg2D[DispatchThreadID.xy];
        if (VisTriPlus1 == 0u)
        {
            PrimaryHit.Hit             = false;
            PrimaryHit.Distance        = PrimaryMaxT;
            PrimaryHit.Position        = CamOrigin;
            PrimaryHit.ShadingNormal   = float3(0.0, 0.0, 1.0);
            PrimaryHit.GeomNormal      = float3(0.0, 0.0, 1.0);
            PrimaryHit.MaterialSlot    = 0u;
            PrimaryHit.LodLevel        = 0u;
            PrimaryHit.MaxLodLevel     = 0u;
            PrimaryHit.ClusterOrdinal  = 0u;
            PrimaryHit.GroupOrdinal    = 0u;
            PrimaryHit.TriangleOrdinal = 0u;
            PrimaryHit.SeamEdgeMask    = 0u;
            PrimaryHit.SelfErrorMeters = 0.0;
            PrimaryHit.EdgeDistMeters  = 1.0e9;
            PrimaryHit.SeamDistMeters  = 1.0e9;
            PrimaryHit.SurfaceUv       = float2(0.0, 0.0);
        }
        else
        {
            PrimaryHit = IsInstancedClusterVisActive()
                ? ReconstructPrimaryHitFromInstancedVis(CamOrigin, RayDir, 0.08, PrimaryMaxT, VisTriPlus1)
                : ReconstructPrimaryHitFromTriangle(CamOrigin, RayDir, 0.08, PrimaryMaxT, VisTriPlus1 - 1u);
            if (!PrimaryHit.Hit)
            {
                NeedPortalTrace = true;
            }
        }
        // Only run software portal traversal on the ~5-15% of pixels whose ray hits a portal aperture closer than PrimaryHit!
        uint ActivePortalCountVis = min(8u, WorldUniforms.GiPortalCounts.w & 0xFFu);
        float VisDistLimit = PrimaryHit.Hit ? PrimaryHit.Distance : PrimaryMaxT;
        if (!NeedPortalTrace && ActivePortalCountVis > 0u && CheckRayHitsAnyPortalAperture(CamOrigin, RayDir, 0.08, VisDistLimit))
        {
            NeedPortalTrace = true;
        }
    }
    if (NeedPortalTrace)
    {
        PortalTraceReading Ptr = TracePrimaryWithPortals(CamOrigin, RayDir, 0.08, PrimaryMaxT);
        PrimaryHit       = Ptr.Hit;
        CamOrigin        = Ptr.FinalRayO;
        RayDir           = Ptr.FinalRayD;
        HitPortalRim     = Ptr.HitPortalRim;
        PortalRimHdr     = Ptr.PortalRimHdr;
        CrossedPortal    = Ptr.CrossedPortal;
        PortalSkyUpper   = Ptr.PortalSkyUpper;
        PortalSkyLower   = Ptr.PortalSkyLower;
        PortalSunDir     = Ptr.PortalSunDir;
        PortalSunRad     = Ptr.PortalSunRad;
    }

    if (HitPortalRim && DebugMode == 0u)
    {
        GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
        GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
        GBufDirectBase[PixelIdx]         = float4(PortalRimHdr, 4.0);
        GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, 4.0);
        GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
        PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
        PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
        PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    // Transparent thin-glass pass-through (allows clear view into/out of vehicle windshield with subtle Fresnel glint)
    float3 GlassGlintHdr = float3(0.0, 0.0, 0.0);
    if (DebugMode == 0u)
    {
        uint MatCountG = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
        for (uint GlassHop = 0u; GlassHop < 2u; ++GlassHop)
        {
            if (!PrimaryHit.Hit) break;
            GpuWorldMaterial80 GMat = MaterialEntries[min(PrimaryHit.MaterialSlot, MatCountG - 1u)];
            if (GMat.CoatRoughnessOptics.y <= 0.50 || GMat.EmissiveRadiancePad.w >= 0.5) break;
            float3 GN    = PrimaryHit.ShadingNormal;
            float  CosG  = saturate(abs(dot(GN, -RayDir)));
            float  FresG = 0.04 + 0.96 * pow(1.0 - CosG, 5.0);
            GlassGlintHdr += EvaluateSkyDome(reflect(RayDir, GN)) * (FresG * 0.30);
            PrimaryHit = TraceSceneClosest(CamOrigin, RayDir, PrimaryHit.Distance + 0.015, PrimaryMaxT);
        }
    }

    float TriHitT      = PrimaryHit.Hit ? PrimaryHit.Distance : PrimaryMaxT;
    float BestGlassT   = TriHitT;
    int   BestGlassIdx = -1;
    if (EngineMode != 0u)
    {
        BestGlassIdx = FindClosestGlassSphere(CamOrigin, RayDir, 0.08, TriHitT, BestGlassT);
    }

    float HitDistForClouds = (BestGlassIdx >= 0) ? BestGlassT : (PrimaryHit.Hit ? PrimaryHit.Distance : 60000.0);
    float HitDistForFog    = (BestGlassIdx >= 0) ? BestGlassT : (PrimaryHit.Hit ? PrimaryHit.Distance : 3500.0);

    bool UsesShadingDebug = (DebugMode >= 8u && DebugMode <= 11u) || DebugMode == 15u;
    if (DebugMode != 0u && !UsesShadingDebug)
    {
        float3 DbgHdr = float3(0.0);
        if (BestGlassIdx >= 0)
        {
            GpuGlassSphere Glass = WorldUniforms.GlassSpheres[BestGlassIdx];
            float3 HitPos = CamOrigin + RayDir * BestGlassT;
            float3 HitNrm = normalize(HitPos - Glass.CenterRadiusPacked.xyz);
            if (DebugMode == 1u)      DbgHdr = float3(pow(saturate(1.0 - BestGlassT / 11.0), 1.8));
            else if (DebugMode == 2u) DbgHdr = float3(0.95, 0.98, 1.00);
            else if (DebugMode == 3u) DbgHdr = HitNrm * 0.5 + 0.5;
            else if (DebugMode == 4u) DbgHdr = float3(clamp(Glass.OpticsSlotPacked.w, 0.025, 1.0));
            else if (DebugMode == 5u) DbgHdr = float3(0.0);
            else if (DebugMode == 6u) DbgHdr = float3(0.28, 0.85, 0.96);
            else if (DebugMode == 7u) DbgHdr = HitNrm * 0.5 + 0.5;
        }
        else if (PrimaryHit.Hit)
        {
            uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
            GpuWorldMaterial80 Mat = MaterialEntries[min(PrimaryHit.MaterialSlot, MatCount - 1u)];
            if (DebugMode == 1u)      DbgHdr = float3(pow(saturate(1.0 - PrimaryHit.Distance / 11.0), 1.8));
            else if (DebugMode == 2u) DbgHdr = Mat.DiffuseAlbedoRoughness.xyz;
            else if (DebugMode == 3u) DbgHdr = PrimaryHit.ShadingNormal * 0.5 + 0.5;
            else if (DebugMode == 4u) DbgHdr = float3(Mat.SpecParams.x);
            else if (DebugMode == 5u) DbgHdr = float3(saturate(Mat.SpecParams.y));
            else if (DebugMode == 6u)
            {
                uint SId = PrimaryHit.MaterialSlot + 1u;
                float H1 = frac(float(SId) * 0.3819660113);
                float H2 = frac(float(SId) * 0.6180339887 + 0.27);
                float H3 = frac(float(SId) * 0.7548776662 + 0.53);
                DbgHdr = float3(0.18 + 0.78 * H1, 0.18 + 0.78 * H2, 0.18 + 0.78 * H3);
            }
            else if (DebugMode == 7u) DbgHdr = PrimaryHit.GeomNormal * 0.5 + 0.5;
            else if (DebugMode == 12u)
            {
                // Distance field heat ramp across nested UDF cascades
                float2 SdfVol = SampleGlobalDistanceVolumes(PrimaryHit.Position);
                DbgHdr = EvaluateSdfDistanceHeatColor(SdfVol.x, SdfVol.y);
            }
            else if (DebugMode == 13u || DebugMode == 14u)
            {
                float3 SdfNormal = EvaluateGlobalDistanceGradientNormal(PrimaryHit.Position, PrimaryHit.GeomNormal);
                if (DebugMode == 13u)
                {
                    float SdfNdotL = saturate(dot(SdfNormal, WorldUniforms.SunDirConeTan.xyz) * 0.5 + 0.5);
                    DbgHdr = Mat.DiffuseAlbedoRoughness.xyz * (0.18 + 0.82 * SdfNdotL);
                }
                else
                {
                    DbgHdr = SdfNormal * 0.5 + 0.5;
                }
            }
            else if (DebugMode == 16u)
            {
                // 4-Cascade Global Distance Field: C0=green, C1=cyan, C2=amber, C3=violet, outside=red
                uint CascadeIdx = QueryGlobalDistanceCascadeIndex(PrimaryHit.Position);
                float3 CascadeTint = (CascadeIdx == 0u) ? float3(0.20, 0.90, 0.30)
                    : ((CascadeIdx == 1u) ? float3(0.20, 0.80, 0.95)
                    : ((CascadeIdx == 2u) ? float3(0.95, 0.65, 0.15)
                    : ((CascadeIdx == 3u) ? float3(0.75, 0.35, 0.95) : float3(0.90, 0.20, 0.20))));
                DbgHdr = CascadeTint * (0.30 + 0.70 * Mat.DiffuseAlbedoRoughness.xyz);
            }
            else if (DebugMode >= 17u && DebugMode <= 22u)
            {
                DbgHdr = EvaluateNaniteDebugChannelHdr(DebugMode, PrimaryHit, RayDir);
            }
        }
        GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
        GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
        GBufDirectBase[PixelIdx]         = float4(DbgHdr, HitDistForClouds);
        GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
        GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
        PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
        PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
        PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    if (BestGlassIdx >= 0 && (DebugMode == 0u || DebugMode == 11u))
    {
        GpuGlassSphere Glass = WorldUniforms.GlassSpheres[BestGlassIdx];
        float3 Center        = Glass.CenterRadiusPacked.xyz;
        float  Radius        = Glass.CenterRadiusPacked.w;
        float3 HitPos        = CamOrigin + RayDir * BestGlassT;
        float3 HitNrm        = normalize(HitPos - Center);
        float3 ViewDir       = -RayDir;
        float  CrownIor      = max(1.05, Glass.OpticsSlotPacked.x);
        float  Dispersion    = clamp(0.45 / max(10.0, Glass.OpticsSlotPacked.y), 0.004, 0.028);

        float  CosI    = saturate(dot(HitNrm, ViewDir));
        float  F0      = pow((CrownIor - 1.0) / (CrownIor + 1.0), 2.0);
        float  Fresnel = IsReflectionsEnabled() ? (F0 + (1.0 - F0) * pow(1.0 - CosI, 5.0)) : 0.0;

        float3 RefrRgb = float3(0.0);
        float3 ReflRgb = float3(0.0);
        int    MaxCh   = IsReflectionsEnabled() ? 4 : 3;
        [loop]
        for (int Ch = 0; Ch < MaxCh; ++Ch)
        {
            if (Ch < 3)
            {
                float  ChIor = (Ch == 0) ? (CrownIor - Dispersion) : ((Ch == 1) ? CrownIor : (CrownIor + Dispersion * 1.15));
                float3 ChRad = TraceThroughGlassSphere(HitPos, HitNrm, RayDir, Center, Radius, ChIor);
                if (Ch == 0) RefrRgb.r = ChRad.r;
                else if (Ch == 1) RefrRgb.g = ChRad.g;
                else RefrRgb.b = ChRad.b;
            }
            else
            {
                ReflRgb = ShadeSecondaryBounce(HitPos + HitNrm * 2.5e-3, reflect(RayDir, HitNrm));
            }
        }
        RefrRgb *= float3(0.95, 0.98, 1.00);

        float3 SunDir = WorldUniforms.SunDirConeTan.xyz;
        float3 HSun   = normalize(ViewDir + SunDir);
        float  SpecGl = IsReflectionsEnabled() ? (pow(max(0.0, dot(HitNrm, HSun)), 380.0) * 6.5) : 0.0;
        if (SpecGl > 0.0)
        {
            SpecGl *= SampleCascadedSunShadowFast(HitPos, HitNrm, HitNrm, SunDir);
        }
        float3 GlassHdr = (DebugMode == 11u)
            ? ApplyAcesFilmicGpu(ReflRgb * Fresnel + WorldUniforms.SolarIrradiancePad.xyz * SpecGl)
            : (lerp(RefrRgb, ReflRgb, Fresnel) + WorldUniforms.SolarIrradiancePad.xyz * SpecGl);
        GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
        GBufNormAo[PixelIdx]             = float4(HitNrm, 0.0);
        GBufDirectBase[PixelIdx]         = float4(GlassHdr, HitDistForClouds);
        GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
        GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
        PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
        PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
        PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    if (!PrimaryHit.Hit)
    {
        uint ActivePortalCountSky = min(8u, WorldUniforms.GiPortalCounts.w & 0xFFu);
        bool InExitWorld = false;
        if (!CrossedPortal && ActivePortalCountSky > 0u)
        {
            float3 D0 = CamOrigin - PortalPairBuffer[0].EntryCenterHalfW.xyz;
            float3 D1 = CamOrigin - PortalPairBuffer[0].ExitCenterPolySides.xyz;
            InExitWorld = (dot(D1, D1) < dot(D0, D0));
        }
        if ((CrossedPortal || InExitWorld) && DebugMode == 0u)
        {
            // Render destination world's distinct sky & sun disc seamlessly inside the 2D portal aperture OR when camera is in World B!
            float3 SkyZ = CrossedPortal ? PortalSkyUpper  : PortalPairBuffer[0].ExitSkyUpper.xyz;
            float3 SkyH = CrossedPortal ? PortalSkyLower : PortalPairBuffer[0].ExitSkyLower.xyz;
            float3 SunD = CrossedPortal ? PortalSunDir     : PortalPairBuffer[0].ExitSunDirPad.xyz;
            float3 SunR = CrossedPortal ? PortalSunRad     : PortalPairBuffer[0].ExitSunRadPad.xyz;
            float3 PortalSky = EvaluatePortalWorldSkyDome(RayDir, SkyZ, SkyH, SunD, SunR);
            GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
            GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
            GBufDirectBase[PixelIdx]         = float4(PortalSky + GlassGlintHdr, 250.0);
            GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, 250.0);
            GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
            PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
            PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
            PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
            return;
        }
        // Defer sky/cloud/celestial background shading to DenoiseCompositeEntry so ComputeEntry stays VGPR-lean!
        GBufPosMask[PixelIdx]            = float4(RayDir, -1.0);
        GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
        GBufDirectBase[PixelIdx]         = float4(GlassGlintHdr, HitDistForClouds);
        GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
        GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
        PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
        PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
        PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    uint  SelFirst = WorldUniforms.SelectionOutlineSpan.x;
    uint  SelCount = WorldUniforms.SelectionOutlineSpan.y;
    float SelMask  = (SelCount > 0u && PrimaryHit.ClusterOrdinal >= SelFirst && PrimaryHit.ClusterOrdinal < SelFirst + SelCount) ? 1.0 : 0.0;

    if (EngineMode == 0u && DebugMode == 0u)
    {
        uint MatCountM = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
        GpuWorldMaterial80 MatM = MaterialEntries[min(PrimaryHit.MaterialSlot, MatCountM - 1u)];
        uint DispSlotM = uint(MatM.EmissiveRadiancePad.w + 0.5);
        float3 MatCapHdr = (DispSlotM > 0u)
            ? EvaluateCockpitDisplayEmission(DispSlotM, PrimaryHit.Position)
            : (EvaluateMatCapSurface(PrimaryHit) + GlassGlintHdr);
        if (QueryNaniteWireframeEnabled())
        {
            MatCapHdr *= (1.0 - 0.72 * EvaluateAnalyticalWireframeAlpha(PrimaryHit, RayDir, PrimaryHit.EdgeDistMeters));
        }
        GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
        GBufNormAo[PixelIdx]             = float4(PrimaryHit.ShadingNormal, SelMask);
        GBufDirectBase[PixelIdx]         = float4(MatCapHdr, HitDistForClouds);
        GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
        GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
        PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
        PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
        PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    float3 DirectBaseHdr      = float3(0.0);
    float3 DirectDiffIrrad    = float3(0.0);
    float3 SpecReflHdr        = float3(0.0);
    float3 UnoccludedSunHdr   = float3(0.0);
    float3 DiffuseAlbedoMatte = float3(0.0);
    float3 IndirectIrradiance = float3(0.0);
    bool   FilterIndirect     = false;
    float  SunVis = 1.0, BlockerDist = 0.0, DiffAo = 1.0, SpecRough = 0.5, SpecAo = 1.0;
    ShadePrimarySurfaceDemod(
        PrimaryHit,
        -RayDir,
        DispatchThreadID.xy,
        DirectBaseHdr,
        DirectDiffIrrad,
        SpecReflHdr,
        UnoccludedSunHdr,
        DiffuseAlbedoMatte,
        IndirectIrradiance,
        FilterIndirect,
        SunVis,
        BlockerDist,
        DiffAo,
        SpecRough,
        SpecAo);
    DirectBaseHdr += GlassGlintHdr;

    if (QueryNaniteWireframeEnabled())
    {
        float WireKeep     = 1.0 - 0.72 * EvaluateAnalyticalWireframeAlpha(PrimaryHit, RayDir, PrimaryHit.EdgeDistMeters);
        DirectBaseHdr      *= WireKeep;
        UnoccludedSunHdr   *= WireKeep;
        DiffuseAlbedoMatte *= WireKeep;
        SpecReflHdr        *= WireKeep;
    }

    AccumulationHdrBuffer[PixelIdx]  = float4(SpecReflHdr, SpecRough);
    GBufPosMask[PixelIdx]            = float4(PrimaryHit.Position, 1.0 + SpecRough);
    GBufNormAo[PixelIdx]             = float4(PrimaryHit.ShadingNormal, SelMask);
    GBufDirectBase[PixelIdx]         = float4(DirectBaseHdr, HitDistForClouds);
    GBufSunContrib[PixelIdx]         = float4(UnoccludedSunHdr, HitDistForFog);
    GBufAlbedo[PixelIdx]             = float4(DiffuseAlbedoMatte, SpecAo);
    PingShadowAo[PixelIdx]           = float4(SunVis, DiffAo, BlockerDist, 1.0);
    PingIndirectIrradiance[PixelIdx] = float4(IndirectIrradiance, FilterIndirect ? 1.0 : 0.0);
    PingDirectDiffuse[PixelIdx]      = float4(DirectDiffIrrad, 1.0);
}

// Dedicated Engine 3 (HighEnd BVH4 GI) compute entry using the Path-Tracer single-loop BVH4 ray march
// architecture (1 TraceSceneClosest call site across primary + sharp specular + 1-spp R2 cosine GI/AO,
// plus stochastic NEE AnyHit shadows) so neither ComputeEntry nor HighEndBvhComputeEntry spills VGPRs.
[shader("compute")]
[numthreads(8, 8, 1)]
void HighEndBvhComputeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint   PixelIdx     = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint   DebugMode    = WorldUniforms.LightGlassMaterialDebug.w;
    uint   PenumbraMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;
    float3 CamOrigin    = WorldUniforms.CameraOriginTanX.xyz;

    float2 PixelUv = (float2(DispatchThreadID.xy) + float2(0.5, 0.5)) / float2(float(Width), float(Height));
    float  NdcX    = PixelUv.x * 2.0 - 1.0;
    float  NdcY    = 1.0 - PixelUv.y * 2.0;
    float3 RayDir  = normalize(
        WorldUniforms.CameraForwardHeight.xyz +
        WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
        WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));

    float PrimaryMaxT = max(120.0, WorldUniforms.SolarIrradiancePad.w);

    RayHitReading PrimaryHit;
    PrimaryHit.Hit = false;

    float3 DirectSurfaceHdr   = float3(0.0);
    float3 DirectDiffIrrad    = float3(0.0);
    float3 SpecReflHdr        = float3(0.0);
    float3 UnoccludedSunHdr   = float3(0.0);
    float3 DiffuseAlbedoMatte = float3(0.0);
    float3 IndirectIrradiance = float3(0.0);
    bool   FilterIndirect     = false;
    float  SunVis             = 1.0;
    float  BlockerDist        = 0.0;
    float  DiffAo             = 1.0;
    float  SpecRough          = 0.5;
    float  SpecAo             = 1.0;
    float  HitDistForClouds   = 60000.0;
    float  HitDistForFog      = 3500.0;

    bool   NeedSpecRay = false;
    bool   NeedGiRay   = false;
    float3 SpecRayOrig = float3(0.0);
    float3 SpecRayDir  = float3(0.0, 0.0, 1.0);
    float3 SpecScale   = float3(0.0);
    float  SpecMaxClamp= 32.0;
    float3 GiRayOrig   = float3(0.0);
    float3 GiRayDir    = float3(0.0, 0.0, 1.0);

    float3 CurRayO = CamOrigin;
    float3 CurRayD = RayDir;
    float  CurMinT = 0.08;
    float  CurMaxT = PrimaryMaxT;

    // Linear Primary Pass (outside the secondary bounce loop -> zero loop-carried shading VGPR pressure!)
    {
        RayHitReading CurHit      = (RayHitReading)0;
        bool NeedPortalTraceRt    = !IsPrimaryVisBufferActive();
        if (!NeedPortalTraceRt)
        {
            uint VisTriPlus1Rt = PrimaryVisImg2D[DispatchThreadID.xy];
            if (VisTriPlus1Rt == 0u)
            {
                CurHit.Hit             = false;
                CurHit.Distance        = CurMaxT;
                CurHit.Position        = CurRayO;
                CurHit.ShadingNormal   = float3(0.0, 0.0, 1.0);
                CurHit.GeomNormal      = float3(0.0, 0.0, 1.0);
                CurHit.MaterialSlot    = 0u;
                CurHit.LodLevel        = 0u;
                CurHit.MaxLodLevel     = 0u;
                CurHit.ClusterOrdinal  = 0u;
                CurHit.GroupOrdinal    = 0u;
                CurHit.TriangleOrdinal = 0u;
                CurHit.SeamEdgeMask    = 0u;
                CurHit.SelfErrorMeters = 0.0;
                CurHit.EdgeDistMeters  = 1.0e9;
                CurHit.SeamDistMeters  = 1.0e9;
                CurHit.SurfaceUv       = float2(0.0, 0.0);
            }
            else
            {
                CurHit = IsInstancedClusterVisActive()
                    ? ReconstructPrimaryHitFromInstancedVis(CurRayO, CurRayD, 0.08, CurMaxT, VisTriPlus1Rt)
                    : ReconstructPrimaryHitFromTriangle(CurRayO, CurRayD, 0.08, CurMaxT, VisTriPlus1Rt - 1u);
                if (!CurHit.Hit)
                {
                    NeedPortalTraceRt = true;
                }
            }
            uint ActivePortalCountRt = min(8u, WorldUniforms.GiPortalCounts.w & 0xFFu);
            float VisDistLimitRt = CurHit.Hit ? CurHit.Distance : CurMaxT;
            if (!NeedPortalTraceRt && ActivePortalCountRt > 0u && CheckRayHitsAnyPortalAperture(CurRayO, CurRayD, 0.08, VisDistLimitRt))
            {
                NeedPortalTraceRt = true;
            }
        }
        if (NeedPortalTraceRt)
        {
            PortalTraceReading PtrRt = TracePrimaryWithPortals(CurRayO, CurRayD, CurMinT, CurMaxT);
            CurHit    = PtrRt.Hit;
            CurRayO   = PtrRt.FinalRayO;
            CurRayD   = PtrRt.FinalRayD;
            CamOrigin = CurRayO;
            RayDir    = CurRayD;
            if (PtrRt.HitPortalRim && DebugMode == 0u)
            {
                GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
                GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
                GBufDirectBase[PixelIdx]         = float4(PtrRt.PortalRimHdr, 4.0);
                GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, 4.0);
                GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
                PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
                PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
                PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
                return;
            }
            if (!CurHit.Hit && PtrRt.CrossedPortal && DebugMode == 0u)
            {
                float3 PortalSky = EvaluatePortalWorldSkyDome(RayDir, PtrRt.PortalSkyUpper, PtrRt.PortalSkyLower, PtrRt.PortalSunDir, PtrRt.PortalSunRad);
                GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
                GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
                GBufDirectBase[PixelIdx]         = float4(PortalSky, 250.0);
                GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, 250.0);
                GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
                PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
                PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
                PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
                return;
            }
        }

        PrimaryHit         = CurHit;
            float3 GlassGlintRt = float3(0.0, 0.0, 0.0);
            if (DebugMode == 0u)
            {
                uint MatCountRt = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
                for (uint GlassHop = 0u; GlassHop < 2u; ++GlassHop)
                {
                    if (!PrimaryHit.Hit) break;
                    GpuWorldMaterial80 GMat = MaterialEntries[min(PrimaryHit.MaterialSlot, MatCountRt - 1u)];
                    if (GMat.CoatRoughnessOptics.y <= 0.50 || GMat.EmissiveRadiancePad.w >= 0.5) break;
                    float3 GN    = PrimaryHit.ShadingNormal;
                    float  CosG  = saturate(abs(dot(GN, -RayDir)));
                    float  FresG = 0.04 + 0.96 * pow(1.0 - CosG, 5.0);
                    GlassGlintRt += EvaluateSkyDome(reflect(RayDir, GN)) * (FresG * 0.30);
                    PrimaryHit = TraceSceneClosest(CamOrigin, RayDir, PrimaryHit.Distance + 0.015, PrimaryMaxT);
                }
            }
            float TriHitT      = PrimaryHit.Hit ? PrimaryHit.Distance : PrimaryMaxT;
            float BestGlassT   = TriHitT;
            int   BestGlassIdx = FindClosestGlassSphere(CamOrigin, RayDir, 0.08, TriHitT, BestGlassT);
            HitDistForClouds   = (BestGlassIdx >= 0) ? BestGlassT : (PrimaryHit.Hit ? PrimaryHit.Distance : 60000.0);
            HitDistForFog      = (BestGlassIdx >= 0) ? BestGlassT : (PrimaryHit.Hit ? PrimaryHit.Distance : 3500.0);

            bool UsesShadingDebug = (DebugMode >= 8u && DebugMode <= 11u) || DebugMode == 15u;
            if (DebugMode != 0u && !UsesShadingDebug)
            {
                float3 DbgHdr = float3(0.0);
                if (BestGlassIdx >= 0)
                {
                    GpuGlassSphere Glass = WorldUniforms.GlassSpheres[BestGlassIdx];
                    float3 HitPos = CamOrigin + RayDir * BestGlassT;
                    float3 HitNrm = normalize(HitPos - Glass.CenterRadiusPacked.xyz);
                    if (DebugMode == 1u)      DbgHdr = float3(pow(saturate(1.0 - BestGlassT / 11.0), 1.8));
                    else if (DebugMode == 2u) DbgHdr = float3(0.95, 0.98, 1.00);
                    else if (DebugMode == 3u) DbgHdr = HitNrm * 0.5 + 0.5;
                    else if (DebugMode == 4u) DbgHdr = float3(clamp(Glass.OpticsSlotPacked.w, 0.025, 1.0));
                    else if (DebugMode == 5u) DbgHdr = float3(0.0);
                    else if (DebugMode == 6u) DbgHdr = float3(0.28, 0.85, 0.96);
                    else if (DebugMode == 7u) DbgHdr = HitNrm * 0.5 + 0.5;
                }
                else if (PrimaryHit.Hit)
                {
                    uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
                    GpuWorldMaterial80 Mat = MaterialEntries[min(PrimaryHit.MaterialSlot, MatCount - 1u)];
                    if (DebugMode == 1u)      DbgHdr = float3(pow(saturate(1.0 - PrimaryHit.Distance / 11.0), 1.8));
                    else if (DebugMode == 2u) DbgHdr = Mat.DiffuseAlbedoRoughness.xyz;
                    else if (DebugMode == 3u) DbgHdr = PrimaryHit.ShadingNormal * 0.5 + 0.5;
                    else if (DebugMode == 4u) DbgHdr = float3(Mat.SpecParams.x);
                    else if (DebugMode == 5u) DbgHdr = float3(saturate(Mat.SpecParams.y));
                    else if (DebugMode == 6u)
                    {
                        uint SId = PrimaryHit.MaterialSlot + 1u;
                        float H1 = frac(float(SId) * 0.3819660113);
                        float H2 = frac(float(SId) * 0.6180339887 + 0.27);
                        float H3 = frac(float(SId) * 0.7548776662 + 0.53);
                        DbgHdr = float3(0.18 + 0.78 * H1, 0.18 + 0.78 * H2, 0.18 + 0.78 * H3);
                    }
                    else if (DebugMode == 7u) DbgHdr = PrimaryHit.GeomNormal * 0.5 + 0.5;
                    else if (DebugMode == 12u)
                    {
                        float2 SdfVol = SampleGlobalDistanceVolumes(PrimaryHit.Position);
                        DbgHdr = EvaluateSdfDistanceHeatColor(SdfVol.x, SdfVol.y);
                    }
                    else if (DebugMode == 13u)
                    {
                        float3 SdfNormal = EvaluateGlobalDistanceGradientNormal(PrimaryHit.Position, PrimaryHit.GeomNormal);
                        float  SdfNdotL  = saturate(dot(SdfNormal, WorldUniforms.SunDirConeTan.xyz) * 0.5 + 0.5);
                        DbgHdr = Mat.DiffuseAlbedoRoughness.xyz * (0.18 + 0.82 * SdfNdotL);
                    }
                    else if (DebugMode == 14u)
                    {
                        DbgHdr = EvaluateGlobalDistanceGradientNormal(PrimaryHit.Position, PrimaryHit.GeomNormal) * 0.5 + 0.5;
                    }
                    else if (DebugMode == 16u)
                    {
                        uint CascadeIdx = QueryGlobalDistanceCascadeIndex(PrimaryHit.Position);
                        float3 CascadeTint = (CascadeIdx == 0u) ? float3(0.20, 0.90, 0.30)
                            : ((CascadeIdx == 1u) ? float3(0.20, 0.80, 0.95)
                            : ((CascadeIdx == 2u) ? float3(0.95, 0.65, 0.15)
                            : ((CascadeIdx == 3u) ? float3(0.75, 0.35, 0.95) : float3(0.90, 0.20, 0.20))));
                        DbgHdr = CascadeTint * (0.30 + 0.70 * Mat.DiffuseAlbedoRoughness.xyz);
                    }
                    else if (DebugMode >= 17u && DebugMode <= 22u)
                    {
                        DbgHdr = EvaluateNaniteDebugChannelHdr(DebugMode, PrimaryHit, RayDir);
                    }
                }
                GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
                GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
                GBufDirectBase[PixelIdx]         = float4(DbgHdr, HitDistForClouds);
                GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
                GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
                PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
                PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
                PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
                return;
            }

            if (BestGlassIdx >= 0 && (DebugMode == 0u || DebugMode == 11u))
            {
                GpuGlassSphere Glass = WorldUniforms.GlassSpheres[BestGlassIdx];
                float3 Center     = Glass.CenterRadiusPacked.xyz;
                float  Radius     = Glass.CenterRadiusPacked.w;
                float3 HitPos     = CamOrigin + RayDir * BestGlassT;
                float3 HitNrm     = normalize(HitPos - Center);
                float3 ViewDirG   = -RayDir;
                float  CrownIor   = max(1.05, Glass.OpticsSlotPacked.x);
                float  Dispersion = clamp(0.45 / max(10.0, Glass.OpticsSlotPacked.y), 0.004, 0.028);
                float  CosI       = saturate(dot(HitNrm, ViewDirG));
                float  F0G        = pow((CrownIor - 1.0) / (CrownIor + 1.0), 2.0);
                float  FresnelG   = IsReflectionsEnabled() ? (F0G + (1.0 - F0G) * pow(1.0 - CosI, 5.0)) : 0.0;
                float3 RefrRgb    = float3(0.0);
                float3 ReflEnv    = float3(0.0);
                int    MaxChG     = IsReflectionsEnabled() ? 4 : 3;
                [loop]
                for (int Ch = 0; Ch < MaxChG; ++Ch)
                {
                    if (Ch < 3)
                    {
                        float  ChIor = (Ch == 0) ? (CrownIor - Dispersion) : ((Ch == 1) ? CrownIor : (CrownIor + Dispersion * 1.15));
                        float3 ChRad = TraceThroughGlassSphere(HitPos, HitNrm, RayDir, Center, Radius, ChIor);
                        if (Ch == 0) RefrRgb.r = ChRad.r;
                        else if (Ch == 1) RefrRgb.g = ChRad.g;
                        else RefrRgb.b = ChRad.b;
                    }
                    else
                    {
                        ReflEnv = ShadeSecondaryBounce(HitPos + HitNrm * 2.5e-3, reflect(RayDir, HitNrm));
                    }
                }
                RefrRgb          *= float3(0.95, 0.98, 1.00);
                float3 SunDirG    = WorldUniforms.SunDirConeTan.xyz;
                float  SpecGl     = IsReflectionsEnabled() ? (pow(max(0.0, dot(HitNrm, normalize(ViewDirG + SunDirG))), 380.0) * 6.5) : 0.0;
                if (SpecGl > 0.0) SpecGl *= SampleCascadedSunShadowFast(HitPos, HitNrm, HitNrm, SunDirG);
                float3 GlassHdr   = (DebugMode == 11u)
                    ? ApplyAcesFilmicGpu(ReflEnv * FresnelG + WorldUniforms.SolarIrradiancePad.xyz * SpecGl)
                    : (lerp(RefrRgb, ReflEnv, FresnelG) + WorldUniforms.SolarIrradiancePad.xyz * SpecGl);
                GBufPosMask[PixelIdx]            = float4(0.0, 0.0, 0.0, 0.0);
                GBufNormAo[PixelIdx]             = float4(HitNrm, 0.0);
                GBufDirectBase[PixelIdx]         = float4(GlassHdr, HitDistForClouds);
                GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
                GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
                PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
                PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
                PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
                return;
            }

            if (!PrimaryHit.Hit)
            {
                GBufPosMask[PixelIdx]            = float4(RayDir, -1.0);
                GBufNormAo[PixelIdx]             = float4(0.0, 0.0, 1.0, 0.0);
                GBufDirectBase[PixelIdx]         = float4(GlassGlintRt, HitDistForClouds);
                GBufSunContrib[PixelIdx]         = float4(0.0, 0.0, 0.0, HitDistForFog);
                GBufAlbedo[PixelIdx]             = float4(0.0, 0.0, 0.0, 1.0);
                PingShadowAo[PixelIdx]           = float4(1.0, 1.0, 0.0, 1.0);
                PingIndirectIrradiance[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
                PingDirectDiffuse[PixelIdx]      = float4(0.0, 0.0, 0.0, 0.0);
                return;
            }

            uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
            GpuWorldMaterial80 Mat = MaterialEntries[min(PrimaryHit.MaterialSlot, MatCount - 1u)];
            float3 ViewDir        = -RayDir;
            float3 N              = PrimaryHit.ShadingNormal;
            float3 SunDir         = WorldUniforms.SunDirConeTan.xyz;
            float3 SunIrr         = WorldUniforms.SolarIrradiancePad.xyz;
            float3 SafePrimaryPos = ComputeSmoothSurfaceRayOrigin(PrimaryHit.Position, PrimaryHit.GeomNormal, N, 0.012);

            DirectSurfaceHdr = Mat.EmissiveRadiancePad.xyz + GlassGlintRt;
            uint DispSlotRt  = uint(Mat.EmissiveRadiancePad.w + 0.5);
            if (DispSlotRt > 0u)
            {
                DirectSurfaceHdr += EvaluateCockpitDisplayEmission(DispSlotRt, PrimaryHit.Position);
            }
            if (dot(N, SunDir) > 1.0e-5)
            {
                float EnvSunTrans = EvaluateSolarCloudTransmittanceGpu(PrimaryHit.Position, SunDir);
                UnoccludedSunHdr  = EvaluateSurfaceBrdf(Mat, N, ViewDir, SunDir) * SunIrr * EnvSunTrans;
                SunVis            = EvaluateSolarShadow(PrimaryHit, SunDir, DispatchThreadID.xy, BlockerDist);
            }
            else
            {
                SunVis = 0.0;
            }

            float2 R2P      = PixelR2(DispatchThreadID.xy);
            uint   LightCnt = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
            uint   PixSalt  = DispatchThreadID.x * 1973u + DispatchThreadID.y * 9277u + 1u;
            [loop]
            for (uint L = 0u; L < LightCnt; ++L)
            {
                float ShadowJit = EvaluateInterleavedGradientNoise01(uint2(DispatchThreadID.x + L * 17u, DispatchThreadID.y + L * 31u));
                float3 AreaDiffIrrad, AreaSpecHdr;
                EvaluateAreaQuadLightSplit(
                    WorldUniforms.AreaLights[L], SafePrimaryPos, PrimaryHit.GeomNormal, N, ViewDir, Mat, PixSalt + L * 7919u, ShadowJit, AreaDiffIrrad, AreaSpecHdr);
                DirectDiffIrrad  += AreaDiffIrrad;
                DirectSurfaceHdr += AreaSpecHdr;
            }

            uint PackedPhotoCounts = WorldUniforms.DenoiseStepParams.z;
            uint PhotoProfileCount = PackedPhotoCounts >> 16u;
            uint PhotoLampCount    = PackedPhotoCounts & 0xFFFFu;
            if (PhotoProfileCount > 0u && PhotoLampCount > 0u)
            {
                [loop]
                for (uint PL = 0u; PL < PhotoLampCount; ++PL)
                {
                    DirectSurfaceHdr += EvaluatePhotometricLampGpu(
                        PhotometricLampEntries[PL], PhotoProfileCount, SafePrimaryPos, N, ViewDir, Mat, false);
                }
            }
            if (WorldUniforms.GiPortalCounts.x > 0u)
            {
                float3 EmDiffIrrad, EmSpecHdr;
                EvaluateStokesEmissiveDirectLightingSplit(
                    SafePrimaryPos, PrimaryHit.GeomNormal, N, ViewDir, Mat, DispatchThreadID.xy, false, EmDiffIrrad, EmSpecHdr);
                DirectDiffIrrad  += EmDiffIrrad;
                DirectSurfaceHdr += EmSpecHdr;
            }

            float NdotV      = max(1.0e-3, dot(N, ViewDir));
            SpecRough        = clamp(Mat.SpecParams.x, 0.025, 1.0);
            float Metalness  = saturate(Mat.SpecParams.y);
            float TransW     = saturate(Mat.CoatRoughnessOptics.y);
            float CoatW      = saturate(Mat.EdgeTintCoatWeight.w);
            DiffuseAlbedoMatte = Mat.DiffuseAlbedoRoughness.xyz * (1.0 - Metalness) * (1.0 - TransW);

            float3 BasisT, BasisB;
            ConstructOrthonormalBasis(N, BasisT, BasisB);

            if (IsReflectionsEnabled())
            {
                float  Ior      = max(1.02, Mat.SpecParams.z);
                float  F0Diel   = pow((Ior - 1.0) / (Ior + 1.0), 2.0);
                float3 F0       = lerp(float3(F0Diel), Mat.DiffuseAlbedoRoughness.xyz, Metalness);
                float  Schlick  = pow(1.0 - NdotV, 5.0);
                float3 RoughMax = max(float3(1.0 - SpecRough), F0);
                float3 Fresnel  = F0 + (RoughMax - F0) * Schlick;
                float  Gloss    = saturate(1.0 - SpecRough * 0.85);
                if (CoatW > 0.15 && Metalness < 0.2)
                {
                    Fresnel = max(Fresnel, float3((0.04 + 0.96 * Schlick) * CoatW));
                    Gloss   = max(Gloss, 1.0 - Mat.CoatRoughnessOptics.x);
                }
                SpecScale    = Fresnel * Gloss;
                SpecMaxClamp = (SpecRough > 0.12) ? lerp(32.0, 3.5, saturate((SpecRough - 0.12) / 0.68)) : 32.0;

                float3 ReflDir = reflect(-ViewDir, N);
                float  Alpha   = max(1.0e-3, SpecRough * SpecRough);
                float3 DomDir  = normalize(lerp(N, ReflDir, (1.0 - Alpha) * (sqrt(max(0.0, 1.0 - Alpha)) + Alpha)));
                bool   ReflectiveLobe = (Metalness > 0.18) || (CoatW > 0.18) || (SpecRough < 0.28);
                if (ReflectiveLobe && WorldUniforms.EngineShadowReflPad.z != 1u && IsRaytracingEnabled())
                {
                    NeedSpecRay = true;
                    SpecRayOrig = PrimaryHit.Position + PrimaryHit.GeomNormal * 3.0e-3;
                    SpecRayDir  = (SpecRough > 0.06 && dot(DomDir, PrimaryHit.GeomNormal) > 0.02) ? DomDir : ReflDir;
                }
                else
                {
                    SpecReflHdr = min(EvaluateSkyDome(DomDir), float3(SpecMaxClamp)) * SpecScale;
                }
            }

            bool DeferHighEndGi = IsHalfResIndirectActive();
            NeedGiRay = !DeferHighEndGi && (PenumbraMode != 2u) && (dot(DiffuseAlbedoMatte, float3(1.0)) > 1.0e-4) && IsRaytracingEnabled();
            if (NeedGiRay)
            {
                float SinT = sqrt(saturate(R2P.x));
                float CosT = sqrt(max(0.0, 1.0 - R2P.x));
                float Phi  = FrontierTau * R2P.y;
                GiRayOrig  = PrimaryHit.Position + PrimaryHit.GeomNormal * 0.014 + N * 0.006;
                GiRayDir   = normalize(BasisT * (SinT * cos(Phi)) + BasisB * (SinT * sin(Phi)) + N * CosT);
                if (dot(GiRayDir, PrimaryHit.GeomNormal) <= 0.01)
                {
                    GiRayDir = N;
                }
            }
        }

    // Compact Secondary Bounce Loop (1 shared TraceSceneClosest call site: Bounce=0 reflection, Bounce=1 cosine GI+AO when not deferred to HalfResHighEndGiEntry)
    [loop]
    for (uint Bounce = 0u; Bounce < 2u; ++Bounce)
    {
        if (Bounce == 0u && !NeedSpecRay)
        {
            continue;
        }
        if (Bounce == 1u && !NeedGiRay)
        {
            break;
        }
        float3 BRayO = (Bounce == 0u) ? SpecRayOrig : GiRayOrig;
        float3 BRayD = (Bounce == 0u) ? SpecRayDir  : GiRayDir;
        float  BMinT = (Bounce == 0u) ? 2.0e-3      : 8.0e-3;
        RayHitReading BounceHit = TraceSceneClosest(BRayO, BRayD, BMinT, 80.0);
        if (Bounce == 0u)
        {
            float3 EnvRad = ShadeSecondaryHitNoTrace(BounceHit, BRayD);
            SpecReflHdr   = min(EnvRad, float3(SpecMaxClamp)) * SpecScale;
        }
        else
        {
            if (BounceHit.Hit)
            {
                DiffAo             = (BounceHit.Distance < 0.85) ? saturate(0.28 + 0.72 * (BounceHit.Distance / 0.85)) : 1.0;
                IndirectIrradiance = min(ShadeSecondaryHitNoTrace(BounceHit, BRayD), float3(6.5));
            }
            else
            {
                DiffAo             = 1.0;
                float3 SmoothSkyDir = normalize(lerp(PrimaryHit.ShadingNormal, BRayD, 0.35));
                IndirectIrradiance = min(EvaluateSkyDome(SmoothSkyDir), float3(6.5));
            }
            FilterIndirect = true;
        }
    }

    // Unified Unreal Engine Analytical 9-Cone DFAO + Bent Normal on High-End CWBVH8 GI
    // (evaluated at 1/4 pixel count in HalfResHighEndGiEntry when IsHalfResIndirectActive() is enabled!)
    if (!IsHalfResIndirectActive() && IsGlobalDistanceFieldReady())
    {
        float3 AoTan, AoBitan;
        ConstructOrthonormalBasis(PrimaryHit.ShadingNormal, AoTan, AoBitan);
        float  DfaoSkyVis = 1.0;
        float3 BentNormal = PrimaryHit.ShadingNormal;
        EvaluateDistanceFieldConeOcclusion(
            PrimaryHit.Position,
            PrimaryHit.ShadingNormal,
            PrimaryHit.GeomNormal,
            AoTan,
            AoBitan,
            DfaoSkyVis,
            BentNormal,
            DispatchThreadID.xy);
        DiffAo = DfaoSkyVis;
        if (!NeedGiRay)
        {
            IndirectIrradiance = min(EvaluateSkyDome(BentNormal), float3(6.5)) * DfaoSkyVis;
        }
    }

    float NdotVFinal = max(1.0e-3, dot(PrimaryHit.ShadingNormal, -RayDir));
    SpecAo = saturate(pow(NdotVFinal + DiffAo, exp2(-16.0 * SpecRough - 1.0)) - 1.0 + DiffAo);

    AccumulationHdrBuffer[PixelIdx]  = float4(SpecReflHdr, SpecRough);
    GBufPosMask[PixelIdx]            = float4(PrimaryHit.Position, 1.0 + SpecRough);
    if (QueryNaniteWireframeEnabled())
    {
        float WireKeep     = 1.0 - 0.72 * EvaluateAnalyticalWireframeAlpha(PrimaryHit, RayDir, PrimaryHit.EdgeDistMeters);
        DirectSurfaceHdr   *= WireKeep;
        UnoccludedSunHdr   *= WireKeep;
        DiffuseAlbedoMatte *= WireKeep;
        SpecReflHdr        *= WireKeep;
    }

    uint  HighSelFirst = WorldUniforms.SelectionOutlineSpan.x;
    uint  HighSelCount = WorldUniforms.SelectionOutlineSpan.y;
    float HighSelMask  = (HighSelCount > 0u && PrimaryHit.ClusterOrdinal >= HighSelFirst && PrimaryHit.ClusterOrdinal < HighSelFirst + HighSelCount) ? 1.0 : 0.0;

    GBufNormAo[PixelIdx]             = float4(PrimaryHit.ShadingNormal, HighSelMask);
    GBufDirectBase[PixelIdx]         = float4(DirectSurfaceHdr, HitDistForClouds);
    GBufSunContrib[PixelIdx]         = float4(UnoccludedSunHdr, HitDistForFog);
    GBufAlbedo[PixelIdx]             = float4(DiffuseAlbedoMatte, SpecAo);
    PingShadowAo[PixelIdx]           = float4(SunVis, DiffAo, BlockerDist, 1.0);
    PingIndirectIrradiance[PixelIdx] = float4(IndirectIrradiance, FilterIndirect ? 1.0 : 0.0);
    PingDirectDiffuse[PixelIdx]      = float4(DirectDiffIrrad, 1.0);
}

float3 ApplyExposureAndPostProcessGpu(float3 FinalHdr, float2 PixelUv)
{
    float ExposureGain = max(0.03125, WorldUniforms.PostProcessParams.x);
    float Saturation   = max(0.0, WorldUniforms.PostProcessParams.y);
    float Contrast     = max(0.1, WorldUniforms.PostProcessParams.z);
    float Vignette     = saturate(WorldUniforms.PostProcessParams.w);

    float3 DisplayLinear = ApplyAcesFilmicGpu(FinalHdr * ExposureGain);

    if (abs(Contrast - 1.0) > 1.0e-4)
    {
        DisplayLinear = max(float3(0.0), (DisplayLinear - float3(0.18)) * Contrast + float3(0.18));
    }
    if (abs(Saturation - 1.0) > 1.0e-4)
    {
        float Luma = dot(DisplayLinear, float3(0.2126, 0.7152, 0.0722));
        DisplayLinear = max(float3(0.0), lerp(float3(Luma), DisplayLinear, Saturation));
    }
    if (Vignette > 1.0e-4)
    {
        float2 Centered = PixelUv * 2.0 - 1.0;
        float  Rad2     = dot(Centered, Centered);
        float  VigAtten = saturate(1.0 - Vignette * smoothstep(0.22, 1.55, Rad2) * 0.78);
        DisplayLinear *= VigAtten;
    }
    return DisplayLinear;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ViewportPathTraceEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint   PixelIdx   = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint   EngineMode = WorldUniforms.EngineShadowReflPad.x;
    uint   SampleIdx  = WorldUniforms.EngineShadowReflPad.w;
    float3 CamOrigin  = WorldUniforms.CameraOriginTanX.xyz;

    float2 PixelUv = (float2(DispatchThreadID.xy) + float2(0.5, 0.5)) / float2(float(Width), float(Height));
    float  NdcX    = PixelUv.x * 2.0 - 1.0;
    float  NdcY    = 1.0 - PixelUv.y * 2.0;
    float3 RayDir  = normalize(
        WorldUniforms.CameraForwardHeight.xyz +
        WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
        WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));

    float3 SampleHdr = EvaluateProgressiveViewportPath(CamOrigin, RayDir, DispatchThreadID.xy, SampleIdx, EngineMode);
    float3 NextAccum = (SampleIdx == 0u)
        ? SampleHdr
        : lerp(AccumulationHdrBuffer[PixelIdx].xyz, SampleHdr, 1.0 / float(SampleIdx + 1u));
    AccumulationHdrBuffer[PixelIdx] = float4(NextAccum, float(SampleIdx + 1u));

    float3 FinalHdr = NextAccum;
    float4 HudOptPt = EvaluateOpticalWindshieldHud(CamOrigin, RayDir, 5000.0);
    if (HudOptPt.w > 1.0e-4)
    {
        FinalHdr = FinalHdr * (1.0 - 0.14 * HudOptPt.w) + HudOptPt.xyz;
    }
    if (WorldUniforms.LensFlareParams.GhostRotationTint.w > 0.5)
    {
        FinalHdr += EvaluateBakedLensFlareGpu(WorldUniforms.LensFlareParams, BakedLensFlareAtlasTexels, PixelUv);
    }
    float3 DisplayLinear = ApplyExposureAndPostProcessGpu(FinalHdr, PixelUv);
    DisplayLinear = CompositeOnScreenHudOverlay(DisplayLinear, PixelUv);
    if (WorldUniforms.MotionBlurParams0.x > 0.5)
    {
        PongShadowAo[PixelIdx] = float4(DisplayLinear, 1.0);
    }
    OutDisplayRgba8[PixelIdx] = PackLinearToSrgb8Rgba(DisplayLinear, DispatchThreadID.xy);
}

// XeGTAO-style ground-truth ambient occlusion: multi-slice horizon search over the G-buffer.
// Each slice integrates cosine-weighted visibility between the two horizon angles found by
// marching the neighbouring world positions, exactly the XeGTAO visibility integral. It shades
// direct PBR ambient/indirect terms only (no GI is added). Toggle + strength ride in
// GlobalDistanceBakeControl.w (bit0, bits 8..15 = strength x255/2).
bool IsXeGtaoEnabled()
{
    return (WorldUniforms.GlobalDistanceBakeControl.w & 1u) != 0u;
}

float QueryXeGtaoStrength()
{
    return float((WorldUniforms.GlobalDistanceBakeControl.w >> 8u) & 0xFFu) * (2.0 / 255.0);
}

float EvaluateGroundTruthAmbientOcclusion(uint2 PixelCoord, float3 WorldPos, float3 WorldNormal)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    float3 CamOrigin = WorldUniforms.CameraOriginTanX.xyz;
    float3 CamRight  = WorldUniforms.CameraRightTanY.xyz;
    float3 CamUp     = WorldUniforms.CameraUpWidth.xyz;
    float  TanHalfY  = max(0.05, WorldUniforms.CameraRightTanY.w);

    float3 ToSurface  = WorldPos - CamOrigin;
    float  ViewDist   = max(0.05, length(ToSurface));
    float3 ViewToward = ToSurface / ViewDist;      // camera -> surface
    float3 ViewFrom   = -ViewToward;               // surface -> camera (V)

    const float SearchRadiusMeters = 0.85;
    float RadiusPx = clamp(SearchRadiusMeters * (float(Height) * 0.5) / (ViewDist * TanHalfY), 3.0, 48.0);

    const uint SliceCount = 4u;
    const uint StepsPerSide = 4u;
    float VisibilitySum = 0.0;

    for (uint SliceIdx = 0u; SliceIdx < SliceCount; ++SliceIdx)
    {
        float  SliceAngle = float(SliceIdx) * 0.7853981; // pi / 4
        float2 SliceScreenDir = float2(cos(SliceAngle), sin(SliceAngle));
        float3 SliceWorldDir  = normalize(CamRight * SliceScreenDir.x + CamUp * SliceScreenDir.y);
        float3 SliceAxis      = SliceWorldDir - ViewFrom * dot(SliceWorldDir, ViewFrom);
        float  SliceAxisLen   = length(SliceAxis);
        if (SliceAxisLen < 1.0e-4)
        {
            VisibilitySum += 1.0;
            continue;
        }
        SliceAxis /= SliceAxisLen;

        // Angle of the surface normal inside this slice, measured from V
        float NormalSlice = dot(WorldNormal, SliceAxis);
        float NormalView  = dot(WorldNormal, ViewFrom);
        float NormalAngle = atan2(NormalSlice, NormalView);

        float HorizonPlus  = NormalAngle;
        float HorizonMinus = NormalAngle;
        for (uint SideIdx = 0u; SideIdx < 2u; ++SideIdx)
        {
            float SideSign = (SideIdx == 0u) ? 1.0 : -1.0;
            for (uint StepIdx = 1u; StepIdx <= StepsPerSide; ++StepIdx)
            {
                float StepFrac = float(StepIdx) / float(StepsPerSide);
                int2 SampleCoord = int2(PixelCoord) + int2(
                    int(round(SliceScreenDir.x * SideSign * RadiusPx * StepFrac)),
                    int(round(-SliceScreenDir.y * SideSign * RadiusPx * StepFrac)));
                SampleCoord = clamp(SampleCoord, int2(0, 0), int2(int(Width) - 1, int(Height) - 1));
                uint   SampleIdx  = uint(SampleCoord.y) * Width + uint(SampleCoord.x);
                float4 SamplePos  = GBufPosMask[SampleIdx];
                if (SamplePos.w <= 0.0) continue;
                float3 SampleVec  = SamplePos.xyz - WorldPos;
                float  SampleDist = length(SampleVec);
                if (SampleDist < 1.0e-4 || SampleDist > SearchRadiusMeters * 1.6) continue;
                float3 SampleDir  = SampleVec / SampleDist;
                float  SampleAngle = atan2(dot(SampleDir, SliceAxis), dot(SampleDir, ViewFrom));
                if (SideSign > 0.0) HorizonPlus  = max(HorizonPlus, SampleAngle);
                else                HorizonMinus = min(HorizonMinus, SampleAngle);
            }
        }

        float UpperAngle = min(HorizonPlus, NormalAngle + 1.5707963);
        float LowerAngle = max(HorizonMinus, NormalAngle - 1.5707963);
        float SliceVisibility = clamp(
            (sin(UpperAngle - NormalAngle) - sin(LowerAngle - NormalAngle)) * 0.5,
            0.0, 1.0);
        VisibilitySum += SliceVisibility;
    }

    float Gtao = clamp(VisibilitySum / float(SliceCount), 0.0, 1.0);
    return pow(Gtao, clamp(QueryXeGtaoStrength(), 0.0, 2.0));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void HalfResIndirectEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    uint HalfW  = (Width + 1u) >> 1u;
    uint HalfH  = (Height + 1u) >> 1u;
    if (DispatchThreadID.x >= HalfW || DispatchThreadID.y >= HalfH)
    {
        return;
    }

    uint HalfIdx = DispatchThreadID.y * HalfW + DispatchThreadID.x;
    uint RawSeq  = QueryRawFrameSeq();
    uint PhaseX  = IsTemporalSvgfActive() ? (RawSeq & 1u) : 0u;
    uint PhaseY  = IsTemporalSvgfActive() ? ((RawSeq >> 1u) & 1u) : 0u;
    uint FullX   = min(DispatchThreadID.x * 2u + PhaseX, Width - 1u);
    uint FullY   = min(DispatchThreadID.y * 2u + PhaseY, Height - 1u);
    uint FullIdx = FullY * Width + FullX;

    float4 PosMask = GBufPosMask[FullIdx];
    if (PosMask.w <= 0.0)
    {
        PongIndirectIrradiance[HalfIdx] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float3 SurfN = normalize(GBufNormAo[FullIdx].xyz);
    float3 BasisT, BasisB;
    ConstructOrthonormalBasis(SurfN, BasisT, BasisB);

    bool   GdfReady = IsGlobalDistanceFieldReady();
    float  DiffAo   = 1.0;
    float3 BentN    = SurfN;
    if (GdfReady)
    {
        EvaluateDistanceFieldConeOcclusion(PosMask.xyz, SurfN, SurfN, BasisT, BasisB, DiffAo, BentN, uint2(FullX, FullY));
    }

    uint   EngineMode   = WorldUniforms.EngineShadowReflPad.x;
    uint   PenumbraMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;
    float3 AlbedoMatte  = GBufAlbedo[FullIdx].xyz;
    float3 IndirIrrad   = float3(0.0);
    if (EngineMode >= 2u && PenumbraMode != 2u && dot(AlbedoMatte, float3(1.0)) > 1.0e-4)
    {
        float3 BentT, BentB;
        ConstructOrthonormalBasis(BentN, BentT, BentB);
        float3 SurfelGi = EvaluateSurfelGiGatherGpu(PosMask.xyz, BentN, SurfN);
        if (GdfReady && EngineMode == 2u)
        {
            float3 VoxelGi = EvaluateGdfVoxelConeGi(PosMask.xyz, BentN, SurfN, BentT, BentB, uint2(FullX, FullY));
            IndirIrrad = max(VoxelGi * 0.65, float3(0.0)) + SurfelGi * 0.85;
        }
        else
        {
            IndirIrrad = SurfelGi * 0.90;
        }
    }

    PongIndirectIrradiance[HalfIdx] = float4(IndirIrrad, DiffAo);
}

// Dedicated 1/4-resolution CWBVH8 diffuse GI + 9-cone DFAO pass for Engine 3 (HighEnd CWBVH8 GI).
// Cycles through all 4 full-res pixels of each 2x2 quad across consecutive frames using (RawSeq & 1, (RawSeq >> 1) & 1),
// then DenoiseCompositeEntry Step 0 upsamples + temporally accumulates across frames with 5-step SVGF!
[shader("compute")]
[numthreads(8, 8, 1)]
void HalfResHighEndGiEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    uint HalfW  = (Width + 1u) >> 1u;
    uint HalfH  = (Height + 1u) >> 1u;
    if (DispatchThreadID.x >= HalfW || DispatchThreadID.y >= HalfH)
    {
        return;
    }

    uint HalfIdx = DispatchThreadID.y * HalfW + DispatchThreadID.x;
    uint RawSeq  = QueryRawFrameSeq();
    uint PhaseX  = IsTemporalSvgfActive() ? (RawSeq & 1u) : 0u;
    uint PhaseY  = IsTemporalSvgfActive() ? ((RawSeq >> 1u) & 1u) : 0u;
    uint FullX   = min(DispatchThreadID.x * 2u + PhaseX, Width - 1u);
    uint FullY   = min(DispatchThreadID.y * 2u + PhaseY, Height - 1u);
    uint FullIdx = FullY * Width + FullX;

    float4 PosMask = GBufPosMask[FullIdx];
    if (PosMask.w <= 0.0)
    {
        PongIndirectIrradiance[HalfIdx] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float3 SurfN = normalize(GBufNormAo[FullIdx].xyz);
    float3 BasisT, BasisB;
    ConstructOrthonormalBasis(SurfN, BasisT, BasisB);

    float  DiffAo      = 1.0;
    float3 BentN       = SurfN;
    bool   GdfReady    = IsGlobalDistanceFieldReady();
    if (GdfReady)
    {
        EvaluateDistanceFieldConeOcclusion(PosMask.xyz, SurfN, SurfN, BasisT, BasisB, DiffAo, BentN, uint2(FullX, FullY));
    }

    uint   PenumbraMode = (WorldUniforms.AtmosphereMaskPad.w >> 16u) & 0x7u;
    float3 AlbedoMatte  = GBufAlbedo[FullIdx].xyz;
    float3 IndirIrrad   = float3(0.0);
    if (PenumbraMode != 2u && dot(AlbedoMatte, float3(1.0)) > 1.0e-4 && IsRaytracingEnabled())
    {
        uint   TempSeq         = QueryTemporalFrameSeq();
        float2 BaseR2          = PixelR2(uint2(FullX, FullY));
        bool   IncludeEmissive = (WorldUniforms.GiPortalCounts.x == 0u);
        float3 GiOrig          = PosMask.xyz + SurfN * 0.020;
        float3 SumBounce       = float3(0.0);
        float  SumFallbackAo   = 0.0;

        // 2 antithetic stratified cosine-hemisphere rays at 1/4-res (= 0.5 rays/full-res pixel, 2x fewer rays than full-res
        // while sampling both halves of the hemisphere per tile to eliminate dark/bright blotch variance!).
        [loop]
        for (uint GiS = 0u; GiS < 2u; ++GiS)
        {
            float2 R2P = float2(
                frac(BaseR2.x + float(TempSeq) * 0.7548776662 + float(GiS) * 0.5),
                frac(BaseR2.y + float(TempSeq) * 0.5698402910 + float(GiS) * 0.5));
            float  SinT  = sqrt(saturate(R2P.x));
            float  CosT  = sqrt(max(0.0, 1.0 - R2P.x));
            float  Phi   = FrontierTau * R2P.y;
            float3 GiDir = normalize(BasisT * (SinT * cos(Phi)) + BasisB * (SinT * sin(Phi)) + SurfN * CosT);

            RayHitReading BounceHit = TraceSceneClosest(GiOrig, GiDir, 8.0e-3, 80.0);
            if (BounceHit.Hit)
            {
                SumFallbackAo += (BounceHit.Distance < 0.85) ? saturate(0.28 + 0.72 * (BounceHit.Distance / 0.85)) : 1.0;
                SumBounce     += min(ShadeSecondaryHitNoTrace(BounceHit, GiDir, IncludeEmissive), float3(4.5));
            }
            else
            {
                SumFallbackAo += 1.0;
                float3 SmoothSkyDir = normalize(lerp(BentN, GiDir, 0.35));
                SumBounce     += min(EvaluateSkyDome(SmoothSkyDir), float3(4.5));
            }
        }
        if (!GdfReady)
        {
            DiffAo = SumFallbackAo * 0.5;
        }
        float3 SurfelGi = EvaluateSurfelGiGatherGpu(PosMask.xyz, BentN, SurfN);
        IndirIrrad      = (SumBounce * 0.5) * 0.75 + SurfelGi * 0.45;
    }
    else if (GdfReady)
    {
        IndirIrrad = min(EvaluateSkyDome(BentN), float3(6.5)) * DiffAo;
    }

    PongIndirectIrradiance[HalfIdx] = float4(IndirIrrad, DiffAo);
}

void FinalizeDisplayOutputGpu(
    uint2  PixelXY,
    uint   Width,
    uint   Height,
    uint   PixelIdx,
    uint   DebugMode,
    float  SelMask,
    float  HitDistForClouds,
    float3 FinalHdr)
{
    float2 PixelUv = (float2(PixelXY) + float2(0.5, 0.5)) / float2(float(Width), float(Height));
    if (DebugMode == 0u)
    {
        float  NdcX             = PixelUv.x * 2.0 - 1.0;
        float  NdcY             = 1.0 - PixelUv.y * 2.0;
        float3 CamOrigin        = WorldUniforms.CameraOriginTanX.xyz;
        float3 RayDir           = normalize(
            WorldUniforms.CameraForwardHeight.xyz +
            WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
            WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));
        bool   SkyRayUnoccluded = (HitDistForClouds >= 50000.0);
        // Optical Windshield Glass Head-Up Display (additive emissive on glass plane)
        float4 HudOpt = EvaluateOpticalWindshieldHud(CamOrigin, RayDir, SkyRayUnoccluded ? 5000.0 : HitDistForClouds);
        if (HudOpt.w > 1.0e-4)
        {
            FinalHdr = FinalHdr * (1.0 - 0.14 * HudOpt.w) + HudOpt.xyz;
        }
    }

    float3 DisplayLinear = (DebugMode != 0u) ? FinalHdr : ApplyExposureAndPostProcessGpu(FinalHdr, PixelUv);

    // Zero-overhead GPU silhouette selection outline (0.000 ms when inactive; works in Editor & Game)
    if (WorldUniforms.SelectionOutlineSpan.y > 0u && DebugMode == 0u)
    {
        if (SelMask < 0.5)
        {
            int   RadiusPx = clamp(int(WorldUniforms.SelectionOutlineColorWidth.w + 0.5), 1, 3);
            float MinDist2 = 1.0e6;
            int2  CenterPx = int2(PixelXY);
            [loop]
            for (int OY = -RadiusPx; OY <= RadiusPx; ++OY)
            {
                int NY = clamp(CenterPx.y + OY, 0, int(Height) - 1);
                [loop]
                for (int OX = -RadiusPx; OX <= RadiusPx; ++OX)
                {
                    if (OX == 0 && OY == 0) continue;
                    float D2 = float(OX * OX + OY * OY);
                    if (D2 > float(RadiusPx * RadiusPx) + 0.5) continue;
                    int NX = clamp(CenterPx.x + OX, 0, int(Width) - 1);
                    if (GBufNormAo[uint(NY) * Width + uint(NX)].w > 0.5)
                    {
                        MinDist2 = min(MinDist2, D2);
                    }
                }
            }
            if (MinDist2 < 1.0e5)
            {
                float  DistPx       = sqrt(MinDist2);
                float  MaxR         = max(1.0, WorldUniforms.SelectionOutlineColorWidth.w);
                float  OutlineAlpha = saturate(1.0 - max(0.0, DistPx - (MaxR - 0.65)) / 0.85);
                float3 OutlineCol   = WorldUniforms.SelectionOutlineColorWidth.xyz;
                DisplayLinear       = lerp(DisplayLinear, OutlineCol, OutlineAlpha * 0.94);
            }
        }
    }

    if (DebugMode == 0u)
    {
        DisplayLinear = CompositeOnScreenHudOverlay(DisplayLinear, PixelUv);
    }

    if (WorldUniforms.MotionBlurParams0.x > 0.5 && DebugMode == 0u)
    {
        PongShadowAo[PixelIdx] = float4(DisplayLinear, 1.0);
    }

    OutDisplayRgba8[PixelIdx] = PackLinearToSrgb8Rgba(DisplayLinear, PixelXY);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void BackgroundSkyCompositeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }
    uint DebugMode = WorldUniforms.LightGlassMaterialDebug.w;
    if (DebugMode != 0u)
    {
        return;
    }
    uint   PixelIdx  = DispatchThreadID.y * Width + DispatchThreadID.x;
    float4 CenterPos = GBufPosMask[PixelIdx];
    if (CenterPos.w >= -0.5)
    {
        return;
    }
    float4 DirectSample = GBufDirectBase[PixelIdx];
    float3 SkyHdr       = EvaluateBackgroundSkyCloudsGpu(normalize(CenterPos.xyz), float2(DispatchThreadID.xy));
    GBufDirectBase[PixelIdx] = float4(DirectSample.xyz + SkyHdr, DirectSample.w);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void VolumetricMediaCompositeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }
    uint   PixelIdx         = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint   DebugMode        = WorldUniforms.LightGlassMaterialDebug.w;
    float4 DirectSample     = GBufDirectBase[PixelIdx];
    float4 SunContrib       = GBufSunContrib[PixelIdx];
    float4 CenterNorm       = GBufNormAo[PixelIdx];
    float3 FinalHdr         = DirectSample.xyz;
    float  HitDistForClouds = DirectSample.w;
    float  HitDistForFog    = SunContrib.w;

    if (DebugMode == 0u)
    {
        float2 PixelUv          = (float2(DispatchThreadID.xy) + float2(0.5, 0.5)) / float2(float(Width), float(Height));
        float  NdcX             = PixelUv.x * 2.0 - 1.0;
        float  NdcY             = 1.0 - PixelUv.y * 2.0;
        float3 CamOrigin        = WorldUniforms.CameraOriginTanX.xyz;
        float3 RayDir           = normalize(
            WorldUniforms.CameraForwardHeight.xyz +
            WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
            WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));
        bool   SkyRayUnoccluded = (HitDistForClouds >= 50000.0);
        float3 SunDir           = normalize(WorldUniforms.SunDirConeTan.xyz);
        float3 CloudSunIrrad    = WorldUniforms.CloudParams.SolarIrradianceExt.xyz;

        bool AnalyticFogActive = (WorldUniforms.FogParams.HeightParams0.x > 0.5) ||
                                 (WorldUniforms.FogParams.AerialParams.x > 0.5);
        bool LocalMediaActive  = (WorldUniforms.FogParams.FogMeta.x > 0.5) ||
                                 (WorldUniforms.CloudParams.FormationOptics.w > 0.5);

        if (AnalyticFogActive || LocalMediaActive)
        {
            float3 SkyAmb  = EvaluateLiveHemisphericalSkyAmbientGpu();
            float3 LowBand = EvaluateLowBandSkyGlowGpu(RayDir);

            if (AnalyticFogActive)
            {
                float  MediaDist = SkyRayUnoccluded
                    ? ComputeSkyFogPathMetersGpu(WorldUniforms.FogParams, CamOrigin.z, RayDir.z)
                    : HitDistForFog;
                float3 TransRgb  = float3(1.0, 1.0, 1.0);
                FinalHdr = ApplyCelestialAnalyticMediaGpu(
                    WorldUniforms.FogParams,
                    FinalHdr,
                    CamOrigin,
                    RayDir,
                    MediaDist,
                    SunDir,
                    CloudSunIrrad,
                    SkyAmb,
                    LowBand,
                    TransRgb);
            }

            if (LocalMediaActive)
            {
                float  LocalMaxDist = SkyRayUnoccluded ? 5000.0 : HitDistForClouds;
                float4 LocalRes     = EvaluateUnifiedLocalMediaGpu(
                    CamOrigin,
                    RayDir,
                    LocalMaxDist,
                    SunDir,
                    CloudSunIrrad,
                    SkyAmb,
                    LowBand,
                    float2(DispatchThreadID.xy));
                FinalHdr = FinalHdr * LocalRes.w + LocalRes.xyz;
            }
        }

        FinalHdr += EvaluateVolumetricGodRaysGpu(
            CamOrigin,
            RayDir,
            HitDistForFog,
            SunDir,
            WorldUniforms.SolarIrradiancePad.xyz,
            float2(DispatchThreadID.xy));

        if (WorldUniforms.LensFlareParams.GhostRotationTint.w > 0.5)
        {
            FinalHdr += EvaluateBakedLensFlareGpu(WorldUniforms.LensFlareParams, BakedLensFlareAtlasTexels, PixelUv);
        }
    }

    FinalizeDisplayOutputGpu(
        DispatchThreadID.xy,
        Width,
        Height,
        PixelIdx,
        DebugMode,
        CenterNorm.w,
        HitDistForClouds,
        FinalHdr);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void DenoiseCompositeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height)
    {
        return;
    }

    uint PixelIdx            = DispatchThreadID.y * Width + DispatchThreadID.x;
    uint DebugMode           = WorldUniforms.LightGlassMaterialDebug.w;
    int  StridePx            = max(1, int(WorldUniforms.DenoiseStepParams.x));
    bool FinalToneStackStep  = (WorldUniforms.DenoiseStepParams.y & DenoiseFinalToneStackBit) != 0u;
    bool SpatialAoDenoise    = (WorldUniforms.DenoiseStepParams.y & DenoiseSpatialAoBit) != 0u;
    bool SpatialSunDenoise   = (WorldUniforms.DenoiseStepParams.y & DenoiseSpatialSunBit) != 0u;
    bool UpsampleHalfResNow  = (WorldUniforms.DenoiseStepParams.y & DenoiseHalfResIndirectBit) != 0u;
    bool TemporalSvgfStep    = (WorldUniforms.DenoiseStepParams.y & DenoiseTemporalSvgfBit) != 0u;

    float4 CenterPos    = GBufPosMask[PixelIdx];
    float4 CenterNorm   = GBufNormAo[PixelIdx];
    float4 InShadAo     = PingShadowAo[PixelIdx];
    float4 InIndir      = (CenterPos.w > 0.0 && !UpsampleHalfResNow) ? PingIndirectIrradiance[PixelIdx] : float4(0.0);
    float4 InDirectDiff = (CenterPos.w > 0.0) ? PingDirectDiffuse[PixelIdx] : float4(0.0);
    float4 CenterAlb    = GBufAlbedo[PixelIdx];

    float  OutSunVis     = InShadAo.x;
    float  OutDiffAo     = InShadAo.y;
    float  OutBlocker    = InShadAo.z;
    float3 OutIndirIrrad = InIndir.xyz;
    float  OutIndirMask  = InIndir.w;
    float3 OutDirectDiff = InDirectDiff.xyz;

    // Step 0 race-free half-res indirect + AO joint-bilateral upsample (reads PingIndirectIrradiance written
    // by HalfResIndirectEntry / HalfResHighEndGiEntry with SwapPingPong=true; writes full-res PongIndirectIrradiance).
    if (UpsampleHalfResNow && CenterPos.w > 0.0)
    {
        uint   HalfW      = (Width + 1u) >> 1u;
        uint   HalfH      = (Height + 1u) >> 1u;
        uint   RawSeq     = QueryRawFrameSeq();
        uint   PhaseX     = IsTemporalSvgfActive() ? (RawSeq & 1u) : 0u;
        uint   PhaseY     = IsTemporalSvgfActive() ? ((RawSeq >> 1u) & 1u) : 0u;
        int    BaseHX     = clamp(int((int(DispatchThreadID.x) - int(PhaseX) + 1) >> 1), 0, int(HalfW) - 1);
        int    BaseHY     = clamp(int((int(DispatchThreadID.y) - int(PhaseY) + 1) >> 1), 0, int(HalfH) - 1);
        float3 CenterN    = normalize(CenterNorm.xyz);
        float  CamDist    = max(0.25, length(CenterPos.xyz - WorldUniforms.CameraOriginTanX.xyz));
        float  InvWorldAo = 1.0 / max(DenoiseAoWorldFloorSq, DenoiseAoWorldDistScale * CamDist);

        float3 SumIndir = float3(0.0);
        float  SumAo    = 0.0;
        float  SumW     = 0.0;

        [loop]
        for (int DY = -1; DY <= 1; ++DY)
        {
            uint  HY     = uint(clamp(BaseHY + DY, 0, int(HalfH) - 1));
            uint  FullY  = min(HY * 2u + PhaseY, Height - 1u);
            float DeltaY = (float(FullY) - float(DispatchThreadID.y)) * 0.5;
            [loop]
            for (int DX = -1; DX <= 1; ++DX)
            {
                uint  HX     = uint(clamp(BaseHX + DX, 0, int(HalfW) - 1));
                uint  FullX  = min(HX * 2u + PhaseX, Width - 1u);
                float DeltaX = (float(FullX) - float(DispatchThreadID.x)) * 0.5;
                uint  SIdx   = FullY * Width + FullX;
                float4 SPos  = GBufPosMask[SIdx];
                if (SPos.w <= 0.0) continue;

                float3 SNrm      = normalize(GBufNormAo[SIdx].xyz);
                float3 WorldDiff = SPos.xyz - CenterPos.xyz;
                float  PlaneDist = abs(dot(CenterN, WorldDiff));
                float  WSpatial  = exp(-(DeltaX * DeltaX + DeltaY * DeltaY) * 0.55);
                float  WPlane    = exp(-PlaneDist * 45.0);
                float  WDist     = exp(-dot(WorldDiff, WorldDiff) * InvWorldAo);
                float  NCos      = saturate(dot(CenterN, SNrm));
                float  NCos2     = NCos * NCos;
                float  NCos4     = NCos2 * NCos2;
                float  WNrm      = NCos4 * NCos4;
                float  W         = WSpatial * WPlane * WDist * WNrm;

                float4 SamplePack = PingIndirectIrradiance[HY * HalfW + HX];
                SumIndir += SamplePack.xyz * W;
                SumAo    += SamplePack.w * W;
                SumW     += W;
            }
        }

        if (SumW > 1.0e-5)
        {
            float InvW    = 1.0 / SumW;
            OutIndirIrrad = SumIndir * InvW;
            OutDiffAo     = SumAo * InvW;
        }
        else
        {
            uint   FallbackHX   = uint(clamp(BaseHX, 0, int(HalfW) - 1));
            uint   FallbackHY   = uint(clamp(BaseHY, 0, int(HalfH) - 1));
            float4 FallbackPack = PingIndirectIrradiance[FallbackHY * HalfW + FallbackHX];
            OutIndirIrrad       = FallbackPack.xyz;
            OutDiffAo           = FallbackPack.w;
        }
        OutIndirMask = 1.0;
    }

    // SVGF Step 0 Temporal Reprojection & Moment Accumulation (Schied et al. 2017)
    if (TemporalSvgfStep)
    {
        if (CenterPos.w > 0.0)
        {
            float3 CenterN  = normalize(CenterNorm.xyz);
            float  CurrCamZ = max(0.01, dot(CenterPos.xyz - WorldUniforms.CameraOriginTanX.xyz, WorldUniforms.CameraForwardHeight.xyz));
            float  CurrLum  = dot(OutIndirIrrad, float3(0.2126, 0.7152, 0.0722));
            float  HistLen  = 1.0;
            float  M1       = CurrLum;
            float  M2       = CurrLum * CurrLum;

            if (WorldUniforms.PrevCameraForwardValid.w > 0.5 && WorldUniforms.PrevCameraUpPad.w > 0.5)
            {
                float3 PrevRel = CenterPos.xyz - WorldUniforms.PrevCameraOriginTanX.xyz;
                float  PrevZ   = dot(PrevRel, WorldUniforms.PrevCameraForwardValid.xyz);
                if (PrevZ > 0.05)
                {
                    float  PrevTanX = max(1.0e-5, WorldUniforms.PrevCameraOriginTanX.w);
                    float  PrevTanY = max(1.0e-5, WorldUniforms.PrevCameraRightTanY.w);
                    float  NdcX     =  dot(PrevRel, WorldUniforms.PrevCameraRightTanY.xyz) / (PrevZ * PrevTanX);
                    float  NdcY     = -dot(PrevRel, WorldUniforms.PrevCameraUpPad.xyz)     / (PrevZ * PrevTanY);
                    float2 PrevUv   = float2(0.5 + 0.5 * NdcX, 0.5 + 0.5 * NdcY);
                    if (PrevUv.x >= 0.0 && PrevUv.x <= 1.0 && PrevUv.y >= 0.0 && PrevUv.y <= 1.0)
                    {
                        float2 PrevPx = PrevUv * float2(float(Width), float(Height)) - float2(0.5, 0.5);
                        int2   BaseP  = int2(floor(PrevPx));
                        float2 FracP  = saturate(PrevPx - float2(BaseP));

                        float3 PrevIndSum = float3(0.0);
                        float  PrevLenSum = 0.0;
                        float  PrevM1Sum  = 0.0;
                        float  PrevM2Sum  = 0.0;
                        float  PrevWSum   = 0.0;

                        [unroll]
                        for (int OY = 0; OY <= 1; ++OY)
                        {
                            float Wy = (OY == 0) ? (1.0 - FracP.y) : FracP.y;
                            int   PY = BaseP.y + OY;
                            if (PY < 0 || PY >= int(Height)) continue;
                            [unroll]
                            for (int OX = 0; OX <= 1; ++OX)
                            {
                                float Wx = (OX == 0) ? (1.0 - FracP.x) : FracP.x;
                                int   PX = BaseP.x + OX;
                                if (PX < 0 || PX >= int(Width)) continue;
                                uint   PIdx   = uint(PY) * Width + uint(PX);
                                float4 PMom   = PrevTemporalMoments[PIdx];
                                if (PMom.w <= 0.0) continue;
                                float  DepthErr = abs(PrevZ - PMom.w) / max(0.05, PrevZ);
                                if (DepthErr > 0.08) continue;
                                float3 PrevN = UnpackOctNormal32(asuint(PMom.z));
                                if (dot(CenterN, PrevN) < 0.85) continue;

                                float4 PInd = PrevTemporalIndirect[PIdx];
                                if (PInd.w <= 0.0) continue;
                                float  Wb   = Wx * Wy;
                                PrevIndSum += PInd.xyz * Wb;
                                PrevLenSum += PInd.w   * Wb;
                                PrevM1Sum  += PMom.x   * Wb;
                                PrevM2Sum  += PMom.y   * Wb;
                                PrevWSum   += Wb;
                            }
                        }

                        if (PrevWSum > 0.01)
                        {
                            float  InvPW    = 1.0 / PrevWSum;
                            float3 PrevInd  = PrevIndSum * InvPW;
                            float  PrevLen  = PrevLenSum * InvPW;
                            float  PrevM1   = PrevM1Sum  * InvPW;
                            float  PrevM2   = PrevM2Sum  * InvPW;
                            HistLen         = min(PrevLen + 1.0, 16.0);
                            float  Alpha    = max(0.08, 1.0 / HistLen);
                            OutIndirIrrad   = lerp(PrevInd, OutIndirIrrad, Alpha);
                            M1              = lerp(PrevM1, CurrLum, Alpha);
                            M2              = lerp(PrevM2, CurrLum * CurrLum, Alpha);
                        }
                    }
                }
            }

            float Variance = max(0.0, M2 - M1 * M1);
            if (HistLen < 4.0)
            {
                // Schied et al. 2017 §4.2: early/disoccluded frames have unreliable temporal variance near 0;
                // floor variance during warmup so Steps 1..4 À-Trous smooths Monte Carlo noise instead of freezing blotches.
                Variance = max(Variance, (4.0 - HistLen) * 0.45 + 0.15 * CurrLum * CurrLum);
            }
            CurrTemporalIndirect[PixelIdx] = float4(OutIndirIrrad, HistLen);
            CurrTemporalMoments[PixelIdx]  = float4(M1, M2, asfloat(PackOctNormal32(CenterN)), CurrCamZ);
            if (OutIndirMask > 0.5)
            {
                OutIndirMask = 1.0 + clamp(Variance, 0.0, 16.0);
            }
        }
        else
        {
            CurrTemporalIndirect[PixelIdx] = float4(0.0, 0.0, 0.0, 0.0);
            CurrTemporalMoments[PixelIdx]  = float4(0.0, 0.0, 0.0, 0.0);
        }
    }

    bool FilterDirectDiff = (SpatialAoDenoise || SpatialSunDenoise || UpsampleHalfResNow) && (InDirectDiff.w > 0.5);
    if ((SpatialAoDenoise || SpatialSunDenoise || FilterDirectDiff) && CenterPos.w > 0.0)
    {
        float3 CenterN    = normalize(CenterNorm.xyz);
        float3 CamOrig    = WorldUniforms.CameraOriginTanX.xyz;
        float  CamDist    = max(0.25, length(CenterPos.xyz - CamOrig));
        float  TanSun     = max(0.004, WorldUniforms.SunDirConeTan.w);
        float  EdgeBlock  = (OutSunVis > 0.005 && OutSunVis < 0.995) ? max(OutBlocker, 0.06) : OutBlocker;
        float  Penumbra   = EdgeBlock * TanSun;
        float  SigmaSh    = clamp(0.85 + (Penumbra / max(CamDist, 1.25)) * float(Height) * 0.90, 0.85, 4.0);
        float  Inv2SigS   = 1.0 / (2.0 * SigmaSh * SigmaSh);
        float  SigmaAo    = max(1.15, float(StridePx) * 1.35);
        float  Inv2SigA   = 1.0 / (2.0 * SigmaAo * SigmaAo);
        bool   FilterGi   = SpatialAoDenoise && (InIndir.w > 0.5);
        float  SigmaGi    = max(1.4, float(StridePx) * 1.65);
        float  Inv2SigGi  = 1.0 / (2.0 * SigmaGi * SigmaGi);
        float  SigmaDir   = max(1.05, float(StridePx) * 1.15);
        float  Inv2SigDir = 1.0 / (2.0 * SigmaDir * SigmaDir);
        float  InvWorldAo = 1.0 / max(DenoiseAoWorldFloorSq, DenoiseAoWorldDistScale * CamDist);
        bool   UseVarGuide = FilterGi && IsTemporalSvgfActive();
        float  CenterGiLum = dot(InIndir.xyz, float3(0.2126, 0.7152, 0.0722));
        float  FilteredVar = max(0.0, InIndir.w - 1.0);
        if (UseVarGuide)
        {
            // Schied et al. 2017 §4.3: 3x3 Gaussian-filtered local variance avoids single-pixel zero-variance noise lock.
            int2 PxC = int2(DispatchThreadID.xy);
            float V0 = max(0.0, InIndir.w - 1.0);
            float VL = max(0.0, PingIndirectIrradiance[uint(PxC.y) * Width + uint(max(0, PxC.x - 1))].w - 1.0);
            float VR = max(0.0, PingIndirectIrradiance[uint(PxC.y) * Width + uint(min(int(Width) - 1, PxC.x + 1))].w - 1.0);
            float VU = max(0.0, PingIndirectIrradiance[uint(max(0, PxC.y - 1)) * Width + uint(PxC.x)].w - 1.0);
            float VD = max(0.0, PingIndirectIrradiance[uint(min(int(Height) - 1, PxC.y + 1)) * Width + uint(PxC.x)].w - 1.0);
            FilteredVar = 0.5 * V0 + 0.125 * (VL + VR + VU + VD);
        }
        float  InvPhiLum   = 1.0 / (4.0 * sqrt(max(0.04, FilteredVar)) + 0.55);

        float  SumVis     = 0.0;
        float  SumWVis    = 0.0;
        float  SumAo      = 0.0;
        float  SumWAo     = 0.0;
        float3 SumGi      = float3(0.0);
        float  SumWGi     = 0.0;
        float  SumVarGi   = 0.0;
        float3 SumDir     = float3(0.0);
        float  SumWDir    = 0.0;
        float  MaxBlock   = OutBlocker;

        [loop]
        for (int KY = -1; KY <= 1; ++KY)
        {
            [loop]
            for (int KX = -1; KX <= 1; ++KX)
            {
                int2 SCoord = clamp(int2(DispatchThreadID.xy) + int2(KX, KY) * StridePx,
                                    int2(0, 0),
                                    int2(int(Width) - 1, int(Height) - 1));
                uint SIdx   = uint(SCoord.y) * Width + uint(SCoord.x);
                float4 NPos = GBufPosMask[SIdx];
                if (NPos.w <= 0.0) continue;

                float3 NNrm   = normalize(GBufNormAo[SIdx].xyz);
                float4 NShAo  = PingShadowAo[SIdx];

                float  DistSq    = float((KX * StridePx) * (KX * StridePx) + (KY * StridePx) * (KY * StridePx));
                float3 WorldDiff = NPos.xyz - CenterPos.xyz;
                float  PlaneDist = abs(dot(CenterN, WorldDiff));
                float  WPlane    = exp(-PlaneDist * 65.0);
                float  NrmCos    = saturate(dot(CenterN, NNrm));
                float  NrmCos2   = NrmCos * NrmCos;
                float  NrmCos4   = NrmCos2 * NrmCos2;
                float  NrmCos8   = NrmCos4 * NrmCos4;
                float  NrmCos12  = NrmCos8 * NrmCos4;
                float  NrmCos16  = NrmCos8 * NrmCos8;
                float  WNrm      = NrmCos16 * NrmCos8;
                float  WGeom     = WPlane * WNrm;

                if (SpatialSunDenoise)
                {
                    float WVis = exp(-DistSq * Inv2SigS) * WGeom;
                    SumVis  += NShAo.x * WVis;
                    SumWVis += WVis;
                    if (PlaneDist < 0.03 && WNrm > 0.5)
                    {
                        MaxBlock = max(MaxBlock, NShAo.z);
                    }
                }

                if (SpatialAoDenoise)
                {
                    float WDistAo = exp(-dot(WorldDiff, WorldDiff) * InvWorldAo);
                    float WAo     = exp(-DistSq * Inv2SigA) * WPlane * NrmCos16 * WDistAo;
                    SumAo  += NShAo.y * WAo;
                    SumWAo += WAo;
                }

                if (FilterGi)
                {
                    float4 NGi  = PingIndirectIrradiance[SIdx];
                    float  WGi  = exp(-DistSq * Inv2SigGi) * exp(-PlaneDist * DenoiseGiPlaneDecay) * NrmCos12;
                    if (UseVarGuide)
                    {
                        float NLum = dot(NGi.xyz, float3(0.2126, 0.7152, 0.0722));
                        WGi *= exp(-abs(CenterGiLum - NLum) * InvPhiLum);
                    }
                    SumGi    += NGi.xyz * WGi;
                    SumWGi   += WGi;
                    SumVarGi += (WGi * WGi) * max(0.0, NGi.w - 1.0);
                }

                if (FilterDirectDiff)
                {
                    float4 NDir = PingDirectDiffuse[SIdx];
                    if (NDir.w > 0.5)
                    {
                        float WDir = exp(-DistSq * Inv2SigDir) * WGeom;
                        SumDir  += NDir.xyz * WDir;
                        SumWDir += WDir;
                    }
                }
            }
        }

        if (SpatialSunDenoise && SumWVis > 1.0e-6)
        {
            OutSunVis  = SumVis / SumWVis;
            OutBlocker = MaxBlock;
        }
        if (SpatialAoDenoise && SumWAo > 1.0e-6)
        {
            OutDiffAo = SumAo / SumWAo;
        }
        if (FilterGi && SumWGi > 1.0e-6)
        {
            float InvWGi  = 1.0 / SumWGi;
            OutIndirIrrad = SumGi * InvWGi;
            if (UseVarGuide)
            {
                float FiltVar = SumVarGi * (InvWGi * InvWGi);
                OutIndirMask  = 1.0 + clamp(FiltVar, 0.0, 16.0);
            }
        }
        if (FilterDirectDiff && SumWDir > 1.0e-6)
        {
            OutDirectDiff = SumDir / SumWDir;
        }
    }

    if (!FinalToneStackStep)
    {
        PongShadowAo[PixelIdx]           = float4(OutSunVis, OutDiffAo, OutBlocker, InShadAo.w);
        PongIndirectIrradiance[PixelIdx] = (CenterPos.w > 0.0) ? float4(OutIndirIrrad, OutIndirMask) : float4(0.0);
        PongDirectDiffuse[PixelIdx]      = (CenterPos.w > 0.0) ? float4(OutDirectDiff, InDirectDiff.w) : float4(0.0);
        return;
    }

    float4 DirectBase = GBufDirectBase[PixelIdx];
    float4 SunContrib = GBufSunContrib[PixelIdx];
    float4 AlbedoPack = CenterAlb;
    bool   UsesShadingDebug = (DebugMode >= 8u && DebugMode <= 11u) || DebugMode == 15u;

    float3 FinalHdr = DirectBase.xyz;
    float  ComputedGtaoAo = 1.0;
    if (CenterPos.w > 0.0 &&
        ((DebugMode == 0u && IsXeGtaoEnabled()) ||
         (DebugMode == DebugChannelFilteredAo && WorldUniforms.EngineShadowReflPad.x == 0u && ((WorldUniforms.GlobalDistanceBakeControl.w & XeGtaoActiveBit) != 0u))))
    {
        ComputedGtaoAo = EvaluateGroundTruthAmbientOcclusion(DispatchThreadID.xy, CenterPos.xyz, normalize(CenterNorm.xyz));
    }
    if (CenterPos.w < -0.5)
    {
        bool PrecomputedSkyBg = (WorldUniforms.AtmosphereMaskPad.w & (1u << 26u)) != 0u;
        FinalHdr = UsesShadingDebug
            ? float3(0.03, 0.04, 0.07)
            : (PrecomputedSkyBg ? DirectBase.xyz : (EvaluateSkyDome(normalize(CenterPos.xyz)) + DirectBase.xyz));
    }
    else if (CenterPos.w > 0.0 && DebugMode == 0u)
    {
        float3 CamOrigin  = WorldUniforms.CameraOriginTanX.xyz;
        float3 VDir       = normalize(CamOrigin - CenterPos.xyz);
        float3 SurfN      = normalize(CenterNorm.xyz);
        float  NdotV      = max(1.0e-3, dot(SurfN, VDir));
        float4 SpecPack   = AccumulationHdrBuffer[PixelIdx];
        float  SpecRough  = clamp(SpecPack.w, 0.025, 1.0);
        float3 SkyFill    = EvaluateSkyDome(SurfN);
        uint   EngineMode = WorldUniforms.EngineShadowReflPad.x;
        float  SkyFillGain = (EngineMode >= 2u && IsGlobalDistanceFieldReady()) ? 0.14 : 0.22;
        float  EffectiveAo = IsXeGtaoEnabled() ? min(OutDiffAo, ComputedGtaoAo) : OutDiffAo;
        // Analytical 9-cone DFAO grounds crevices cleanly on both Low-End GTX and High-End GTX
        float RawSpecAo  = saturate(pow(NdotV + EffectiveAo, exp2(-16.0 * SpecRough - 1.0)) - 1.0 + EffectiveAo);
        bool  TracedSpec = (EngineMode >= 2u && IsGlobalDistanceFieldReady()) || (SpecRough < 0.18);
        float SpecAo     = TracedSpec ? lerp(1.0, RawSpecAo, 0.55) : RawSpecAo;
        FinalHdr = DirectBase.xyz
                 + AlbedoPack.xyz * OutDirectDiff
                 + AlbedoPack.xyz * OutIndirIrrad * (0.18 + 0.82 * EffectiveAo)
                 + SpecPack.xyz * SpecAo
                 + SunContrib.xyz * OutSunVis
                 + AlbedoPack.xyz * SkyFill * SkyFillGain * (0.15 + 0.85 * EffectiveAo);
    }
    else if (CenterPos.w > 0.0 && DebugMode == 8u)
    {
        FinalHdr = float3(OutSunVis);
    }
    else if (CenterPos.w > 0.0 && DebugMode == DebugChannelFilteredAo)
    {
        uint  EngineMode  = WorldUniforms.EngineShadowReflPad.x;
        float EffectiveAo = (EngineMode == 0u && ((WorldUniforms.GlobalDistanceBakeControl.w & XeGtaoActiveBit) != 0u) && !IsGlobalDistanceFieldReady())
            ? ComputedGtaoAo
            : OutDiffAo;
        FinalHdr = float3(EffectiveAo);
    }
    else if (CenterPos.w > 0.0 && DebugMode == DebugChannelRawUdfAo)
    {
        // 📝 UDF AO Raw: per-pixel 12-ray UDF Clipmap AO before 3-step bilateral spatial denoising
        FinalHdr = float3(InShadAo.y);
    }
    else if (CenterPos.w > 0.0 && DebugMode == 10u)
    {
        FinalHdr = ApplyAcesFilmicGpu(DirectBase.xyz + AlbedoPack.xyz * (OutDirectDiff + OutIndirIrrad) + SunContrib.xyz * OutSunVis);
    }
    else if (CenterPos.w > 0.0 && DebugMode == 11u)
    {
        // Pure specular/reflection buffer without diffuse-AO double-darkening
        float4 SpecPack = AccumulationHdrBuffer[PixelIdx];
        FinalHdr = ApplyAcesFilmicGpu(SpecPack.xyz);
    }

    // When volumetric fog, local tire smoke, god rays, or lens flare are active, store linear HDR
    // and let the lazy VolumetricMediaCompositeEntry apply media + tone-stack + sRGB8 output!
    if (DebugMode == 0u && ((WorldUniforms.AtmosphereMaskPad.w & (1u << 27u)) != 0u))
    {
        GBufDirectBase[PixelIdx] = float4(FinalHdr, DirectBase.w);
        return;
    }

    FinalizeDisplayOutputGpu(
        DispatchThreadID.xy,
        Width,
        Height,
        PixelIdx,
        DebugMode,
        CenterNorm.w,
        DirectBase.w,
        FinalHdr);
}

float TraceSceneShadowDepthClosest(float3 Origin, float3 Dir, float MinT, float MaxT)
{
    uint CwbvhTlasCount = WorldUniforms.SurfelStepControl.w;
    uint ActiveClips    = (WorldUniforms.GiPortalCounts.w >> 8u) & 0xFFu;
    if (CwbvhTlasCount > 0u && ActiveClips == 0u)
    {
        RayHitReading CwHit = TraceSceneClosestCwbvh8(Origin, Dir, MinT, MaxT, CwbvhTlasCount);
        return CwHit.Hit ? CwHit.Distance : 1.0e6;
    }

    uint EntryCount = uint(WorldUniforms.SkyRadianceBvhCount.w + 0.5);
    if (EntryCount == 0u) return 1.0e6;

    float  BestT   = MaxT;
    bool   AnyHit  = false;
    float3 SafeDir = select(abs(Dir) > float3(1.0e-8), Dir, float3(1.0e-8));
    float3 InvDir  = 1.0 / SafeDir;

    uint Stack[32];
    int  StackTop = 0;
    Stack[0]      = 0u;

    while (StackTop >= 0)
    {
        uint CurIdx = Stack[StackTop--];
        if (CurIdx >= EntryCount) continue;

        float4 BoxT = IntersectFourBoxes(Origin, InvDir, MinT, BestT, CurIdx);
        uint4  Refs = SceneBvhEntries[CurIdx].BranchReference;
        uint4  Cnts = SceneBvhEntries[CurIdx].BranchPrimitiveCount;

        for (uint Lane = 0u; Lane < 4u; ++Lane)
        {
            if (BoxT[Lane] >= BestT) continue;
            uint Ref = Refs[Lane];
            uint Cnt = Cnts[Lane];
            if (Ref == 0xFFFFFFFFu) continue;

            uint GatePlusOne = Cnt >> 4u;
            if (GatePlusOne != 0u && !QueryClusterBitActive(GatePlusOne - 1u)) continue;

            uint TriCnt = Cnt & 0xFu;
            if (TriCnt > 0u)
            {
                uint Start = Ref & 0x7FFFFFFFu;
                for (uint P = 0u; P < TriCnt; ++P)
                {
                    uint TriIdx = Start + P;
                    if (SceneTriangles[TriIdx].Normal2Slot.w < 0.0) continue;
                    float HitT = IntersectTriangleMT(Origin, Dir, MinT, BestT, TriIdx).x;
                    if (HitT > 0.0)
                    {
                        BestT  = HitT;
                        AnyHit = true;
                    }
                }
            }
            else if (StackTop < 28)
            {
                Stack[++StackTop] = Ref;
            }
        }
    }
    return AnyHit ? BestT : 1.0e6;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void ShadowCascadeComputeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint CascadeIdx = DispatchThreadID.z + WorldUniforms.GlobalDistanceBakeControl.y;
    if (CascadeIdx > 1u) return;

    uint   Res         = (CascadeIdx == 0u) ? uint(WorldUniforms.FineCascadeParams.x + 0.5) : uint(WorldUniforms.SunCascadeRightRes.w + 0.5);
    float  HalfSpan    = (CascadeIdx == 0u) ? WorldUniforms.FineCascadeCenterSpan.w : WorldUniforms.SunCascadeCenterSpan.w;
    float  DepthExtent = (CascadeIdx == 0u) ? WorldUniforms.FineCascadeParams.y : WorldUniforms.SunCascadeUpDepth.w;
    float3 Center      = (CascadeIdx == 0u) ? WorldUniforms.FineCascadeCenterSpan.xyz : WorldUniforms.SunCascadeCenterSpan.xyz;
    uint   OutOffset   = (CascadeIdx == 0u) ? 0u : uint(WorldUniforms.FineCascadeParams.z + 0.5);

    if (Res < 4u || DispatchThreadID.x >= Res || DispatchThreadID.y >= Res) return;

    float3 LightRight = WorldUniforms.SunCascadeRightRes.xyz;
    float3 LightUp    = WorldUniforms.SunCascadeUpDepth.xyz;
    float3 LightFwd   = WorldUniforms.SunCascadeForwardPad.xyz;

    float LocalU = (((float(DispatchThreadID.x) + 0.5) / float(Res)) * 2.0 - 1.0) * HalfSpan;
    float LocalV = (1.0 - ((float(DispatchThreadID.y) + 0.5) / float(Res)) * 2.0) * HalfSpan;
    float3 RayOrig = Center + LightRight * LocalU + LightUp * LocalV - LightFwd * DepthExtent;

    SolarShadowDepthBuffer[OutOffset + DispatchThreadID.y * Res + DispatchThreadID.x] =
        TraceSceneShadowDepthClosest(RayOrig, LightFwd, 0.0, DepthExtent * 2.0 + 4.0);
}

//------------------------------------------------------------------------------------------------------------------------
//                  EVENT-DRIVEN GLOBAL DISTANCE FIELD BAKE & 2-BOUNCE RADIOSITY PYRAMID KERNELS
//------------------------------------------------------------------------------------------------------------------------

float4 PointToFourBoxesDistSq(float3 P, uint EntryIndex)
{
    float4 DX = max(max(SceneBvhEntries[EntryIndex].BranchBoundsMinX - P.xxxx, P.xxxx - SceneBvhEntries[EntryIndex].BranchBoundsMaxX), float4(0.0));
    float4 DY = max(max(SceneBvhEntries[EntryIndex].BranchBoundsMinY - P.yyyy, P.yyyy - SceneBvhEntries[EntryIndex].BranchBoundsMaxY), float4(0.0));
    float4 DZ = max(max(SceneBvhEntries[EntryIndex].BranchBoundsMinZ - P.zzzz, P.zzzz - SceneBvhEntries[EntryIndex].BranchBoundsMaxZ), float4(0.0));
    return DX * DX + DY * DY + DZ * DZ;
}

float3 ClosestPointOnTriangleBary(float3 P, float3 A, float3 AB, float3 AC, out float3 OutBary)
{
    float3 AP = P - A;
    float  D1 = dot(AB, AP);
    float  D2 = dot(AC, AP);
    if (D1 <= 0.0 && D2 <= 0.0) { OutBary = float3(1.0, 0.0, 0.0); return A; }

    float3 B  = A + AB;
    float3 BP = P - B;
    float  D3 = dot(AB, BP);
    float  D4 = dot(AC, BP);
    if (D3 >= 0.0 && D4 <= D3) { OutBary = float3(0.0, 1.0, 0.0); return B; }

    float VC = D1 * D4 - D3 * D2;
    if (VC <= 0.0 && D1 >= 0.0 && D3 <= 0.0)
    {
        float V = D1 / max(1.0e-10, D1 - D3);
        OutBary = float3(1.0 - V, V, 0.0);
        return A + AB * V;
    }

    float3 C  = A + AC;
    float3 CP = P - C;
    float  D5 = dot(AB, CP);
    float  D6 = dot(AC, CP);
    if (D6 >= 0.0 && D5 <= D6) { OutBary = float3(0.0, 0.0, 1.0); return C; }

    float VB = D5 * D2 - D1 * D6;
    if (VB <= 0.0 && D2 >= 0.0 && D6 <= 0.0)
    {
        float W = D2 / max(1.0e-10, D2 - D6);
        OutBary = float3(1.0 - W, 0.0, W);
        return A + AC * W;
    }

    float VA = D3 * D6 - D5 * D4;
    if (VA <= 0.0 && (D4 - D3) >= 0.0 && (D5 - D6) >= 0.0)
    {
        float W  = (D4 - D3) / max(1.0e-10, (D4 - D3) + (D5 - D6));
        OutBary  = float3(0.0, 1.0 - W, W);
        return B + (C - B) * W;
    }

    float Denom = 1.0 / max(1.0e-10, VA + VB + VC);
    float V     = VB * Denom;
    float W     = VC * Denom;
    OutBary     = float3(1.0 - V - W, V, W);
    return A + AB * V + AC * W;
}

void QueryActiveToroidalSlab(out uint3 OutSlabMin, out uint3 OutSlabMax)
{
    if (WorldUniforms.GlobalDistanceSlabBounds.w != 0u)
    {
        uint3 Packed = WorldUniforms.GlobalDistanceSlabBounds.xyz;
        OutSlabMin   = Packed & InstanceSlotMask16;
        OutSlabMax   = min(uint3(GdfGridRes), Packed >> InstanceActiveBitShift);
    }
    else
    {
        OutSlabMin = uint3(0u);
        OutSlabMax = uint3(GdfGridRes);
    }
}

[shader("compute")]
[numthreads(4, 4, 4)]
void GlobalDistanceBakeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint3 SlabMin = uint3(0u), SlabMax = uint3(GdfGridRes);
    QueryActiveToroidalSlab(SlabMin, SlabMax);
    uint3 LogicalCoord = SlabMin + DispatchThreadID;
    if (any(LogicalCoord >= SlabMax))
    {
        return;
    }

    uint   CascadeIdx = min(1u, WorldUniforms.GlobalDistanceBakeControl.y);
    float4 CenterSpan = (CascadeIdx == 0u)
        ? WorldUniforms.GlobalDistanceFineCenterSpan
        : WorldUniforms.GlobalDistanceCoarseCenterSpan;
    int3   MinCell    = (CascadeIdx == 0u)
        ? WorldUniforms.GlobalDistanceFineToroidalCell.xyz
        : WorldUniforms.GlobalDistanceCoarseToroidalCell.xyz;
    float  HalfSpan   = max(0.25, CenterSpan.w);
    float  VoxSize    = (2.0 * HalfSpan) / float(GdfGridRes);
    int3   WorldCell  = MinCell + int3(LogicalCoord);
    float3 VoxelPos   = (float3(WorldCell) + 0.5) * VoxSize;
    uint3  PhysCoord  = WrapGdfToroidalCoord(WorldCell);

    uint   LinearIdx         = PhysCoord.z * (GdfGridRes * GdfGridRes) + PhysCoord.y * GdfGridRes + PhysCoord.x;
    uint   LocalSdfInstCount = (WorldUniforms.GlobalDistanceBakeControl.w >> InstanceActiveBitShift) & InstanceSlotMask16;
    float  MaxDist           = VoxSize * UdfTruncationVoxelMultiple;
    float  SignedFieldDist   = MaxDist;
    float  SurfaceAbsDist    = MaxDist;
    float3 BestNormal        = float3(0.0, 0.0, 1.0);
    uint   BestMat           = 0u;
    bool   FoundSurface      = false;

    if (LocalSdfInstCount > 0u)
    {
        float BestVolumeDist  = MaxDist;
        float BestAbsDist     = MaxDist;
        float SurfaceBandDist = VoxSize * SurfaceBandVoxelScale;

        [loop]
        for (uint InstIdx = 0u; InstIdx < LocalSdfInstCount; ++InstIdx)
        {
            GpuDynamicLocalSdfInstance144 Inst = DynamicLocalSdfInstanceBuffer[InstIdx];
            uint PackedBits = Inst.ResolutionOffset.w;
            if ((PackedBits >> InstanceActiveBitShift) == 0u)
            {
                continue;
            }

            bool AnalyticGroundSlab = (PackedBits & InstanceGroundSlabBit) != 0u;
            if (AnalyticGroundSlab)
            {
                // Analytic horizontal ground slabs are evaluated exactly via QueryGlobalDistanceAnalyticGroundZ()
                // in AO, shadows, and cone tracing; excluding them from RadiosityMip0..3 eliminates all
                // floor-mip dilation self-reflection / Cascade-0 square artifacts in Lit and Debug 11 Specular.
                continue;
            }

            float3 LocalP = float3(
                dot(Inst.WorldToLocalRow0.xyz, VoxelPos) + Inst.WorldToLocalRow0.w,
                dot(Inst.WorldToLocalRow1.xyz, VoxelPos) + Inst.WorldToLocalRow1.w,
                dot(Inst.WorldToLocalRow2.xyz, VoxelPos) + Inst.WorldToLocalRow2.w);

            float  MinWorldScale = max(MinimumBoxHalfExtentMeters, Inst.LocalToWorldNormRow0.w);
            float3 ClampedLocal  = clamp(LocalP, Inst.LocalMinPad.xyz, Inst.LocalMaxPad.xyz);
            float  BoxLowerWorld = length(LocalP - ClampedLocal) * MinWorldScale;
            float  SafeVolBound  = max(BestVolumeDist, 0.0);
            float  CullBound     = AnalyticGroundSlab
                ? SurfaceBandDist
                : ((CascadeIdx == 0u) ? max(SafeVolBound, min(BestAbsDist, SurfaceBandDist)) : SafeVolBound);
            if (BoxLowerWorld > CullBound + MinimumBoxHalfExtentMeters)
            {
                continue;
            }

            uint  ShapeCode = (Inst.ResolutionOffset.y >> InstanceActiveBitShift) & InstanceSlotMask16;
            uint3 Res       = uint3(
                Inst.ResolutionOffset.x & InstanceSlotMask16,
                (Inst.ResolutionOffset.x >> InstanceActiveBitShift) & InstanceSlotMask16,
                Inst.ResolutionOffset.y & InstanceSlotMask16);

            float LocalD = EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP);
            float WorldD = LocalD * MinWorldScale;
            float AbsD   = abs(WorldD);

            // Preserve TRUE SIGNED DISTANCE (WorldD < 0 inside closed geometry, > 0 outside)
            // Eliminates the unsigned |d| V-kink, diagonal zebra gradient stripes, and blunted shadow leaks!
            if (!AnalyticGroundSlab)
            {
                BestVolumeDist = min(BestVolumeDist, WorldD);
            }

            if (!FoundSurface || AbsD < BestAbsDist)
            {
                BestAbsDist  = AbsD;
                BestMat      = PackedBits & InstanceSlotMask16;
                FoundSurface = true;

                if (CascadeIdx == 0u && AbsD <= SurfaceBandDist)
                {
                    float StepEps = (ShapeCode == 0u)
                        ? max(1.0e-3, max(Inst.LocalMinPad.w, max(Inst.LocalMaxPad.w, Inst.LocalToWorldNormRow1.w)) * 0.85)
                        : 0.008;
                    float Dx = EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP + float3(StepEps, 0.0, 0.0))
                             - EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP - float3(StepEps, 0.0, 0.0));
                    float Dy = EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP + float3(0.0, StepEps, 0.0))
                             - EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP - float3(0.0, StepEps, 0.0));
                    float Dz = EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP + float3(0.0, 0.0, StepEps))
                             - EvaluateInstanceLocalSdf(Inst, ShapeCode, Res, LocalP - float3(0.0, 0.0, StepEps));
                    float3 LocalGrad = float3(Dx, Dy, Dz);
                    float3 WorldGrad = float3(
                        dot(Inst.LocalToWorldNormRow0.xyz, LocalGrad),
                        dot(Inst.LocalToWorldNormRow1.xyz, LocalGrad),
                        dot(Inst.LocalToWorldNormRow2.xyz, LocalGrad));
                    float GradLenSq = dot(WorldGrad, WorldGrad);
                    BestNormal = (GradLenSq > 1.0e-12) ? (WorldGrad * rsqrt(GradLenSq)) : float3(0.0, 0.0, 1.0);
                }
            }
        }

        SignedFieldDist = clamp(BestVolumeDist, -MaxDist, MaxDist);
        SurfaceAbsDist  = BestAbsDist;
    }
    else
    {
        uint  EntryCount = uint(WorldUniforms.SkyRadianceBvhCount.w + 0.5);
        float BestDistSq = MaxDist * MaxDist;
        float BestAbsCos = -1.0;

        if (EntryCount > 0u)
        {
            uint Stack[32];
            int  StackTop = 0;
            Stack[0]      = 0u;

            while (StackTop >= 0)
            {
                uint CurIdx = Stack[StackTop--];
                if (CurIdx >= EntryCount) continue;

                float4 BoxDSq = PointToFourBoxesDistSq(VoxelPos, CurIdx);
                uint4  Refs   = SceneBvhEntries[CurIdx].BranchReference;
                uint4  Cnts   = SceneBvhEntries[CurIdx].BranchPrimitiveCount;

                uint4 Order = uint4(0u, 1u, 2u, 3u);
                if (BoxDSq[Order.x] < BoxDSq[Order.y]) { uint Tmp = Order.x; Order.x = Order.y; Order.y = Tmp; }
                if (BoxDSq[Order.z] < BoxDSq[Order.w]) { uint Tmp = Order.z; Order.z = Order.w; Order.w = Tmp; }
                if (BoxDSq[Order.x] < BoxDSq[Order.z]) { uint Tmp = Order.x; Order.x = Order.z; Order.z = Tmp; }
                if (BoxDSq[Order.y] < BoxDSq[Order.w]) { uint Tmp = Order.y; Order.y = Order.w; Order.w = Tmp; }
                if (BoxDSq[Order.y] < BoxDSq[Order.z]) { uint Tmp = Order.y; Order.y = Order.z; Order.z = Tmp; }

                for (int LaneIdx = 0; LaneIdx < 4; ++LaneIdx)
                {
                    uint Lane = Order[LaneIdx];
                    if (BoxDSq[Lane] > BestDistSq + 1.0e-5) continue;

                    uint Ref = Refs[Lane];
                    uint Cnt = Cnts[Lane];
                    if (Ref == 0xFFFFFFFFu) continue;

                    uint GatePlusOne = Cnt >> 4u;
                    if (GatePlusOne != 0u && !QueryClusterBitActive(GatePlusOne - 1u)) continue;

                    uint TriCnt = Cnt & 0xFu;
                    if (TriCnt > 0u)
                    {
                        uint Start = Ref & 0x7FFFFFFFu;
                        for (uint P = 0u; P < TriCnt; ++P)
                        {
                            uint   TriIdx = Start + P;
                            float3 Bary   = float3(1.0, 0.0, 0.0);
                            float3 Corner = SceneTriangles[TriIdx].Corner0Pad.xyz;
                            float3 Edge01 = SceneTriangles[TriIdx].Edge01Pad.xyz;
                            float3 Edge02 = SceneTriangles[TriIdx].Edge02Pad.xyz;
                            float3 CloseP = ClosestPointOnTriangleBary(VoxelPos, Corner, Edge01, Edge02, Bary);
                            float3 Diff   = VoxelPos - CloseP;
                            float  DistSq = dot(Diff, Diff);
                            float  TieEps = max(1.0e-6, BestDistSq * 2.5e-4);
                            if (DistSq <= BestDistSq + TieEps)
                            {
                                float4 N2Slot  = SceneTriangles[TriIdx].Normal2Slot;
                                float3 SmoothN = normalize(
                                    SceneTriangles[TriIdx].Normal0Pad.xyz * Bary.x +
                                    SceneTriangles[TriIdx].Normal1Pad.xyz * Bary.y +
                                    N2Slot.xyz * Bary.z);
                                float  InvDist = rsqrt(max(1.0e-12, DistSq));
                                float  CosVal  = dot(Diff, SmoothN) * InvDist;
                                float  AbsCos  = abs(CosVal);
                                bool StrictlyCloser = !FoundSurface || (DistSq < BestDistSq - TieEps);
                                if (StrictlyCloser || AbsCos > BestAbsCos)
                                {
                                    BestAbsCos   = StrictlyCloser ? AbsCos : max(BestAbsCos, AbsCos);
                                    BestDistSq   = min(BestDistSq, DistSq);
                                    BestNormal   = SmoothN;
                                    BestMat      = UnpackTriangleMaterialSlot(N2Slot.w);
                                    FoundSurface = true;
                                }
                            }
                        }
                    }
                    else if (StackTop < 28)
                    {
                        Stack[++StackTop] = Ref;
                    }
                }
            }
        }

        SignedFieldDist = FoundSurface ? min(sqrt(BestDistSq), MaxDist) : MaxDist;
        SurfaceAbsDist  = abs(SignedFieldDist);
    }

    GdfBakeTargetImg3D[int3(PhysCoord)] = SignedFieldDist;

    if (CascadeIdx == 0u && ((PhysCoord.x | PhysCoord.y | PhysCoord.z) & 1u) == 0u)
    {
        uint3 RadPhys         = PhysCoord >> 1u;
        uint  RadLinearIdx    = RadPhys.z * (RadiosityGridRes * RadiosityGridRes) + RadPhys.y * RadiosityGridRes + RadPhys.x;
        float RadiometricBand = VoxSize * 2.0 * RadiometricSurfaceBandScale;
        float Opacity         = FoundSurface ? saturate(1.0 - SurfaceAbsDist / RadiometricBand) : 0.0;
        if (Opacity > 0.01)
        {
            uint PackedNrm = PackOctNormal32(BestNormal);
            uint OpacU16   = uint(clamp(Opacity * 65535.0 + 0.5, 0.0, 65535.0));
            uint PackedMat = (BestMat & 0xFFFFu) | (OpacU16 << 16u);
            GlobalSurfaceShellBuffer[RadLinearIdx] = uint2(PackedNrm, PackedMat);
        }
        else
        {
            GlobalSurfaceShellBuffer[RadLinearIdx] = uint2(0u, 0u);
        }
    }
}

void DownsampleRadiosityMipStep(uint3 Coord, uint DstMip)
{
    uint SrcRes = 64u, SrcOff = 0u, DstRes = 32u, DstOff = 0u;
    QueryRadiosityMipLayout(DstMip - 1u, SrcRes, SrcOff);
    QueryRadiosityMipLayout(DstMip, DstRes, DstOff);
    if (any(Coord >= uint3(DstRes))) return;

    uint3  BaseSrc   = Coord * 2u;
    int3   RadMin    = WorldUniforms.GlobalDistanceFineToroidalCell.xyz >> int3(1);
    float4 SumPrem   = float4(0.0);
    float  ActiveCnt = 0.0;
    for (uint DZ = 0u; DZ < 2u; ++DZ)
    {
        for (uint DY = 0u; DY < 2u; ++DY)
        {
            for (uint DX = 0u; DX < 2u; ++DX)
            {
                uint3  LogicalSrc = BaseSrc + uint3(DX, DY, DZ);
                uint3  P = (DstMip == 1u)
                    ? WrapRadiosityToroidalCoord(RadMin + int3(LogicalSrc))
                    : LogicalSrc;
                // For DstMip == 1: read Mip 0 3D texture; for DstMip == 2,3: C++ binds source mip view as mip 0 of RadiosityCoarseTex3D
                float4 V = (DstMip == 1u)
                    ? RadiosityMip0Tex3D.Load(int4(int3(P), 0))
                    : RadiosityCoarseTex3D.Load(int4(int3(P), 0));
                SumPrem += V;
                if (V.a > 0.02) ActiveCnt += 1.0;
            }
        }
    }

    // Planar wall shells occupy ~4 of 8 child octants when 2x2x2 downsampled: divide by planar footprint (4.0)
    // so thin walls preserve full radiosity density & opacity across coarser cone-trace mips!
    float4 OutPrem = float4(0.0);
    if (ActiveCnt > 0.0 && SumPrem.a > 1.0e-4)
    {
        float3 MeanColor = SumPrem.rgb / SumPrem.a;
        float  PlanarOcc = saturate(SumPrem.a * 0.25);
        OutPrem = float4(MeanColor * PlanarOcc, PlanarOcc);
    }

    RadiosityBakeDstImg3D[int3(Coord)] = OutPrem;
}

[shader("compute")]
[numthreads(4, 4, 4)]
void GlobalRadiosityBakeEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint BakePhase = WorldUniforms.GlobalDistanceBakeControl.x;

    // Phases 1..3 & 5..7: 2x2x2 Premultiplied Radiosity Pyramid Downsample
    if (BakePhase == 1u || BakePhase == 5u) { DownsampleRadiosityMipStep(DispatchThreadID, 1u); return; }
    if (BakePhase == 2u || BakePhase == 6u) { DownsampleRadiosityMipStep(DispatchThreadID, 2u); return; }
    if (BakePhase == 3u || BakePhase == 7u) { DownsampleRadiosityMipStep(DispatchThreadID, 3u); return; }

    uint3 SlabMin = uint3(0u), SlabMax = uint3(RadiosityGridRes);
    QueryActiveToroidalSlab(SlabMin, SlabMax);
    SlabMin = min(SlabMin, uint3(RadiosityGridRes));
    SlabMax = min(SlabMax, uint3(RadiosityGridRes));
    uint3 LogicalCoord = SlabMin + DispatchThreadID;
    if (any(LogicalCoord >= SlabMax))
    {
        return;
    }

    int3  RadMinCell  = WorldUniforms.GlobalDistanceFineToroidalCell.xyz >> int3(1);
    int3  RadCell     = RadMinCell + int3(LogicalCoord);
    uint3 PhysCoord   = WrapRadiosityToroidalCoord(RadCell);
    uint  LinearIdx   = PhysCoord.z * (RadiosityGridRes * RadiosityGridRes) + PhysCoord.y * RadiosityGridRes + PhysCoord.x;
    uint2 ShellMeta   = GlobalSurfaceShellBuffer[LinearIdx];
    float Opacity     = float((ShellMeta.y >> 16u) & 0xFFFFu) * (1.0 / 65535.0);
    if (Opacity <= 0.01)
    {
        if (BakePhase == 0u || BakePhase == 4u)
        {
            RadiosityBakeDstImg3D[int3(PhysCoord)] = float4(0.0);
        }
        return;
    }

    float4 CenterSpan = WorldUniforms.GlobalDistanceCascadeCenterSpan[0];
    float  HalfSpan   = max(0.25, CenterSpan.w);
    float  VoxSize    = (2.0 * HalfSpan) / float(RadiosityGridRes);
    float3 VoxelPos   = (float3(RadCell) + 0.5) * VoxSize;
    float  FieldDist  = GdfFineTex3D.Load(int4(int3(PhysCoord * 2u), 0));
    float  GroundZ    = QueryGlobalDistanceAnalyticGroundZ();
    if (GroundZ > ValidAnalyticGroundFloorZ)
    {
        FieldDist = min(FieldDist, VoxelPos.z - GroundZ);
    }
    float3 SurfN      = UnpackOctNormal32(ShellMeta.x);
    float3 SurfPos    = VoxelPos - SurfN * clamp(FieldDist, -VoxSize, VoxSize);

    uint MatCount = max(1u, WorldUniforms.LightGlassMaterialDebug.z);
    uint MatSlot  = min(ShellMeta.y & InstanceSlotMask16, MatCount - 1u);
    GpuWorldMaterial80 Mat = MaterialEntries[MatSlot];

    float3 DiffAlbedo = Mat.DiffuseAlbedoRoughness.xyz *
                        (1.0 - saturate(Mat.SpecParams.y)) *
                        (1.0 - saturate(Mat.CoatRoughnessOptics.y));

    if (BakePhase == 0u)
    {
        // Phase 0: Direct Sun + Area Quad LTC + .ies Photometric + Sky Hemisphere Fill + Material Blackbody Emission -> Mip 0
        float3 OutgoingRad = Mat.EmissiveRadiancePad.xyz;
        float3 SunDir      = WorldUniforms.SunDirConeTan.xyz;
        float3 SunIrr      = WorldUniforms.SolarIrradiancePad.xyz;
        float  SunVis      = SampleCascadedSunShadowFast(SurfPos, SurfN, SurfN, SunDir);
        if (SunVis > 1.0e-3)
        {
            float CloudTr = EvaluateSolarCloudTransmittanceGpu(SurfPos, SunDir);
            OutgoingRad += DiffAlbedo * (FrontierInvPi * max(0.0, dot(SurfN, SunDir)) * SunVis * CloudTr) * SunIrr;
        }

        // Subtle sky-hemisphere ambient + glossy metallic sky bounce so shadowed surfaces and
        // downward-facing/metallic geometry never bake as pitch-black (0, 0, 0, 1) voids in glossy cones.
        float  Metalness    = saturate(Mat.SpecParams.y);
        float  SpecRough    = clamp(Mat.SpecParams.x, 0.025, 1.0);
        float  UpHemisphere = saturate(SurfN.z * 0.5 + 0.5);
        float3 SkySampleDir = normalize(float3(SurfN.x, SurfN.y, max(0.15, SurfN.z)));
        float3 SkyAmbient   = EvaluateSkyDome(SkySampleDir);
        float3 SpecTint     = lerp(float3(0.04), Mat.DiffuseAlbedoRoughness.xyz, Metalness) * (1.0 - SpecRough * 0.65);
        OutgoingRad += (DiffAlbedo * (0.05 + 0.13 * UpHemisphere) + SpecTint * (0.08 + 0.20 * UpHemisphere)) * SkyAmbient;

        uint   LightCnt = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
        float3 SafePos  = SurfPos + SurfN * 0.015;
        for (uint L = 0u; L < LightCnt; ++L)
        {
            OutgoingRad += EvaluateAreaQuadLightGdfFast(WorldUniforms.AreaLights[L], SafePos, SurfN, SurfN, SurfN, Mat);
        }

        uint PackedPhotoCounts = WorldUniforms.DenoiseStepParams.z;
        uint PhotoProfileCount = PackedPhotoCounts >> 16u;
        uint PhotoLampCount    = PackedPhotoCounts & 0xFFFFu;
        if (PhotoProfileCount > 0u && PhotoLampCount > 0u)
        {
            for (uint PL = 0u; PL < PhotoLampCount; ++PL)
            {
                OutgoingRad += EvaluatePhotometricLampGpu(PhotometricLampEntries[PL], PhotoProfileCount, SafePos, SurfN, SurfN, Mat, true);
            }
        }

        // Inject active emissive mesh clusters into 2-bounce Radiosity Mip 0 using pure GDF cone penumbra
        uint EmClusterCnt = min(16u, WorldUniforms.GiPortalCounts.x);
        if (EmClusterCnt > 0u && dot(DiffAlbedo, float3(1.0)) > 1.0e-4)
        {
            for (uint EC = 0u; EC < EmClusterCnt; ++EC)
            {
                GpuEmissiveCluster64 Cl = EmissiveClusterBuffer[EC];
                float3 ToEm   = Cl.CenterRadius.xyz - SafePos;
                float  DistSq = dot(ToEm, ToEm);
                float  EffR   = max(0.06, Cl.MeanNormalSphere.w > 0.0 ? Cl.MeanNormalSphere.w : Cl.CenterRadius.w);
                if (DistSq <= EffR * EffR * 0.90 || DistSq > 256.0) continue;
                float  Dist   = sqrt(DistSq);
                float  NdotL  = dot(SurfN, ToEm / Dist);
                float  Band   = saturate((Dist * NdotL + EffR) / max(1.0e-4, 2.0 * EffR));
                if (Band <= 1.0e-3) continue;
                float  EmVis  = TraceGlobalDistanceEmissivePenumbra(SafePos, SurfN, Cl.CenterRadius.xyz, EffR, 20u, false);
                if (EmVis > 1.0e-3)
                {
                    float SolidF = (EffR * EffR) / max(DistSq, EffR * EffR * 1.08);
                    OutgoingRad += DiffAlbedo * Cl.MeanRadianceArea.xyz * (SolidF * Band * saturate(max(0.0, NdotL) + 0.12) * EmVis);
                }
            }
        }

        OutgoingRad = min(max(float3(0.0), OutgoingRad), float3(24.0));
        RadiosityBakeDstImg3D[int3(PhysCoord)] = float4(OutgoingRad * Opacity, Opacity);
        return;
    }

    if (BakePhase == 4u)
    {
        float4 PrevPrem = RadiosityMip0Tex3D.Load(int4(int3(PhysCoord), 0));
        if (dot(DiffAlbedo, float3(1.0)) <= 1.0e-4)
        {
            RadiosityBakeDstImg3D[int3(PhysCoord)] = PrevPrem;
            return;
        }
        // Phase 4: 2nd-Bounce Radiosity Gather (4 wide cosine cones sampling Mips 1..3)
        float3 TAxis, BAxis;
        ConstructOrthonormalBasis(SurfN, TAxis, BAxis);
        float  Vox0   = (2.0 * HalfSpan) / float(RadiosityGridRes);
        float3 StartP = SurfPos + SurfN * (Vox0 * 1.45);
        float3 Bounce1Irr = float3(0.0);
        [loop]
        for (uint ConeIdx = 0u; ConeIdx < 4u; ++ConeIdx)
        {
            float3 TangentDir = (ConeIdx == 0u) ? TAxis : ((ConeIdx == 1u) ? -TAxis : ((ConeIdx == 2u) ? BAxis : -BAxis));
            float3 ConeDir    = normalize(SurfN * 0.7071 + TangentDir * 0.7071);
            Bounce1Irr += 0.25 * TraceSingleRadiosityCone(SurfPos, SurfN, StartP, ConeDir, 0.72, 4u, 0.34, false);
        }

        float3 BaseRad  = (PrevPrem.a > 1.0e-4) ? (PrevPrem.rgb / PrevPrem.a) : float3(0.0);
        float3 TotalRad = min(BaseRad + DiffAlbedo * Bounce1Irr, float3(28.0));
        RadiosityBakeDstImg3D[int3(PhysCoord)] = float4(TotalRad * Opacity, Opacity);
    }
}

[shader("compute")]
[numthreads(8, 8, 1)]
void MotionBlurPostEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint Width  = uint(WorldUniforms.CameraUpWidth.w + 0.5);
    uint Height = uint(WorldUniforms.CameraForwardHeight.w + 0.5);
    if (DispatchThreadID.x >= Width || DispatchThreadID.y >= Height) return;

    uint   PixelIdx    = DispatchThreadID.y * Width + DispatchThreadID.x;
    float3 CenterColor = PongShadowAo[PixelIdx].xyz;

    float ShutterGain = max(0.0, WorldUniforms.MotionBlurParams0.y);
    if (WorldUniforms.MotionBlurParams0.x < 0.5 || ShutterGain <= 1.0e-4)
    {
        OutDisplayRgba8[PixelIdx] = PackLinearToSrgb8Rgba(CenterColor, DispatchThreadID.xy);
        return;
    }

    float2 ResF      = float2(float(Width), float(Height));
    float2 PixelUv   = (float2(DispatchThreadID.xy) + float2(0.5, 0.5)) / ResF;
    uint   Style     = uint(WorldUniforms.MotionBlurParams1.z + 0.5);
    float2 VelocityPx = float2(0.0, 0.0);

    float2 OverrideUv = WorldUniforms.MotionBlurParams1.xy;
    if (dot(OverrideUv, OverrideUv) > 1.0e-8)
    {
        VelocityPx = OverrideUv * ResF * ShutterGain;
    }
    else if (Style == 1u)
    {
        // Directional shutter smear
        float AngleRad = WorldUniforms.MotionBlurParams1.w;
        float2 DirUv   = float2(cos(AngleRad), sin(AngleRad)) * 0.045;
        VelocityPx     = DirUv * ResF * ShutterGain;
    }
    else if (Style == 2u)
    {
        // Radial zoom + spin velocity field
        float2 FromCenter = PixelUv - float2(0.5, 0.5);
        float  Spin       = WorldUniforms.MotionBlurParams1.w;
        float2 Tang       = float2(-FromCenter.y, FromCenter.x) * Spin;
        VelocityPx        = (FromCenter * 0.14 + Tang * 0.10) * ResF * ShutterGain;
    }
    else if (WorldUniforms.PrevCameraForwardValid.w > 0.5)
    {
        // CameraVelocity: exact per-pixel 3D world-space camera reprojection using GBufPosMask
        float4 HitPack = GBufPosMask[PixelIdx];
        float3 WorldP;
        if (HitPack.w > 0.5)
        {
            WorldP = HitPack.xyz;
        }
        else
        {
            float  NdcX   = PixelUv.x * 2.0 - 1.0;
            float  NdcY   = 1.0 - PixelUv.y * 2.0;
            float3 RayDir = normalize(
                WorldUniforms.CameraForwardHeight.xyz +
                WorldUniforms.CameraRightTanY.xyz * (NdcX * WorldUniforms.CameraOriginTanX.w) +
                WorldUniforms.CameraUpWidth.xyz   * (NdcY * WorldUniforms.CameraRightTanY.w));
            WorldP = WorldUniforms.CameraOriginTanX.xyz + RayDir * 1000.0;
        }

        float3 PrevRel  = WorldP - WorldUniforms.PrevCameraOriginTanX.xyz;
        float  PrevFwd  = dot(PrevRel, WorldUniforms.PrevCameraForwardValid.xyz);
        if (PrevFwd > 0.05)
        {
            float PrevRight = dot(PrevRel, WorldUniforms.PrevCameraRightTanY.xyz);
            float PrevUp    = dot(PrevRel, WorldUniforms.PrevCameraUpPad.xyz);
            float PrevTanX  = max(1.0e-3, WorldUniforms.PrevCameraOriginTanX.w);
            float PrevTanY  = max(1.0e-3, WorldUniforms.PrevCameraRightTanY.w);
            float PrevU     = 0.5 + 0.5 * (PrevRight / (PrevFwd * PrevTanX));
            float PrevV     = 0.5 - 0.5 * (PrevUp    / (PrevFwd * PrevTanY));
            VelocityPx      = (PixelUv - float2(PrevU, PrevV)) * ResF * ShutterGain;
        }
    }

    float MaxRadiusPx = clamp(WorldUniforms.MotionBlurParams0.w, 1.0, 48.0);
    float VelLenPx    = length(VelocityPx);
    if (VelLenPx < 0.35)
    {
        OutDisplayRgba8[PixelIdx] = PackLinearToSrgb8Rgba(CenterColor, DispatchThreadID.xy);
        return;
    }
    if (VelLenPx > MaxRadiusPx)
    {
        VelocityPx *= (MaxRadiusPx / VelLenPx);
    }

    int    BaseSamples = clamp(int(WorldUniforms.MotionBlurParams0.z + 0.5), 4, 32);
    int    Samples     = clamp(max(BaseSamples, int(ceil(VelLenPx)) + 2), 4, 32);
    float2 CenterPx    = float2(DispatchThreadID.xy);
    float3 AccumColor  = float3(0.0);
    float  AccumW      = 0.0;

    float InvSamples = 1.0 / float(Samples);

    [loop]
    for (int I = 0; I < Samples; ++I)
    {
        float  T       = (float(I) + 0.5) * InvSamples - 0.5;
        float  Weight  = 1.0 - 0.35 * abs(T * 2.0);
        float2 TapF    = clamp(CenterPx + VelocityPx * T, float2(0.0, 0.0), float2(float(Width - 1u), float(Height - 1u)));
        int2   P0      = int2(floor(TapF));
        int2   P1      = min(P0 + int2(1, 1), int2(int(Width) - 1, int(Height) - 1));
        float2 Fr      = TapF - float2(P0);

        float3 C00 = PongShadowAo[uint(P0.y) * Width + uint(P0.x)].xyz;
        float3 C10 = PongShadowAo[uint(P0.y) * Width + uint(P1.x)].xyz;
        float3 C01 = PongShadowAo[uint(P1.y) * Width + uint(P0.x)].xyz;
        float3 C11 = PongShadowAo[uint(P1.y) * Width + uint(P1.x)].xyz;
        float3 SampleCol = lerp(lerp(C00, C10, Fr.x), lerp(C01, C11, Fr.x), Fr.y);

        AccumColor += SampleCol * Weight;
        AccumW     += Weight;
    }

    float3 Blurred = (AccumW > 1.0e-5) ? (AccumColor / AccumW) : CenterColor;
    OutDisplayRgba8[PixelIdx] = PackLinearToSrgb8Rgba(Blurred, DispatchThreadID.xy);
}

//------------------------------------------------------------------------------------------------------------------------
//      GPU 2-BOUNCE SURFEL RADIOSITY SOLVE ENTRY (PASS 0 = DIRECT + STOKES EMISSIVES, PASS 1 = ALBEDO COLOR BLEED)
//------------------------------------------------------------------------------------------------------------------------

[shader("compute")]
[numthreads(64, 1, 1)]
void SurfelRadiositySolveEntry(uint3 DispatchThreadID : SV_DispatchThreadID)
{
    uint SurfelCount = min(128u, WorldUniforms.GiPortalCounts.z);
    uint SIdx        = DispatchThreadID.x;
    if (SIdx >= SurfelCount)
    {
        return;
    }

    uint Phase = WorldUniforms.SurfelStepControl.x;
    GpuSurfel96 Me = SurfelRadiosityBuffer[SIdx];
    float3 Pos     = Me.PositionRadius.xyz;
    float3 N       = normalize(Me.NormalArea.xyz);
    float3 Albedo  = Me.DiffuseAlbedoPad.xyz;

    if (Phase == 0u)
    {
        float3 DirectIrr = float3(0.0);

        // 1. Direct Solar Irradiance with exact 1-ray BVH4 visibility (works across World A, World B & far track!)
        float3 SunDir = WorldUniforms.SunDirConeTan.xyz;
        float3 SunIrr = WorldUniforms.SolarIrradiancePad.xyz;
        float  NdotS  = dot(N, SunDir);
        if (NdotS > 1.0e-4 && dot(SunIrr, float3(1.0)) > 1.0e-4)
        {
            float SunVis = TraceSceneAnyHit(Pos + N * 0.025, SunDir, 0.025, 120.0) ? 0.0 : 1.0;
            DirectIrr += SunIrr * (NdotS * SunVis);
        }

        // 2. Studio Polygonal LTC Quad Area Lights
        uint LightCnt = min(4u, WorldUniforms.LightGlassMaterialDebug.x);
        GpuWorldMaterial80 MatteMat;
        MatteMat.DiffuseAlbedoRoughness = float4(1.0, 1.0, 1.0, 1.0);
        MatteMat.SpecParams             = float4(0.95, 0.0, 1.5, 0.0);
        MatteMat.EdgeTintCoatWeight     = float4(0.0, 0.0, 0.0, 0.0);
        MatteMat.CoatRoughnessOptics    = float4(0.5, 0.0, 0.0, 0.0);
        MatteMat.EmissiveRadiancePad    = float4(0.0, 0.0, 0.0, 0.0);
        [loop]
        for (uint L = 0u; L < LightCnt; ++L)
        {
            DirectIrr += EvaluateAreaQuadLight(
                WorldUniforms.AreaLights[L], Pos + N * 0.02, N, N, N, MatteMat, SIdx * 1973u + L * 919u, 0.5) * FrontierPi;
        }

        // 3. ANSI/IESNA Photometric Point Luminaires
        uint PackedPhotoCounts = WorldUniforms.DenoiseStepParams.z;
        uint PhotoProfileCount = PackedPhotoCounts >> 16u;
        uint PhotoLampCount    = PackedPhotoCounts & 0xFFFFu;
        if (PhotoProfileCount > 0u && PhotoLampCount > 0u)
        {
            [loop]
            for (uint PL = 0u; PL < PhotoLampCount; ++PL)
            {
                DirectIrr += EvaluatePhotometricLampGpu(PhotometricLampEntries[PL], PhotoProfileCount, Pos + N * 0.02, N, N, MatteMat, false) * FrontierPi;
            }
        }

        // 4. Live Stokes / Spherical Emissive Luminaires (e.g. moving DynamicEmissiveOrb, headlights, emissive panels)
        if (WorldUniforms.GiPortalCounts.x > 0u)
        {
            DirectIrr += EvaluateStokesEmissiveDirectLighting(Pos + N * 0.02, N, N, N, MatteMat, uint2(SIdx & 63u, SIdx >> 6u), true);
        }

        // 5. Subtle hemisphere sky fill
        DirectIrr += EvaluateSkyDome(N) * (0.28 * FrontierPi);

        float3 Exitance = (Albedo * (1.0 / FrontierPi)) * DirectIrr + Me.EmissiveSelfPad.xyz;
        Me.DirectExitance = float4(min(Exitance, float3(28.0)), 1.0);
        Me.BounceExitance = float4(Me.DirectExitance.xyz, Me.BounceExitance.w);
        SurfelRadiosityBuffer[SIdx] = Me;
    }
    else
    {
        // Pass 1: Exact 2nd-Bounce Bunnell Surfel-to-Surfel Albedo Color-Bleed Integration
        float3 BounceIrr = float3(0.0);
        float3 OffsetP   = Pos + N * 0.035;

        [loop]
        for (uint J = 0u; J < SurfelCount; ++J)
        {
            if (J == SIdx) continue;
            GpuSurfel96 OtherSurfel = SurfelRadiosityBuffer[J];
            float3 OtherRad   = OtherSurfel.DirectExitance.xyz;
            if (dot(OtherRad, float3(1.0)) <= 1.0e-4) continue;

            float3 Delta  = OtherSurfel.PositionRadius.xyz - OffsetP;
            float  DistSq = dot(Delta, Delta);
            if (DistSq < 0.04 || DistSq > 160.0) continue;

            float  InvD   = rsqrt(DistSq);
            float3 Dir    = Delta * InvD;
            float  CosI   = dot(N, Dir);
            float  CosJ   = dot(OtherSurfel.NormalArea.xyz, -Dir);
            if (CosI <= 0.02 || CosJ <= 0.02) continue;

            float OtherArea = max(0.04, OtherSurfel.NormalArea.w);
            float FormF    = (CosI * CosJ * OtherArea) / (FrontierPi * DistSq + OtherArea * 1.15);

            float Vis = 1.0;
            if (DistSq > 0.45 && IsGlobalDistanceFieldReady())
            {
                float2 MidSdf = SampleGlobalDistanceVolumes(OffsetP + Delta * 0.5);
                Vis = saturate((MidSdf.x + 0.04) / max(0.18, MidSdf.y * 2.0));
            }
            BounceIrr += OtherRad * (FrontierPi * FormF * Vis);
        }

        float3 TotalExit = Me.DirectExitance.xyz + (Albedo * (1.0 / FrontierPi)) * min(BounceIrr, float3(14.0));
        Me.BounceExitance = float4(min(TotalExit, float3(32.0)), Me.BounceExitance.w);
        SurfelRadiosityBuffer[SIdx] = Me;
    }
}

