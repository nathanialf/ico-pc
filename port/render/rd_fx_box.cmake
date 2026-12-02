# rd_fx_box.cmake: the glow's WORK2 into WORK0 above 1x by the area box over a 9 x 13 window of
# taps at immediate offsets, fx_box9x13_ps (rd_fx_box.c, rd_fx_box.h, port/shaders/box_fixed.hlsli;
# docs/port/RENDER_PERF.md, "The glow's reduction at fixed taps"), included from rd_lamps.cmake
# after rd_fx_blend.cmake.  _dc_env is rd_date_cut.cmake's validation layer env.
#
# rd_fx_box_test: the pure parts (CPU).  rd_fx_box_ab (test/rd_fx_box_ab.cmake): the fixtures of
# test/fixtures/lists/fx_box.txt (the opening's lamps and sun, the title) with the reduction's
# inside by fx_box9x13_ps (ICO_RD_FX_BOX=1) against fx_plain_ps whole (=0) at the Pixel 4 XL's
# window, Original 1x, Enhanced 2x and without dual-source blending: every PNG byte for byte, the
# path ran; rd_fx_box_sabotage: refused, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_fx_box.c)

add_executable(rd_fx_box_test test/rd_fx_box_test.c)
target_compile_options(rd_fx_box_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fx_box_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_fx_box_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_fx_box_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_fx_box COMMAND rd_fx_box_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_xb ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fx_box_${_xb}")
        set(_xb_sab "")
        if(_xb STREQUAL "sabotage")
            set(_xb_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_fx_box_${_xb}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fx_box.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fx_box_${_xb}"
                         ${_xb_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fx_box_ab.cmake")
        set_tests_properties(rd_fx_box_${_xb} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_fx_box_${_xb} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
