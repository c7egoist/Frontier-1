#============================================================================================================================================
#                                                           CMAKELISTS.TXT
#============================================================================================================================================
# 🧩 Root ISO C++20 build configuration enforcing Editor, Development, and Shipping profiles across Windows, Linux, and Android.

cmake_minimum_required(VERSION 3.21)
project(Frontier LANGUAGES C CXX)

include(CTest)

#------------------------------------------------------------------------------------------------------------------------
#                                                LANGUAGE & PROFILE POLICY
#------------------------------------------------------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(FRONTIER_PROFILE "Editor" CACHE STRING "Active Frontier build profile (Editor, Development, Shipping)")
set_property(CACHE FRONTIER_PROFILE PROPERTY STRINGS Editor Development Shipping)

option(FRONTIER_ENABLE_EOS_SDK    "Compile the EOS Auth/Connect/P2P/Sessions adapter" OFF)
option(FRONTIER_ENABLE_PHOTON_SDK "Compile proprietary Photon Realtime C++ transport adapter instead of open-source stub" OFF)
set(FRONTIER_EOS_SDK_ROOT "" CACHE PATH "Authorized local EOS SDK root (SDK files are never vendored into Git)")
set(FRONTIER_PHOTON_SDK_ROOT "" CACHE PATH "Authorized local Photon Realtime Core package root (SDK files are never vendored into Git)")

if(FRONTIER_ENABLE_PHOTON_SDK)
    if(NOT FRONTIER_PHOTON_SDK_ROOT)
        message(FATAL_ERROR "FRONTIER_ENABLE_PHOTON_SDK=ON requires -DFRONTIER_PHOTON_SDK_ROOT=<directory containing RealtimeCore/>")
    endif()
    if(MSVC AND NOT CMAKE_MSVC_RUNTIME_LIBRARY)
        # Photon Realtime Core ships /MD variants but no /MDd package. Keep the
        # SDK and engine on the compatible DLL runtime unless the caller chose one.
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL" CACHE STRING "MSVC runtime for the Photon Realtime Core package")
    endif()
    find_package(RealtimeCore CONFIG REQUIRED
        PATHS "${FRONTIER_PHOTON_SDK_ROOT}"
        CMAKE_FIND_ROOT_PATH_BOTH)
    if(NOT TARGET RealtimeCore::Matchmaking)
        message(FATAL_ERROR "Photon Realtime Core package did not define RealtimeCore::Matchmaking")
    endif()
    message(STATUS "Photon Realtime Core enabled from local package: ${FRONTIER_PHOTON_SDK_ROOT}")
endif()

if(FRONTIER_ENABLE_EOS_SDK)
    if(NOT FRONTIER_EOS_SDK_ROOT)
        message(FATAL_ERROR "FRONTIER_ENABLE_EOS_SDK=ON requires -DFRONTIER_EOS_SDK_ROOT=<authorized EOS SDK directory>")
    endif()
    find_path(FRONTIER_EOS_INCLUDE_DIR eos_sdk.h
        HINTS "${FRONTIER_EOS_SDK_ROOT}/Include" "${FRONTIER_EOS_SDK_ROOT}/include"
        REQUIRED NO_DEFAULT_PATH)
    if(WIN32)
        if(CMAKE_GENERATOR_PLATFORM MATCHES "ARM64|arm64" OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
            set(FRONTIER_EOS_IMPORT_NAME EOSSDK-Win64-Shippingarm64.lib)
            set(FRONTIER_EOS_RUNTIME_NAME EOSSDK-Win64-Shippingarm64.dll)
        else()
            set(FRONTIER_EOS_IMPORT_NAME EOSSDK-Win64-Shipping.lib)
            set(FRONTIER_EOS_RUNTIME_NAME EOSSDK-Win64-Shipping.dll)
        endif()
        find_file(FRONTIER_EOS_IMPORT_LIBRARY "${FRONTIER_EOS_IMPORT_NAME}"
            HINTS "${FRONTIER_EOS_SDK_ROOT}/Lib" "${FRONTIER_EOS_SDK_ROOT}/Lib/Win64" "${FRONTIER_EOS_SDK_ROOT}/lib"
            REQUIRED NO_DEFAULT_PATH)
        find_file(FRONTIER_EOS_RUNTIME "${FRONTIER_EOS_RUNTIME_NAME}"
            HINTS "${FRONTIER_EOS_SDK_ROOT}/Bin" "${FRONTIER_EOS_SDK_ROOT}/Bin/Win64" "${FRONTIER_EOS_SDK_ROOT}/bin"
            REQUIRED NO_DEFAULT_PATH)
        add_library(FrontierEOSSDK SHARED IMPORTED GLOBAL)
        set_target_properties(FrontierEOSSDK PROPERTIES
            IMPORTED_IMPLIB "${FRONTIER_EOS_IMPORT_LIBRARY}"
            IMPORTED_LOCATION "${FRONTIER_EOS_RUNTIME}")
    elseif(APPLE)
        find_file(FRONTIER_EOS_RUNTIME libEOSSDK-Mac-Shipping.dylib
            HINTS "${FRONTIER_EOS_SDK_ROOT}/Bin" "${FRONTIER_EOS_SDK_ROOT}/Bin/Mac" "${FRONTIER_EOS_SDK_ROOT}/lib"
            REQUIRED NO_DEFAULT_PATH)
        add_library(FrontierEOSSDK SHARED IMPORTED GLOBAL)
        set_target_properties(FrontierEOSSDK PROPERTIES IMPORTED_LOCATION "${FRONTIER_EOS_RUNTIME}")
    elseif(ANDROID)
        message(FATAL_ERROR "The currently staged EOS flattened runtime set has no Android binary; provide a platform-matched EOS SDK package.")
    else()
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
            set(FRONTIER_EOS_RUNTIME_NAME libEOSSDK-LinuxArm64-Shipping.so)
        else()
            set(FRONTIER_EOS_RUNTIME_NAME libEOSSDK-Linux-Shipping.so)
        endif()
        find_file(FRONTIER_EOS_RUNTIME "${FRONTIER_EOS_RUNTIME_NAME}"
            HINTS "${FRONTIER_EOS_SDK_ROOT}/Bin" "${FRONTIER_EOS_SDK_ROOT}/Bin/Linux" "${FRONTIER_EOS_SDK_ROOT}/lib"
            REQUIRED NO_DEFAULT_PATH)
        add_library(FrontierEOSSDK SHARED IMPORTED GLOBAL)
        set_target_properties(FrontierEOSSDK PROPERTIES IMPORTED_LOCATION "${FRONTIER_EOS_RUNTIME}")
    endif()
    get_filename_component(FRONTIER_EOS_RUNTIME_DIR "${FRONTIER_EOS_RUNTIME}" DIRECTORY)
    list(APPEND CMAKE_BUILD_RPATH "${FRONTIER_EOS_RUNTIME_DIR}")
    message(STATUS "EOS SDK enabled from local package: ${FRONTIER_EOS_SDK_ROOT}")
endif()

function(frontier_stage_eos_runtime TargetName)
    if(FRONTIER_ENABLE_EOS_SDK AND WIN32)
        add_custom_command(TARGET ${TargetName} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:FrontierEOSSDK>" "$<TARGET_FILE_DIR:${TargetName}>"
            COMMENT "Staging EOSSDK-Win64-Shipping.dll beside ${TargetName}")
    endif()
endfunction()

if(FRONTIER_PROFILE STREQUAL "Editor")
    set(FRONTIER_PROFILE_EDITOR_DEF      1)
    set(FRONTIER_PROFILE_DEVELOPMENT_DEF 0)
    set(FRONTIER_PROFILE_SHIPPING_DEF    0)
elseif(FRONTIER_PROFILE STREQUAL "Development")
    set(FRONTIER_PROFILE_EDITOR_DEF      0)
    set(FRONTIER_PROFILE_DEVELOPMENT_DEF 1)
    set(FRONTIER_PROFILE_SHIPPING_DEF    0)
elseif(FRONTIER_PROFILE STREQUAL "Shipping")
    set(FRONTIER_PROFILE_EDITOR_DEF      0)
    set(FRONTIER_PROFILE_DEVELOPMENT_DEF 0)
    set(FRONTIER_PROFILE_SHIPPING_DEF    1)
else()
    message(FATAL_ERROR "Invalid FRONTIER_PROFILE='${FRONTIER_PROFILE}'. Choose Editor, Development, or Shipping.")
endif()

message(STATUS "Frontier active profile: ${FRONTIER_PROFILE}")

#------------------------------------------------------------------------------------------------------------------------
#                                          PINNED DEPENDENCY & PATCH VERIFICATION
#------------------------------------------------------------------------------------------------------------------------

find_package(Threads REQUIRED)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Automation/PrepareDependencies.py" --verify
    RESULT_VARIABLE FRONTIER_DEP_STATUS
)
if(NOT FRONTIER_DEP_STATUS EQUAL 0)
    message(FATAL_ERROR "Dependencies or ImGui patches unverified. Run: python3 Automation/PrepareDependencies.py")
endif()

#------------------------------------------------------------------------------------------------------------------------
#                                             COMPILER WARNING & PROFILE FLAGS
#------------------------------------------------------------------------------------------------------------------------

add_library(FrontierCompileSettings INTERFACE)
target_compile_features(FrontierCompileSettings INTERFACE cxx_std_20)
target_compile_definitions(FrontierCompileSettings INTERFACE
    FRONTIER_PROFILE_EDITOR=${FRONTIER_PROFILE_EDITOR_DEF}
    FRONTIER_PROFILE_DEVELOPMENT=${FRONTIER_PROFILE_DEVELOPMENT_DEF}
    FRONTIER_PROFILE_SHIPPING=${FRONTIER_PROFILE_SHIPPING_DEF}
)

if(MSVC)
    target_compile_definitions(FrontierCompileSettings INTERFACE
        _ENABLE_EXTENDED_ALIGNED_STORAGE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS
    )
    target_compile_options(FrontierCompileSettings INTERFACE /utf-8 /W4 /permissive- /bigobj)
    if(FRONTIER_PROFILE STREQUAL "Shipping")
        target_compile_options(FrontierCompileSettings INTERFACE $<$<NOT:$<CONFIG:Debug>>:/O2> /DNDEBUG)
    else()
        # Use /Z7 (embedded debug info per .obj) instead of /Zi so parallel Ninja builds never hit C1041 .pdb contention and sccache can cache objects.
        target_compile_options(FrontierCompileSettings INTERFACE $<$<NOT:$<CONFIG:Debug>>:/O2> /Z7)
    endif()
else()
    target_compile_options(FrontierCompileSettings INTERFACE -Wall -Wextra -Wpedantic)
    if(FRONTIER_PROFILE STREQUAL "Shipping")
        target_compile_options(FrontierCompileSettings INTERFACE -O3 -DNDEBUG)
    else()
        target_compile_options(FrontierCompileSettings INTERFACE -O2 -g)
    endif()
endif()

#------------------------------------------------------------------------------------------------------------------------
#                                     PATCHED IMGUI (EXCLUDED FROM SHIPPING RUNTIME)
#------------------------------------------------------------------------------------------------------------------------

if(FRONTIER_PROFILE STREQUAL "Editor" OR BUILD_TESTING)
    set(IMGUI_ROOT "${CMAKE_SOURCE_DIR}/ExternalPackages/imgui")
    if(NOT FRONTIER_PROFILE STREQUAL "Editor")
        add_library(FrontierImGui STATIC EXCLUDE_FROM_ALL
            "${IMGUI_ROOT}/imgui.cpp"
            "${IMGUI_ROOT}/imgui_draw.cpp"
            "${IMGUI_ROOT}/imgui_tables.cpp"
            "${IMGUI_ROOT}/imgui_widgets.cpp"
            "${IMGUI_ROOT}/backends/imgui_impl_vulkan.cpp"
        )
    else()
        add_library(FrontierImGui STATIC
            "${IMGUI_ROOT}/imgui.cpp"
            "${IMGUI_ROOT}/imgui_draw.cpp"
            "${IMGUI_ROOT}/imgui_tables.cpp"
            "${IMGUI_ROOT}/imgui_widgets.cpp"
            "${IMGUI_ROOT}/backends/imgui_impl_vulkan.cpp"
        )
    endif()
    target_include_directories(FrontierImGui PUBLIC
        "${IMGUI_ROOT}"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/vulkan-headers/include"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/volk")
    target_compile_definitions(FrontierImGui PRIVATE IMGUI_IMPL_VULKAN_USE_VOLK)
    target_compile_definitions(FrontierImGui PUBLIC "ImDrawIdx=unsigned int")
    if(NOT MSVC)
        target_compile_options(FrontierImGui PRIVATE -w)
    endif()
endif()

#------------------------------------------------------------------------------------------------------------------------
#                                         DESKTOP GLFW 3.4 WINDOWING (NON-ANDROID)
#------------------------------------------------------------------------------------------------------------------------

if(NOT ANDROID)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

    if(UNIX AND NOT APPLE)
        include(CheckIncludeFile)
        check_include_file("X11/Xlib.h" FRONTIER_HAS_X11_HEADERS)
        check_include_file("wayland-client.h" FRONTIER_HAS_WAYLAND_HEADERS)
        find_program(FRONTIER_WAYLAND_SCANNER NAMES wayland-scanner)

        if(FRONTIER_HAS_X11_HEADERS)
            set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
        else()
            set(GLFW_BUILD_X11 OFF CACHE BOOL "" FORCE)
        endif()

        if(FRONTIER_HAS_WAYLAND_HEADERS AND FRONTIER_WAYLAND_SCANNER)
            set(GLFW_BUILD_WAYLAND ON CACHE BOOL "" FORCE)
        else()
            set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
        endif()
    endif()

    add_subdirectory(ExternalPackages/glfw EXCLUDE_FROM_ALL)
endif()

#------------------------------------------------------------------------------------------------------------------------
#                                    PINNED ZSTD DECOMPRESSION (SOLIDARC .BLEND IMPORT)
#------------------------------------------------------------------------------------------------------------------------

set(ZSTD_ROOT "${CMAKE_SOURCE_DIR}/ExternalPackages/zstd")
if(NOT EXISTS "${ZSTD_ROOT}/lib/zstd.h")
    message(FATAL_ERROR "Pinned zstd not found at ${ZSTD_ROOT}. Run: python3 Automation/PrepareDependencies.py")
endif()

add_library(FrontierZstdDecompress STATIC
    "${ZSTD_ROOT}/lib/common/debug.c"
    "${ZSTD_ROOT}/lib/common/entropy_common.c"
    "${ZSTD_ROOT}/lib/common/error_private.c"
    "${ZSTD_ROOT}/lib/common/fse_decompress.c"
    "${ZSTD_ROOT}/lib/common/pool.c"
    "${ZSTD_ROOT}/lib/common/threading.c"
    "${ZSTD_ROOT}/lib/common/xxhash.c"
    "${ZSTD_ROOT}/lib/common/zstd_common.c"
    "${ZSTD_ROOT}/lib/compress/fse_compress.c"
    "${ZSTD_ROOT}/lib/compress/hist.c"
    "${ZSTD_ROOT}/lib/compress/huf_compress.c"
    "${ZSTD_ROOT}/lib/compress/zstd_compress.c"
    "${ZSTD_ROOT}/lib/compress/zstd_compress_literals.c"
    "${ZSTD_ROOT}/lib/compress/zstd_compress_sequences.c"
    "${ZSTD_ROOT}/lib/compress/zstd_compress_superblock.c"
    "${ZSTD_ROOT}/lib/compress/zstd_double_fast.c"
    "${ZSTD_ROOT}/lib/compress/zstd_fast.c"
    "${ZSTD_ROOT}/lib/compress/zstd_lazy.c"
    "${ZSTD_ROOT}/lib/compress/zstd_ldm.c"
    "${ZSTD_ROOT}/lib/compress/zstd_opt.c"
    "${ZSTD_ROOT}/lib/compress/zstd_preSplit.c"
    "${ZSTD_ROOT}/lib/decompress/huf_decompress.c"
    "${ZSTD_ROOT}/lib/decompress/zstd_ddict.c"
    "${ZSTD_ROOT}/lib/decompress/zstd_decompress.c"
    "${ZSTD_ROOT}/lib/decompress/zstd_decompress_block.c"
)
target_include_directories(FrontierZstdDecompress PUBLIC "${ZSTD_ROOT}/lib" "${ZSTD_ROOT}/lib/common" "${ZSTD_ROOT}/lib/compress")
target_compile_definitions(FrontierZstdDecompress PRIVATE ZSTD_DISABLE_ASM=1)
set_target_properties(FrontierZstdDecompress PROPERTIES POSITION_INDEPENDENT_CODE ON)

