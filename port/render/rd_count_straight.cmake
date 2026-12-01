# rd_count_straight.cmake: the shadow count at its GS size by a fixed window of stencil gathers
# (rd_count_straight.c, rd_count_straight.h; port/shaders/shadow_count_straight.hlsl;
# docs/port/WORK_BUFFERS.md, "The shadow count by a fixed window"), included from rd_lamps.cmake
# after rd_aura_rows.cmake.
#
# rd_count_straight_test (rd_count_straight): the window and the gate; both entries' sums
# written out in C over random stencils at the Pixel 4 XL's, the PowerVR phone's, 2x and 1x
# scales, with Full pixel's crop and without, every GS pixel the same bits; the words.
# rd_count_straight_ab (test/rd_count_straight_ab.cmake): the fixtures of
# test/fixtures/lists/count_straight.txt at the Pixel 4 XL's setting and the PowerVR phone's,
# ICO_RD_COUNT_STRAIGHT=1 against =0: B's self-test passed, at least one count by the window
# over the list, every target byte for byte; rd_count_straight_sabotage:
# ICO_RD_COUNT_STRAIGHT=sabotage refused, none by the window, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_count_straight.c)

add_executable(rd_count_straight_test test/rd_count_straight_test.c)
target_compile_options(rd_count_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_count_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                         "${CMAKE_SOURCE_DIR}/port/rhi"
                                                         "${CMAKE_SOURCE_DIR}/port/shaders"
                                                         "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_count_straight_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_count_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_count_straight COMMAND rd_count_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_cst ab sabotage)
        set(_cst_sab "")
        if(_cst STREQUAL "sabotage")
            set(_cst_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_count_straight_${_cst}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/count_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/count_straight_${_cst}"
                         ${_cst_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_count_straight_ab.cmake")
        set_tests_properties(rd_count_straight_${_cst} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_count_straight_${_cst} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
