# Frontier Surfel GI, Emissive Light-BVH ReSTIR-DI & Hi-Z GTAO Architecture Plan

## Core Engineering Directives
1. **No-Divergence**: Single unified pure-CWBVH8 geometry & shadow ray pipeline across all real-time rendering engines (`OpenPbrDirect`, `SurfelGi`, `RealTimeGiHighEnd`, and `PathTracerSceneFinalRender`). Zero runtime Signed Distance Fields (SDF), Global Distance Fields (GDF), sparse brick clipmaps, or 3D Radiosity grids.
2. **Quality-Without-Compromise**: Unbiased importance-sampled direct lighting from arbitrary curved emissive meshes (Conty-Kulla 2018 orientation-bounded Light-BVH + spatiotemporal ReSTIR-DI with Wyman 2021 Pairwise MIS), multi-bounce adaptive 3D Surfel GI with MSME temporal stability and `.Irradiance` persistence, and physically grounded Hi-Z GTAO + Bent Normals + Specular GI.
3. **Zero CPU/GPU Bottlenecks**: GPU-driven indirect culling & visibility buffer, flat cache-coherent 64 B Light-BVH nodes, 32 B ReSTIR-DI reservoirs, lock-free spatial hash surfel grid, and lazy pipeline creation.

## Why Hi-Z GTAO Instead of SDF AO
- Reuses the existing hardware VisBuffer Hi-Z depth pyramid (`HiZCopyMip0` + `HiZDownsample`) at zero extra geometry memory.
- Captures exact sub-centimeter mesh crevices, thin panels, and curved trim with screen-space horizon integration (Jimenez et al. 2016) + directional Bent Normals (`BentNormalOct`) that steer both sky/ambient specular occlusion and Surfel GI lobe lookup.
- Zero 3D voxel quantization artifacts, zero local-SDF baking cost, and zero dynamic-mesh staleness.

## 4-Phase Roadmap
- **Phase 0 — Pure BVH + Surfel GI Migration (Zero Runtime SDF/GDF/3D-Radiosity)**: Remove all runtime GDF/SDF/3D-Radiosity shaders, sequences, buffers, and UI controls; rename Engine 2 to `WorldRenderEngine::SurfelGi` with `SurfelGiQualityTier`; migrate Editor, AutoSpace, and Exhibits cleanly to pure CWBVH8 + SVGF.
- **Phase 1 — Unified Emissive Triangle Light-BVH + Unbiased ReSTIR-DI**: Conty-Kulla (2018) 8-bin SAOH orientation-bounded Light-BVH over up to 65,536 world-space emissive triangles; 32 B spatiotemporal ReSTIR-DI (`GenerateRestirDiInitialReservoir` + `RestirDiReuseEntry` with temporal + 7 golden-angle Poisson spatial neighbors & Wyman Pairwise MIS + 1 CWBVH8 `TraceSceneAnyHit` ray) shared across Engines 1, 2, 3, and Path Tracer NEE.
- **Phase 2 — Adaptive 3D Surfel GI + Spatial Hash + MSME + `.Irradiance` Baking**: Screen-space adaptive surfel spawning with projected pixel coverage, open-addressed 3D spatial hash table, multi-bounce CWBVH8 hemisphere gathering with Light-BVH NEE, MSME (Multi-Scale Mean Estimator) temporal variance tracking, tile-cooperative surfel resolve, and native `.Irradiance` baked surfel archive persistence.
- **Phase 3 — Hi-Z GTAO + Bent Normals + Specular GI**: Horizon-based GTAO over Hi-Z depth pyramid with directional bent normal reconstruction, horizon specular occlusion, and glossy CWBVH8 / Surfel specular GI with rough-lobe energy conservation.
