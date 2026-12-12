# rd_tail_depth.cmake: the last step's screen draws on SCENE without its dead depth
# (rd_tail_depth.c, rd_tail_depth.h; docs/port/WORK_BUFFERS.md, "The last step without SCENE's
# dead depth"), included from rd_lamps.cmake after rd_depth_alone.cmake.  _dc_env is
# rd_date_cut.cmake's validation layer env.
#
# rd_tail_depth_test (rd_tail_depth): the dead point, form 1's key and every field that refuses
# it, form 2's state and scale rules, ICO_RD_TAIL_DEPTH's words, a replay's verdict without a
# device (kept: the self-test), the --stats words.
# rd_tail_depth_ab (test/rd_tail_depth_ab.cmake): the fixtures of
# test/fixtures/lists/tail_depth.txt with the fades fold off at the Pixel 4 XL's setting (both
# forms and the writes alone), Enhanced 2x and without dual-source blending, ICO_RD_TAIL_DEPTH=1
# against =0 under the store plan's poison: every target byte for byte, the same draws, no more
# passes, the self-test passed, the replays each fixture declares; rd_tail_depth_sabotage: the
# self-test sabotaged (ICO_RD_TAIL_DEPTH=sabotage) refused, nothing changed, the same bytes.  No
# device: SKIP.
# rd_l11_pass (test/rd_l11_pass_test.c): list 11 in a pass of its own while SCENE's depth is read
# after the step (the effects depth forced), three synthetic paused frames replayed with it off and
# on: SCENE's colour and depth byte for byte, form A and form B each ran, a list that writes the
# depth kept; rd_l11_pass_sabotage: ICO_RD_L11_NODEPTH=sabotage, the writing list taken without the
# depth and its depth apart (the A/B sees it).  No device: 77 (skipped).
target_sources(ico_render PRIVATE rd_tail_depth.c)

add_executable(rd_tail_depth_test test/rd_tail_depth_test.c)
target_compile_options(rd_tail_depth_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_tail_depth_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_tail_depth_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_tail_depth_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_tail_depth COMMAND rd_tail_depth_test)
endif()

add_executable(rd_l11_pass_test test/rd_l11_pass_test.c)
target_compile_options(rd_l11_pass_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_l11_pass_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_l11_pass_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_l11_pass_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_l11_pass COMMAND rd_l11_pass_test)
    add_test(NAME rd_l11_pass_sabotage COMMAND rd_l11_pass_test sabotage)
    set_tests_properties(rd_l11_pass rd_l11_pass_sabotage PROPERTIES SKIP_RETURN_CODE 77)
    if(_dc_env)
        set_tests_properties(rd_l11_pass rd_l11_pass_sabotage PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_tdp ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tail_depth_${_tdp}")
        set(_tdp_sab "")
        if(_tdp STREQUAL "sabotage")
            set(_tdp_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_tail_depth_${_tdp}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/tail_depth.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/tail_depth_${_tdp}"
                         ${_tdp_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_tail_depth_ab.cmake")
        set_tests_properties(rd_tail_depth_${_tdp} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_tail_depth_${_tdp} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    # rd_release_on_default (test/rd_release_on_default.cmake): the five exact units on in a release
    # by the owner's ruling for lamps of 2026-12-12 (this one, the VU passes' early twins, the
    # shadows over the volumes' rectangles, the DATE snapshot's pass over its area, the depth copied
    # without its stencil) held to the build's default under --game-selftests: no word, each first
    # ask by the build's default and each self-test passed; each word at 0, each off by it.  No
    # device: SKIP
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/release_on_default")
    add_test(NAME rd_release_on_default
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-lightning-0300
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/release_on_default"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_release_on_default.cmake")
    set_tests_properties(rd_release_on_default PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_release_on_default PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
    # rd_check_record_runs (test/rd_check_record_runs.cmake): the three slow self-tests' record
    # (rd_check_record.h: this one, the VU passes' early twins, the shadows over the volumes'
    # rectangles) through five runs: written, taken, not taken after a bad end, a recorded failure
    # kept and a tests' word running its test, another build running each again.  No device: SKIP
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/check_record_runs")
    add_test(NAME rd_check_record_runs
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-lightning-0300
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/check_record_runs"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_check_record_runs.cmake")
    set_tests_properties(rd_check_record_runs PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 900)
    if(_dc_env)
        set_tests_properties(rd_check_record_runs PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
