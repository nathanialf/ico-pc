# rd_comp_three.cmake: the shadow composites of one shadow as one draw (rd_comp_three.c,
# rd_comp_three_math.c, rd_comp_three.h; docs/port/RENDER_PERF_2.md "The shadow composites as
# one draw"), included from rd_date_cut.cmake after rd_sheet_half.cmake (its tests share the
# validation set-up).
#
# rd_comp_three (rd_comp_three_test cpu, ICO_RD_COMP_THREE=0): the arithmetic of the one draw
# against the three blends on four blender models (within 2 rounding to nearest, the factor
# exact or at 8 bits; rounding down with its bias within 2 for Cs 32 and up, its Cs-0
# counter-example; 8-bit products over 2 at every bias; the self-test's cases within 2; the bias
# by the measured rounding), the switch's words, the vertex checks, the UV map, the rectangles;
# off, the hooks take nothing (the replay's state as it was, nothing counted).
# rd_comp_three_selftest (selftest, ICO_RD_COMP_THREE=1): the start-up self-test passed on the
# device, the unit on, no validation error.  rd_comp_three_sabotage (ICO_RD_COMP_THREE=sabotage):
# the self-test refused, the unit off.
# rd_comp_three_ab (test/rd_comp_three_ab.cmake): the fixtures of
# test/fixtures/lists/comp_three.txt at the Pixel 4 XL's setting, ICO_RD_COMP_THREE=1 against =0:
# B's self-test passed, the picture's largest level difference and its pixels over 1 and over 2
# levels printed (tools/png_level_diff.py), none over 2, at least one composite inside a one
# draw over the list; rd_comp_three_ab_sabotage: =sabotage refused, none taken, every target A's
# bytes, the same draws and passes (asked but off is today's path).  No device: SKIP.
target_sources(ico_render PRIVATE rd_comp_three.c rd_comp_three_math.c)

add_executable(rd_comp_three_test test/rd_comp_three_test.c)
target_compile_options(rd_comp_three_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_comp_three_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_comp_three_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_comp_three_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_comp_three COMMAND rd_comp_three_test cpu)
    set_tests_properties(rd_comp_three PROPERTIES ENVIRONMENT "ICO_RD_COMP_THREE=0")
    add_test(NAME rd_comp_three_selftest COMMAND rd_comp_three_test selftest)
    set_tests_properties(rd_comp_three_selftest PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_dc_env};ICO_RD_COMP_THREE=1")
    add_test(NAME rd_comp_three_sabotage COMMAND rd_comp_three_test sabotage)
    set_tests_properties(rd_comp_three_sabotage PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_dc_env};ICO_RD_COMP_THREE=sabotage")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_c3 ab ab_sabotage)
        set(_c3_sab "")
        if(_c3 STREQUAL "ab_sabotage")
            set(_c3_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_comp_three_${_c3}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/comp_three.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/comp_three_${_c3}"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_level_diff.py"
                         ${_c3_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_comp_three_ab.cmake")
        set_tests_properties(rd_comp_three_${_c3} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_comp_three_${_c3} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
