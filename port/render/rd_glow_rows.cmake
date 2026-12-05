# rd_glow_rows.cmake: the glow's paste onto SCENE over the rows its glow can reach (rd_glow_rows.c,
# rd_glow_rows.h; the pass's area rd_pass_area.c's; docs/port/RENDER_PERF_3.md, "The glow's paste
# over its rows"), included from rd_lamps.cmake after rd_glow_band.cmake.
#
# rd_glow_rows_test (rd_glow_rows): the bound (rd__glow_rows_bound) against a row model of the
# chain on synthetic lamp sets (lamps at the top and bottom edges, one row, none, WORK2 whole,
# CLAMP and REPEAT, the blur's taps or none, WORK0 at 96, 128 and 256 rows): every model-lit
# SCENE row inside the bound, rows left out in most cases, and the sabotage twin (every window
# one source texel narrower) caught; the forms refused, the env words.
target_sources(ico_render PRIVATE rd_glow_rows.c)

add_executable(rd_glow_rows_test test/rd_glow_rows_test.c)
target_compile_options(rd_glow_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_glow_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_glow_rows_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_glow_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_glow_rows COMMAND rd_glow_rows_test)
endif()

# rd_glow_rows_ab (test/rd_glow_rows_ab.cmake): the fixtures of test/fixtures/lists/glow_rows.txt
# at the Pixel 4 XL's setting, the pass area on (ICO_RD_PASS_AREA=1), ICO_RD_GLOW_ROWS=1 against
# =0: every target byte for byte, the same passes and draws, and over the list at least one paste
# over its rows that left rows out;
# rd_glow_rows_sabotage: ICO_RD_GLOW_ROWS=sabotage (the bound's first half dropped): some picture apart.
# No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_grw ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_rows_${_grw}")
        set(_grw_sab "")
        if(_grw STREQUAL "sabotage")
            set(_grw_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_glow_rows_${_grw}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_rows.txt"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_rows_${_grw}"
                         ${_grw_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_rows_ab.cmake")
        set_tests_properties(rd_glow_rows_${_grw} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 600)
        if(_dc_env)
            set_tests_properties(rd_glow_rows_${_grw} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
