# rd_reduce_spec.cmake: the reduction drawn by its own entry at scale 1, fx_reduce_ps
# (rd_reduce_spec.c, rd_reduce_spec.h; docs/port/RENDER_POST.md, "The reduction by its own
# entry"), included from rd_lamps.cmake after rd_paste_spec.cmake (port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).  _dc_env is rd_date_cut.cmake's validation
# layer env.
target_sources(ico_render PRIVATE rd_reduce_spec.c)

# rd_reduce_spec_test: the pure parts (CPU): the bits fx_reduce_ps holds, the gate on the
# reduction's DrawCB and key (each held word refused with its reason), the start-up set's key
# and its twin, the draw's counting, the loss ladder's rung, the switch's words
add_executable(rd_reduce_spec_test test/rd_reduce_spec_test.c)
target_compile_options(rd_reduce_spec_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_reduce_spec_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_reduce_spec_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_reduce_spec COMMAND rd_reduce_spec_test)
endif()

# rd_reduce_spec_ab (test/rd_reduce_spec_ab.cmake): the fixtures of
# test/fixtures/lists/reduce_spec.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails) with the reduction by
# fx_reduce_ps (ICO_RD_REDUCE_SPEC=1) against fx_sprite_ps (ICO_RD_REDUCE_SPEC=0) at the
# Mali-G52's setting (Original 1x, half height), Original 4:3 at 1x and at full height: every
# PNG byte for byte, the same draws and passes, the self-test passed, every reduction drawn by
# it (the path ran); rd_reduce_spec_sabotage the Mali's setting with the self-test sabotaged
# (ICO_RD_REDUCE_SPEC=sabotage): refused, the same bytes.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_rs ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/reduce_spec_${_rs}")
        set(_rs_sab "")
        if(_rs STREQUAL "sabotage")
            set(_rs_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_reduce_spec_${_rs}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/reduce_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/reduce_spec_${_rs}"
                         ${_rs_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_reduce_spec_ab.cmake")
        set_tests_properties(rd_reduce_spec_${_rs} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_reduce_spec_${_rs} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