#------------------------------------------------------------------------------------------------------------------------
#                                               ENGINE RUNTIME LIBRARY
#------------------------------------------------------------------------------------------------------------------------

set(FRONTIER_UI_COMPONENT_SOURCES
    Engine/Components/PixelSpace.cpp
    Engine/Components/RetainedCanvasCache.cpp
    Engine/Components/VectorIcons/VectorIconRepository.cpp
    Engine/Components/VectorIcons/EditorIconAtlas.cpp
    Engine/Components/Appearance/ThemeRepository.cpp
    Engine/Components/Appearance/TypographyRepository.cpp
    Engine/Components/Motion/SpringIntegrator.cpp
    Engine/Components/Notch/PanelExpansionTab.cpp
    Engine/Components/Controls/ControlAppearance.cpp
    Engine/Components/Controls/ControlTooltip.cpp
    Engine/Components/Controls/ScalarSlider.cpp
    Engine/Components/Controls/ColourRampEditor.cpp
    Engine/Components/Controls/ColourSwatchPicker.cpp
    Engine/Components/Controls/SimulationPlaybackControls.cpp
    Engine/Components/Controls/SimulationTimeRuler.cpp
    Engine/Components/Controls/SimulationTimelineFooter.cpp
    Engine/Components/Controls/ExecutionModeStrip.cpp
    Engine/Components/Controls/ScalarCurveEditor.cpp
    Engine/Components/Diagnostics/DiagnosticInfographicCanvas.cpp
    Engine/Components/Diagnostics/DiagnosticsOverlay.cpp
    Engine/Components/Diagnostics/LogStreamDrawer.cpp
    Engine/Components/Controls/ExclusiveSelector.cpp
    Engine/Components/Controls/CapsuleButton.cpp
    Engine/Components/Controls/ConstraintTilePicker.cpp
    Engine/Components/Controls/Vector3CapsuleInput.cpp
    Engine/Components/Controls/ThemePreviewTile.cpp
    Engine/Components/Controls/SmoothScrollView.cpp
    Engine/Components/Controls/DropdownSelector.cpp
    Engine/Components/Controls/TextInputField.cpp
    Engine/Components/Controls/ConfirmationDialogue.cpp
    Engine/Components/Controls/NotificationSequence.cpp
    Engine/Components/Controls/InspectorSectionPrimitives.cpp
    Engine/Components/Controls/PolarDirectionDial.cpp
    Engine/Components/Docking/WorkspaceTabStrip.cpp
    Engine/Components/Docking/WorkspaceDockContainer.cpp
    Engine/Components/Panes/WorkspaceAppearance.cpp
    Engine/Components/Panes/ExecutionSequencePane.cpp
    Engine/Components/Panes/OutlinerPanel.cpp
    Engine/Components/Panes/InspectorPanel.cpp
    Engine/Components/Panes/BotanicalInspectorSection.cpp
    Engine/Components/Panes/ViewportPanel.cpp
    Engine/Components/Panes/ViewportProjectionPane.cpp
    Engine/Components/Panes/DeterministicPathTracerPane.cpp
    Engine/Components/ControlCentre/ControlCentrePanel.cpp
    Engine/Components/ContentBrowser/ColourSwatchBrowserView.cpp
    Engine/Components/ContentBrowser/ThumbnailSheetRepository.cpp
    Engine/Components/ContentBrowser/ContentBrowserPanel.cpp
    Engine/Workspaces/ComponentEditor/ComponentWorkspaceSession.cpp
    Engine/Workspaces/ComponentEditor/ComponentTreePanel.cpp
    Engine/Workspaces/ComponentEditor/ComponentContentTray.cpp
    Engine/Workspaces/ComponentEditor/ComponentViewportHost.cpp
    Engine/Workspaces/ComponentEditor/ComponentDrawerPanel.cpp
    Engine/Workspaces/ComponentEditor/ComponentDetailsPanel.cpp
    Engine/Workspaces/ComponentEditor/ComponentWorkspaceHost.cpp
    Engine/Workspaces/UV/UVOutlinerPanel.cpp
    Engine/Workspaces/UV/UVInspectorPanel.cpp
    Engine/Workspaces/UV/UVViewportInteractor.cpp
    Engine/Workspaces/UV/UVViewportHost.cpp
    Engine/Workspaces/UV/UVWorkspaceHost.cpp
    Engine/Workspaces/Material/MaterialPreviewRenderer.cpp
    Engine/Workspaces/Material/MaterialWorkspaceSession.cpp
    Engine/Workspaces/Material/MaterialViewportHost.cpp
    Engine/Workspaces/Material/MaterialOutlinerPane.cpp
    Engine/Workspaces/Material/MaterialInspectorPane.cpp
    Engine/Workspaces/Material/MaterialWorkspaceHost.cpp
    Engine/Workspaces/Fracture/FractureViewportRenderer.cpp
    Engine/Workspaces/Fracture/FractureWorkspaceSession.cpp
    Engine/Workspaces/Fracture/FractureOutlinerPanel.cpp
    Engine/Workspaces/Fracture/FractureViewportHost.cpp
    Engine/Workspaces/Fracture/FractureInspectorPanel.cpp
    Engine/Workspaces/Fracture/FractureWorkspaceHost.cpp
    Engine/Workspaces/Simulation/SimulationWorkspaceSession.cpp
    Engine/Workspaces/Simulation/SimulationOutlinerPane.cpp
    Engine/Workspaces/Simulation/SimulationInspectorPane.cpp
    Engine/Workspaces/Simulation/SimulationTimelinePane.cpp
    Engine/Workspaces/Simulation/SimulationDrawerPane.cpp
    Engine/Workspaces/Simulation/SimulationWorkspaceHost.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherIcons.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherStyleSheet.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherOutliner.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherProjectBrowser.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherOptions.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherNavigation.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherFileDialog.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherScript.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherOperationInput.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherInterface.cpp
    Engine/Workspaces/ParametricSketcher/Interface/SketcherWorkspaceHost.cpp
    Engine/Workspaces/Texturing/PatternStampLayerStackPane.cpp
    Engine/Workspaces/Texturing/PatternStampToolHeaderPane.cpp
    Engine/Workspaces/Texturing/PatternStampInspectorPane.cpp
    Engine/Workspaces/Texturing/VectorViewportInteractor.cpp
    Engine/Workspaces/Texturing/PatternStampWorkspaceHost.cpp
    Engine/Workspaces/Texturing/BakingTargetsPane.cpp
    Engine/Workspaces/Texturing/BakingViewportPane.cpp
    Engine/Workspaces/Texturing/BakingInspectorPane.cpp
    Engine/Workspaces/Texturing/BakingWorkspaceHost.cpp
    Engine/Workspaces/Texturing/TexturePaintLayerStackPane.cpp
    Engine/Workspaces/Texturing/TexturePaintViewportPane.cpp
    Engine/Workspaces/Texturing/TexturePaintInspectorPane.cpp
    Engine/Workspaces/Texturing/TexturePaintWorkspaceHost.cpp
    Engine/GeometricRaster/Rasterization/ImGuiOverlayRasterization.cpp
    Engine/GeometricRaster/Gizmo/WorldGizmoOverlayRasterization.cpp
    Engine/GeometricRaster/GlobalIllumination/ShowcaseGalleryScene.cpp
    Engine/GeometricRaster/GlobalIllumination/ApocalypticCityBuilder.cpp
    Engine/Input/ImGuiInputAdapter.cpp
    Engine/Configuration/InputSettings.cpp
    Engine/Configuration/ProjectSpaceRepository.cpp
    Engine/Configuration/ProjectGenerator.cpp
    Engine/Lifecycle/ProjectEditorSceneRegistry.cpp
    Engine/Lifecycle/WorkspaceLifecycle.cpp
    Engine/SimulationSpace/EditorSimulationAdapter.cpp
    Engine/SimulationSpace/WorldPhysicsExchange.cpp
)
if(NOT ANDROID)
    list(APPEND FRONTIER_UI_COMPONENT_SOURCES Engine/Lifecycle/DesktopWorkspaceLaunch.cpp)
endif()

#------------------------------------------------------------------------------------------------------------------------
#                                      SLANG -> SPIR-V SHADER COMPILATION PIPELINE
#------------------------------------------------------------------------------------------------------------------------

if(CMAKE_HOST_WIN32)
    set(FRONTIER_SLANGC_BIN "${CMAKE_SOURCE_DIR}/ExternalPackages/VulkanCompute/Slang/slangtorch/bin/slangc.exe")
    set(FRONTIER_SLANG_GLSLANG_LIB "${CMAKE_SOURCE_DIR}/ExternalPackages/VulkanCompute/Slang/slangtorch/bin/slang-glslang.dll")
else()
    set(FRONTIER_SLANGC_BIN "${CMAKE_SOURCE_DIR}/ExternalPackages/VulkanCompute/Slang/slangtorch/bin/slangc")
    set(FRONTIER_SLANG_GLSLANG_LIB "${CMAKE_SOURCE_DIR}/ExternalPackages/VulkanCompute/Slang/slangtorch/bin/libslang-glslang-2026.14.1.so")
endif()
if(NOT EXISTS "${FRONTIER_SLANGC_BIN}" OR NOT EXISTS "${FRONTIER_SLANG_GLSLANG_LIB}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Automation/PrepareShaderToolchain.py"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        RESULT_VARIABLE FRONTIER_SHADER_TOOLCHAIN_STATUS
    )
endif()
if(EXISTS "${FRONTIER_SLANG_GLSLANG_LIB}")
    set(FRONTIER_SLANG_SPIRV_OPT_FLAG "-O3")
else()
    set(FRONTIER_SLANG_SPIRV_OPT_FLAG "-O0")
    message(WARNING "[Frontier] slang-glslang (spirv-opt) missing next to slangc; falling back to -O0 SPIR-V.")
endif()

set(FRONTIER_COMPILED_SHADER_DIR "${CMAKE_BINARY_DIR}/CompiledShaders")
file(MAKE_DIRECTORY "${FRONTIER_COMPILED_SHADER_DIR}")
set(FRONTIER_SHADER_SRC_DIR "${CMAKE_SOURCE_DIR}/Engine/Shaders/GeometricRaster")
set(FRONTIER_SPV_OUTPUTS "")

function(frontier_compile_slang_shader SLANG_FILE ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${FRONTIER_SHADER_SRC_DIR}/${SLANG_FILE}"
            -I "${FRONTIER_SHADER_SRC_DIR}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/DistanceField"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            ${ARGN}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${FRONTIER_SHADER_SRC_DIR}/${SLANG_FILE}"
            "${FRONTIER_SHADER_SRC_DIR}/TinyBvh8Traversal.slang"
            "${FRONTIER_SHADER_SRC_DIR}/MatCapEvaluation.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/SkyViewTransmittanceCompute.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudNoise.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudDensity.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudTransport.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudAerialPerspective.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/VolumetricCloudCompute.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CelestialDiscStarCompute.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/LensFlareCompute.slang"
        COMMENT "[Slang] Compiling ${SLANG_FILE} (${SHADER_UNIT}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_slang_shader(SurfaceShading.slang           VertexEntry   vertex   SurfaceShading.vert.spv)
frontier_compile_slang_shader(SurfaceShading.slang           FragmentEntry fragment SurfaceShading.frag.spv)
frontier_compile_slang_shader(UVTileRasterization.slang      VertexEntry   vertex   UVTileRasterization.vert.spv)
frontier_compile_slang_shader(UVTileRasterization.slang      FragmentEntry fragment UVTileRasterization.frag.spv)
frontier_compile_slang_shader(GizmoRasterization.slang        VertexEntry   vertex   GizmoRasterization.vert.spv)
frontier_compile_slang_shader(GizmoRasterization.slang        FragmentEntry fragment GizmoRasterization.frag.spv)
frontier_compile_slang_shader(WorldViewportBlit.slang         VertexEntry   vertex   WorldViewportBlit.vert.spv)
frontier_compile_slang_shader(WorldViewportBlit.slang         FragmentEntry fragment WorldViewportBlit.frag.spv)
frontier_compile_slang_shader(ViewportSwapchainBlit.slang     VertexEntry   vertex   ViewportSwapchainBlit.vert.spv)
frontier_compile_slang_shader(ViewportSwapchainBlit.slang     FragmentEntry fragment ViewportSwapchainBlit.frag.spv)
frontier_compile_slang_shader(ImGuiOverlayRasterization.slang VertexEntry   vertex   ImGuiOverlayRasterization.vert.spv)
frontier_compile_slang_shader(ImGuiOverlayRasterization.slang FragmentEntry fragment ImGuiOverlayRasterization.frag.spv)
frontier_compile_slang_shader(SelectionMaskCompute.slang     ComputeEntry  compute  SelectionMaskCompute.comp.spv)
frontier_compile_slang_shader(ViewportPickReduction.slang    ComputeEntry  compute  ViewportPickReduction.comp.spv)
frontier_compile_slang_shader(UVDistortionInspection.slang   ComputeEntry  compute  UVDistortionInspection.comp.spv)
frontier_compile_slang_shader(StretchRelaxCompute.slang               ComputeEntry  compute  StretchRelaxCompute.comp.spv)
frontier_compile_slang_shader(ConcaveSkylineCompute.slang             ComputeEntry  compute  ConcaveSkylineCompute.comp.spv)
frontier_compile_slang_shader(CameraVisualEffects.slang               ComputeEntry  compute  CameraVisualEffects.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   ComputeEntry              compute  WorldViewportRadiometricCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   HighEndBvhComputeEntry    compute  WorldViewportHighEndCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   HighEndFastCwbvhEntry     compute  WorldViewportHighEndFastCompute.comp.spv -DFRONTIER_HIGHEND_CWBVH_ONLY=1)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   CloudComputeEntry         compute  WorldViewportCloudCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   HalfResIndirectEntry      compute  WorldViewportHalfResIndirectCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   HalfResHighEndGiEntry     compute  WorldViewportHalfResHighEndGiCompute.comp.spv -DFRONTIER_HIGHEND_CWBVH_ONLY=1)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   DenoiseCompositeEntry         compute  WorldViewportDenoiseCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   BackgroundSkyCompositeEntry   compute  WorldViewportBackgroundSkyCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   VolumetricMediaCompositeEntry compute  WorldViewportVolumetricMediaCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   ShadowCascadeComputeEntry compute  WorldViewportShadowCascadeCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   ViewportPathTraceEntry    compute  WorldViewportPathTraceCompute.comp.spv)
frontier_compile_slang_shader(WorldViewportRadiometricCompute.slang   MotionBlurPostEntry       compute  WorldViewportMotionBlurCompute.comp.spv)

