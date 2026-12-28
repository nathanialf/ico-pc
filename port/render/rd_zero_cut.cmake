# rd_zero_cut.cmake: lists 4-6's additive and subtractive VU work that adds nothing to SCENE's colour
# left undrawn where SCENE's alpha is written again before any read (rd_zero_cut.c, rd_zero_cut.h;
# docs/port/RENDER_PERF_2.md, "Lists 4-6's zero work not drawn"), included from rd_lamps.cmake after
# rd_vu_early.cmake.
#
# rd_zero_cut (rd_zero_cut_test, no device): the states it takes, the live rule a bound of every
# bilinear sample's term, the GS's arithmetic, the live box of an image (REPEAT and CLAMP), a
# sprite's live box against a sweep of its pixel centres (dead, minified, flipped, the sabotage's
# smaller box), the runs (every live sprite in one, every box held, in order, at most RD_ZC_RUNS),
# the switch's words.
# rd_zero_cut_ab (test/rd_zero_cut_ab.cmake, MODE=ab): the fixtures of
# test/fixtures/lists/zero_cut.txt at the Pixel 4 XL's setting, ICO_RD_ZERO_CUT=1 against =0: the
# pictures byte for byte, commands left out or cut above 0 over the list (the path ran);
# rd_zero_cut_selftest (MODE=selftest): =held under --game-selftests, its self-test passed, the same
# bytes; rd_zero_cut_selftest1x (MODE=selftest1x): the same at 1x with the trilinear filter; rd_zero_cut_sabotage
# (MODE=sabotage): refused, nothing left out, the same bytes. No device: SKIP.
target_sources(ico_render PRIVATE rd_zero_cut.c rd_zc_judge.c rd_zc_judge_run.c)

add_executable(rd_zero_cut_test test/rd_zero_cut_test.c)
target_compile_options(rd_zero_cut_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_zero_cut_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_zero_cut_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_zero_cut_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_zero_cut COMMAND rd_zero_cut_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_zc ab selftest selftest1x sabotage)
        add_test(NAME rd_zero_cut_${_zc}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/zero_cut.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/zero_cut_${_zc}" -DMODE=${_zc}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_zero_cut_ab.cmake")
        set_tests_properties(rd_zero_cut_${_zc} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_zero_cut_${_zc} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()

# rd_zc_judge (test/rd_zc_judge_test.c, CPU): the sprite check timed in play (rd_zc_judge.h), made-up
# pictures through the judge, and made-up records through the renderer's half (rd_zc_judge_run.c).
add_executable(rd_zc_judge_test test/rd_zc_judge_test.c rd_zc_judge.c rd_zc_judge_run.c rd_ab.c)
target_include_directories(rd_zc_judge_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_zc_judge_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(UNIX)
    target_link_libraries(rd_zc_judge_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_zc_judge COMMAND rd_zc_judge_test)
endif()

# rd_zc_count (test/rd_zc_count_test.c): what the check costs a particle command, in the driver's
# calls and on the render thread, over made-up pictures shaped like the game's; the same bytes with
# it and without it, and in both arms of a trial in play. _gl on OpenGL, _gles on OpenGL ES.
add_executable(rd_zc_count_test test/rd_zc_count_test.c)
target_compile_options(rd_zc_count_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_zc_count_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_zc_count_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_zc_count_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_zc_count COMMAND rd_zc_count_test)
    set_tests_properties(rd_zc_count PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
                         ENVIRONMENT "ICO_RD_CHECKS_ONLY=none;LP_NUM_THREADS=1")
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        foreach(_zgn gl gles)
            string(REPLACE "gl" "opengl" _zgb "${_zgn}")
            add_test(NAME rd_zc_count_${_zgn} COMMAND rd_zc_count_test)
            set_tests_properties(rd_zc_count_${_zgn} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
                                 LABELS "gl" ENVIRONMENT
                                 "ICO_RHI_BACKEND=${_zgb};LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_RD_CHECKS_ONLY=none;LP_NUM_THREADS=1")
        endforeach()
    endif()
endif()

# rd_zc_fast (rd_zc_fast_test, no device): the sprite test from a footprint table against the
# reference (rd_zc_fast.c, rd_zc_fast.h): the rule's thresholds at every (mtc, mta), random images,
# boxes and sprites (REPEAT, CLAMP, minified, the sabotage's pad) give the same answers, the kept
# tables found again only for the same bytes, the table quicker on 64 minified sprites.
# rd_zc_fast_sabotage: ICO_RD_ZC_FAST=sabotage (every footprint's maxima halved) must be seen.
# rd_zc_fast_ab (test/rd_zc_fast_ab.cmake, MODE=ab): the zero cut's fixtures with the reference at
# every sprite (ICO_RD_ZC_FAST=0) against the tables: the pictures and the zero cut's words the
# same, tables used; rd_zc_fast_ab_sabotage (MODE=sabotage): a difference seen. No device: SKIP.
target_sources(ico_render PRIVATE rd_zc_fast.c)
add_executable(rd_zc_fast_test test/rd_zc_fast_test.c)
target_compile_options(rd_zc_fast_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_zc_fast_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_zc_fast_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_zc_fast_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_zc_fast COMMAND rd_zc_fast_test)
    add_test(NAME rd_zc_fast_sabotage COMMAND rd_zc_fast_test sabotage)
    set_tests_properties(rd_zc_fast_sabotage PROPERTIES ENVIRONMENT "ICO_RD_ZC_FAST=sabotage")
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_zf ab sabotage)
        set(_zfn rd_zc_fast_ab)
        if(_zf STREQUAL "sabotage")
            set(_zfn rd_zc_fast_ab_sabotage)
        endif()
        add_test(NAME ${_zfn}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/zero_cut.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/zc_fast_${_zf}" -DMODE=${_zf}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_zc_fast_ab.cmake")
        set_tests_properties(${_zfn} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800)
        if(_dc_env)
            set_tests_properties(${_zfn} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
