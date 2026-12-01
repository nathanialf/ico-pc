# rd_glow_band.cmake: the glow's rows pass over the lamps' rows of WORK2 alone (rd_glow_band.c,
# rd_glow_band.h; the pass rd_aura_box.c's, the rows rd_lamps.c's rd__lamps_lit_rows;
# docs/port/WORK_BUFFERS.md, "The glow's rows over the lamps' band"), included from rd_lamps.cmake
# after rd_tail_depth.cmake.  _dc_env is rd_date_cut.cmake's validation layer env.
#
# rd_glow_band_test (rd_glow_band): the verdict from each of its inputs (the switch, the lamps'
# answer, the source's format, the rows), ICO_RD_GLOW_BAND's words, a pass asked without a
# device (kept, counted), the 10 s and --stats words.
# rd_glow_band_ab (test/rd_glow_band_ab.cmake): the fixtures of test/fixtures/lists/glow_band.txt
# at the Pixel 4 XL's setting and the PowerVR phone's, the glow's reduction in two passes on
# (ICO_RD_GLOW_BOX=1), ICO_RD_GLOW_BAND=1 against =0: every target byte for byte, the same passes,
# no more draws, the self-test passed in run B, and over the list and the settings at least one
# rows pass over the lamps' rows alone; rd_glow_band_sabotage: ICO_RD_GLOW_BAND=sabotage (the
# self-test's band one row short) refused, no rows pass banded, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_glow_band.c)

add_executable(rd_glow_band_test test/rd_glow_band_test.c)
target_compile_options(rd_glow_band_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_glow_band_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_glow_band_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_glow_band_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_glow_band COMMAND rd_glow_band_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_gbd ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_band_${_gbd}")
        set(_gbd_sab "")
        if(_gbd STREQUAL "sabotage")
            set(_gbd_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_glow_band_${_gbd}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_band.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_band_${_gbd}"
                         ${_gbd_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_band_ab.cmake")
        set_tests_properties(rd_glow_band_${_gbd} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_glow_band_${_gbd} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
