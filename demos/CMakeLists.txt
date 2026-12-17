# =====================================================================
# glide-ng: Interactive Showcase Demos CMake Configuration
# =====================================================================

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

install(TARGETS
    glide2_fog glide2_gamma glide2_mipmap
    glide3_state glide3_extensions
    RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/glide-ng/demos"
    COMPONENT demos
)
