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
# bytes; rd_zero_cut_sabotage (MODE=sabotage): refused, nothing left out, the same bytes. No
# device: SKIP.
target_sources(ico_render PRIVATE rd_zero_cut.c)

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
    foreach(_zc ab selftest sabotage)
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
