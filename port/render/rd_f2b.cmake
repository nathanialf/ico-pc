# rd_f2b.cmake: list 0's opaque draws front to back where the order cannot change a byte
# (rd_f2b.c, rd_f2b.h; docs/port/RENDER_PERF_2.md, "List 0's opaque draws front to back"),
# included from rd_lamps.cmake after rd_start_checks.cmake.
#
# rd_f2b_test (rd_f2b): the apart rule, the order (every held pair in place, nearest or farthest
# first), the alpha test's proof, the state's refusals, and a pixel model: random planes drawn
# under GEQUAL and GREATER with the Z write in the game's order and the new one, the same colour
# and depth; the sabotaged order differs on a tie.
# rd_f2b_ab (test/rd_f2b_ab.cmake): the fixtures of test/fixtures/lists/f2b.txt at the Pixel 4
# XL's setting, ICO_RD_F2B=1 against =0: B's draws moved (the path ran, its stats' count above
# 0), A's none, the pictures byte for byte; rd_f2b_sabotage: ICO_RD_F2B=sabotage leaves each
# reordered run's last draw out, so the pictures must differ (the check sees the unit).  No
# device: SKIP.
# Where the unit moves no draw on any listed fixture (v0.12.1: every opaque draw refused by its
# bound or its alpha proof, on the two listed and ten more tried) both report SKIP after holding
# A's bytes: the A/B has nothing to compare, and says so.
target_sources(ico_render PRIVATE rd_f2b.c rd_cost_rows.c) # rd_cost_rows.c: the rc bench's fixed-cost rows

add_executable(rd_f2b_test test/rd_f2b_test.c)
target_compile_options(rd_f2b_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_f2b_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                               "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                               "${CMAKE_SOURCE_DIR}/port/rhi"
                                               "${CMAKE_SOURCE_DIR}/port/shaders"
                                               "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_f2b_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_f2b_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_f2b COMMAND rd_f2b_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_fb ab sabotage)
        set(_fb_sab "")
        if(_fb STREQUAL "sabotage")
            set(_fb_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_f2b_${_fb}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/f2b.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/f2b_${_fb}" ${_fb_sab}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_f2b_ab.cmake")
        set_tests_properties(rd_f2b_${_fb} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_f2b_${_fb} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
