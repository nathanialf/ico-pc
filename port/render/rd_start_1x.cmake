# rd_start_1x.cmake: what a device played at Original 1x does not pay for, included from
# rd_lamps.cmake after rd_zero_cut.cmake.
#
# rd_above1x_wait (test/rd_above1x_wait_test.c): a start at 1x keeps the pipelines of the units that
# draw only above 1x out of the start-up set and leaves their checks (rd_start_checks.c kAbove1x);
# the first change above 1x makes those pipelines and runs those checks before a replay draws; with
# ICO_RD_ABOVE1X_WAIT=0 (the tests' way) everything at the start, as before. No device: SKIP.
# rd_display_checks (test/rd_display_checks_test.c): a display change's checks all behind its progress
# screen, one step each; a size chosen again takes the verdicts it had; a start after a run through
# many sizes finds its own lines in the record. rd_display_checks_fail: the same units failing, off
# after a kept verdict as after their check. rd_display_checks_rows: which verdicts a change at
# SCENE's own size leaves standing for the new state (rd_check_state.h). No device: SKIP.
# rd_display_checks_play: the renderer made by the host's thread at the window's size, then the game's
# first frame and changes on a thread that rounds as the game's does: the start's verdicts stand, and
# the first return to the start's size runs no check. No device: SKIP.
# rd_play_scale (test/rd_play_scale_test.c): the scales and every target's size worked out by the
# host's thread and by the game's, bit for bit (port/platform/fpenv_scope.h); with a device, one
# frame's bytes after the start and after two other sizes.
# rd_display_shown (test/rd_display_shown_test.c): the pictures shown around a display change: none
# recorded for the layout before it, byte for byte. rd_display_shown_turned: a blank present after a
# picture on a turned swapchain is turned into the image too. No device: SKIP.
# rd_fades_fold_idle_ab (test/rd_fades_fold_idle_ab.cmake): the fades fold's steps of factor 0 left
# out of the reduction at scale 1 against the same steps run (ICO_RD_FOLD_IDLE=0), every target byte
# for byte. No device: SKIP.
# rd_check_apart, rd_compile_sum: the words of a failed self-test's two pictures (rd_check_apart.h)
# and of the compile time by shader (rd_compile_sum.h), CPU only.
target_sources(ico_render PRIVATE rd_check_apart.c rd_compile_sum.c)
foreach(_t check_apart compile_sum)
    add_executable(rd_${_t}_test test/rd_${_t}_test.c rd_${_t}.c)
    target_include_directories(rd_${_t}_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(rd_${_t}_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    if(UNIX)
        target_link_libraries(rd_${_t}_test PRIVATE m)
    endif()
    if(ICO_RUN_TESTS)
        add_test(NAME rd_${_t} COMMAND rd_${_t}_test)
    endif()
endforeach()

foreach(_t above1x_wait display_checks display_shown play_scale)
    add_executable(rd_${_t}_test test/rd_${_t}_test.c "${CMAKE_SOURCE_DIR}/port/platform/fpenv.c")
    target_compile_options(rd_${_t}_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_${_t}_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
    target_link_libraries(rd_${_t}_test PRIVATE ico_render)
    if(COMMAND ico_copy_sdl3_dll)
        ico_copy_sdl3_dll(rd_${_t}_test)
    endif()
endforeach()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS)
    add_test(NAME rd_above1x_wait COMMAND rd_above1x_wait_test)
    set_tests_properties(rd_above1x_wait PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    add_test(NAME rd_display_checks
             COMMAND rd_display_checks_test "${CMAKE_CURRENT_BINARY_DIR}/rd_display_checks_test.txt")
    add_test(NAME rd_display_checks_fail
             COMMAND rd_display_checks_test
                     "${CMAKE_CURRENT_BINARY_DIR}/rd_display_checks_fail_test.txt" failing)
    add_test(NAME rd_display_checks_rows
             COMMAND rd_display_checks_test
                     "${CMAKE_CURRENT_BINARY_DIR}/rd_display_checks_rows_test.txt" rows)
    add_test(NAME rd_display_checks_play
             COMMAND rd_display_checks_test
                     "${CMAKE_CURRENT_BINARY_DIR}/rd_display_checks_play_test.txt" play)
    add_test(NAME rd_play_scale COMMAND rd_play_scale_test)
    set_tests_properties(rd_display_checks rd_display_checks_fail rd_display_checks_rows
                         rd_display_checks_play rd_play_scale PROPERTIES SKIP_RETURN_CODE 77
                         TIMEOUT 600)
    add_test(NAME rd_display_shown COMMAND rd_display_shown_test)
    add_test(NAME rd_display_shown_turned COMMAND rd_display_shown_test turned)
    set_tests_properties(rd_display_shown rd_display_shown_turned PROPERTIES SKIP_RETURN_CODE 77
                         TIMEOUT 300)
    if(_dc_env)
        set_tests_properties(rd_above1x_wait rd_display_checks rd_display_checks_fail
                             rd_display_checks_rows rd_display_checks_play rd_play_scale
                             rd_display_shown PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
    set_tests_properties(rd_display_shown_turned PROPERTIES ENVIRONMENT
                         "${_dc_env};ICO_VK_FAKE_TRANSFORM=90;ICO_RD_TURN_ALL=1")
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    add_test(NAME rd_fades_fold_idle_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/fades_fold_idle.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fades_fold_idle_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fades_fold_idle_ab.cmake")
    set_tests_properties(rd_fades_fold_idle_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_fades_fold_idle_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()

# rd_fades_fold_thin_ab, _gl, _gles (test/rd_fades_fold_thin_ab.cmake): the fades
# fold with the steps that change no texel left out against every step run, on
# lists/fades_fold_thin.txt, byte for byte
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_fft ab gl gles)
        if(NOT _fft STREQUAL "ab" AND NOT (ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl))
            continue()
        endif()
        set(_fft_api "")
        set(_fft_env "${_dc_env}")
        set(_fft_labels "")
        if(_fft STREQUAL "gl")
            set(_fft_api -DAPI=gl)
            set(_fft_labels gl)
            set(_fft_env "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        elseif(_fft STREQUAL "gles")
            set(_fft_api -DAPI=gles)
            set(_fft_labels "gl;gles")
            set(_fft_env "ICO_RHI_BACKEND=opengles;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fades_fold_thin_${_fft}")
        add_test(NAME rd_fades_fold_thin_${_fft}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fades_fold_thin.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fades_fold_thin_${_fft}" ${_fft_api}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fades_fold_thin_ab.cmake")
        set_tests_properties(rd_fades_fold_thin_${_fft} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 1200)
        if(_fft_labels)
            set_tests_properties(rd_fades_fold_thin_${_fft} PROPERTIES LABELS "${_fft_labels}")
        endif()
        if(_fft_env)
            set_tests_properties(rd_fades_fold_thin_${_fft} PROPERTIES ENVIRONMENT "${_fft_env}")
        endif()
    endforeach()
endif()
