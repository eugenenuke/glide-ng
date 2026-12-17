if(NOT WIN32)
    # --- Self-Contained Test Library Compatibility Layer (tlib_compat) ---
    add_library(tlib_compat STATIC 
        tlib_compat.cpp
    )
    target_link_libraries(tlib_compat PRIVATE glide_warnings)
    target_include_directories(tlib_compat PUBLIC 
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )

    # --- Shared Diagnostic Helper for Glide 2.x ---
    add_library(tool_info2 STATIC DiagnosticInfo.cpp)
    target_compile_definitions(tool_info2 PRIVATE GLIDE_VERSION=2)
    target_link_libraries(tool_info2 PRIVATE glide_warnings PUBLIC ${CMAKE_DL_LIBS})
    target_include_directories(tool_info2 PUBLIC 
        "${CMAKE_CURRENT_SOURCE_DIR}" 
        "${CMAKE_SOURCE_DIR}/include/glide2"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
    )

    # --- Shared Diagnostic Helper for Glide 3.x ---
    add_library(tool_info3 STATIC DiagnosticInfo.cpp)
    target_compile_definitions(tool_info3 PRIVATE GLIDE_VERSION=3)
    target_link_libraries(tool_info3 PRIVATE glide_warnings)
    target_include_directories(tool_info3 PUBLIC 
        "${CMAKE_CURRENT_SOURCE_DIR}" 
        "${CMAKE_SOURCE_DIR}/include/glide3"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
    )

    add_subdirectory(glidegears)
    add_subdirectory(glidecube)
endif()