function(frontier_compile_slang_shader_rtx SLANG_FILE ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${FRONTIER_SHADER_SRC_DIR}/${SLANG_FILE}"
            -I "${FRONTIER_SHADER_SRC_DIR}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/DistanceField"
            -target spirv
            -profile spirv_1_4
            -capability spvRayQueryKHR
            -DFRONTIER_USE_HW_RAY_QUERY=1
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            ${ARGN}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${FRONTIER_SHADER_SRC_DIR}/${SLANG_FILE}"
            "${FRONTIER_SHADER_SRC_DIR}/TinyBvh8Traversal.slang"
            "${FRONTIER_SHADER_SRC_DIR}/MatCapEvaluation.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/SkyViewTransmittanceCompute.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudNoise.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudDensity.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudTransport.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudAerialPerspective.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/VolumetricCloudCompute.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CelestialDiscStarCompute.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/LensFlareCompute.slang"
        COMMENT "[Slang RTX] Compiling ${SLANG_FILE} (${SHADER_UNIT}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang ComputeEntry            compute WorldViewportRadiometricCompute_RTX.comp.spv)
frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang HighEndBvhComputeEntry  compute WorldViewportHighEndCompute_RTX.comp.spv)
frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang HighEndFastCwbvhEntry   compute WorldViewportHighEndFastCompute_RTX.comp.spv -DFRONTIER_HIGHEND_CWBVH_ONLY=1)
frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang HalfResIndirectEntry    compute WorldViewportHalfResIndirectCompute_RTX.comp.spv)
frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang HalfResHighEndGiEntry   compute WorldViewportHalfResHighEndGiCompute_RTX.comp.spv -DFRONTIER_HIGHEND_CWBVH_ONLY=1)
frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang ShadowCascadeComputeEntry compute WorldViewportShadowCascadeCompute_RTX.comp.spv)
frontier_compile_slang_shader_rtx(WorldViewportRadiometricCompute.slang ViewportPathTraceEntry  compute WorldViewportPathTraceCompute_RTX.comp.spv)
frontier_compile_slang_shader(WorldPrimaryVisRaster.slang             PrimaryVisVertexEntry       vertex   WorldPrimaryVisRaster.vert.spv)
frontier_compile_slang_shader(WorldPrimaryVisRaster.slang             PrimaryVisFragmentEntry     fragment WorldPrimaryVisRaster.frag.spv)
frontier_compile_slang_shader(HiZPyramidBuild.slang                   HiZCopyMip0Entry            compute  HiZCopyMip0Compute.comp.spv)
frontier_compile_slang_shader(HiZPyramidBuild.slang                   HiZDownsampleEntry          compute  HiZDownsampleCompute.comp.spv)
frontier_compile_slang_shader(WorldClusterCullCompute.slang           ClusterCullPhase1Entry      compute  WorldClusterCullPhase1.comp.spv)
frontier_compile_slang_shader(WorldClusterCullCompute.slang           FinalizePhase2DispatchEntry compute  WorldClusterCullFinalize.comp.spv)
frontier_compile_slang_shader(WorldClusterCullCompute.slang           ClusterCullPhase2Entry      compute  WorldClusterCullPhase2.comp.spv)
frontier_compile_slang_shader(WorldClusterVisRaster.slang             ClusterVisVertexEntry       vertex   WorldClusterVisRaster.vert.spv)
frontier_compile_slang_shader(WorldClusterVisRaster.slang             ClusterVisFragmentEntry     fragment WorldClusterVisRaster.frag.spv)
frontier_compile_slang_shader(WorldInstanceTransformCompute.slang     TransformBvhNodesEntry    compute  WorldInstanceTransformBvh.comp.spv)
frontier_compile_slang_shader(WorldInstanceTransformCompute.slang     TransformTrianglesEntry   compute  WorldInstanceTransformTri.comp.spv)

set(FRONTIER_GENERATED_INCLUDE_DIR "${CMAKE_BINARY_DIR}/Generated")
file(MAKE_DIRECTORY "${FRONTIER_GENERATED_INCLUDE_DIR}")
set(FRONTIER_PLANETARY_CLOUD_GENERATED "${FRONTIER_GENERATED_INCLUDE_DIR}/PlanetaryCloudGenerated.hpp")
add_custom_command(
    OUTPUT "${FRONTIER_PLANETARY_CLOUD_GENERATED}"
    COMMAND "${FRONTIER_SLANGC_BIN}"
        "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudCompute.slang"
        -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere"
        -entry CloudCaptureEntry
        -target cpp
        -fp-mode precise
        -O2
        -o "${FRONTIER_PLANETARY_CLOUD_GENERATED}"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudNoise.slang"
        "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudDensity.slang"
        "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudTransport.slang"
        "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudAerialPerspective.slang"
        "${CMAKE_SOURCE_DIR}/Engine/Shaders/Atmosphere/CloudCompute.slang"
    COMMENT "[Slang->C++] Generating single-source PlanetaryCloudGenerated.hpp"
    VERBATIM
)
list(APPEND FRONTIER_SPV_OUTPUTS "${FRONTIER_PLANETARY_CLOUD_GENERATED}")

set(FRONTIER_MODULAR_SHADER_DIR "${CMAKE_SOURCE_DIR}/Engine/Shaders")

