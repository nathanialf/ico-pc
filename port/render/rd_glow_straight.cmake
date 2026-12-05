# rd_glow_straight.cmake: the glow's paste, its mask and the constant fold by straight-line entries
# over their inside, fx_paste_straight_ps, fx_mask_straight_ps and fx_const_straight_ps
# (rd_glow_straight.c, rd_glow_straight.h; port/shaders/glow_straight.hlsl; docs/port/RENDER_PERF_2.md,
# "The glow's paste, its mask and the constant fold"), included from rd_crack_work.cmake.
#
# rd_glow_straight_test (rd_glow_straight): the pure parts (CPU).  rd_glow_straight_ab
# (test/rd_glow_straight_ab.cmake): the fixtures of test/fixtures/lists/glow_straight.txt with the
# entries on (ICO_RD_GLOW_STRAIGHT=1) against off (=0) at the Pixel 4 XL's setting with and without
# the local read, Enhanced 2x and without dual-source blending, byte for byte, the path ran;
# rd_glow_straight_sabotage: refused, none split, the same bytes.  No device: SKIP.
# The paste's inside over its live cells (rd_glow_cells.c, rd_glow_cells.h; port/shaders/
# glow_cells.hlsl; docs/port/RENDER_PERF_2.md, "The glow's paste over its live cells") rides here,
# with the clean-up skipped in a lamps picture (rd_glow_cleanup.c, rd_glow_cleanup.h; the same
# section) and the two units' start-up self-tests (rd_glow_selftest.c).
target_sources(ico_render PRIVATE rd_glow_straight.c rd_glow_cells.c rd_glow_cleanup.c rd_glow_selftest.c)

add_executable(rd_glow_straight_test test/rd_glow_straight_test.c)
target_compile_options(rd_glow_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_glow_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_glow_straight_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_glow_straight_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_glow_straight_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_glow_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_glow_straight COMMAND rd_glow_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_gls ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_straight_${_gls}")
        set(_gls_sab "")
        if(_gls STREQUAL "sabotage")
            set(_gls_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_glow_straight_${_gls}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_straight_${_gls}"
                         ${_gls_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_straight_ab.cmake")
        set_tests_properties(rd_glow_straight_${_gls} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_glow_straight_${_gls} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()

# rd_glow_cells_ab (test/rd_glow_cells_ab.cmake): the fixtures of
# test/fixtures/lists/glow_cells.txt with the paste over its live cells, the clean-up left out,
# and both, each against both off, the picture byte for byte, each self-test passed and each path
# ran; rd_glow_cells_sabotage: both words sabotage, each self-test refused, none taken, the same
# bytes.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_gcl ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_cells_${_gcl}")
        set(_gcl_sab "")
        if(_gcl STREQUAL "sabotage")
            set(_gcl_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_glow_cells_${_gcl}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_cells.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_cells_${_gcl}"
                         ${_gcl_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_cells_ab.cmake")
        set_tests_properties(rd_glow_cells_${_gcl} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_glow_cells_${_gcl} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
