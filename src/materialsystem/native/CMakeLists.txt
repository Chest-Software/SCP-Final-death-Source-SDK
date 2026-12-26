# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
cmake_minimum_required(VERSION 3.23)
project(scp_native_materialsystem LANGUAGES C CXX)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The Source test ABI requires MSVC x64")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(sdk "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(header "${sdk}/public/materialsystem/imaterialsystem.h")
set(fallback "${CMAKE_CURRENT_BINARY_DIR}/unsupported.inc")
add_custom_command(OUTPUT "${fallback}"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/interfaces.py" "${header}" "${fallback}"
    DEPENDS interfaces.py "${header}" "${sdk}/public/materialsystem/imaterial.h"
            "${sdk}/public/materialsystem/itexture.h" VERBATIM)
option(SCP_NATIVE_ASAN_CRT "Disable the engine CRT override for a separate, instrumented diagnostic build" OFF)
add_library(materialsystem SHARED materialsystem.cpp "${fallback}")
if(NOT SCP_NATIVE_ASAN_CRT)
    target_sources(materialsystem PRIVATE "${sdk}/public/tier0/memoverride.cpp")
elseif(NOT CMAKE_CXX_FLAGS MATCHES "/fsanitize=address")
    message(FATAL_ERROR "SCP_NATIVE_ASAN_CRT is diagnostic-only; enable MSVC AddressSanitizer")
