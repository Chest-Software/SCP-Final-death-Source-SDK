# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
cmake_minimum_required(VERSION 3.23)
project(scp_shaderapidx11 LANGUAGES C CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "ShaderApi030 x64 requires an MSVC-compatible 64-bit toolchain")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/sdk_windows.cmake")
foreach(lib IN ITEMS tier0 tier1 vstdlib)
    scp_sdk_dependency(${lib})
endforeach()

add_library(shaderapidx11_device STATIC
    d3d11_device.cpp
    d3d11_draw_pass.cpp
    d3d11_draw_queue.cpp
    d3d11_geometry_buffer.cpp
    d3d11_loading_frame.cpp
    d3d11_material_pipeline.cpp
    d3d11_shader_api.cpp
    d3d11_shader_api_commands.cpp
    d3d11_shader_api_state.cpp
    d3d11_shader_api_textures.cpp
    d3d11_shader_api_transforms.cpp
    d3d11_shader_api_unported.cpp
    d3d11_source_mesh.cpp
    d3d11_shader_shadow.cpp
    d3d11_shader_device.cpp
    d3d11_shader_constants.cpp
    d3d11_textures.cpp
    d3d11_vertex_layout.cpp)
target_compile_features(shaderapidx11_device PUBLIC cxx_std_17)
target_compile_definitions(shaderapidx11_device PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(shaderapidx11_device PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(shaderapidx11_device PUBLIC d3d11 dxgi PRIVATE d3dcompiler scp_sdk_tier0)

if(SCP_NATIVE_MATERIALS)
    # This definition affects the MaterialPipeline class layout in public headers.
    target_compile_definitions(shaderapidx11_device PUBLIC SCP_NATIVE_MATERIALS)
else()
    # Only the standalone target for the stock material system needs SM2/3.
    set(dxup "${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/dxup/src")
    add_library(scp_dxup_shader STATIC
        "${dxup}/dx9asm/dx9asm_modifiers.cpp"
        "${dxup}/dx9asm/dx9asm_operand.cpp"
        "${dxup}/dx9asm/dx9asm_operations.cpp"
        "${dxup}/dx9asm/dx9asm_register_map.cpp"
        "${dxup}/dx9asm/dx9asm_standard_operations.cpp"
        "${dxup}/dx9asm/dx9asm_translator.cpp"
        "${dxup}/dx9asm/dx9asm_unique_operations.cpp"
        "${dxup}/dx9asm/dx9asm_util.cpp"
        "${dxup}/dx9asm/dxbc_bytecode.cpp"
        "${dxup}/dx9asm/dxbc_chunks.cpp"
        "${dxup}/dx9asm/dxbc_helpers.cpp"
        "${dxup}/extern/gpuopen/DXBCChecksum.cpp"
        "${dxup}/util/config.cpp"
        "${dxup}/util/log.cpp"
        "${dxup}/util/shared_conversions.cpp")
    target_include_directories(scp_dxup_shader PUBLIC "${dxup}")
    target_compile_features(scp_dxup_shader PRIVATE cxx_std_17)
    target_compile_definitions(scp_dxup_shader PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(scp_dxup_shader PRIVATE /utf-8)
    set_property(TARGET scp_dxup_shader PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
    target_sources(shaderapidx11_device PRIVATE source_shader_library.cpp source_shader_vcs.cpp
        ../../utils/lzma/C/LzmaDec.c)
    target_link_libraries(shaderapidx11_device PRIVATE scp_dxup_shader)
endif()

add_library(shaderapidx11 SHARED shaderapi_dx11.cpp)
target_compile_definitions(shaderapidx11_device PUBLIC PLATFORM_64BITS COMPILER_MSVC COMPILER_MSVC64)
target_include_directories(shaderapidx11_device PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../../public"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../public/tier0"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../public/tier1")
target_link_libraries(shaderapidx11 PRIVATE shaderapidx11_device user32
    scp_sdk_tier1
    scp_sdk_vstdlib)

add_executable(dx11_snapshot_test EXCLUDE_FROM_ALL tests/snapshot_cache.cpp)
target_link_libraries(dx11_snapshot_test PRIVATE shaderapidx11_device user32
    scp_sdk_tier1
    scp_sdk_vstdlib)

add_executable(dx11_screen_fx_test EXCLUDE_FROM_ALL tests/screen_fx.cpp)
target_link_libraries(dx11_screen_fx_test PRIVATE shaderapidx11_device user32
    scp_sdk_tier1 scp_sdk_vstdlib)

set_property(TARGET shaderapidx11_device shaderapidx11 dx11_snapshot_test dx11_screen_fx_test
    PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
