# rd_turn_all.cmake: the present drawn turned in one pass, the scaled box blit and the overlay
# too (rd_turn_all.c, rd_turn_all.h; docs/port/RENDER_PERF.md, "The present drawn turned in one
# pass"), included from rd_lamps.cmake after rd_fog_early.cmake.
#
# rd_turn_all_test: the pure parts (CPU): the reasons in their order, the 12.4 turn of a point
# and its range, the gate's counts and verdicts, the 10 s line's text, the tie nudge and the
# texture coordinates taken back by it.
# rd_turn_all_ab (test/rd_turn_all_ab.cmake): the fixtures of test/fixtures/lists/turn_all.txt
# through the headless twin at 90, 180 and 270 degrees at the phone's window, 1x at 640x480 (the
# box blit scaled) and with the overlay test, ICO_RD_TURN_ALL=1 against =0: the self-test passed,
# the present drawn turned in one pass, the pictures held to the gate; rd_turn_all_sabotage
# (ICO_RD_TURN_ALL=sabotage): the self-test refuses and the pictures are byte for byte.
# No device: SKIP.
target_sources(ico_render PRIVATE rd_turn_all.c)

add_executable(rd_turn_all_test test/rd_turn_all_test.c)
target_compile_options(rd_turn_all_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_turn_all_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_turn_all_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_turn_all_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_turn_all COMMAND rd_turn_all_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    if(TRUE)
        foreach(_ta ab sabotage)
            set(_ta_sab "")
            if(_ta STREQUAL "sabotage")
                set(_ta_sab -DSABOTAGE=1)
            endif()
            add_test(NAME rd_turn_all_${_ta}
                     COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                             -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                             "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                             "-DLIST=${ICO_FIXTURE_DIR}/lists/turn_all.txt"
                             "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/turn_all_${_ta}"
                             "-DPYTHON=${Python3_EXECUTABLE}"
                             "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                             "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_turn_all.h"
                             ${_ta_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_turn_all_ab.cmake")
            set_tests_properties(rd_turn_all_${_ta} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                 TIMEOUT 7200)
            if(_dc_env)
                set_tests_properties(rd_turn_all_${_ta} PROPERTIES ENVIRONMENT "${_dc_env}")
            endif()
        endforeach()
    endif()
endif()
