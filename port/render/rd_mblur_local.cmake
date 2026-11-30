# rd_mblur_local.cmake: the motion blur on the local read by its own entry, fx_local_mblur_ps
# (rd_mblur_local.c, rd_mblur_local.h; docs/port/RENDER_PERF.md, "The motion blur by its own
# entry on the local read"), included from rd_lamps.cmake after rd_aura_move.cmake.
#
# rd_mblur_local_test: the pure parts (CPU): the gate on the motion blur's DrawCB and key (each
# flag the entry holds clear or set refused, the run-time ones free, an alpha test and another
# key refused), the 10 s line's text.
# rd_mblur_local_ab (test/rd_mblur_local_ab.cmake): the fixtures of
# test/fixtures/lists/mblur_local.txt at the PowerVR phone's setting and at Original 1x under the
# tile class's fakes with lavapipe's local read, ICO_RD_MBLUR_LOCAL=1 against =0: every PNG the
# same bytes, the same draws and passes, every motion blur on the local read by the entry;
# rd_mblur_local_sabotage (ICO_RD_MBLUR_LOCAL=sabotage): the self-test refuses and the pictures
# are byte for byte.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mblur_local.c)

add_executable(rd_mblur_local_test test/rd_mblur_local_test.c)
target_compile_options(rd_mblur_local_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_mblur_local_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                         "${CMAKE_SOURCE_DIR}/port/rhi"
                                                         "${CMAKE_SOURCE_DIR}/port/shaders"
                                                         "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_mblur_local_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_mblur_local_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_mblur_local COMMAND rd_mblur_local_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_ml ab sabotage)
        set(_ml_sab "")
        if(_ml STREQUAL "sabotage")
            set(_ml_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mblur_local_${_ml}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mblur_local.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mblur_local_${_ml}"
                         ${_ml_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mblur_local_ab.cmake")
        set_tests_properties(rd_mblur_local_${_ml} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_mblur_local_${_ml} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
