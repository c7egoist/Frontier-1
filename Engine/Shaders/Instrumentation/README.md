# 🧩 `Engine/Shaders/Instrumentation/`

> **TL;DR**: Zero-GI-coupling `.slang` shaders for instanced vertex-dilated SDF/MSDF vehicle instrumentation and post-world 3D cockpit/collimated-windshield surface projection (`2` shader files).

---

## Files

| File | Mechanism |
| :--- | :--- |
| `InstrumentPrimitiveRasterization.slang` | Expands `96 B` `InstrumentPrimitiveEntry` records via `SV_VulkanVertexID` (`0..3` quad strip) + `SV_VulkanInstanceID` and shades 12 analytical SDF & MSDF primitive categories in a single instanced draw per target |
| `CockpitSurfaceRasterization.slang` | Projects offscreen GPU render targets onto 3D diegetic LCD/OLED cockpit quads and a collimated virtual-image windshield combiner strictly after world/GI rendering |

## Verification

Compiled to Vulkan SPIR-V via `slangc` (`VertexEntry` / `FragmentEntry`) and validated pixel-for-pixel by `Exhibits/VehicleInstrumentationValidation.cpp`.