# Helper macro to configure portable C99 tools across Linux & Win32
function(configure_glide_c99_tool TARGET_NAME GLIDE_VER NEED_MATH)
    set_target_properties(${TARGET_NAME} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
    target_compile_definitions(${TARGET_NAME} PRIVATE GLIDE_VERSION=${GLIDE_VER})
    target_link_libraries(${TARGET_NAME} PRIVATE glide_warnings)
    if(WIN32)
        if(GLIDE_VER EQUAL 2)
            # Win32 Glide 2 tools dynamically load glide2x.dll via LoadLibraryA
            add_dependencies(${TARGET_NAME} glide2x)
        else()
            # Win32 Glide 3 tools link against canonical 3dfx _Func@N import lib
            if(MINGW AND TARGET glide3x_3dfx_implib)
                target_link_libraries(${TARGET_NAME} PRIVATE glide3x_3dfx_implib)
            else()
                target_link_libraries(${TARGET_NAME} PRIVATE glide3x)
            endif()
        endif()
        if(MINGW)
            # Link portable Win32 C99 diagnostic/conformance tools against classic
            # MSVCRT.DLL (when the toolchain defaults to UCRT) and i586 baseline
            # so they run natively on Windows 98 / ME / 2000 / XP as well as modern Windows/Wine.
            include(CheckCCompilerFlag)
            check_c_compiler_flag("-mcrtdll=msvcrt-os" GLIDE_MINGW_HAS_MSVCRT_OS)
            if(GLIDE_MINGW_HAS_MSVCRT_OS)
                target_compile_options(${TARGET_NAME} PRIVATE -mcrtdll=msvcrt-os -march=i586)
                target_link_options(${TARGET_NAME} PRIVATE -mcrtdll=msvcrt-os -static -mstackrealign)
            else()
                target_compile_options(${TARGET_NAME} PRIVATE -march=i586)
                target_link_options(${TARGET_NAME} PRIVATE -static -mstackrealign)
            endif()
        endif()
    else()
        if(GLIDE_VER EQUAL 2)
            target_link_libraries(${TARGET_NAME} PRIVATE glide2x ${CMAKE_DL_LIBS})
        else()
            target_link_libraries(${TARGET_NAME} PRIVATE glide3x ${CMAKE_DL_LIBS})
        endif()
        if(NEED_MATH)
            target_link_libraries(${TARGET_NAME} PRIVATE m)
        endif()
    endif()
endfunction()

# --- Glide 2.x System Info Tool (Unified Pure C99) ---
add_executable(glide2_info glide_info/glide_info.c)
configure_glide_c99_tool(glide2_info 2 FALSE)
target_include_directories(glide2_info PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide2"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
)

# --- Glide 3.x System Info Tool (Unified Pure C99) ---
add_executable(glide3_info glide_info/glide_info.c)
configure_glide_c99_tool(glide3_info 3 FALSE)
target_include_directories(glide3_info PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide3"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
)

# --- Optional DOS/32 CauseWay glide_info.exe (Open Watcom v2) ---
if(NOT WIN32)
add_dos_glide_executable(glide_info
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_info/glide_info.c"
    INCLUDES
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/include/glide2"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
        "${CMAKE_CURRENT_SOURCE_DIR}/common"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/include/glide_ng/env_vars.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide_tool_platform.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide2_dos_ovl.h"
)
endif()

# --- Glide 2.x Benchmark Suite (Unified Pure C99) ---
set(GLIDE_BENCH_SOURCES
    glide_bench/glide_bench.c
    glide_bench/bench_hud.c
    glide_bench/bench_scenes.c
)

add_executable(glide2_bench ${GLIDE_BENCH_SOURCES})
configure_glide_c99_tool(glide2_bench 2 TRUE)
target_include_directories(glide2_bench PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide2"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench"
)

# --- Glide 3.x Benchmark Suite (Unified Pure C99) ---
add_executable(glide3_bench ${GLIDE_BENCH_SOURCES})
configure_glide_c99_tool(glide3_bench 3 TRUE)
target_include_directories(glide3_bench PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide3"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench"
)

# --- Optional DOS/32 CauseWay glide_bench.exe (Open Watcom v2) ---
if(NOT WIN32)
add_dos_glide_executable(glide_bench
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench/glide_bench.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench/bench_hud.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench/bench_scenes.c"
    INCLUDES
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/include/glide2"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
        "${CMAKE_CURRENT_SOURCE_DIR}/common"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide_tool_platform.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide2_dos_ovl.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_bench/glide_bench.h"
)
endif()

# --- Glide 2.x Environment Variable Verifier (Unified Pure C99) ---
add_executable(glide2_envtest glide_envtest/glide_envtest.c)
configure_glide_c99_tool(glide2_envtest 2 FALSE)
target_include_directories(glide2_envtest PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide2"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
)

# --- Glide 3.x Environment Variable Verifier (Unified Pure C99) ---
add_executable(glide3_envtest glide_envtest/glide_envtest.c)
configure_glide_c99_tool(glide3_envtest 3 FALSE)
target_include_directories(glide3_envtest PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide3"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
)

# --- Optional DOS/32 CauseWay glide_envtest.exe (Open Watcom v2) ---
if(NOT WIN32)
add_dos_glide_executable(glide_envtest
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_envtest/glide_envtest.c"
    INCLUDES
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/include/glide2"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
        "${CMAKE_CURRENT_SOURCE_DIR}/common"
    DEPENDS
        "${CMAKE_SOURCE_DIR}/include/glide_ng/env_vars.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide_tool_platform.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide2_dos_ovl.h"
)
endif()

# --- Glide 2.11 Conformance Test Suite (Standalone Pure C99) ---
add_executable(glide211_conformance glide_conformance/glide211_conformance.c)
set_target_properties(glide211_conformance PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
target_link_libraries(glide211_conformance PRIVATE glide_warnings)
target_include_directories(glide211_conformance PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide211"
    "${CMAKE_SOURCE_DIR}/include/glide2"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
)
if(WIN32)
    add_dependencies(glide211_conformance glide)
    if(MINGW)
        include(CheckCCompilerFlag)
        check_c_compiler_flag("-mcrtdll=msvcrt-os" GLIDE_MINGW_HAS_MSVCRT_OS)
        if(GLIDE_MINGW_HAS_MSVCRT_OS)
            target_compile_options(glide211_conformance PRIVATE -mcrtdll=msvcrt-os -march=i586)
            target_link_options(glide211_conformance PRIVATE -mcrtdll=msvcrt-os -static -mstackrealign)
        else()
            target_compile_options(glide211_conformance PRIVATE -march=i586)
            target_link_options(glide211_conformance PRIVATE -static -mstackrealign)
        endif()
    endif()
else()
    target_link_libraries(glide211_conformance PRIVATE glide ${CMAKE_DL_LIBS} m)
endif()

# --- Glide 2.x / 3.x Conformance Test Suite (Unified Pure C99) ---
set(GLIDE_CONFORMANCE_SOURCES
    glide_conformance/conformance_main.c
    glide_conformance/conformance_helpers.c
    glide_conformance/conformance_specs.c
    glide_conformance/tests_abi.c
    glide_conformance/tests_gu.c
    glide_conformance/tests_raster.c
    glide_conformance/tests_combine_fog.c
    glide_conformance/tests_tex_lfb.c
    glide_conformance/tests_vsa100.c
)

add_executable(glide2_conformance ${GLIDE_CONFORMANCE_SOURCES})
configure_glide_c99_tool(glide2_conformance 2 TRUE)
target_include_directories(glide2_conformance PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide2"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance"
)

add_executable(glide3_conformance ${GLIDE_CONFORMANCE_SOURCES})
configure_glide_c99_tool(glide3_conformance 3 TRUE)
target_include_directories(glide3_conformance PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/include/glide3"
    "${CMAKE_SOURCE_DIR}/include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance"
)

if(NOT WIN32)
add_dos_glide_executable(glide_conformance
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/conformance_main.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/conformance_helpers.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/conformance_specs.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/tests_abi.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/tests_gu.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/tests_raster.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/tests_combine_fog.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/tests_tex_lfb.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/tests_vsa100.c"
    INCLUDES
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/include/glide2"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
        "${CMAKE_CURRENT_SOURCE_DIR}/common"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide_tool_platform.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/common/glide2_dos_ovl.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/glide_conformance/conformance.h"
)
if(BUILD_TESTING)
    add_test(
        NAME Glide211Conformance
        COMMAND $<TARGET_FILE:glide211_conformance> --strict
    )
    set_tests_properties(Glide211Conformance PROPERTIES
        ENVIRONMENT "GLIDE_NG_HEADLESS=1"
        TIMEOUT 30
    )
    add_test(
        NAME Glide2Conformance
        COMMAND $<TARGET_FILE:glide2_conformance> --strict
    )
    set_tests_properties(Glide2Conformance PROPERTIES
        ENVIRONMENT "GLIDE_NG_HEADLESS=1"
        TIMEOUT 30
    )
    add_test(
        NAME Glide3ConformanceVoodoo5
        COMMAND $<TARGET_FILE:glide3_conformance> --strict
    )
    set_tests_properties(Glide3ConformanceVoodoo5 PROPERTIES
        ENVIRONMENT "GLIDE_NG_HEADLESS=1;GLIDE_NG_CARD_MODEL=Voodoo5"
        TIMEOUT 30
    )
endif()

install(TARGETS
    glide2_info glide3_info
    glide2_bench glide3_bench
    glide2_envtest glide3_envtest
    glide211_conformance glide2_conformance glide3_conformance
    glide2_cube glide3_cube
    glide2_gears glide3_gears
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    COMPONENT tools
)
endif()



# add_subdirectory(snake)
