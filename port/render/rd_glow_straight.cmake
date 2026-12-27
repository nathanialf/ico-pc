# rd_glow_straight.cmake: the glow's paste, its mask and the constant fold by straight-line entries
# over their inside, fx_paste_straight_ps, fx_mask_straight_ps and fx_const_straight_ps
# (rd_glow_straight.c, rd_glow_straight.h; port/shaders/glow_straight.hlsl; docs/port/RENDER_PERF_2.md,
# "The glow's paste, its mask and the constant fold"), included from rd_crack_work.cmake.
#
# rd_glow_straight_test (rd_glow_straight): the pure parts (CPU).  rd_glow_straight_ab
# (test/rd_glow_straight_ab.cmake): the fixtures of test/fixtures/lists/glow_straight.txt with the
# entries on (ICO_RD_GLOW_STRAIGHT=1) against off (=0) at the Pixel 4 XL's setting with and without
# the local read, Enhanced 2x and without dual-source blending, byte for byte, the path ran;
# rd_glow_straight_sabotage: refused, none split, the same bytes.  No device: SKIP.
# The clean-up skipped in a lamps picture (rd_glow_cleanup.c, rd_glow_cleanup.h; docs/port/
# RENDER_PERF_2.md, "The glow's clean-up skipped in a lamps picture") rides here, with its start-up
# self-test (rd_glow_selftest.c).
target_sources(ico_render PRIVATE rd_glow_straight.c rd_glow_cleanup.c rd_glow_selftest.c)

add_executable(rd_glow_straight_test test/rd_glow_straight_test.c)
target_compile_options(rd_glow_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_glow_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_glow_straight_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_glow_straight_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_glow_straight_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_glow_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_glow_straight COMMAND rd_glow_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_gls ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_straight_${_gls}")
        set(_gls_sab "")
        if(_gls STREQUAL "sabotage")
            set(_gls_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_glow_straight_${_gls}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_straight_${_gls}"
                         ${_gls_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_straight_ab.cmake")
        set_tests_properties(rd_glow_straight_${_gls} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_glow_straight_${_gls} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    # rd_glow_cleanup_ab (test/rd_glow_cleanup_ab.cmake): the clean-up skip on against off on the
    # fixtures of test/fixtures/lists/glow_cleanup.txt at the Pixel 4 XL's setting with the
    # start-up checks: its self-test passed, sprites left out (the path ran), the same bytes.
    add_test(NAME rd_glow_cleanup_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_cleanup.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_cleanup_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_cleanup_ab.cmake")
    set_tests_properties(rd_glow_cleanup_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_glow_cleanup_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
    # rd_glow_cleanup_ab_gl: the same on OpenGL (llvmpipe), where fx_paste_ps is not made and the
    # self-test draws the paste by fx_frame_ps (rd_glow_selftest.c pasteKey; issue 233: it asked
    # for fx_paste_ps's pipeline there, which failed, and the skip was off for the run)
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        add_test(NAME rd_glow_cleanup_ab_gl
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_cleanup.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gl/glow_cleanup_ab"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_cleanup_ab.cmake")
        set_tests_properties(rd_glow_cleanup_ab_gl PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 600 LABELS gl
                             ENVIRONMENT "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()

# rd_straight_1x_ab, _gl, _gles (test/rd_straight_1x_ab.cmake): these entries and
# rd_fx_straight.c's at Original's 1x on the frames of lists/straight_1x.txt
# against the entries they replace whole, byte for byte
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_s1x ab gl gles)
        if(NOT _s1x STREQUAL "ab" AND NOT (ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl))
            continue()
        endif()
        set(_s1x_api "")
        set(_s1x_env "${_dc_env}")
        set(_s1x_labels "")
        if(_s1x STREQUAL "gl")
            set(_s1x_api -DAPI=gl)
            set(_s1x_labels gl)
            set(_s1x_env "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        elseif(_s1x STREQUAL "gles")
            set(_s1x_api -DAPI=gles)
            set(_s1x_labels "gl;gles")
            set(_s1x_env "ICO_RHI_BACKEND=opengles;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/straight_1x_${_s1x}")
        add_test(NAME rd_straight_1x_${_s1x}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/straight_1x.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/straight_1x_${_s1x}" ${_s1x_api}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_straight_1x_ab.cmake")
        set_tests_properties(rd_straight_1x_${_s1x} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 1200)
        if(_s1x_labels)
            set_tests_properties(rd_straight_1x_${_s1x} PROPERTIES LABELS "${_s1x_labels}")
        endif()
        if(_s1x_env)
            set_tests_properties(rd_straight_1x_${_s1x} PROPERTIES ENVIRONMENT "${_s1x_env}")
        endif()
    endforeach()
endif()
