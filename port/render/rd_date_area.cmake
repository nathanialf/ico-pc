# rd_date_area.cmake: the DATE snapshot's pass over the texels it takes alone (rd_date_area.c,
# rd_date_area.h; docs/port/WORK_BUFFERS.md "The DATE snapshot's pass over its area"), included
# from rd_date_cut.cmake after rd_date_one.cmake (the snapshot's pass is rd_date_cut.c's).
#
# rd_date_area (rd_date_area_test cpu): the gate, ICO_RD_DATE_AREA's words, the pass's area and
# load op over takes inside and outside the pass and the sabotage's, a pass kept whole without a
# device (counted), the --stats words.
# rd_date_area_selftest (selftest, ICO_RD_DATE_AREA=1): the start-up self-test passed on the
# device, the unit on, no validation error.  rd_date_area_sabotage (ICO_RD_DATE_AREA=sabotage):
# the self-test refused, the unit off.
# rd_date_area_ab (test/rd_date_area_ab.cmake): the fixtures of test/fixtures/lists/date_area.txt
# at the Pixel 4 XL's setting with DATE by the snapshot, ICO_RD_DATE_AREA=1 against =0: B's
# self-test passed, every target byte for byte, the same draws and passes, at least one snapshot
# over its area that is a part of the target over the list; rd_date_area_ab_sabotage: =sabotage
# refused, none over its area, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_date_area.c)

add_executable(rd_date_area_test test/rd_date_area_test.c)
target_compile_options(rd_date_area_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_date_area_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_date_area_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_date_area_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_date_area COMMAND rd_date_area_test cpu)
    add_test(NAME rd_date_area_selftest COMMAND rd_date_area_test selftest)
    set_tests_properties(rd_date_area_selftest PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_dc_env};ICO_RD_DATE_AREA=1")
    add_test(NAME rd_date_area_sabotage COMMAND rd_date_area_test sabotage)
    set_tests_properties(rd_date_area_sabotage PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_dc_env};ICO_RD_DATE_AREA=sabotage")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_dta ab ab_sabotage)
        set(_dta_sab "")
        if(_dta STREQUAL "ab_sabotage")
            set(_dta_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_date_area_${_dta}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/date_area.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/date_area_${_dta}"
                         ${_dta_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_date_area_ab.cmake")
        set_tests_properties(rd_date_area_${_dta} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_date_area_${_dta} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