function(frontier_compile_modular_slang_shader DOMAIN_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    file(GLOB DOMAIN_SLANG_DEPS
        "${FRONTIER_MODULAR_SHADER_DIR}/MaterialSpace/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Visibility/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/DirectLighting/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/GlobalIllumination/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Atmosphere/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Colour/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Compute/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/DistanceField/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/SurfelGi/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/GeometricRaster/*.slang"
    )
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${FRONTIER_MODULAR_SHADER_DIR}/${DOMAIN_REL_PATH}"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/MaterialSpace"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Visibility"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/DirectLighting"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/GlobalIllumination"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Atmosphere"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Colour"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Compute"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/DistanceField"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/SurfelGi"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/GeometricRaster"
            -I "${FRONTIER_MODULAR_SHADER_DIR}"
            -I "${CMAKE_SOURCE_DIR}"
            -target spirv
            -profile spirv_1_3+spvGroupNonUniformArithmetic+spvInt64Atomics
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${FRONTIER_MODULAR_SHADER_DIR}/${DOMAIN_REL_PATH}"
            ${DOMAIN_SLANG_DEPS}
        COMMENT "[Slang] Compiling ${DOMAIN_REL_PATH} (${SHADER_UNIT}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_modular_slang_shader(MaterialSpace/BounceLayerSummary.slang                     BounceSummaryComputeEntry       compute  BounceLayerSummary.comp.spv)
frontier_compile_modular_slang_shader(Colour/ColourRampSampling.slang                            SampleColourRampLutComputeEntry compute  ColourRampSampling.comp.spv)
frontier_compile_modular_slang_shader(MaterialSpace/OpenPbrSurfaceScattering.slang               ComputeEntry                    compute  OpenPbrSurfaceScattering.comp.spv)
frontier_compile_modular_slang_shader(MaterialSpace/DynamicMaterialResolve.slang                 DynamicStudioPreviewCompute     compute  DynamicMaterialResolve.comp.spv)
frontier_compile_modular_slang_shader(GeometricRaster/FractureSurfaceResolve.slang               FractureVertexEntry             vertex   FractureSurfaceResolve.vert.spv)
frontier_compile_modular_slang_shader(GeometricRaster/FractureSurfaceResolve.slang               FractureFragmentEntry           fragment FractureSurfaceResolve.frag.spv)
frontier_compile_modular_slang_shader(Visibility/DepthPyramidDownsample.slang                    DepthPyramidComputeEntry        compute  DepthPyramidDownsample.comp.spv)
frontier_compile_modular_slang_shader(Visibility/ClusterVisibilityCull.slang                     ClusterCullComputeEntry         compute  ClusterVisibilityCull.comp.spv)
frontier_compile_modular_slang_shader(Visibility/HardwareVisibilityRasterization.slang           VisibilityVertexEntry           vertex   HardwareVisibilityRasterization.vert.spv)
frontier_compile_modular_slang_shader(Visibility/HardwareVisibilityRasterization.slang           VisibilityFragmentEntry         fragment HardwareVisibilityRasterization.frag.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelVisibilityGBuffer.slang                     ComputeEntry                    compute  SurfelVisibilityGBuffer.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelLodTransfer.slang                           ComputeEntry                    compute  SurfelLodTransfer.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelActiveCompact.slang                         ComputeEntry                    compute  SurfelActiveCompact.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelActiveFinalize.slang                        ComputeEntry                    compute  SurfelActiveFinalize.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelRadiosityCommit.slang                       ComputeEntry                    compute  SurfelRadiosityCommit.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelRadiosityIntegrate.slang                    ComputeEntry                    compute  SurfelRadiosityIntegrate.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelDirectLighting.slang                        ComputeEntry                    compute  SurfelDirectLighting.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelShadowTemporal.slang                        ComputeEntry                    compute  SurfelShadowTemporal.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelSvgfAtrous.slang                            ComputeEntry                    compute  SurfelSvgfAtrous.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelDepthPyramid.slang                          ComputeEntry                    compute  SurfelDepthPyramid.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelHiZGtao.slang                               ComputeEntry                    compute  SurfelHiZGtao.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelTileClassify.slang                          ClassifyEntry                   compute  SurfelTileClassify.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelTileFinalize.slang                          ComputeEntry                    compute  SurfelTileFinalize.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelGlossyReflections.slang                     ComputeEntry                    compute  SurfelGlossyReflections.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelSpecularDenoise.slang                       ComputeEntry                    compute  SurfelSpecularDenoise.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelGiMatteResolve.slang                        ComputeEntry                    compute  SurfelGiMatteResolve.comp.spv)
frontier_compile_modular_slang_shader(SurfelGi/SurfelGiSpecularResolve.slang                     ComputeEntry                    compute  SurfelGiSpecularResolve.comp.spv)

function(frontier_compile_modular_slang_shader_rtx DOMAIN_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    file(GLOB DOMAIN_SLANG_DEPS CONFIGURE_DEPENDS
        "${FRONTIER_MODULAR_SHADER_DIR}/MaterialSpace/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Visibility/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/DirectLighting/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/GlobalIllumination/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Atmosphere/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Colour/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/Compute/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/DistanceField/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/SurfelGi/*.slang"
        "${FRONTIER_MODULAR_SHADER_DIR}/GeometricRaster/*.slang"
    )
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${FRONTIER_MODULAR_SHADER_DIR}/${DOMAIN_REL_PATH}"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/MaterialSpace"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Visibility"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/DirectLighting"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/GlobalIllumination"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Atmosphere"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Colour"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/Compute"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/DistanceField"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/SurfelGi"
            -I "${FRONTIER_MODULAR_SHADER_DIR}/GeometricRaster"
            -I "${FRONTIER_MODULAR_SHADER_DIR}"
            -I "${CMAKE_SOURCE_DIR}"
            -target spirv
            -profile spirv_1_4+spvGroupNonUniformArithmetic+spvInt64Atomics
            -capability spvRayQueryKHR
            -DFRONTIER_USE_HW_RAY_QUERY=1
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${FRONTIER_MODULAR_SHADER_DIR}/${DOMAIN_REL_PATH}"
            ${DOMAIN_SLANG_DEPS}
        COMMENT "[Slang RTX] Compiling ${DOMAIN_REL_PATH} (${SHADER_UNIT}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_modular_slang_shader_rtx(SurfelGi/SurfelVisibilityGBuffer.slang  ComputeEntry compute SurfelVisibilityGBuffer_RTX.comp.spv)
frontier_compile_modular_slang_shader_rtx(SurfelGi/SurfelRadiosityIntegrate.slang ComputeEntry compute SurfelRadiosityIntegrate_RTX.comp.spv)
frontier_compile_modular_slang_shader_rtx(SurfelGi/SurfelDirectLighting.slang     ComputeEntry compute SurfelDirectLighting_RTX.comp.spv)
frontier_compile_modular_slang_shader_rtx(SurfelGi/SurfelGlossyReflections.slang  ComputeEntry compute SurfelGlossyReflections_RTX.comp.spv)
frontier_compile_modular_slang_shader_rtx(SurfelGi/SurfelGiSpecularResolve.slang  ComputeEntry compute SurfelGiSpecularResolve_RTX.comp.spv)
frontier_compile_modular_slang_shader(Visibility/MicroFaceSoftwareRasterization.slang            MicroFaceComputeEntry           compute  MicroFaceSoftwareRasterization.comp.spv)
frontier_compile_modular_slang_shader(Visibility/AnalyticBarycentricResolve.slang                AnalyticResolveComputeEntry     compute  AnalyticBarycentricResolve.comp.spv)
frontier_compile_modular_slang_shader(DirectLighting/SolarFrustumShadow.slang                    SolarShadowComputeEntry         compute  SolarFrustumShadow.comp.spv)
frontier_compile_modular_slang_shader(DirectLighting/PlaneAwareShadowFilter.slang                PlaneFilterComputeEntry         compute  PlaneAwareShadowFilter.comp.spv)
frontier_compile_modular_slang_shader(GlobalIllumination/SpecularGlassRaytrace.slang          SpecularRaytraceComputeEntry    compute  SpecularGlassRaytrace.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/SkyViewTransmittanceCompute.slang              TransmittanceLutComputeEntry    compute  TransmittanceLutCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/SkyViewTransmittanceCompute.slang              MultiScatterLutComputeEntry     compute  MultiScatterLutCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/SkyViewTransmittanceCompute.slang              ComputeEntry                    compute  SkyViewTransmittanceCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/VolumetricCloudCompute.slang                   ComputeEntry                    compute  VolumetricCloudCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/VolumetricFogCompute.slang                     ComputeEntry                    compute  VolumetricFogCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/CelestialDiscStarCompute.slang                 ComputeEntry                    compute  CelestialDiscStarCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/StellarTileCullCompute.slang                 ClearStellarTilesEntry          compute  StellarTileClearCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/StellarTileCullCompute.slang                 ProjectCullStellarTilesEntry    compute  StellarTileCullCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/LensFlareBakeCompute.slang                     ComputeEntry                    compute  LensFlareBakeCompute.comp.spv)
frontier_compile_modular_slang_shader(Atmosphere/LensFlareCompute.slang                         ComputeEntry                    compute  LensFlareCompute.comp.spv)
frontier_compile_modular_slang_shader(Baking/ThumbnailSpecimenCompute.slang                     ComputeEntry                    compute  ThumbnailSpecimenCompute.comp.spv)
frontier_compile_modular_slang_shader(Baking/MeshThumbnailPbrRaster.slang                       MeshThumbBackdropVertexEntry    vertex   MeshThumbnailPbrBackdrop.vert.spv)
frontier_compile_modular_slang_shader(Baking/MeshThumbnailPbrRaster.slang                       MeshThumbBackdropFragmentEntry  fragment MeshThumbnailPbrBackdrop.frag.spv)
frontier_compile_modular_slang_shader(Baking/MeshThumbnailPbrRaster.slang                       MeshThumbVertexEntry            vertex   MeshThumbnailPbrMesh.vert.spv)
frontier_compile_modular_slang_shader(Baking/MeshThumbnailPbrRaster.slang                       MeshThumbFragmentEntry          fragment MeshThumbnailPbrMesh.frag.spv)
frontier_compile_modular_slang_shader(GeometricRaster/InspectorPreviewCompute.slang             ComputeEntry                    compute  InspectorPreviewCompute.comp.spv)
frontier_compile_modular_slang_shader(DistanceField/EvaluateSolidArcFieldCompute.slang          EvaluateSolidArcFieldEntry      compute  EvaluateSolidArcFieldCompute.comp.spv)
frontier_compile_modular_slang_shader(Instrumentation/InstrumentPrimitiveRasterization.slang   VertexEntry                     vertex   InstrumentPrimitiveRasterization.vert.spv)
frontier_compile_modular_slang_shader(Instrumentation/InstrumentPrimitiveRasterization.slang   FragmentEntry                   fragment InstrumentPrimitiveRasterization.frag.spv)
frontier_compile_modular_slang_shader(Instrumentation/CockpitSurfaceRasterization.slang        VertexEntry                     vertex   CockpitSurfaceRasterization.vert.spv)
frontier_compile_modular_slang_shader(Instrumentation/CockpitSurfaceRasterization.slang        FragmentEntry                   fragment CockpitSurfaceRasterization.frag.spv)

function(frontier_compile_sketcher_slang_shader SLANG_FILE ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/Sketcher/${SLANG_FILE}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            -profile spirv_1_5
            -target spirv
            -emit-spirv-directly
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -I "${CMAKE_SOURCE_DIR}"
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            "${IN_SLANG}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Sketcher/SketcherProjection.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Sketcher/SketcherMatCapLookup.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Sketcher/SketcherCadStroke.slang"
        COMMENT "[Slang] Compiling Sketcher/${SLANG_FILE} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_sketcher_slang_shader(SketcherSurface.slang    SketcherSurfaceVertex          vertex   SketcherSurface.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherSurface.slang    SketcherSurfaceFragment        fragment SketcherSurface.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherEdge.slang       SketcherEdgeVertex             vertex   SketcherEdge.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherEdge.slang       SketcherEdgeFragment           fragment SketcherEdge.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherEdge.slang       SketcherEdgeOccludedFragment   fragment SketcherEdgeOccluded.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherEdge.slang       SketcherEdgeIdentityFragment   fragment SketcherEdgeIdentity.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherGrid.slang       SketcherGridVertex             vertex   SketcherGrid.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherGrid.slang       SketcherGridFragment           fragment SketcherGrid.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherImagePlane.slang SketcherImagePlaneVertex       vertex   SketcherImagePlane.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherImagePlane.slang SketcherImagePlaneFragment     fragment SketcherImagePlane.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherGizmo.slang            SketcherGizmoVertex            vertex   SketcherGizmo.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherGizmo.slang            SketcherGizmoFragment          fragment SketcherGizmo.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherReferenceSurface.slang SketcherReferenceSurfaceVertex   vertex   SketcherReferenceSurface.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherReferenceSurface.slang SketcherReferenceSurfaceFragment fragment SketcherReferenceSurface.frag.spv)
frontier_compile_sketcher_slang_shader(SketcherReferenceSurface.slang SketcherReferenceCreaseVertex    vertex   SketcherReferenceCrease.vert.spv)
frontier_compile_sketcher_slang_shader(SketcherReferenceSurface.slang SketcherReferenceCreaseFragment  fragment SketcherReferenceCrease.frag.spv)

function(frontier_compile_vector_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/Vector/${SLANG_REL_PATH}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/Vector"
            -I "${FRONTIER_SHADER_SRC_DIR}"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Vector/VectorSharedLayouts.slang"
        COMMENT "[Slang] Compiling Vector/${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_vector_slang_shader(VectorModifierExpand.slang    ComputeEntry  compute  VectorModifierExpand.comp.spv)
frontier_compile_vector_slang_shader(VectorStencilFill.slang       VertexEntry   vertex   VectorStencilFill.vert.spv)
frontier_compile_vector_slang_shader(VectorStencilFill.slang       FragmentEntry fragment VectorStencilFill.frag.spv)
frontier_compile_vector_slang_shader(VectorShapeCover.slang        VertexEntry       vertex   VectorShapeCover.vert.spv)
frontier_compile_vector_slang_shader(VectorShapeCover.slang        FragmentEntry     fragment VectorShapeCover.frag.spv)
frontier_compile_vector_slang_shader(VectorShapeCover.slang        StrokeVertexEntry   vertex   VectorStrokeCover.vert.spv)
frontier_compile_vector_slang_shader(VectorShapeCover.slang        StrokeFragmentEntry fragment VectorStrokeCover.frag.spv)
frontier_compile_vector_slang_shader(VectorLayerStackCompute.slang ComputeEntry  compute  VectorLayerStackCompute.comp.spv)
frontier_compile_vector_slang_shader(VectorPbrSurfaceCompute.slang ComputeEntry  compute  VectorPbrSurfaceCompute.comp.spv)
frontier_compile_vector_slang_shader(VectorGuideOverlay.slang      VertexEntry   vertex   VectorGuideOverlay.vert.spv)
frontier_compile_vector_slang_shader(VectorGuideOverlay.slang      FragmentEntry fragment VectorGuideOverlay.frag.spv)

function(frontier_compile_forcefield_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/${SLANG_REL_PATH}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields"
            -I "${FRONTIER_SHADER_SRC_DIR}"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceFieldNoise.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceModelEvaluation.slang"
        COMMENT "[Slang] Compiling ForceFields/${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_forcefield_slang_shader(ForceFieldOverlayRasterization.slang ForceGizmoVertexEntry    vertex   ForceFieldGizmoOverlay.vert.spv)
frontier_compile_forcefield_slang_shader(ForceFieldOverlayRasterization.slang ForceVectorVertexEntry   vertex   ForceFieldVectorOverlay.vert.spv)
frontier_compile_forcefield_slang_shader(ForceFieldOverlayRasterization.slang ForceOverlayFragmentEntry fragment ForceFieldOverlay.frag.spv)

function(frontier_compile_particlespace_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/ParticleSpace/${SLANG_REL_PATH}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/ParticleSpace"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceFieldNoise.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceModelEvaluation.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ParticleSpace/ParticleShapeAnchor.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ParticleSpace/ParticleShadingCommon.slang"
        COMMENT "[Slang] Compiling ParticleSpace/${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_particlespace_slang_shader(ParticleUpdateCompute.slang       ComputeEntry                compute  ParticleUpdateCompute.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleTrailUpdateCompute.slang  ComputeEntry                compute  ParticleTrailUpdateCompute.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpriteRasterization.slang ParticleSpriteVertexEntry   vertex   ParticleSpriteQuad.vert.spv)
frontier_compile_particlespace_slang_shader(ParticleSpriteRasterization.slang ParticleStreakVertexEntry   vertex   ParticleSpriteStreak.vert.spv)
frontier_compile_particlespace_slang_shader(ParticleSpriteRasterization.slang ParticleSpriteFragmentEntry fragment ParticleSprite.frag.spv)
frontier_compile_particlespace_slang_shader(ParticleRibbonRasterization.slang       ParticleRibbonVertexEntry         vertex   ParticleRibbon.vert.spv)
frontier_compile_particlespace_slang_shader(ParticleRibbonRasterization.slang       ParticleRibbonFragmentEntry       fragment ParticleRibbon.frag.spv)
frontier_compile_particlespace_slang_shader(ParticleCarrierSolidRasterization.slang ParticleCarrierSolidVertexEntry   vertex   ParticleCarrierSolid.vert.spv)
frontier_compile_particlespace_slang_shader(ParticleCarrierSolidRasterization.slang ParticleCarrierSolidFragmentEntry fragment ParticleCarrierSolid.frag.spv)
frontier_compile_particlespace_slang_shader(ParticleStrandRasterization.slang       ParticleStrandVertexEntry         vertex   ParticleStrand.vert.spv)
frontier_compile_particlespace_slang_shader(ParticleStrandRasterization.slang       ParticleStrandFragmentEntry       fragment ParticleStrand.frag.spv)
frontier_compile_particlespace_slang_shader(ParticleCollisionCompute.slang          ComputeEntry                      compute  ParticleCollisionCompute.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        ClearBucketsComputeEntry          compute  ParticleSpatialHashClear.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        CountCellsComputeEntry            compute  ParticleSpatialHashCount.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        PrefixSumLocalComputeEntry        compute  ParticleSpatialHashScanLocal.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        PrefixSumBlocksComputeEntry       compute  ParticleSpatialHashScanBlocks.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        PrefixSumAddBlocksComputeEntry    compute  ParticleSpatialHashScanAdd.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        ScatterIndicesComputeEntry        compute  ParticleSpatialHashScatter.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleSpatialHashCompute.slang        ResolveNeighborsComputeEntry      compute  ParticleSpatialHashResolve.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               PredictInertiaComputeEntry        compute  ParticleXpbdPredictInertia.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               ResetDualsComputeEntry            compute  ParticleXpbdResetDuals.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               SolveDistanceBatchComputeEntry    compute  ParticleXpbdSolveDistance.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               SolveSeamBatchComputeEntry        compute  ParticleXpbdSolveSeam.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               SolveFaceBatchComputeEntry        compute  ParticleXpbdSolveFace.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               SolveHingeBatchComputeEntry       compute  ParticleXpbdSolveHinge.comp.spv)
frontier_compile_particlespace_slang_shader(ParticleXpbdCompute.slang               FinalizeSubstepComputeEntry       compute  ParticleXpbdFinalizeSubstep.comp.spv)

function(frontier_compile_fluid_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/Fluid/${SLANG_REL_PATH}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/Fluid"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceFieldNoise.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceModelEvaluation.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Fluid/FluidVolumeAccess.slang"
        COMMENT "[Slang] Compiling Fluid/${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_fluid_slang_shader(FluidAdvectCompute.slang              ComputeEntry           compute FluidAdvectCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidMacCormackCompute.slang          ComputeEntry           compute FluidMacCormackCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidInjectCompute.slang              ComputeEntry           compute FluidInjectCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidForcesCompute.slang              ComputeEntry           compute FluidForcesCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidCurlVorticityCompute.slang       CurlComputeEntry       compute FluidCurlCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidCurlVorticityCompute.slang       VorticityComputeEntry  compute FluidVorticityCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidThermodynamicsCompute.slang      ComputeEntry           compute FluidThermodynamicsCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidDivergencePressureCompute.slang  DivergenceComputeEntry compute FluidDivergenceCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidDivergencePressureCompute.slang  PressureComputeEntry   compute FluidPressureCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidGradientShiftCompute.slang       GradientComputeEntry   compute FluidGradientCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidGradientShiftCompute.slang       ShiftComputeEntry      compute FluidShiftCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidGradientShiftCompute.slang       OccupancyComputeEntry  compute FluidOccupancyCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidVolumeRaymarch.slang             FullscreenVertexEntry  vertex   FluidVolumeRaymarch.vert.spv)
frontier_compile_fluid_slang_shader(FluidVolumeRaymarch.slang             FragmentEntry          fragment FluidVolumeRaymarch.frag.spv)
frontier_compile_fluid_slang_shader(SimulationPostOverlay.slang           FullscreenVertexEntry  vertex   SimulationPostOverlay.vert.spv)
frontier_compile_fluid_slang_shader(SimulationPostOverlay.slang           FragmentEntry          fragment SimulationPostOverlay.frag.spv)
frontier_compile_fluid_slang_shader(FluidTracerDebrisCompute.slang        TracerUpdateComputeEntry compute FluidTracerUpdateCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidTracerDebrisCompute.slang        DebrisUpdateComputeEntry compute FluidDebrisUpdateCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       VelocityVectorVertexEntry  vertex   FluidVelocityVector.vert.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       ScalarSliceVertexEntry     vertex   FluidScalarSlice.vert.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       ScalarSliceFragmentEntry   fragment FluidScalarSlice.frag.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       TracerRenderVertexEntry    vertex   FluidTracerRender.vert.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       DebrisRenderVertexEntry    vertex   FluidDebrisRender.vert.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       GizmoLineVertexEntry       vertex   FluidGizmoLine.vert.spv)
frontier_compile_fluid_slang_shader(FluidOverlayRasterization.slang       OverlayColourFragmentEntry fragment FluidOverlayColour.frag.spv)
frontier_compile_fluid_slang_shader(FluidSunTransmittanceCompute.slang    ResolveSunTransmittanceEntry compute FluidSunTransmittanceCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidVolumeMarchCompute.slang         MarchFluidVolumeEntry        compute FluidVolumeMarchCompute.comp.spv)
frontier_compile_fluid_slang_shader(FluidVolumeCompositeCompute.slang     CompositeFluidVolumeEntry    compute FluidVolumeCompositeCompute.comp.spv)

function(frontier_compile_deformable_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/Deformable/${SLANG_REL_PATH}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/Deformable"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceFieldNoise.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ForceFields/ForceModelEvaluation.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Deformable/DeformableLayouts.slang"
        COMMENT "[Slang] Compiling Deformable/${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_deformable_slang_shader(XpbdPredictIntegrate.slang         CsXpbdPredictIntegrate    compute  DeformableXpbdPredict.comp.spv)
frontier_compile_deformable_slang_shader(XpbdDistanceBatch.slang            CsXpbdDistanceBatch       compute  DeformableXpbdDistance.comp.spv)
frontier_compile_deformable_slang_shader(XpbdBendBatch.slang                CsXpbdBendBatch           compute  DeformableXpbdBend.comp.spv)
frontier_compile_deformable_slang_shader(NeoHookeanTetBatch.slang           CsNeoHookeanTetBatch      compute  DeformableNeoHookeanTet.comp.spv)
frontier_compile_deformable_slang_shader(DeformableContactUpdate.slang      CsDeformableContactUpdate compute  DeformableContactUpdate.comp.spv)
frontier_compile_deformable_slang_shader(VertexMotionAtlasBakeCompute.slang CsVertexMotionAtlasBake   compute  DeformableVatBake.comp.spv)
frontier_compile_deformable_slang_shader(CageSkinningVertex.slang           VsCageSkinning            vertex   DeformableCageSkinning.vert.spv)
frontier_compile_deformable_slang_shader(VertexMotionAtlasSampling.slang    VsVertexMotionAtlas       vertex   DeformableVatSampling.vert.spv)
frontier_compile_deformable_slang_shader(TireCarcassMaterial.slang          FsTireCarcassMaterial     fragment DeformableTireMaterial.frag.spv)

function(frontier_compile_baking_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME USE_HW_RAYQUERY)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/Baking/${SLANG_REL_PATH}")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    if(USE_HW_RAYQUERY)
        set(BAKE_SLANG_FLAGS
            -target spirv
            -profile spirv_1_4
            -capability spvRayQueryKHR
            "-DFRONTIER_USE_HW_RAY_QUERY=1"
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG})
    else()
        set(BAKE_SLANG_FLAGS
            -target spirv
            -profile spirv_1_3
            "-DFRONTIER_USE_HW_RAY_QUERY=0"
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG})
    endif()
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/Baking"
            -I "${FRONTIER_SHADER_SRC_DIR}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders/DirectLighting"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders"
            ${BAKE_SLANG_FLAGS}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/Baking/BakeShaderLayouts.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/DirectLighting/WideTreeRayQuery.slang"
        COMMENT "[Slang] Compiling Baking/${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_baking_slang_shader(BakeLowUvRasterization.slang    VertexEntry   vertex   BakeLowUvRasterization.vert.spv    FALSE)
frontier_compile_baking_slang_shader(BakeLowUvRasterization.slang    FragmentEntry fragment BakeLowUvRasterization.frag.spv    FALSE)
frontier_compile_baking_slang_shader(BakeSurfaceTransferCompute.slang ComputeEntry compute  BakeSurfaceTransferCompute_GTX.comp.spv FALSE)
frontier_compile_baking_slang_shader(BakeSurfaceTransferCompute.slang ComputeEntry compute  BakeSurfaceTransferCompute_RTX.comp.spv TRUE)
frontier_compile_baking_slang_shader(BakeChannelResolveCompute.slang ComputeEntry  compute  BakeChannelResolveCompute.comp.spv FALSE)
frontier_compile_baking_slang_shader(BakeDilationCompute.slang       ComputeEntry  compute  BakeDilationCompute.comp.spv       FALSE)
frontier_compile_baking_slang_shader(BakeVolumeSdfCompute.slang      ComputeEntry  compute  BakeVolumeSdfCompute_GTX.comp.spv  FALSE)
frontier_compile_baking_slang_shader(BakeVolumeSdfCompute.slang      ComputeEntry  compute  BakeVolumeSdfCompute_RTX.comp.spv  TRUE)
frontier_compile_baking_slang_shader(ExtractSdfSectionCompute.slang  ComputeEntry  compute  ExtractSdfSectionCompute.comp.spv  FALSE)
frontier_compile_baking_slang_shader(BakeViewportPreview.slang       VertexEntry   vertex   BakeViewportPreview.vert.spv       FALSE)
frontier_compile_baking_slang_shader(BakeViewportPreview.slang       FragmentEntry fragment BakeViewportPreview.frag.spv       FALSE)

function(frontier_compile_component_editor_slang_shader SLANG_STEM ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/ComponentEditor/${SLANG_STEM}.slang")
    set(OUT_SPV "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/ComponentEditor/ComponentEditorShared.slang"
        COMMENT "[Slang] Compiling ComponentEditor/${SLANG_STEM}.slang (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

foreach(CE_SHADER_STEM
    ComponentChannelInspection
    ComponentFieldHull
    ComponentLightVolume
    ComponentDotFloor
    ComponentConstraintVisual)
    frontier_compile_component_editor_slang_shader("${CE_SHADER_STEM}" "VertexMain"   "vertex"   "${CE_SHADER_STEM}.vert.spv")
    frontier_compile_component_editor_slang_shader("${CE_SHADER_STEM}" "FragmentMain" "fragment" "${CE_SHADER_STEM}.frag.spv")
endforeach()

function(frontier_compile_world_module_slang_shader SLANG_REL_PATH ENTRY_NAME SHADER_UNIT OUT_SPV_NAME)
    set(IN_SLANG "${CMAKE_SOURCE_DIR}/Engine/Shaders/${SLANG_REL_PATH}")
    set(OUT_SPV  "${FRONTIER_COMPILED_SHADER_DIR}/${OUT_SPV_NAME}")
    add_custom_command(
        OUTPUT "${OUT_SPV}"
        COMMAND "${FRONTIER_SLANGC_BIN}"
            "${IN_SLANG}"
            -I "${CMAKE_SOURCE_DIR}/Engine/Shaders"
            -I "${FRONTIER_SHADER_SRC_DIR}"
            -target spirv
            -profile spirv_1_3
            -emit-spirv-directly
            -fvk-use-entrypoint-name
            -matrix-layout-row-major
            ${FRONTIER_SLANG_SPIRV_OPT_FLAG}
            -entry "${ENTRY_NAME}"
            -stage "${SHADER_UNIT}"
            -o "${OUT_SPV}"
        DEPENDS
            "${IN_SLANG}"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/DirectLighting/WideTreeRayQuery.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/DirectLighting/UnifiedLightEvaluation.slang"
            "${CMAKE_SOURCE_DIR}/Engine/Shaders/GlobalIllumination/QuadratureSequence.slang"
        COMMENT "[Slang] Compiling ${SLANG_REL_PATH} (${SHADER_UNIT}:${ENTRY_NAME}) -> ${OUT_SPV_NAME}"
        VERBATIM
    )
    set(FRONTIER_SPV_OUTPUTS ${FRONTIER_SPV_OUTPUTS} "${OUT_SPV}" PARENT_SCOPE)
endfunction()

frontier_compile_world_module_slang_shader(DirectLighting/RefitWideBoundingTreeCompute.slang            ComputeEntry           compute  RefitWideBoundingTreeCompute.comp.spv)
frontier_compile_world_module_slang_shader(DirectLighting/BakeStaticLightClipmapCompute.slang           ComputeEntry           compute  BakeStaticLightClipmapCompute.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DeterministicRadianceIntegration.slang    IntegrateRadiance      compute  DeterministicRadianceIntegration.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DeterministicRadianceIntegration.slang    ReprojectHistory       compute  DeterministicHistoryReproject.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DeterministicRadianceIntegration.slang    ResolveSurfaceFeatures compute  DeterministicSurfaceFeatures.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DeterministicRadianceIntegration.slang    ExtractQuadrature      compute  DeterministicQuadratureExtract.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/VisibilityTriangleRasterization.slang     VertexEntry            vertex   VisibilityTriangleRasterization.vert.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/VisibilityTriangleRasterization.slang     FragmentEntry          fragment VisibilityTriangleRasterization.frag.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DisplayReconstructionFilter.slang         GatherEstimate         compute  DisplayReconstructionGather.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DisplayReconstructionFilter.slang         FilterAtrous           compute  DisplayReconstructionAtrous.comp.spv)
frontier_compile_world_module_slang_shader(GlobalIllumination/DisplayToneTransform.slang                ComputeEntry           compute  DisplayToneTransform.comp.spv)

add_custom_target(FrontierShaders DEPENDS ${FRONTIER_SPV_OUTPUTS})

set(FRONTIER_ENGINE_SOURCES
    Engine/Lifecycle/ThoughtLog.cpp
    Engine/Configuration/EngineConfiguration.cpp
    Engine/Configuration/WorkspaceConfiguration.cpp
    Engine/MaterialSpace/SurfaceMaterial.cpp
    Engine/MaterialSpace/CompactMaterialRegister.cpp
    Engine/MaterialSpace/MaterialSurfaceLayer/MaterialSurfaceLayer.cpp
    Engine/MaterialSpace/MaterialSurfaceLayer/BounceLayerSummary.cpp
    Engine/MaterialSpace/EnergyCompensation/DirectionalAlbedoIntegral.cpp
    Engine/MaterialSpace/EnergyCompensation/SheenCosineIntegral.cpp
    Engine/MaterialSpace/Baking/ProceduralChannelBaker.cpp
    Engine/MaterialSpace/Baking/MaterialSpecimenRasterizer.cpp
    Engine/GeometricRaster/Baking/GeometrySpecimenRasterizer.cpp
    Engine/MaterialSpace/Dynamic/DynamicParameterBlock.cpp
    Engine/MaterialSpace/Dynamic/DynamicMaterialRecipe.cpp
    Engine/MaterialSpace/Dynamic/DynamicMaterialCompiler.cpp
    Engine/MaterialSpace/Dynamic/DynamicMaterialRepository.cpp
    Engine/MaterialSpace/Dynamic/DynamicSurfaceResolver.cpp
    Engine/GeometricRaster/Visibility/DepthPyramidSequence.cpp
    Engine/GeometricRaster/Visibility/ClusterCullEncoder.cpp
    Engine/GeometricRaster/Visibility/VisibilityClusterRasterization.cpp
    Engine/GeometricRaster/Visibility/VisibilityMaterialResolve.cpp
    Engine/GeometricRaster/DirectLighting/SolarShadowSequence.cpp
    Engine/GeometricRaster/DirectLighting/LinearCosineLightIntegration.cpp
    Engine/GeometricRaster/DirectLighting/PhotometricLightTree.cpp
    Engine/GeometricRaster/DirectLighting/CubeGridPodAtlas.cpp
    Engine/GeometricRaster/DirectLighting/StaticToroidalLightClipmap.cpp
    Engine/GeometricRaster/DirectLighting/UnifiedLightHierarchy.cpp
    Engine/GeometricRaster/GlobalIllumination/SpecularReflectionSequence.cpp
    Engine/GeometricRaster/GlobalIllumination/StokesContourIrradianceSequence.cpp
    Engine/GeometricRaster/GlobalIllumination/SurfelRadiosityLatticeSequence.cpp
    Engine/GeometricRaster/GlobalIllumination/DeterministicPathTraceSequence.cpp
    Engine/GeometricRaster/GlobalIllumination/TieredWorldRenderSequence.cpp
    Engine/GeometricRaster/GlobalIllumination/VulkanWorldRenderSequence.cpp
    Engine/GeometricRaster/SurfelGi/SurfelLatticeSampler.cpp
    Engine/GeometricRaster/SurfelGi/SurfelLodHierarchy.cpp
    Engine/GeometricRaster/SurfelGi/ToroidalSurfelClipmap.cpp
    Engine/GeometricRaster/SurfelGi/UnifiedLuminairePacker.cpp
    Engine/GeometricRaster/SurfelGi/SurfelGiRenderPass.cpp
    Engine/GeometricRaster/Atmosphere/CelestialEphemerisSolver.cpp
    Engine/GeometricRaster/Atmosphere/AtmosphericWindSolver.cpp
    Engine/GeometricRaster/Atmosphere/AtmosphericSkySequence.cpp
    Engine/GeometricRaster/Atmosphere/LunarStarfieldSequence.cpp
    Engine/GeometricRaster/Atmosphere/VolumetricCloudSequence.cpp
    Engine/GeometricRaster/Atmosphere/VolumetricFogSequence.cpp
    Engine/GeometricRaster/Atmosphere/LensFlareSequence.cpp
    Engine/Components/Camera/CameraComponent.cpp
    Engine/Components/Camera/CameraLagComponent.cpp
    Engine/Components/Instrumentation/CenterConsoleHmiEncoder.cpp
    Engine/Components/Instrumentation/DashboardWidgetOverlayEncoder.cpp
    Engine/Components/Instrumentation/GraphicalInterfaceWidgets.cpp
    Engine/Components/Instrumentation/InstrumentClusterEncoder.cpp
    Engine/Components/Instrumentation/InstrumentPrimitiveBuffer.cpp
    Engine/Components/Instrumentation/InstrumentPrimitiveSoftwareRasterizer.cpp
    Engine/Components/Instrumentation/InstrumentSpringMotion.cpp
    Engine/Components/Instrumentation/ModularGaugeComponents.cpp
    Engine/Components/Instrumentation/ReusableClusterWidgets.cpp
    Engine/Components/Instrumentation/WindshieldOpticalHudEncoder.cpp
    Engine/GeometricRaster/Instrumentation/CockpitSurfaceRegister.cpp
    Engine/GeometricRaster/Instrumentation/VulkanInstrumentSurfaceRasterizer.cpp
    Engine/Components/Camera/VisualEffects/CameraOpticsEncoder.cpp
    Engine/GeometrySpace/Network/PolygonNetwork.cpp
    Engine/GeometrySpace/Network/GeometryInstance.cpp
    Engine/GeometrySpace/Network/FacePartitionRegister.cpp
    Engine/GeometrySpace/Primitives/AnalyticPrimitives.cpp
    Engine/GeometrySpace/Primitives/RevolutionSweepPrimitives.cpp
    Engine/GeometrySpace/Primitives/WatertightSewing.cpp
    Engine/GeometrySpace/Procedural/ProceduralGeometry.cpp
    Engine/GeometrySpace/Procedural/Botanical/BotanicalSpeciesSchema.cpp
    Engine/GeometrySpace/Procedural/Botanical/BotanicalThinLeafSdf.cpp
    Engine/GeometrySpace/Procedural/Botanical/BotanicalWeldedManifold.cpp
    Engine/GeometrySpace/Procedural/Botanical/BotanicalGenerator.cpp
    Engine/GeometrySpace/Procedural/Botanical/BotanicalWorldPartition.cpp
    Engine/GeometrySpace/Procedural/Botanical/BotanicalThumbnailBaker.cpp
    Engine/GeometrySpace/Analysis/CurvatureAnalysis.cpp
    Engine/GeometrySpace/Analysis/StretchMeasurement.cpp
    Engine/GeometrySpace/Selection/ComponentSelectionMask.cpp
    Engine/GeometrySpace/Selection/GeometrySelection.cpp
    Engine/GeometrySpace/Selection/IslandFloodSelection.cpp
    Engine/GeometrySpace/Fracture/FractureMaterialRepository.cpp
    Engine/GeometrySpace/Fracture/FastRuntimeFracture.cpp
    Engine/GeometrySpace/Fracture/EngineeringBakedFracture.cpp
    Engine/GeometrySpace/Fracture/ConvexPartitioning.cpp
    Engine/GeometrySpace/Deformation/TireSurfaceBuilder.cpp
    Engine/GeometrySpace/Deformation/TetrahedralCageEmbedder.cpp
    Engine/GeometrySpace/Deformation/SurfaceQuadCageEmbedder.cpp
    Engine/GeometrySpace/Deformation/VertexMotionAtlasBaker.cpp
    Engine/GeometrySpace/Deformation/VertexMotionAtlasGpuBaker.cpp
    Engine/GeometrySpace/Deformation/VertexMotionAtlasPlayer.cpp
    Engine/GeometrySpace/Deformation/VertexMotionAtlasExporter.cpp
    Engine/GeometrySpace/Deformation/PolygonNetworkDeformer.cpp
    Engine/GeometrySpace/Deformation/DeformableSurfaceBuilder.cpp
    Engine/GeometrySpace/Parametric/Arrangement/ArrangementAnalysis.cpp
    Engine/GeometrySpace/Parametric/Arrangement/JointSolver.cpp
    Engine/GeometrySpace/Parametric/Audit/EnclosedVolume.cpp
    Engine/GeometrySpace/Parametric/Audit/IntersectionAudit.cpp
    Engine/GeometrySpace/Parametric/Audit/ModelAudit.cpp
    Engine/GeometrySpace/Parametric/Audit/TessellationAudit.cpp
    Engine/GeometrySpace/Parametric/Blend/BlendRepository.cpp
    Engine/GeometrySpace/Parametric/Blend/EdgeBlend.cpp
    Engine/GeometrySpace/Parametric/Blend/FairPatch.cpp
    Engine/GeometrySpace/Parametric/Blend/RollingBallGeometry.cpp
    Engine/GeometrySpace/Parametric/Boolean/BooleanRepository.cpp
    Engine/GeometrySpace/Parametric/Boolean/GeneralFuse.cpp
    Engine/GeometrySpace/Parametric/Construction/BodyArrangement.cpp
    Engine/GeometrySpace/Parametric/Construction/BodyModifiers.cpp
    Engine/GeometrySpace/Parametric/Construction/BodyTransform.cpp
    Engine/GeometrySpace/Parametric/Construction/PrimitiveConstruction.cpp
    Engine/GeometrySpace/Parametric/Containment/FaceDomain.cpp
    Engine/GeometrySpace/Parametric/Containment/WindingNumber.cpp
    Engine/GeometrySpace/Parametric/Diagnostics/OperationTrace.cpp
    Engine/GeometrySpace/Parametric/Drawing/DrawingExport.cpp
    Engine/GeometrySpace/Parametric/Drawing/DrawingProjection.cpp
    Engine/GeometrySpace/Parametric/Drawing/DrawingSheet.cpp
    Engine/GeometrySpace/Parametric/Exchange/SolidArcFieldCompiler.cpp
    Engine/GeometrySpace/Parametric/Exchange/StepExchange.cpp
    Engine/GeometrySpace/Parametric/Exchange/StepReading.cpp
    Engine/GeometrySpace/Parametric/Exchange/StlExchange.cpp
    Engine/GeometrySpace/Parametric/Feature/BodyCut.cpp
    Engine/GeometrySpace/Parametric/Feature/FeatureRepository.cpp
    Engine/GeometrySpace/Parametric/Feature/FeatureTree.cpp
    Engine/GeometrySpace/Parametric/Feature/PathSweep.cpp
    Engine/GeometrySpace/Parametric/Feature/ProfileSweep.cpp
    Engine/GeometrySpace/Parametric/Feature/ReplayDigest.cpp
    Engine/GeometrySpace/Parametric/Feature/TopologicalNaming.cpp
    Engine/GeometrySpace/Parametric/Geometry/CurveGeometry.cpp
    Engine/GeometrySpace/Parametric/Geometry/NurbsCarrier.cpp
    Engine/GeometrySpace/Parametric/Geometry/ParallelCarrier.cpp
    Engine/GeometrySpace/Parametric/Geometry/ProjectedCurve.cpp
    Engine/GeometrySpace/Parametric/Geometry/RollingBallCarrier.cpp
    Engine/GeometrySpace/Parametric/Geometry/SurfaceGeometry.cpp
    Engine/GeometrySpace/Parametric/Inspection/BlendEncoding.cpp
    Engine/GeometrySpace/Parametric/Inspection/BooleanEncoding.cpp
    Engine/GeometrySpace/Parametric/Inspection/FaceOperationEncoding.cpp
    Engine/GeometrySpace/Parametric/Inspection/FeatureEncoding.cpp
    Engine/GeometrySpace/Parametric/Inspection/InspectionEncoding.cpp
    Engine/GeometrySpace/Parametric/Inspection/IntersectionRepository.cpp
    Engine/GeometrySpace/Parametric/Inspection/IntersectionEncoding.cpp
    Engine/GeometrySpace/Parametric/Inspection/SpecimenRepository.cpp
    Engine/GeometrySpace/Parametric/Inspection/TessellationEncoding.cpp
    Engine/GeometrySpace/Parametric/Intersection/BernsteinPolynomial.cpp
    Engine/GeometrySpace/Parametric/Intersection/CurveSurfaceIntersection.cpp
    Engine/GeometrySpace/Parametric/Intersection/ImplicitSurface.cpp
    Engine/GeometrySpace/Parametric/Intersection/IntersectionCurve.cpp
    Engine/GeometrySpace/Parametric/Intersection/IsoParameterCurve.cpp
    Engine/GeometrySpace/Parametric/Intersection/SurfaceIntersection.cpp
    Engine/GeometrySpace/Parametric/Local/FaceChange.cpp
    Engine/GeometrySpace/Parametric/Local/FaceOperationRepository.cpp
    Engine/GeometrySpace/Parametric/Local/FaceOperations.cpp
    Engine/GeometrySpace/Parametric/Local/RedundantConnectivity.cpp
    Engine/GeometrySpace/Parametric/Local/ConnectivityRebuild.cpp
    Engine/GeometrySpace/Parametric/Measurement/MassProperties.cpp
    Engine/GeometrySpace/Parametric/Measurement/MinimumDistance.cpp
    Engine/GeometrySpace/Parametric/Measurement/PlaneSection.cpp
    Engine/GeometrySpace/Parametric/Precision/ExactPredicates.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchRepository.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchConstraining.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchCorner.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchEditing.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchRailDeform.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchProfile.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchRegion.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchSection.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchSolver.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchSpline.cpp
    Engine/GeometrySpace/Parametric/Sketch/SketchTrim.cpp
    Engine/GeometrySpace/Parametric/Surfacing/CarrierApproximation.cpp
    Engine/GeometrySpace/Parametric/Surfacing/CurveFitting.cpp
    Engine/GeometrySpace/Parametric/Surfacing/CurveNetwork.cpp
    Engine/GeometrySpace/Parametric/Surfacing/LinearSystem.cpp
    Engine/GeometrySpace/Parametric/Surfacing/PanelJoining.cpp
    Engine/GeometrySpace/Parametric/Surfacing/SectionLoft.cpp
    Engine/GeometrySpace/Parametric/Surfacing/SurfaceAlgebra.cpp
    Engine/GeometrySpace/Parametric/Surfacing/SurfaceDistanceCurve.cpp
    Engine/GeometrySpace/Parametric/Tessellation/BodyTessellation.cpp
    Engine/GeometrySpace/Parametric/Tessellation/ChartTriangulation.cpp
    Engine/GeometrySpace/Parametric/Connectivity/EulerEdits.cpp
    Engine/GeometrySpace/Parametric/Connectivity/ModelPartition.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherCamera.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherGizmoSpace.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherOrbitCamera.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherPortableImage.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherRasterization.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherSnapping.cpp
    Engine/Workspaces/ParametricSketcher/Viewport/SketcherSurfaceTracing.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherBlendDecoder.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherCurveImport.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherDocument.cpp
    Engine/Workspaces/ParametricSketcher/Document/SolidArcProductionEquipment.cpp
    Engine/Workspaces/ParametricSketcher/Document/SolidArcModularComponent.cpp
    Engine/Workspaces/ParametricSketcher/Document/SolidArcArchitecturalProps.cpp
    Engine/Workspaces/ParametricSketcher/Document/SolidArcWorkshopProps.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherDocumentCodec.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherDrawingSheet.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherExchange.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherImagePlane.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherKnife.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherMatcap.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherMeasurement.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherReferenceSurface.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherScene.cpp
    Engine/Workspaces/ParametricSketcher/Document/SketcherSpecimen.cpp
    Engine/DistanceFieldSpace/CompiledSurfaceField.cpp
    Engine/DistanceFieldSpace/LocalSignedDistanceVolume.cpp
    Engine/Configuration/SystemHardwareProfile.cpp
    Engine/SpatialAcceleration/ClusterPyramid.cpp
    Engine/SpatialAcceleration/WideBoundingTree.cpp
    Engine/SpatialAcceleration/CompressedWideTree.cpp
    Engine/SpatialAcceleration/CompressedBvh8Accelerator.cpp
    Engine/SpatialAcceleration/SharedAccelerationBakeCache.cpp
    Engine/SpatialAcceleration/WorldHardwareRtAccelerator.cpp
    Engine/AudioSpace/AudioBusAccumulator.cpp
    Engine/AudioSpace/AudioExtension.cpp
    Engine/AudioSpace/AudioHardwareOutput.cpp
    Engine/AudioSpace/SpatialAcoustics.cpp
    Engine/AudioSpace/WaveformDecoder.cpp
    Engine/ColourSpace/TransferFunction.cpp
    Engine/ColourSpace/WhitePointAdaptation.cpp
    Engine/ColourSpace/ChromaticitySpace.cpp
    Engine/ColourSpace/SpectralDistribution.cpp
    Engine/ColourSpace/GamutCompression.cpp
    Engine/ColourSpace/ColourRampSampler.cpp
    Engine/ColourSpace/ColourPresetRepository.cpp
    Engine/ColourSpace/ColourAliasRepository.cpp
    Engine/ColourSpace/ColourDocument.cpp
    Engine/ColourSpace/ColourAssetRegister.cpp
    Engine/Interchange/ColourInterchange.cpp
    Engine/Interchange/GeometryInterchange.cpp
    Engine/Interchange/IndexedTriangleStreamInterchange.cpp
    Engine/GeometricRaster/Gizmo/TransformGizmo.cpp
    Engine/Components/Camera/ViewportProjection.cpp
    Engine/GeometricRaster/VulkanInterchange.cpp
    Engine/GeometricRaster/Compute/TimelineTransferRegister.cpp
    Engine/GeometricRaster/Compute/ComputeDispatchEncoder.cpp
    Engine/GeometricRaster/Picking/ViewportPickQuery.cpp
    Engine/GeometricRaster/UV/UVWorkspaceRasterizer.cpp
    Engine/GeometricRaster/Vector/VulkanVectorRenderMethod.cpp
    Engine/GeometricRaster/Vector/VectorCanvasRasterizer.cpp
    Engine/GeometricRaster/Baking/StudyGeometryBuilder.cpp
    Engine/GeometricRaster/Baking/BakingAccelerationStructure.cpp
    Engine/GeometricRaster/Baking/GpuTextureBaker.cpp
    Engine/GeometricRaster/Baking/GpuSdfBaker.cpp
    Engine/GeometricRaster/Baking/TextureBakerRasterizer.cpp
    Engine/GeometricRaster/ComponentEditor/ComponentGizmoGeometry.cpp
    Engine/GeometricRaster/ComponentEditor/ComponentViewportRenderer.cpp
    Engine/GeometricRaster/ComponentEditor/ComponentSpecimenBaker.cpp
    Engine/GeometricRaster/Rasterization/ViewportSwapchainPresenter.cpp
    Engine/Workspaces/Texturing/PatternStampStackSession.cpp
    Engine/Workspaces/Texturing/BakingWorkspaceSession.cpp
    Engine/Workspaces/Texturing/TexturePaintSession.cpp
    Engine/Input/InputExchange.cpp
    Engine/Input/InputExtension.cpp
    Engine/Lifecycle/ProjectExecutionPolicy.cpp
    Engine/Lifecycle/RuntimeLifecycle.cpp
    Engine/Lifecycle/RuntimeWorldHost.cpp
    Engine/Lifecycle/ProjectExecutionRunner.cpp
    Engine/SimulationSpace/Policies/GameplayRulePolicy.cpp
    Engine/SimulationSpace/Policies/DeterministicDrivingPolicy.cpp
    Engine/Workspaces/WorkspaceCapabilityRegister.cpp
    Engine/Windowing/PlatformWindowStub.cpp
    Engine/Threading/Tasks/TaskScheduler.cpp
    Engine/Threading/Threads/Audio/AudioThread.cpp
    Engine/Threading/Threads/Workspace/WorkspaceThread.cpp
    Engine/Codecs/AcousticCodec.cpp
    Engine/Codecs/SpaceContainerCodec.cpp
    Engine/Codecs/RevisionCodec.cpp
    Engine/Codecs/ProjectCodec.cpp
    Engine/Codecs/InputCodec.cpp
    Engine/Codecs/ColourCodec.cpp
    Engine/Codecs/GeometryCodec.cpp
    Engine/Codecs/SolidArcContainerCodec.cpp
    Engine/Codecs/FontCodec.cpp
    Engine/Codecs/UVCodec.cpp
    Engine/Codecs/ImageCodec.cpp
    Engine/Codecs/LosslessPngEncoder.cpp
    Engine/Codecs/TextureCodec.cpp
    Engine/Codecs/MaterialCodec.cpp
    Engine/Codecs/VectorCodec.cpp
    Engine/Codecs/NetworkCodec.cpp
    Engine/Codecs/ComponentSpaceCodec.cpp
    Engine/Codecs/PhotometricProfile.cpp
    Engine/Codecs/PhotometrySpaceCodec.cpp
    Engine/Codecs/VolumetricSpaceCodec.cpp
    Engine/Codecs/Simulation/ForceFieldCodec.cpp
    Engine/Codecs/Simulation/FluidGridCodec.cpp
    Engine/Codecs/Simulation/ParticleSpaceCodec.cpp
    Engine/Codecs/Simulation/SoftBodyCodec.cpp
    Engine/Codecs/Simulation/VertexAtlasCodec.cpp
    Engine/Codecs/RenderSpaceCodec.cpp
    Engine/Codecs/WorldSpaceCodec.cpp
    Engine/Codecs/InstanceCodec.cpp
    Engine/Codecs/ControlVehicleSurfaceDecoder.cpp
    Engine/Codecs/GritTyrxCodec.cpp
    Engine/World/WorldInstanceRegister.cpp
    Engine/World/CategoryInstances.cpp
    Engine/World/WorldSceneSyncBridge.cpp
    Engine/World/PortalSystem.cpp
    Engine/Tools/DefaultContentGenerator.cpp
    Engine/ComponentClass/ComponentInstanceStorage.cpp
    Engine/ComponentClass/ComponentClassDefinition.cpp
    Engine/ComponentClass/ComponentClassValidator.cpp
    Engine/ComponentClass/ComponentWorldPlacement.cpp
    Engine/ComponentClass/ControlVehicleClassBuilder.cpp
    Engine/SimulationSpace/ForceFields/ForceModelRegistry.cpp
    Engine/SimulationSpace/ForceFields/ForceFieldSampler.cpp
    Engine/SimulationSpace/ForceFields/BoundedForceModel.cpp
    Engine/SimulationSpace/ForceFields/KeyTrackSampler.cpp
    Engine/SimulationSpace/ForceFields/ForceFieldRegister.cpp
    Engine/SimulationSpace/ForceFields/ForceFieldGpuUploader.cpp
    Engine/SimulationSpace/EffectLayers/EffectLayerSpecification.cpp
    Engine/SimulationSpace/EffectLayers/EffectLayerStack.cpp
    Engine/SimulationSpace/EffectLayers/SimulationCheckpointRing.cpp
    Engine/ParticleSpace/FireworkPatternSampler.cpp
    Engine/ParticleSpace/ParticleTemplateRegistry.cpp
    Engine/ParticleSpace/ParticleUnifiedParameters.cpp
    Engine/ParticleSpace/ParticleUnifiedSimulator.cpp
    Engine/ParticleSpace/ParticleLifecyclePool.cpp
    Engine/ParticleSpace/CarrierSolidRegistry.cpp
    Engine/ParticleSpace/ParticleGpuSimulation.cpp
    Engine/ParticleSpace/ParticleGpuRenderer.cpp
    Engine/ParticleSpace/ParticleSpatialHash.cpp
    Engine/ParticleSpace/ParticleXpbdNetworkBuilder.cpp
    Engine/SimulationSpace/Fluid/SparseTileBank.cpp
    Engine/SimulationSpace/Fluid/BoundedTyreSmokeGrid.cpp
    Engine/SimulationSpace/Fluid/FluidGpuSolver.cpp
    Engine/SimulationSpace/Fluid/VehicleTyreFluidCoupling.cpp
    Engine/SimulationSpace/Fluid/FluidVolumeRenderer.cpp
    Engine/SimulationSpace/Fluid/FluidSimulationPostOverlay.cpp
    Engine/SimulationSpace/Fluid/FluidPresetRegistry.cpp
    Engine/SimulationSpace/Deformable/TetrahedralSolidBuilder.cpp
    Engine/SimulationSpace/Deformable/ConflictColorPartitioner.cpp
    Engine/SimulationSpace/Deformable/NeoHookeanTetSolver.cpp
    Engine/SimulationSpace/Deformable/PneumaticTireSolver.cpp
    Engine/SimulationSpace/Deformable/DeformablePhysicsCoupling.cpp
    Engine/SimulationSpace/Deformable/XpbdConstraintSolver.cpp
    Engine/SimulationSpace/Deformable/DeformablePresetRegistry.cpp
    Engine/SimulationSpace/Deformable/DeformableGpuDispatch.cpp
    Engine/SimulationSpace/Deformable/VehicleTireDeformBridge.cpp
    Engine/SimulationSpace/Deformable/DeformableThreadExchange.cpp
    Engine/SimulationSpace/Deformable/DeformableVulkanExecutor.cpp
    Engine/SimulationSpace/Deformable/DeformableWorldRegistry.cpp
    Engine/SimulationSpace/Deformable/VehicleDeformableCoupling.cpp
    Engine/SimulationSpace/Deformable/VehicleReadingConverter.cpp
    Engine/SimulationSpace/Deformable/DeformableExtension.cpp
    Engine/SimulationSpace/SimulationCoordinatorExtension.cpp
    Engine/SimulationSpace/SimulationSceneDocument.cpp
    Engine/SimulationSpace/ComponentClassSimulationAssembler.cpp
    Engine/SimulationSpace/ComponentSimulationPreviewDriver.cpp
    Engine/SimulationSpace/WorldSimulationSession.cpp
    Engine/SimulationSpace/DualLoopSimulationPools.cpp
    Engine/SimulationSpace/SimulationGpuRenderFeed.cpp
    Engine/SimulationSpace/SimulationViewportOverlayPass.cpp
    Engine/SimulationSpace/SimulationCheckpointBuffer.cpp
    Engine/SimulationSpace/SimulationBudgetGovernor.cpp
    Engine/SimulationSpace/SimulationTelemetryProfiler.cpp
    Engine/SimulationSpace/SimulationInteractionBridge.cpp
    Engine/SimulationSpace/SimulationTriggerRouter.cpp
    Engine/SimulationSpace/SimulationEventTimeline.cpp
    Engine/SimulationSpace/SimulationSpatialQuery.cpp
    Engine/SimulationSpace/SimulationReplayRecorder.cpp
    Engine/SimulationSpace/SimulationAcousticBridge.cpp
    Engine/SimulationSpace/SimulationAeroBuoyancyBridge.cpp
    Engine/SimulationSpace/SimulationParallelDispatcher.cpp
    Engine/SimulationSpace/SimulationFractureCouplingBridge.cpp
    Engine/SimulationSpace/Deformable/VertexAtlasFleetTable.cpp
    Engine/SimulationSpace/PhysicsSpace/ForceFieldPhysicsCoupling.cpp
    Engine/SimulationSpace/PhysicsSpace/RigidBodyDynamics.cpp
    Engine/SimulationSpace/PhysicsSpace/BroadphaseSolver.cpp
    Engine/SimulationSpace/PhysicsSpace/CollisionDetection.cpp
    Engine/SimulationSpace/PhysicsSpace/ConstraintSolver.cpp
    Engine/SimulationSpace/PhysicsSpace/PhysicsExtension.cpp
    Engine/SimulationSpace/PhysicsSpace/FractureSimulationRunner.cpp
    Engine/SimulationSpace/PhysicsSpace/VehicleDynamicsSolver.cpp
    Engine/NetworkingSpace/PacketSerializer.cpp
    Engine/NetworkingSpace/NetworkEndpointRegister.cpp
    Engine/NetworkingSpace/DifferentialWorldEncoder.cpp
    Engine/NetworkingSpace/RemoteDirectiveRouter.cpp
    Engine/NetworkingSpace/NetworkingExtension.cpp
    Engine/NetworkingSpace/Policies/AuthenticationScopePolicy.cpp
    Engine/NetworkingSpace/Policies/TransportSelectionPolicy.cpp
    Engine/NetworkingSpace/Policies/ReplicationPolicy.cpp
    Engine/NetworkingSpace/Policies/SessionLifecyclePolicy.cpp
    Engine/NetworkingSpace/Transports/LoopbackTransport.cpp
    Engine/NetworkingSpace/Transports/SocketTransport.cpp
    Engine/Workspaces/Revision/ContentRegion.cpp
    Engine/Workspaces/Revision/NonLinearHistory.cpp
    Engine/Workspaces/Revision/OperationRecorder.cpp
    Engine/Workspaces/Revision/CursorResolution.cpp
    Engine/Workspaces/Revision/RevisionTracker.cpp
    Engine/Workspaces/Revision/RevisionExtension.cpp
    Engine/Workspaces/WorkspaceDocument.cpp
    Engine/Workspaces/WorkspaceRegistry.cpp
    Engine/Workspaces/WorkspaceExchange.cpp
    Engine/Workspaces/WorkspaceExtension.cpp
    Engine/Workspaces/UV/Operations/UVAuthoringOperations.cpp
    Engine/Workspaces/UV/Solvers/SeamCutGenerator.cpp
    Engine/Workspaces/UV/Solvers/ConformalUnwrapSolver.cpp
    Engine/Workspaces/UV/Solvers/ProgressiveStretchRelaxer.cpp
    Engine/Workspaces/UV/Solvers/ConcaveSkylinePacker.cpp
    Engine/Workspaces/UV/Solvers/TexelDensityEqualizer.cpp
    Engine/Workspaces/UV/Solvers/UVProjectionSolvers.cpp
    Engine/Workspaces/UV/Solvers/UVIslandLayoutOperations.cpp
    Engine/Workspaces/UV/UVWorkspaceSession.cpp
)
if(NOT ANDROID)
    list(APPEND FRONTIER_ENGINE_SOURCES Engine/Windowing/PlatformWindowDesktop.cpp)
endif()
if(FRONTIER_ENABLE_EOS_SDK)
    list(APPEND FRONTIER_ENGINE_SOURCES Engine/NetworkingSpace/Transports/EpicOnlineTransport.cpp)
else()
    list(APPEND FRONTIER_ENGINE_SOURCES Engine/NetworkingSpace/Transports/EpicStubTransport.cpp)
endif()
if(FRONTIER_ENABLE_PHOTON_SDK)
    list(APPEND FRONTIER_ENGINE_SOURCES Engine/NetworkingSpace/Transports/PhotonRealtimeTransport.cpp)
else()
    list(APPEND FRONTIER_ENGINE_SOURCES Engine/NetworkingSpace/Transports/PhotonStubTransport.cpp)
endif()
if(FRONTIER_PROFILE STREQUAL "Editor")
    list(APPEND FRONTIER_ENGINE_SOURCES
        Engine/Editor/Explorer/ContentBrowser.cpp
        Engine/Editor/Explorer/ProjectBrowser.cpp
        Engine/Editor/WorldEnvironmentRegistry.cpp
        Engine/Editor/WorldInstanceEditorBridge.cpp
        Engine/Editor/Inspectors/InspectorInstanceRegister.cpp
        Engine/Editor/Inspectors/AtmosphereInspector.cpp
        Engine/Editor/Inspectors/SolarInspector.cpp
        Engine/Editor/Inspectors/CloudInspector.cpp
        Engine/Editor/Inspectors/LocalCloudInspector.cpp
        Engine/Editor/Inspectors/LunarInspector.cpp
        Engine/Editor/Inspectors/StarfieldInspector.cpp
        Engine/Editor/Inspectors/WindInspector.cpp
        Engine/Editor/Inspectors/HeightFogInspector.cpp
        Engine/Editor/Inspectors/AtmosphericFogInspector.cpp
        Engine/Editor/Inspectors/LocalFogInspector.cpp
        Engine/Editor/Inspectors/GodRaysInspector.cpp
        Engine/Editor/Inspectors/PrecipitationInspector.cpp
        Engine/Editor/Inspectors/RainbowInspector.cpp
        Engine/Editor/Inspectors/CameraInspector.cpp
        Engine/Editor/Inspectors/CameraSettingsInspector.cpp
        Engine/Editor/Inspectors/LensFlareInspector.cpp
        Engine/Editor/Inspectors/MotionBlurInspector.cpp
        Engine/Editor/Inspectors/PointLightInspector.cpp
        Engine/Editor/Inspectors/SpotLightInspector.cpp
        Engine/Editor/Inspectors/IesLightInspector.cpp
        Engine/Editor/Inspectors/AreaLightInspector.cpp
        Engine/Editor/Inspectors/TubeLightInspector.cpp
        Engine/Editor/Inspectors/LedLightInspector.cpp
        Engine/Editor/Inspectors/LedStripInspector.cpp
        Engine/Editor/Inspectors/EnvironmentLightInspector.cpp
        Engine/Editor/Inspectors/PostProcessInspector.cpp
        Engine/Editor/Inspectors/ExposureInspector.cpp
        Engine/Editor/Inspectors/HeatShimmerInspector.cpp
        Engine/Editor/Inspectors/GlitchInspector.cpp
        Engine/Editor/Inspectors/ChromaticAberrationInspector.cpp
        Engine/Editor/Inspectors/FilmGrainInspector.cpp
        Engine/Editor/Inspectors/LensDistortionInspector.cpp
        Engine/Editor/Inspectors/ScanlinesInspector.cpp
        Engine/Editor/Inspectors/SharpenInspector.cpp
        Engine/Editor/Inspectors/AnalyticPrimitiveInspector.cpp
        Engine/Editor/Inspectors/NativeGeometryInspector.cpp
        Engine/Editor/Inspectors/ImportedGeometryInspector.cpp
        Engine/Editor/Inspectors/ProceduralGeometryInspector.cpp
        Engine/Editor/Inspectors/ProjectInspectorFoundation.cpp
        Engine/Editor/Inspectors/FolderInspector.cpp
        Engine/Editor/Inspectors/InspectorGpuBaker.cpp
        Engine/Editor/Inspectors/InspectorRegistry.cpp
        Engine/Lifecycle/EditorLifecycle.cpp
    )
endif()
if(FRONTIER_PROFILE STREQUAL "Editor")
    list(APPEND FRONTIER_ENGINE_SOURCES ${FRONTIER_UI_COMPONENT_SOURCES})
endif()

include(Automation/ThorVGVector.cmake)
include(Automation/JoltPhysics.cmake)

set_source_files_properties(Engine/GeometricRaster/Vector/VulkanVectorRenderMethod.cpp
    PROPERTIES INCLUDE_DIRECTORIES "${THORVG_VECTOR_SPI_INCLUDES}")

add_library(FrontierThreading STATIC
    Engine/Threading/Sync/ThreadProgressionTracker.cpp
    Engine/Threading/Tasks/TaskChannel.cpp
    Engine/Threading/Tasks/ExecutionChannels.cpp
    Engine/Threading/Threads/Physics/PhysicsThread.cpp
    Engine/Threading/Threads/Streaming/AssetStreamThread.cpp
)
target_include_directories(FrontierThreading PUBLIC "${CMAKE_SOURCE_DIR}")
target_link_libraries(FrontierThreading PUBLIC FrontierCompileSettings Threads::Threads)

add_library(FrontierSerialization STATIC
    Engine/Serialization/Container/SuffixRegistry.cpp
    Engine/Serialization/Container/AtomicFileWriter.cpp
    Engine/Serialization/Container/MemoryMappedFileView.cpp
    Engine/Serialization/Container/DocumentContainerCodec.cpp
    Engine/Serialization/DependencyOrder/ContentHashCalculator.cpp
    Engine/Serialization/DependencyOrder/DependencyOrderLedger.cpp
    Engine/Serialization/DependencyOrder/CompiledDiskRepository.cpp
    Engine/Serialization/Embedding/InstanceContainerCodec.cpp
    Engine/Serialization/Codecs/FormatCodecSuite.cpp
    Engine/Serialization/Configuration/BootConfigurationLoader.cpp
)
target_include_directories(FrontierSerialization PUBLIC
    "${CMAKE_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/ExternalPackages/tomlpp/include"
)
target_link_libraries(FrontierSerialization PUBLIC FrontierThreading FrontierCompileSettings)

add_library(FrontierEngine STATIC ${FRONTIER_ENGINE_SOURCES})
add_dependencies(FrontierEngine FrontierShaders thorvg_static Jolt)

target_include_directories(FrontierEngine PUBLIC
    "${CMAKE_SOURCE_DIR}"
    "${FRONTIER_GENERATED_INCLUDE_DIR}"
    "${CMAKE_SOURCE_DIR}/ExternalPackages/vulkan-headers/include"
    "${CMAKE_SOURCE_DIR}/ExternalPackages/volk"
    "${CMAKE_SOURCE_DIR}/ExternalPackages/tomlpp/include"
    "${CMAKE_SOURCE_DIR}/ExternalPackages/stb"
    "${CMAKE_SOURCE_DIR}/ExternalPackages/tinybvh"
)
# Seed FrontierBuildInfo.h at configure time AND refresh it at build time via FrontierGitRevisionStamp
# (only rewrites the header when git HEAD actually changes so sccache keeps ~99% hit rate!).
set(_FRONTIER_BUILD_HEADER "${FRONTIER_GENERATED_INCLUDE_DIR}/FrontierBuildInfo.h")
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "-DOUTPUT_HEADER=${_FRONTIER_BUILD_HEADER}"
        -P "${CMAKE_SOURCE_DIR}/CMake/StampGitRevisionHeader.cmake"
)
add_custom_target(FrontierGitRevisionStamp ALL
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
        "-DOUTPUT_HEADER=${_FRONTIER_BUILD_HEADER}"
        -P "${CMAKE_SOURCE_DIR}/CMake/StampGitRevisionHeader.cmake"
    COMMENT "Checking active Git revision for FrontierBuildInfo.h"
    VERBATIM
)
add_dependencies(FrontierEngine FrontierGitRevisionStamp)
target_compile_definitions(FrontierEngine PUBLIC
    "FRONTIER_COMPILED_SHADER_DIR=\"${FRONTIER_COMPILED_SHADER_DIR}\""
    "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\""
)
target_link_libraries(FrontierEngine PUBLIC FrontierSerialization FrontierCompileSettings thorvg_static Threads::Threads ${CMAKE_DL_LIBS})
target_link_libraries(FrontierEngine PRIVATE Jolt FrontierZstdDecompress)
if(FRONTIER_ENABLE_EOS_SDK)
    target_include_directories(FrontierEngine PRIVATE "${FRONTIER_EOS_INCLUDE_DIR}")
    target_link_libraries(FrontierEngine PUBLIC FrontierEOSSDK)
endif()
if(FRONTIER_ENABLE_PHOTON_SDK)
    target_link_libraries(FrontierEngine PUBLIC RealtimeCore::Matchmaking)
endif()
if(WIN32)
    target_link_libraries(FrontierEngine PUBLIC ws2_32)
endif()
if(FRONTIER_PROFILE STREQUAL "Editor")
    target_link_libraries(FrontierEngine PUBLIC FrontierImGui)
endif()
if(NOT ANDROID)
    target_include_directories(FrontierEngine PUBLIC "${CMAKE_SOURCE_DIR}/ExternalPackages/glfw/include")
    target_link_libraries(FrontierEngine PRIVATE glfw)
endif()

#------------------------------------------------------------------------------------------------------------------------
#                         SHARED ENGINE & WORKSPACE UI BINARIES FOR GENERATED PROJECTS (Binaries/Win64)
#------------------------------------------------------------------------------------------------------------------------

set(FRONTIER_SHARED_BIN_DIR "${CMAKE_BINARY_DIR}/Binaries/Win64")

add_library(FrontierEngineRuntimeDll SHARED Engine/Lifecycle/ProjectExecutionRunner.cpp)
set_target_properties(FrontierEngineRuntimeDll PROPERTIES
    OUTPUT_NAME                "FrontierEngine"
    CXX_VISIBILITY_PRESET      "hidden"
    VISIBILITY_INLINES_HIDDEN  ON
    RUNTIME_OUTPUT_DIRECTORY   "${FRONTIER_SHARED_BIN_DIR}"
    LIBRARY_OUTPUT_DIRECTORY   "${FRONTIER_SHARED_BIN_DIR}"
    ARCHIVE_OUTPUT_DIRECTORY   "${FRONTIER_SHARED_BIN_DIR}"
)
target_compile_definitions(FrontierEngineRuntimeDll PRIVATE FRONTIER_BUILDING_ENGINE_DLL=1)
target_link_libraries(FrontierEngineRuntimeDll PRIVATE FrontierEngine)
frontier_stage_eos_runtime(FrontierEngineRuntimeDll)
if(UNIX AND NOT APPLE)
    target_link_options(FrontierEngineRuntimeDll PRIVATE "-Wl,--exclude-libs,ALL")
endif()

if(NOT ANDROID AND FRONTIER_PROFILE STREQUAL "Editor")
    add_library(FrontierWorkspaceUiDll SHARED Engine/Lifecycle/ProjectExecutionRunner.cpp)
    set_target_properties(FrontierWorkspaceUiDll PROPERTIES
        OUTPUT_NAME                "FrontierWorkspaceUi"
        CXX_VISIBILITY_PRESET      "hidden"
        VISIBILITY_INLINES_HIDDEN  ON
        RUNTIME_OUTPUT_DIRECTORY   "${FRONTIER_SHARED_BIN_DIR}"
        LIBRARY_OUTPUT_DIRECTORY   "${FRONTIER_SHARED_BIN_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY   "${FRONTIER_SHARED_BIN_DIR}"
    )
    target_compile_definitions(FrontierWorkspaceUiDll PRIVATE
        FRONTIER_BUILDING_WORKSPACE_UI_DLL=1
        FRONTIER_COMPILE_WORKSPACE_UI_RUNNER=1
        "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\""
    )
    target_link_libraries(FrontierWorkspaceUiDll PRIVATE FrontierEngine FrontierImGui)
    frontier_stage_eos_runtime(FrontierWorkspaceUiDll)
    if(UNIX AND NOT APPLE)
        target_link_options(FrontierWorkspaceUiDll PRIVATE "-Wl,--exclude-libs,ALL")
    endif()
endif()

foreach(CFG_TYPE DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(FrontierEngineRuntimeDll PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${CFG_TYPE} "${FRONTIER_SHARED_BIN_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_${CFG_TYPE} "${FRONTIER_SHARED_BIN_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY_${CFG_TYPE} "${FRONTIER_SHARED_BIN_DIR}"
    )
    if(TARGET FrontierWorkspaceUiDll)
        set_target_properties(FrontierWorkspaceUiDll PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${CFG_TYPE} "${FRONTIER_SHARED_BIN_DIR}"
            LIBRARY_OUTPUT_DIRECTORY_${CFG_TYPE} "${FRONTIER_SHARED_BIN_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY_${CFG_TYPE} "${FRONTIER_SHARED_BIN_DIR}"
        )
    endif()
endforeach()

#------------------------------------------------------------------------------------------------------------------------
#                         DESKTOP APPLICATION EXECUTABLES (FRONTIER HOST & SOLIDARC SKETCHER)
#------------------------------------------------------------------------------------------------------------------------

if(NOT ANDROID AND FRONTIER_PROFILE STREQUAL "Editor")
    function(frontier_register_desktop_app APP_NAME LAUNCH_SOURCE)
        add_executable(${APP_NAME} ${LAUNCH_SOURCE})
        target_compile_definitions(${APP_NAME} PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
        target_link_libraries(${APP_NAME} PRIVATE FrontierEngine FrontierImGui)
        frontier_stage_eos_runtime(${APP_NAME})
        if(WIN32)
            target_link_options(${APP_NAME} PRIVATE "/STACK:8388608")
        endif()
    endfunction()

    frontier_register_desktop_app(Frontier         Engine/Lifecycle/FrontierHostLaunch.cpp)
    frontier_register_desktop_app(FrontierSketcher Engine/Lifecycle/FrontierSketcherLaunch.cpp)

    add_executable(FrontierDefaultContentGenerator EXCLUDE_FROM_ALL Engine/Tools/DefaultContentGeneratorMain.cpp)
    target_compile_definitions(FrontierDefaultContentGenerator PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(FrontierDefaultContentGenerator PRIVATE FrontierEngine)
    frontier_stage_eos_runtime(FrontierDefaultContentGenerator)
    add_custom_target(FrontierGenerateDefaultContent
        COMMAND FrontierDefaultContentGenerator "--repo-root=${CMAKE_SOURCE_DIR}"
        DEPENDS FrontierDefaultContentGenerator
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Generating & verifying zero-abbreviation Content/ .Space repository"
    )
endif()

#------------------------------------------------------------------------------------------------------------------------
#                                         VALIDATION EXHIBITS (CTEST TARGETS)
#------------------------------------------------------------------------------------------------------------------------

if(BUILD_TESTING)
    if(NOT FRONTIER_PROFILE STREQUAL "Editor")
        add_library(FrontierShippingExhibitUi STATIC EXCLUDE_FROM_ALL ${FRONTIER_UI_COMPONENT_SOURCES})
        target_include_directories(FrontierShippingExhibitUi PUBLIC "${CMAKE_SOURCE_DIR}")
        target_link_libraries(FrontierShippingExhibitUi PUBLIC FrontierEngine FrontierImGui)
        if(NOT ANDROID)
            target_link_libraries(FrontierShippingExhibitUi PRIVATE glfw)
        endif()
    endif()

    function(frontier_register_exhibit EXHIBIT_NAME EXHIBIT_SOURCE)
        add_executable(${EXHIBIT_NAME} ${EXHIBIT_SOURCE} ${ARGN})
        target_include_directories(${EXHIBIT_NAME} PRIVATE "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
        target_compile_definitions(${EXHIBIT_NAME} PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
        if(FRONTIER_PROFILE STREQUAL "Editor")
            target_link_libraries(${EXHIBIT_NAME} PRIVATE FrontierEngine FrontierImGui)
        else()
            target_link_libraries(${EXHIBIT_NAME} PRIVATE FrontierShippingExhibitUi FrontierEngine FrontierImGui)
        endif()
        frontier_stage_eos_runtime(${EXHIBIT_NAME})
        add_test(NAME ${EXHIBIT_NAME} COMMAND ${EXHIBIT_NAME})
    endfunction()

    frontier_register_exhibit(ClusterLodBakeValidation                  Exhibits/ClusterLodBakeValidation.cpp)
    frontier_register_exhibit(NaniteViewportVehicleValidation           Exhibits/NaniteViewportVehicleValidation.cpp)
    frontier_register_exhibit(InputValidation                           Exhibits/InputValidation.cpp)
    frontier_register_exhibit(CameraComponentValidation                 Exhibits/CameraComponentValidation.cpp)
    frontier_register_exhibit(CameraEffectsValidation                   Exhibits/CameraEffectsValidation.cpp)
    frontier_register_exhibit(WindowValidation                          Exhibits/WindowValidation.cpp)
    frontier_register_exhibit(DockingValidation                         Exhibits/DockingValidation.cpp)
    frontier_register_exhibit(ControlCentreValidation                   Exhibits/ControlCentreValidation.cpp)
    frontier_register_exhibit(WorkspacePanesValidation                  Exhibits/WorkspacePanesValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(EnvironmentConstructValidation        Exhibits/EnvironmentConstructValidation.cpp)
        frontier_register_exhibit(StandaloneInspectorsValidation        Exhibits/StandaloneInspectorsValidation.cpp)
        frontier_register_exhibit(GeometryInspectorThemeValidation      Exhibits/GeometryInspectorThemeValidation.cpp)
        frontier_register_exhibit(LifecycleValidation                   Exhibits/LifecycleValidation.cpp)
    endif()
    frontier_register_exhibit(WorkspaceRevisionValidation               Exhibits/WorkspaceRevisionValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(ContentBrowserValidation              Exhibits/ContentBrowserValidation.cpp)
    endif()
    frontier_register_exhibit(ColourSpaceValidation                     Exhibits/ColourSpaceValidation.cpp)
    frontier_register_exhibit(ColourCodecInterchangeValidation          Exhibits/ColourCodecInterchangeValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(ColourComponentsValidation            Exhibits/ColourComponentsValidation.cpp)
    endif()
    frontier_register_exhibit(PhysicsSpaceValidation                    Exhibits/PhysicsSpaceValidation.cpp)
    frontier_register_exhibit(ComponentClassPhysicsValidation           Exhibits/ComponentClassPhysicsValidation.cpp)
    frontier_register_exhibit(CrossThreadConstraintValidation           Exhibits/CrossThreadConstraintValidation.cpp)
    frontier_register_exhibit(ControlVehiclePhysicsValidation           Exhibits/ControlVehiclePhysicsValidation.cpp)
    frontier_register_exhibit(VehiclePhysicsDriveExhibit                Exhibits/VehiclePhysicsDriveExhibit.cpp)
    frontier_register_exhibit(ForceFieldValidation                      Exhibits/ForceFieldValidation.cpp)
    target_compile_definitions(ForceFieldValidation PRIVATE FRONTIER_FORCEFIELD_WITH_LIVE_JOLT=1)
    frontier_register_exhibit(ParticleGpuPhysicsValidation              Exhibits/ParticleGpuPhysicsValidation.cpp)
    frontier_register_exhibit(FluidSolverValidation                     Exhibits/FluidSolverValidation.cpp)
    frontier_register_exhibit(VehicleTyreSmokeValidation                Exhibits/VehicleTyreSmokeValidation.cpp)
    frontier_register_exhibit(BoundedParticleFluidValidation            Exhibits/BoundedParticleFluidValidation.cpp)
    frontier_register_exhibit(SimulationCodecValidation                 Exhibits/SimulationCodecValidation.cpp)
    frontier_register_exhibit(DeformableSolverValidation                Exhibits/DeformableSolverValidation.cpp)
    frontier_register_exhibit(VertexMotionAtlasValidation               Exhibits/VertexMotionAtlasValidation.cpp)
    frontier_register_exhibit(DeformableIntegrationValidation           Exhibits/DeformableIntegrationValidation.cpp)
    frontier_register_exhibit(DeformableWorldValidation                 Exhibits/DeformableWorldValidation.cpp)
    frontier_register_exhibit(DeformableRuntimeExtensionValidation      Exhibits/DeformableRuntimeExtensionValidation.cpp)
    frontier_register_exhibit(UnifiedSimulationCouplingValidation       Exhibits/UnifiedSimulationCouplingValidation.cpp)
    frontier_register_exhibit(SimulationSceneValidation                 Exhibits/SimulationSceneValidation.cpp)
    frontier_register_exhibit(ComponentClassSimulationValidation        Exhibits/ComponentClassSimulationValidation.cpp)
    frontier_register_exhibit(ComponentSimulationPreviewValidation      Exhibits/ComponentSimulationPreviewValidation.cpp)
    frontier_register_exhibit(SimulationWorkspaceSessionValidation      Exhibits/SimulationWorkspaceSessionValidation.cpp)
    frontier_register_exhibit(WorldSimulationSessionValidation          Exhibits/WorldSimulationSessionValidation.cpp)
    frontier_register_exhibit(GpuPipelineMergeReadinessValidation       Exhibits/GpuPipelineMergeReadinessValidation.cpp)
    frontier_register_exhibit(SimulationGpuRenderFeedValidation         Exhibits/SimulationGpuRenderFeedValidation.cpp)
    frontier_register_exhibit(SimulationPhaseHValidation                Exhibits/SimulationPhaseHValidation.cpp)
    frontier_register_exhibit(SimulationPhaseIValidation                Exhibits/SimulationPhaseIValidation.cpp)
    frontier_register_exhibit(SimulationPhaseJValidation                Exhibits/SimulationPhaseJValidation.cpp)
    frontier_register_exhibit(SimulationPhaseKValidation                Exhibits/SimulationPhaseKValidation.cpp)
    frontier_register_exhibit(SimulationPhaseLValidation                Exhibits/SimulationPhaseLValidation.cpp)
    frontier_register_exhibit(SimulationPhaseMValidation                Exhibits/SimulationPhaseMValidation.cpp)
    frontier_register_exhibit(SimulationLiveVulkanValidation            Exhibits/SimulationLiveVulkanValidation.cpp)
    frontier_register_exhibit(GeometryNetworkValidation                 Exhibits/GeometryNetworkValidation.cpp)
    frontier_register_exhibit(GeometryCompletionValidation              Exhibits/GeometryCompletionValidation.cpp)
    frontier_register_exhibit(VisibilityRasterValidation                Exhibits/VisibilityRasterValidation.cpp)
    frontier_register_exhibit(SolarShadowValidation                     Exhibits/SolarShadowValidation.cpp)
    frontier_register_exhibit(TieredWorldRenderValidation               Exhibits/TieredWorldRenderValidation.cpp)
    frontier_register_exhibit(AudioSpaceValidation                      Exhibits/AudioSpaceValidation.cpp)
    frontier_register_exhibit(CelestialCloudsValidation                 Exhibits/CelestialCloudsValidation.cpp)
    frontier_register_exhibit(AtmosphereAuditProof                      Exhibits/AtmosphereAuditProof.cpp)
    frontier_register_exhibit(LensFlareValidation                       Exhibits/LensFlareValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(DrawerGestureWorldValidation          Exhibits/DrawerGestureWorldValidation.cpp)
    endif()
    frontier_register_exhibit(NetworkingSpaceValidation                 Exhibits/NetworkingSpaceValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(ProjectBrowserValidation              Exhibits/ProjectBrowserValidation.cpp)
    endif()
    frontier_register_exhibit(DirectPbrWorldValidation                  Exhibits/DirectPbrWorldValidation.cpp)
    frontier_register_exhibit(DeterministicPathTracerValidation         Exhibits/DeterministicPathTracerValidation.cpp)
    frontier_register_exhibit(ApocalypticCityValidation                 Exhibits/ApocalypticCityValidation.cpp)
    frontier_register_exhibit(WindCloudsFogValidation                   Exhibits/WindCloudsFogValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(CameraEffectsAndAtmosphereValidation  Exhibits/CameraEffectsAndAtmosphereValidation.cpp)
    endif()
    frontier_register_exhibit(SketcherKernelValidation                  Exhibits/ParametricSketcher/SketcherKernelValidation.cpp)
    frontier_register_exhibit(SketcherDocumentValidation                Exhibits/ParametricSketcher/SketcherDocumentValidation.cpp)
    frontier_register_exhibit(SketcherViewportValidation                Exhibits/ParametricSketcher/SketcherViewportValidation.cpp)
    frontier_register_exhibit(SolidArcUnifiedContainerValidation        Exhibits/ParametricSketcher/SolidArcUnifiedContainerValidation.cpp)
    frontier_register_exhibit(SolidArcProductionEquipmentValidation     Exhibits/ParametricSketcher/SolidArcProductionEquipmentValidation.cpp)
    frontier_register_exhibit(SolidArcModularComponentValidation      Exhibits/ParametricSketcher/SolidArcModularComponentValidation.cpp)
    add_executable(SerializationValidation Exhibits/SerializationValidation.cpp)
    target_include_directories(SerializationValidation PRIVATE "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(SerializationValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(SerializationValidation PRIVATE FrontierSerialization)
    add_test(NAME SerializationValidation COMMAND SerializationValidation)

    frontier_register_exhibit(SketcherBlendImportValidation             Exhibits/ParametricSketcher/SketcherBlendImportValidation.cpp)
    frontier_register_exhibit(DataDrivenSpaceContentValidation          Exhibits/DataDrivenSpaceContentValidation.cpp)
    frontier_register_exhibit(WorldInstanceValidation                   Exhibits/WorldInstanceValidation.cpp)
    frontier_register_exhibit(RuntimeWorldHostValidation                Exhibits/RuntimeWorldHostValidation.cpp)
    if(FRONTIER_PROFILE STREQUAL "Editor")
        frontier_register_exhibit(SketcherWorkspaceValidation           Exhibits/ParametricSketcher/SketcherWorkspaceValidation.cpp)
        frontier_register_exhibit(WorldInstanceEditorBridgeValidation   Exhibits/WorldInstanceEditorBridgeValidation.cpp)
        frontier_register_exhibit(OutlinerWorldLifecycleValidation      Exhibits/OutlinerWorldLifecycleValidation.cpp)
    endif()
endif()

add_subdirectory(Projects)

if(NOT ANDROID AND FRONTIER_PROFILE STREQUAL "Editor" AND TARGET Frontier AND TARGET AutoSpaceProject)
    target_link_libraries(Frontier PRIVATE AutoSpaceProject)
    target_compile_definitions(Frontier PRIVATE FRONTIER_HAS_AUTOSPACE_PROJECT=1)
endif()

if(BUILD_TESTING)
    add_executable(ProjectLifecyclePolicyValidation Exhibits/ProjectLifecyclePolicyValidation.cpp)
    target_include_directories(ProjectLifecyclePolicyValidation PRIVATE "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(ProjectLifecyclePolicyValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(ProjectLifecyclePolicyValidation PRIVATE UntitledRuntimeLibrary)
    add_test(NAME ProjectLifecyclePolicyValidation COMMAND ProjectLifecyclePolicyValidation)

    add_test(
        NAME UntitledExecutableSmoke
        COMMAND Untitled --headless --ticks=12 --verify-policy
    )

    add_executable(AutoSpaceStudioValidation Exhibits/AutoSpaceStudioValidation.cpp)
    target_include_directories(AutoSpaceStudioValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(AutoSpaceStudioValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(AutoSpaceStudioValidation PRIVATE AutoSpaceProject)
    add_test(NAME AutoSpaceStudioValidation COMMAND AutoSpaceStudioValidation)

    add_executable(GtxShadowAndSwitchValidation Exhibits/GtxShadowAndSwitchValidation.cpp)
    target_include_directories(GtxShadowAndSwitchValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(GtxShadowAndSwitchValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(GtxShadowAndSwitchValidation PRIVATE AutoSpaceProject)
    add_test(NAME GtxShadowAndSwitchValidation COMMAND GtxShadowAndSwitchValidation)

    add_executable(LiveLightingSynchronizationValidation Exhibits/LiveLightingSynchronizationValidation.cpp)
    target_include_directories(LiveLightingSynchronizationValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(LiveLightingSynchronizationValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(LiveLightingSynchronizationValidation PRIVATE AutoSpaceProject)
    add_test(NAME LiveLightingSynchronizationValidation COMMAND LiveLightingSynchronizationValidation)

    add_executable(NativeSpaceResourceRoundTripValidation Exhibits/NativeSpaceResourceRoundTripValidation.cpp)
    target_include_directories(NativeSpaceResourceRoundTripValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(NativeSpaceResourceRoundTripValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(NativeSpaceResourceRoundTripValidation PRIVATE AutoSpaceProject)
    add_test(NAME NativeSpaceResourceRoundTripValidation COMMAND NativeSpaceResourceRoundTripValidation)

    add_executable(InteractiveWorldPhysicsValidation Exhibits/InteractiveWorldPhysicsValidation.cpp)
    target_include_directories(InteractiveWorldPhysicsValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(InteractiveWorldPhysicsValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(InteractiveWorldPhysicsValidation PRIVATE AutoSpaceProject)
    add_test(NAME InteractiveWorldPhysicsValidation COMMAND InteractiveWorldPhysicsValidation)

    add_executable(OutlinerSpecimenIconsValidation Exhibits/OutlinerSpecimenIconsValidation.cpp)
    target_include_directories(OutlinerSpecimenIconsValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(OutlinerSpecimenIconsValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(OutlinerSpecimenIconsValidation PRIVATE AutoSpaceProject)
    add_test(NAME OutlinerSpecimenIconsValidation COMMAND OutlinerSpecimenIconsValidation)

    add_executable(ClusterIndirectLodScaleValidation Exhibits/ClusterIndirectLodScaleValidation.cpp)
    target_include_directories(ClusterIndirectLodScaleValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(ClusterIndirectLodScaleValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(ClusterIndirectLodScaleValidation PRIVATE AutoSpaceProject)
    add_test(NAME ClusterIndirectLodScaleValidation COMMAND ClusterIndirectLodScaleValidation)

    add_executable(SvgfAndSphericalShadowValidation Exhibits/SvgfAndSphericalShadowValidation.cpp)
    target_include_directories(SvgfAndSphericalShadowValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(SvgfAndSphericalShadowValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(SvgfAndSphericalShadowValidation PRIVATE AutoSpaceProject)
    add_test(NAME SvgfAndSphericalShadowValidation COMMAND SvgfAndSphericalShadowValidation)

    add_executable(SurfelGiValidation Exhibits/SurfelGiValidation.cpp)
    target_include_directories(SurfelGiValidation PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
        "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
    target_compile_definitions(SurfelGiValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(SurfelGiValidation PRIVATE AutoSpaceProject)
    add_test(NAME SurfelGiValidation COMMAND SurfelGiValidation)

    add_executable(VehicleInstrumentationValidation Exhibits/VehicleInstrumentationValidation.cpp)
    target_include_directories(VehicleInstrumentationValidation PRIVATE "${CMAKE_SOURCE_DIR}")
    target_compile_definitions(VehicleInstrumentationValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(VehicleInstrumentationValidation PRIVATE FrontierEngine)
    add_test(NAME VehicleInstrumentationValidation COMMAND VehicleInstrumentationValidation)

    if(FRONTIER_PROFILE STREQUAL "Editor")
        add_executable(ObjectPickingAndOutlineValidation Exhibits/ObjectPickingAndOutlineValidation.cpp)
        target_include_directories(ObjectPickingAndOutlineValidation PRIVATE
            "${CMAKE_SOURCE_DIR}"
            "${CMAKE_SOURCE_DIR}/Projects/AutoSpace"
            "${CMAKE_SOURCE_DIR}/ExternalPackages/stb")
        target_compile_definitions(ObjectPickingAndOutlineValidation PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
        target_link_libraries(ObjectPickingAndOutlineValidation PRIVATE AutoSpaceProject)
        add_test(NAME ObjectPickingAndOutlineValidation COMMAND ObjectPickingAndOutlineValidation)
    endif()

    add_executable(PortalVehicleVerification Exhibits/PortalVehicleVerification.cpp)
    target_include_directories(PortalVehicleVerification PRIVATE
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/Projects/AutoSpace")
    target_compile_definitions(PortalVehicleVerification PRIVATE "FRONTIER_REPO_ROOT_DIR=\"${CMAKE_SOURCE_DIR}\"")
    target_link_libraries(PortalVehicleVerification PRIVATE AutoSpaceProject)
    add_test(NAME PortalVehicleVerification COMMAND PortalVehicleVerification)

    add_test(
        NAME AutoSpaceGameModeSmoke
        COMMAND AutoSpace --verify --frames=1 --width=320 --height=180
    )

    if(NOT ANDROID AND FRONTIER_PROFILE STREQUAL "Editor")
        add_test(
            NAME FrontierExecutableSmoke
            COMMAND Frontier --frames=3
        )
        add_test(
            NAME FrontierAutoSpaceProjectSmoke
            COMMAND Frontier --project=${CMAKE_SOURCE_DIR}/Projects/AutoSpace/AutoSpace.projectspace --frames=2
        )
        add_test(
            NAME FrontierSketcherExecutableSmoke
            COMMAND FrontierSketcher --frames=1
        )
    endif()
endif()