endif()
# The SDK's tier1 and VTF static libraries use the static MSVC runtime.
set_property(TARGET materialsystem PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
get_filename_component(_scp_default_shaderapi "${CMAKE_CURRENT_LIST_DIR}/../shaderapidx11" ABSOLUTE)
set(SCP_DX11_SHADERAPI_SOURCE_DIR "${_scp_default_shaderapi}" CACHE PATH "ShaderAPI source checkout to build and test with Native MaterialSystem")
get_filename_component(_scp_dx11_shaderapi "${SCP_DX11_SHADERAPI_SOURCE_DIR}" REALPATH
    BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT EXISTS "${_scp_dx11_shaderapi}/CMakeLists.txt" OR NOT EXISTS "${_scp_dx11_shaderapi}/sdk_windows.cmake")
    message(FATAL_ERROR "SCP_DX11_SHADERAPI_SOURCE_DIR is not a compatible ShaderAPI source directory: ${_scp_dx11_shaderapi}")
endif()
get_filename_component(_scp_backend_sdk "${_scp_dx11_shaderapi}/../.." ABSOLUTE)
# Refuse to pair checkouts with unreviewed changes to the common exported ABI.
foreach(_contract IN ITEMS shaderapi/IShaderDevice.h shaderapi/ishaderapi.h shaderapi/ishaderutil.h
                           materialsystem/imaterialsystem.h materialsystem/imaterial.h
                           materialsystem/imaterialsystemhardwareconfig.h materialsystem/imesh.h)
    file(SHA256 "${sdk}/public/${_contract}" _front_sha)
    file(SHA256 "${_scp_backend_sdk}/public/${_contract}" _back_sha)
    if(NOT _front_sha STREQUAL _back_sha)
        message(FATAL_ERROR "MaterialSystem/ShaderAPI header mismatch: ${_contract}")
    endif()
endforeach()
message(STATUS "Native MaterialSystem paired ShaderAPI source: ${_scp_dx11_shaderapi}")
include("${_scp_dx11_shaderapi}/sdk_windows.cmake")
foreach(lib IN ITEMS vtf bitmap mathlib tier1 vstdlib tier0)
    scp_sdk_dependency(${lib})
endforeach()
foreach(lib IN ITEMS vtf bitmap mathlib tier1 vstdlib)
    target_link_libraries(materialsystem PRIVATE scp_sdk_${lib})
endforeach()
target_include_directories(materialsystem PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
add_executable(material_probe probe.cpp)
target_link_libraries(material_probe PRIVATE scp_sdk_tier1 scp_sdk_vstdlib)
set_property(TARGET material_probe PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
# This pair accepts only native D3D11 programs. Select the backend before its
# dependency graph is built, so DXUP and the VCS loader are never linked.
set(SCP_NATIVE_MATERIALS ON)
add_subdirectory("${_scp_dx11_shaderapi}" renderer EXCLUDE_FROM_ALL)
find_program(FXC fxc HINTS "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64" REQUIRED)
foreach(entry IN ITEMS world_vs world_ps ui_vs ui_color_vs ui_ps shadow_ps
                       model_vs model_packed_vs model_skin_vs model_packed_skin_vs model_ps
                       model_baked_vs model_packed_baked_vs model_skin_baked_vs model_packed_skin_baked_vs)
    string(REGEX MATCH "(vs|ps)$" stage "${entry}")
    set(out "${CMAKE_CURRENT_BINARY_DIR}/${entry}.inc")
    add_custom_command(OUTPUT "${out}"
        COMMAND "${FXC}" /nologo /T ${stage}_5_0 /E ${entry} /Vn ${entry}
            /Fh "${out}" "${CMAKE_CURRENT_SOURCE_DIR}/world.hlsl"
        DEPENDS world.hlsl VERBATIM)
    list(APPEND world_headers "${out}")
endforeach()
# NMake's generated compiler depfile can miss headers when regenerating from
# an older build tree. These files are local inputs of the native translation unit.
set_property(SOURCE materialsystem.cpp APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/video_controls.h;${CMAKE_CURRENT_SOURCE_DIR}/library.h;${CMAKE_CURRENT_SOURCE_DIR}/context.h;${CMAKE_CURRENT_SOURCE_DIR}/variable.h;${CMAKE_CURRENT_SOURCE_DIR}/targets.h;${CMAKE_CURRENT_SOURCE_DIR}/atlas.h;${CMAKE_CURRENT_SOURCE_DIR}/../shaderapidx11/d3d11_failure_log.h")
add_custom_target(world_shaders DEPENDS ${world_headers})
add_dependencies(shaderapidx11_device world_shaders)
target_include_directories(shaderapidx11_device PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set_target_properties(shaderapidx11 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
add_dependencies(material_probe materialsystem shaderapidx11 dx11_screen_fx_test dx11_snapshot_test)
foreach(target IN ITEMS materialsystem material_probe)
    target_compile_features(${target} PRIVATE cxx_std_17)
    target_compile_definitions(${target} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX PLATFORM_64BITS COMPILER_MSVC COMPILER_MSVC64)
    target_include_directories(${target} PRIVATE "${sdk}/public" "${sdk}/public/tier0" "${sdk}/public/tier1")
    target_link_libraries(${target} PRIVATE user32 scp_sdk_tier0)
endforeach()
set(DX11_RUNTIME "${CMAKE_CURRENT_SOURCE_DIR}/../../../../native-runtime/bin/x64" CACHE PATH "Directory containing shaderapidx11.dll")
enable_testing()
add_test(NAME materialsystem_dx11 COMMAND material_probe "${DX11_RUNTIME}" "${DX11_RUNTIME}/../../scp")
add_test(NAME materialsystem_lockdown COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/map_probe.py"
    "$<TARGET_FILE:material_probe>" "${DX11_RUNTIME}" "${DX11_RUNTIME}/../../scp")
add_test(NAME materialsystem_site19 COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/map_probe.py"
    "$<TARGET_FILE:material_probe>" "${DX11_RUNTIME}" "${DX11_RUNTIME}/../../scp" scp_site19_a1)
set_tests_properties(materialsystem_dx11 materialsystem_lockdown materialsystem_site19 PROPERTIES TIMEOUT 90
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${DX11_RUNTIME}")

add_executable(dx11_loading_frame_test "${_scp_dx11_shaderapi}/tests/loading_frame.cpp")
set_property(TARGET dx11_loading_frame_test PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
target_link_libraries(dx11_loading_frame_test PRIVATE shaderapidx11_device user32 scp_sdk_tier1 scp_sdk_vstdlib)
add_test(NAME materialsystem_loading_frame COMMAND dx11_loading_frame_test)
add_test(NAME materialsystem_screen_fx COMMAND dx11_screen_fx_test --check)
add_test(NAME materialsystem_snapshot COMMAND dx11_snapshot_test)
set_tests_properties(materialsystem_screen_fx materialsystem_snapshot PROPERTIES TIMEOUT 60
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${DX11_RUNTIME}")
set_tests_properties(materialsystem_loading_frame PROPERTIES TIMEOUT 20
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${DX11_RUNTIME}")

# Optional on an installation that actually includes the stock vehicle asset.
# The probe renders the real bind-pose model, not an engine/gameplay frame.
if(EXISTS "${DX11_RUNTIME}/vpk.exe" AND EXISTS "${DX11_RUNTIME}/../../scp/hl2_misc_dir.vpk")
    add_test(NAME materialsystem_site19_vehicle COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/model_asset_probe.py"
        "$<TARGET_FILE:material_probe>" "${DX11_RUNTIME}" "${DX11_RUNTIME}/../../scp" "${CMAKE_CURRENT_BINARY_DIR}/site19_vehicle.ppm")
    set_tests_properties(materialsystem_site19_vehicle PROPERTIES TIMEOUT 90 ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${DX11_RUNTIME}")
endif()
