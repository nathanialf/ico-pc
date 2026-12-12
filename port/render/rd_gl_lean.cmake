# rd_gl_lean.cmake: which lean entries made under Vulkan the OpenGL library's backends
# make too (rd_gl_lean.c, rd_gl_lean.h; docs/port/RENDER_PERF_4.md, "The lean entries on
# OpenGL and OpenGL ES"), included from port/render/CMakeLists.txt (a file of its own:
# that file is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_gl_lean.c)

# rd_gl_lean_test (ctest rd_gl_lean, CPU): ICO_RD_GL_LEAN's words, the units each backend
# kind makes (Vulkan every one, OpenGL and OpenGL ES every one outside a release candidate's
# build and the word's units alone inside one, "0", "off" or "none" none, Direct3D none)
add_executable(rd_gl_lean_test test/rd_gl_lean_test.c)
target_compile_options(rd_gl_lean_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_gl_lean_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_gl_lean_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_gl_lean_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_gl_lean COMMAND rd_gl_lean_test)
endif()

# rd_gl_lean_gles_selftest, rd_gl_lean_gl_selftest (test/rd_shadow_selftest.cmake through
# rd_fog_selftest_test, whose fog self-test's first run runs the volumes' and the
# composites' own after the shadow count's): on OpenGL ES 3.2 and on OpenGL (llvmpipe), with
# no switch, the units taken by the build's default ("gl lean: ... the glow's paste the
# shadow volumes the shadow composites (the build's default"), the volumes' and the
# composites' self-tests passed and each unit on by the build's default (the path the
# phone's OpenGL ES takes); rd_gl_lean_gles_selftest_sabotage: on OpenGL ES the volumes'
# self-test sabotaged (ICO_RD_VOLUME_FS=sabotage) and the composites' entry drawing with its
# second blend output lost (ICO_GL_FAKE_DUAL_LOST=sprite_comp_ps, gl_resource.c: what the
# Adreno 640's OpenGL ES drew for sprite_ps in the flat self-test): each refused by its own
# self-test, off with the failure logged; rd_gl_lean_gles_paste_sabotage: on OpenGL ES the
# glow paste's start-up self-test (rd_paste_spec.c, the start checks' "paste") sabotaged
# (ICO_RD_PASTE_SPEC=sabotage: one band's FIX moved), which must name the texel it found and
# leave the paste to fx_frame_ps, the units line still naming the paste (the build's
# default asked it).  The shadow count's lines matched loosely, as rd_volume_fs_selftest
# matches them.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_fog_selftest_test AND ICO_RHI_OPENGL AND TARGET ico_rhi_opengl)
    set(_gl_lean_env "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _gl_lean_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    set(_gl_lean_units "gl lean: OpenGL( ES)? makes the lean entries made under Vulkan for: the glow's paste the shadow volumes the shadow composites \\(the build's default")
    set(_gl_lean_vol "no colour output, no discard\\): on \\(the build's default; self-test passed: ")
    set(_gl_lean_comp "sprite_ps's path for them alone\\): on \\(the build's default; self-test passed: ")
    set(_gl_lean_tests "")
    if(ICO_SHADERS_GLSL)
        add_test(NAME rd_gl_lean_gl_selftest
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                         "-DPATH=(one|seven) draws?" "-DRESULTS=[^)]*" "-DEXTRA=${_gl_lean_units}"
                         "-DEXTRA2=${_gl_lean_vol}" "-DEXTRA3=${_gl_lean_comp}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
        set_tests_properties(rd_gl_lean_gl_selftest PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengl;${_gl_lean_env}" LABELS gl)
        list(APPEND _gl_lean_tests rd_gl_lean_gl_selftest)
    endif()
    if(ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL_ES AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(_gl_lean_es "ICO_RHI_BACKEND=opengles" "ICO_GL_EXPECT_CONTEXT=es3.2" ${_gl_lean_env})
        add_test(NAME rd_gl_lean_gles_selftest
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                         "-DPATH=(one|seven) draws?" "-DRESULTS=[^)]*" "-DEXTRA=${_gl_lean_units}"
                         "-DEXTRA2=${_gl_lean_vol}" "-DEXTRA3=${_gl_lean_comp}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
        add_test(NAME rd_gl_lean_gles_selftest_sabotage
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                         "-DPATH=(one|seven) draws?" "-DRESULTS=[^)]*"
                         "-DEXTRA=no colour output, no discard\\): off until its self-test passes \\(ICO_RD_VOLUME_FS=sabotage; self-test failed at texel "
                         "-DEXTRA2=composites: self-test failed: SCENE differs at [1-9][0-9]* of [0-9]+ texels"
                         "-DEXTRA3=sprite_ps's path for them alone\\): off until its self-test passes \\(the build's default; self-test failed at texel "
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
        add_test(NAME rd_gl_lean_gles_paste_sabotage
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                         "-DPATH=(one|seven) draws?" "-DRESULTS=[^)]*"
                         "-DEXTRA=paste: self-test failed at texel [0-9]+ \\([0-9]+, [0-9]+\\) of case [a-z0-9-]+ \\([0-9]+x[0-9]+\\): [0-9A-F]+ for [0-9A-F]+ \\(ICO_RD_PASTE_SPEC=sabotage\\): fx_frame_ps draws the paste"
                         "-DEXTRA2=gl lean: OpenGL ES makes the lean entries made under Vulkan for: the glow's paste"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
        set(_gl_lean_es_s ${_gl_lean_es} "ICO_RD_VOLUME_FS=sabotage" "ICO_GL_FAKE_DUAL_LOST=sprite_comp_ps")
        set_tests_properties(rd_gl_lean_gles_selftest PROPERTIES ENVIRONMENT "${_gl_lean_es}"
                             LABELS "gl;gles")
        set_tests_properties(rd_gl_lean_gles_selftest_sabotage PROPERTIES
                             ENVIRONMENT "${_gl_lean_es_s}" LABELS "gl;gles")
        set_tests_properties(rd_gl_lean_gles_paste_sabotage PROPERTIES
                             ENVIRONMENT "${_gl_lean_es};ICO_RD_PASTE_SPEC=sabotage"
                             LABELS "gl;gles")
        list(APPEND _gl_lean_tests rd_gl_lean_gles_selftest rd_gl_lean_gles_selftest_sabotage
             rd_gl_lean_gles_paste_sabotage)
    endif()
    if(_gl_lean_tests)
        set_tests_properties(${_gl_lean_tests} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 300)
    endif()
endif()
