# rd_mblur_axis.cmake: the motion blur's inside with its sample points read from a table the CPU
# proves, fx_mblur_axis_ps (rd_mblur_axis.c, rd_mblur_axis.h; port/shaders/mblur_axis.hlsl;
# docs/port/RENDER_PERF_2.md, "The motion blur's axis table"), included from rd_crack_work.cmake.
#
# rd_mblur_axis_test (rd_mblur_axis): the pure parts (CPU): the table against fx_mblur_ps's
# statements in C floats at the phone's geometries, the self-test's and random ones, with the GPU's
# allowed roundings; the refusals; the bytes.  rd_mblur_axis_ab (test/rd_mblur_axis_ab.cmake): the
# fixtures of test/fixtures/lists/mblur_axis.txt with the entry on (ICO_RD_MBLUR_AXIS=1) against off
# (=0), each replayed after itself (--prev: the table goes up with the second picture's uploads), at
# the Pixel 4 XL's setting with and without the local read, Enhanced 2x and without dual-source
# blending, byte for byte, the path ran; rd_mblur_axis_sabotage: refused, none by it, the same
# bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mblur_axis.c)

add_executable(rd_mblur_axis_test test/rd_mblur_axis_test.c)
target_compile_options(rd_mblur_axis_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_mblur_axis_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_mblur_axis_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_mblur_axis_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_mblur_axis_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_mblur_axis_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_mblur_axis COMMAND rd_mblur_axis_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_pl ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mblur_axis_${_pl}")
        set(_pl_sab "")
        if(_pl STREQUAL "sabotage")
            set(_pl_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mblur_axis_${_pl}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mblur_axis.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mblur_axis_${_pl}"
                         ${_pl_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mblur_axis_ab.cmake")
        set_tests_properties(rd_mblur_axis_${_pl} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_mblur_axis_${_pl} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
