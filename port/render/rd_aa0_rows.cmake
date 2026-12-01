# rd_aa0_rows.cmake: the softening's SCENE into AA0 in two steps, the area box's rows into ROWS then
# AA0's column of them (rd_aa0_rows.c, rd_aa0_rows.h; port/shaders/aa0_rows.hlsl;
# docs/port/RENDER_PERF_2.md, "The softening's decimation in two steps"), included from
# rd_lamps.cmake after rd_a1x_form.cmake.
#
# rd_aa0_rows_test (rd_aa0_rows): the two steps on the CPU (the entries' paths written out in C,
# ROWS through a half float) against the box of test/above1x_ref.c at the phone's, the title's, a
# tall case's and random steps, inside the image and at its edges; the windows hold the box; the
# fit at the Pixel 4 XL's play (every column 120 c - 99, margin 0.5) and its refusals; the
# shader's tap lists.
# rd_aa0_rows_ab (test/rd_aa0_rows_ab.cmake): the fixtures of test/fixtures/lists/aa0_rows.txt at
# the Pixel 4 XL's setting, ICO_RD_AA0_ROWS=1 against =0 (the pairs and quads off in both): B's
# self-test passed, at least one decimation drawn in two steps over the list, the pictures byte
# for byte; rd_aa0_rows_sabotage: ICO_RD_AA0_ROWS=sabotage refused, none drawn in two steps, A's
# bytes.  No device: SKIP.
# rd_aa0_rows_later_checks (test/rd_aa0_rows_later_checks.cmake): rd_replay_tool --game-selftests on
# fx-lightning-0300 at the Pixel 4 XL's setting with the two steps, the pairs and the quads asked:
# the pairs' and quads' checks, which run after the two steps' own, pass (the two steps held off
# for their arms); under the mutant ICO_RD_AA0_ROWS=leak both refuse arms drawn in two steps.  No
# device: SKIP.
target_sources(ico_render PRIVATE rd_aa0_rows.c)

add_executable(rd_aa0_rows_test test/rd_aa0_rows_test.c test/above1x_ref.c)
target_compile_options(rd_aa0_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(rd_aa0_rows_test
                           PRIVATE "ICO_TEST_ROWS_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/aa0_rows.hlsl\"")
target_include_directories(rd_aa0_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aa0_rows_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aa0_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aa0_rows COMMAND rd_aa0_rows_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_ar ab sabotage)
        set(_ar_sab "")
        if(_ar STREQUAL "sabotage")
            set(_ar_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aa0_rows_${_ar}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aa0_rows.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aa0_rows_${_ar}"
                         ${_ar_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aa0_rows_ab.cmake")
        set_tests_properties(rd_aa0_rows_${_ar} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_aa0_rows_${_ar} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    add_test(NAME rd_aa0_rows_later_checks
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-lightning-0300
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aa0_rows_later_checks"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aa0_rows_later_checks.cmake")
    set_tests_properties(rd_aa0_rows_later_checks PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 3600)
    if(_dc_env)
        set_tests_properties(rd_aa0_rows_later_checks PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
