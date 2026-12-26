# Copyright (c) 2026 Chest-Software (REKISX)
# SPDX-License-Identifier: LicenseRef-MITNC-1.0
# Windows link dependencies for the experimental Source renderer.
# The static C++ libraries come from the current SDK checkout when not supplied.
include_guard(GLOBAL)

get_filename_component(_scp_default_sdk_lib "${CMAKE_CURRENT_LIST_DIR}/../../lib/public/x64" ABSOLUTE)
set(SCP_SDK_LIBRARY_DIR "${_scp_default_sdk_lib}" CACHE PATH
    "Directory of Windows x64 Source SDK libraries (official Valve vtf/bitmap and tier0/vstdlib import libraries)")
unset(_scp_default_sdk_lib)

function(scp_sdk_dependency name)
    set(target "scp_sdk_${name}")
    if(TARGET "${target}")
        return()
    endif()

    set(prebuilt "${SCP_SDK_LIBRARY_DIR}/${name}.lib")
    if(EXISTS "${prebuilt}")
        add_library("${target}" UNKNOWN IMPORTED GLOBAL)
        set_target_properties("${target}" PROPERTIES IMPORTED_LOCATION "${prebuilt}")
        return()
    endif()

    if(NOT name MATCHES "^(tier1|mathlib)$")
        message(FATAL_ERROR
            "Missing Windows x64 Source SDK library: ${prebuilt}. "
            "Point SCP_SDK_LIBRARY_DIR at the compatible official Valve SDK x64 libraries. "
            "tier1 and mathlib can be built from this checkout.")
    endif()

    # Match the Windows source lists in tier1.vpc / mathlib.vpc (SOURCESDK).
    get_filename_component(sdk "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../.." ABSOLUTE)
    if(name STREQUAL "tier1")
        set(files bitbuf newbitbuf byteswap characterset checksum_crc checksum_md5
            checksum_sha1 commandbuffer convar datamanager diff exprevaluator generichash
            ilocalize interface KeyValues keyvaluesjson kvpacker lzmaDecoder mempool
            memstack NetAdr splitstring processor_detect rangecheckedvar reliabletimer
            stringpool strtools strtools_unicode tier1 tokenreader sparsematrix uniqueid
            utlbuffer utlbufferutil utlstring utlsymbol utlbinaryblock snappy
            snappy-sinksource snappy-stubs-internal)
        set(extra "${sdk}/utils/lzma/C/LzmaDec.c")
        set(kind TIER1_STATIC_LIB)
    else()
        set(files color_conversion halton lightdesc mathlib_base powsse
            sparse_convolution_noise sseconst sse ssenoise 3dnow anorms bumpvects
            IceKey imagequant polyhedron quantize randsse spherical simdvectormatrix
            vector vmatrix almostequal)
        set(kind MATHLIB_LIB)
    endif()
    foreach(stem IN LISTS files)
        list(APPEND extra "${sdk}/${name}/${stem}.cpp")
    endforeach()
    add_library("${target}" STATIC ${extra})
    set_property(TARGET "${target}" PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
    target_compile_features("${target}" PRIVATE cxx_std_17)
    target_compile_options("${target}" PRIVATE /utf-8 /Zc:__cplusplus)
    target_compile_definitions("${target}" PRIVATE SOURCESDK "${kind}"
        WIN32 WIN64 PLATFORM_64BITS COMPILER_MSVC COMPILER_MSVC64)
    target_include_directories("${target}" PRIVATE "${sdk}/public"
        "${sdk}/public/tier0" "${sdk}/public/tier1" "${sdk}/public/mathlib" "${sdk}/common")
    scp_sdk_dependency(tier0)
    target_link_libraries("${target}" PRIVATE scp_sdk_tier0)
    if(name STREQUAL "tier1")
        scp_sdk_dependency(vstdlib)
        target_link_libraries("${target}" PRIVATE scp_sdk_vstdlib rpcrt4 ws2_32)
    endif()
endfunction()
