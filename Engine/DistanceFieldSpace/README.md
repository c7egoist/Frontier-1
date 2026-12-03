# Engine/DistanceFieldSpace — Offline/CAD Signed Distance Baking Primitives

This directory provides compact signed distance primitives retained strictly for offline/CAD geometry baking and serialization codecs (`CompiledSurfaceField`, `SolidArcFieldCompiler`, `SolidArcContainerCodec`, `GeometryCodec`).

**Runtime Rendering Invariant:** All real-time world render engines (`MatCap`, `OpenPbrDirect`, `SurfelGi`, `RealTimeGiHighEnd`, and `PathTracer*`) allocate **`0` bytes** of runtime SDF/GDF volumes and perform all lighting, shadows, and GI directly over CWBVH8 + Surfel GI + Hi-Z GTAO (`Engine/GeometricRaster/GlobalIllumination/SURFEL_GI_ARCHITECTURE_PLAN.md`).

## Units

- `LocalSignedDistanceVolume.{h,cpp}` — Per-asset compact `48^3` binary16 local signed distance volume used by offline CAD/SolidArc codecs.
- `CompiledSurfaceField.{h,cpp}` — Compiled implicit surface representation for SolidArc/CAD baking pipelines.
