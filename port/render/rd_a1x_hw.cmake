# rd_a1x_hw.cmake: a textured screen draw above 1x (the softening's SCENE into AA0) drawn by its own
# entry, sprite_a1x_ps (rd_a1x_hw.c, rd_a1x_hw.h; docs/port/RENDER_PERF.md, "Screen draws above 1x
# by their own entry"), included from rd_lamps.cmake after rd_flat_hw.cmake.  _dc_env is
# rd_date_cut.cmake's validation layer env.
#
# rd_a1x_hw_test: the pure parts (CPU).  rd_a1x_hw_ab (test/rd_a1x_hw_ab.cmake): the fixtures of
# test/fixtures/lists/a1x_hw.txt (the softening's frames) with the draws above 1x by
# sprite_a1x_ps (ICO_RD_A1X_HW=1) against sprite_ps (=0) at the Pixel 4 XL's window, the same with
# the box's pairs (ICO_RD_AA0_PAIRS=1), Enhanced 2x and without dual-source blending: every PNG
# byte for byte, the same draws and passes, the path ran; rd_a1x_hw_sabotage: refused, the same
# bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_a1x_hw.c)

add_executable(rd_a1x_hw_test test/rd_a1x_hw_test.c)
target_compile_options(rd_a1x_hw_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_a1x_hw_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_a1x_hw_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_a1x_hw COMMAND rd_a1x_hw_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_ah ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/a1x_hw_${_ah}")
        set(_ah_sab "")
        if(_ah STREQUAL "sabotage")
            set(_ah_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_a1x_hw_${_ah}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/a1x_hw.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/a1x_hw_${_ah}"
                         ${_ah_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_a1x_hw_ab.cmake")
        set_tests_properties(rd_a1x_hw_${_ah} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_a1x_hw_${_ah} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
