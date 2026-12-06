# rd_sheet_add.cmake: lists 4-6's additive sheets that change the picture by at most 2 levels left
# undrawn (rd_sheet_add.c, rd_sheet_add_check.c, rd_sheet_add.h; docs/port/RENDER_PERF_2.md, "The
# additive sheets within 2 levels left out"), included from rd_lamps.cmake after rd_zero_cut.cmake.
#
# rd_sheet_add (rd_sheet_add_test, no device): the term's bound under each rounding kind against the
# GS's term for every Cs and FIX, the largest Cs, the probes' kinds, a box's cells, the choice
# (smallest bound first, the budget at every cell, bound 0 whatever the budget, a box not known on
# every cell, the sabotage's budget), the switch's words.
target_sources(ico_render PRIVATE rd_sheet_add.c rd_sheet_add_check.c)

add_executable(rd_sheet_add_test test/rd_sheet_add_test.c)
target_compile_options(rd_sheet_add_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sheet_add_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_sheet_add_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sheet_add_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sheet_add COMMAND rd_sheet_add_test)
endif()

# rd_sheet_add_selftest (test/rd_sheet_add_ab.cmake, MODE=selftest): the fixture of
# test/fixtures/lists/sheet_add.txt at the Pixel 4 XL's setting, ICO_RD_SHEET_ADD=held under
# --game-selftests against =0: its self-test passed, sheets left out above 0 (the path ran), the
# pictures within 2 levels; rd_sheet_add_sabotage (MODE=sabotage): refused, nothing left out, the
# same bytes. No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_sa selftest sabotage)
        add_test(NAME rd_sheet_add_${_sa}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/sheet_add.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/sheet_add_${_sa}" -DMODE=${_sa}
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_level_diff.py"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_sheet_add_ab.cmake")
        set_tests_properties(rd_sheet_add_${_sa} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 600)
        if(_dc_env)
            set_tests_properties(rd_sheet_add_${_sa} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
