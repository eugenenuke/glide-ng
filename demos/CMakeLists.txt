# =====================================================================
# glide-ng: Interactive Showcase Demos CMake Configuration
# =====================================================================

if(NOT WIN32)
# --- Glide 2.x Interactive Fog Showcase ---
add_executable(glide2_fog glide2_fog.cpp)
target_include_directories(glide2_fog PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/glide2"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools"
)
target_compile_definitions(glide2_fog PRIVATE __linux__)
target_link_libraries(glide2_fog PRIVATE
    glide_warnings
    glide2x
    tool_info2
    tlib_compat
    ${CMAKE_DL_LIBS}
    -lm
)

# --- Glide 2.x Interactive Gamma / RAMDAC LUT Showcase ---
add_executable(glide2_gamma glide2_gamma.cpp)
target_include_directories(glide2_gamma PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/glide2"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools"
)
target_compile_definitions(glide2_gamma PRIVATE __linux__)
target_link_libraries(glide2_gamma PRIVATE
    glide_warnings
    glide2x
    tool_info2
    tlib_compat
    ${CMAKE_DL_LIBS}
    -lm
)

# --- Glide 2.x Interactive Perspective Mipmapping Showcase ---
add_executable(glide2_mipmap glide2_mipmap.cpp)
target_include_directories(glide2_mipmap PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/glide2"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools"
)
target_compile_definitions(glide2_mipmap PRIVATE __linux__)
target_link_libraries(glide2_mipmap PRIVATE
    glide_warnings
    glide2x
    tool_info2
    tlib_compat
    ${CMAKE_DL_LIBS}
    -lm
)

# --- Glide 3.x Interactive State & Clip-Coord Showcase ---
add_executable(glide3_state glide3_state.cpp)
target_include_directories(glide3_state PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/glide3"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools"
)
target_compile_definitions(glide3_state PRIVATE __linux__ GLIDE_VERSION=3)
target_link_libraries(glide3_state PRIVATE
    glide_warnings
    glide3x
    tool_info3
    tlib_compat
    ${CMAKE_DL_LIBS}
    -lm
)

# --- Glide 3.x Interactive Extensions Showcase (TEXMIRROR / CHROMA_RANGE / PALETTE6666) ---
add_executable(glide3_extensions glide3_extensions.cpp)
target_include_directories(glide3_extensions PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/3dfx"
    "${CMAKE_CURRENT_SOURCE_DIR}/../include/glide3"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools"
)
target_compile_definitions(glide3_extensions PRIVATE __linux__ GLIDE_VERSION=3)
target_link_libraries(glide3_extensions PRIVATE
    glide_warnings
    glide3x
    tool_info3
    tlib_compat
    ${CMAKE_DL_LIBS}
    -lm
)
endif()

# =====================================================================
# The Amber & Chrome Observatory Anthology (Portable Pure C99)
#   Chapters I–II:   Glide 2.x (Linux, Win32, DOS/32 CauseWay)
#   Chapters III–IV: Glide 3.x / VSA-100 (Linux, Win32)
# =====================================================================
if(WIN32 AND MINGW)
    include(CheckCCompilerFlag)
    check_c_compiler_flag("-mcrtdll=msvcrt-os" GLIDE_MINGW_HAS_MSVCRT_OS)
elseif(UNIX AND NOT APPLE)
    find_package(SDL2 QUIET)
    if(NOT SDL2_FOUND)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(OBS_SDL2 QUIET sdl2)
        endif()
    endif()
endif()

function(add_observatory_demo TARGET_NAME SOURCE_REL GLIDE_VER ENABLE_DOS)
    add_executable(${TARGET_NAME} "${SOURCE_REL}")
    set_target_properties(${TARGET_NAME} PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
    target_compile_definitions(${TARGET_NAME} PRIVATE GLIDE_VERSION=${GLIDE_VER})
    target_include_directories(${TARGET_NAME} PRIVATE
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/include/3dfx"
        "${CMAKE_SOURCE_DIR}/include/glide${GLIDE_VER}"
        "${CMAKE_SOURCE_DIR}/tools/common"
        "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common"
    )
    target_link_libraries(${TARGET_NAME} PRIVATE glide_warnings)

    if(WIN32)
        if(GLIDE_VER EQUAL 2)
            add_dependencies(${TARGET_NAME} glide2x)
        else()
            if(MINGW AND TARGET glide3x_3dfx_implib)
                target_link_libraries(${TARGET_NAME} PRIVATE glide3x_3dfx_implib)
            else()
                target_link_libraries(${TARGET_NAME} PRIVATE glide3x)
            endif()
        endif()
        if(MINGW)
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
            target_link_libraries(${TARGET_NAME} PRIVATE glide2x ${CMAKE_DL_LIBS} m)
        else()
            target_link_libraries(${TARGET_NAME} PRIVATE glide3x ${CMAKE_DL_LIBS} m)
        endif()
        if(UNIX AND NOT APPLE)
            if(TARGET SDL2::SDL2)
                target_compile_definitions(${TARGET_NAME} PRIVATE OBS_USE_SDL2)
                target_link_libraries(${TARGET_NAME} PRIVATE SDL2::SDL2)
            elseif(OBS_SDL2_FOUND)
                target_compile_definitions(${TARGET_NAME} PRIVATE OBS_USE_SDL2)
                target_include_directories(${TARGET_NAME} PRIVATE ${OBS_SDL2_INCLUDE_DIRS})
                target_link_libraries(${TARGET_NAME} PRIVATE ${OBS_SDL2_LIBRARIES})
            endif()
        endif()
        if(ENABLE_DOS)
            add_dos_glide_executable(${TARGET_NAME}
                SOURCES
                    "${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_REL}"
                INCLUDES
                    "${CMAKE_SOURCE_DIR}/include"
                    "${CMAKE_SOURCE_DIR}/include/3dfx"
                    "${CMAKE_SOURCE_DIR}/include/glide2"
                    "${CMAKE_SOURCE_DIR}/tools/common"
                    "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common"
                DEPENDS
                    "${CMAKE_SOURCE_DIR}/tools/common/glide_tool_platform.h"
                    "${CMAKE_SOURCE_DIR}/tools/common/glide2_dos_ovl.h"
                    "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common/obs_cli.h"
                    "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common/obs_math.h"
                    "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common/obs_geom.h"
                    "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common/obs_texgen.h"
                    "${CMAKE_CURRENT_SOURCE_DIR}/observatory/common/obs_hud.h"
            )
        endif()
    endif()
endfunction()

add_observatory_demo(obs_01_crucible    observatory/01_foundry_crucible/main.c 2 ON)
add_observatory_demo(obs_02_orrery      observatory/02_orrery_cathedral/main.c 2 ON)
add_observatory_demo(obs_03_tbuffer     observatory/03_pendulum_tbuffer/main.c 3 OFF)
add_observatory_demo(obs_04_celestarium observatory/04_celestarium_mirror/main.c 3 OFF)

if(NOT WIN32)
    install(TARGETS
        glide2_fog glide2_gamma glide2_mipmap
        glide3_state glide3_extensions
        obs_01_crucible obs_02_orrery obs_03_tbuffer obs_04_celestarium
        RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/glide-ng/demos"
        COMPONENT demos
    )
endif()
