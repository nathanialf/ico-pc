# rd_sheet_half.cmake: lists 4-6's sheets at reduced size (rd_sheet_half.c, rd_sheet_half.h;
# docs/port/WORK_BUFFERS.md "Lists 4-6's sheets at reduced size"), included from
# rd_date_cut.cmake after rd_date_area.cmake (its tests share the validation set-up).
#
# rd_sheet_half (rd_sheet_half_test cpu, ICO_RD_SHEET_HALF=0): the gate's every reason, the
# target's size, the sheets target's blend and the composite's, the switch's words; off, the
# replay's hooks take nothing (no slot reserved, no depth kept, no key added, the state left as
# it was); the --stats words.
# rd_sheet_half_selftest (selftest, ICO_RD_SHEET_HALF=1): the start-up self-test passed on the
# device, the unit on, no validation error (skipped where the device's own self-test refuses
# the unit, as the arm64 runner's lavapipe does: the unit off, no validation error).
# rd_sheet_half_sabotage (ICO_RD_SHEET_HALF=sabotage):
# the self-test refused, the unit off.
# rd_sheet_half_ab (test/rd_sheet_half_ab.cmake): the fixtures of
# test/fixtures/lists/sheet_half.txt at the Pixel 4 XL's setting, ICO_RD_SHEET_HALF=1 against =0:
# B's self-test passed, the picture's largest level difference and share of pixels over 2 levels
# printed (tools/png_level_diff.py), at least one sheet reduced over the list;
# rd_sheet_half_ab_sabotage: =sabotage refused, none reduced, every target A's bytes, the same
# draws and passes (asked but off is today's path).  No device: SKIP.
# png_level_diff_selftest: the measure on known pictures; png_level_diff_sabotage: its count
# over 1 level instead of 2, which must fail (WILL_FAIL).
target_sources(ico_render PRIVATE rd_sheet_half.c)

add_executable(rd_sheet_half_test test/rd_sheet_half_test.c)
target_compile_options(rd_sheet_half_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sheet_half_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_sheet_half_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sheet_half_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sheet_half COMMAND rd_sheet_half_test cpu)
    set_tests_properties(rd_sheet_half PROPERTIES ENVIRONMENT "ICO_RD_SHEET_HALF=0")
    add_test(NAME rd_sheet_half_selftest COMMAND rd_sheet_half_test selftest)
    set_tests_properties(rd_sheet_half_selftest PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_dc_env};ICO_RD_SHEET_HALF=1")
    add_test(NAME rd_sheet_half_sabotage COMMAND rd_sheet_half_test sabotage)
    set_tests_properties(rd_sheet_half_sabotage PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_dc_env};ICO_RD_SHEET_HALF=sabotage")
    add_test(NAME png_level_diff_selftest
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/png_level_diff.py"
                     --selftest)
    add_test(NAME png_level_diff_sabotage
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/png_level_diff.py"
                     --selftest sabotage)
    set_tests_properties(png_level_diff_sabotage PROPERTIES WILL_FAIL TRUE)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_shh ab ab_sabotage)
        set(_shh_sab "")
        if(_shh STREQUAL "ab_sabotage")
            set(_shh_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_sheet_half_${_shh}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/sheet_half.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/sheet_half_${_shh}"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_level_diff.py"
                         ${_shh_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_sheet_half_ab.cmake")
        set_tests_properties(rd_sheet_half_${_shh} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_sheet_half_${_shh} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
