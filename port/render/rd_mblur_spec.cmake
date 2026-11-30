# rd_mblur_spec.cmake: the motion blur drawn by its own entry, fx_mblur_ps (rd_mblur_spec.c,
# rd_mblur_spec.h; docs/port/RENDER_POST.md, "The motion blur by its own entry"), included from
# rd_lamps.cmake after rd_reduce_hw.cmake.
#
# rd_mblur_spec_test: the pure parts (CPU): the gate on the motion blur's DrawCB and key (each
# held and each fixed flag, the alpha test, another key refused), the twin key, the start-up set,
# the draw's counting, the loss rung, the switch's words.
# rd_mblur_spec_ab (test/rd_mblur_spec_ab.cmake): the fixtures of test/fixtures/lists/
# mblur_spec.txt with the motion blur by fx_mblur_ps and the swap's pass unloaded
# (ICO_RD_MBLUR_SPEC=1) against fx_sprite_ps with the load (ICO_RD_MBLUR_SPEC=0
# ICO_RD_SWAP_LOAD=1) at the Pixel 4 XL's Enhanced window, Original 1x, Enhanced 2x and without
# dual-source blending: every PNG byte for byte, the same draws and passes, the self-test passed,
# every motion blur drawn by it; rd_mblur_spec_sabotage the Pixel 4 XL's setting with the
# self-test sabotaged (ICO_RD_MBLUR_SPEC=sabotage): refused, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mblur_spec.c)

add_executable(rd_mblur_spec_test test/rd_mblur_spec_test.c)
target_compile_options(rd_mblur_spec_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_mblur_spec_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_mblur_spec_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_mblur_spec COMMAND rd_mblur_spec_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_ms ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mblur_spec_${_ms}")
        set(_ms_sab "")
        if(_ms STREQUAL "sabotage")
            set(_ms_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mblur_spec_${_ms}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mblur_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mblur_spec_${_ms}"
                         ${_ms_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mblur_spec_ab.cmake")
        set_tests_properties(rd_mblur_spec_${_ms} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_mblur_spec_${_ms} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
