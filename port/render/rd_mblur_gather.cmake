# rd_mblur_gather.cmake: the motion blur's DISPLAY by three gathers in its own entry,
# fx_mblur_gather_ps (rd_mblur_gather.c, rd_mblur_gather.h; port/shaders/fx_mblur_gather.hlsl;
# docs/port/RENDER_PERF_2.md, "The motion blur's three gathers"), included from rd_lamps.cmake
# after rd_mblur_forms.cmake.
#
# rd_mblur_gather_test (rd_mblur_gather): the CPU parts: the gate (RGB24, LINEAR, textured), the
# gathers' corner coordinate flooring to the 2 x 2 footprint's first texel half a texel from its
# edges at every size up to 4096 and the large powers of two and their neighbours, the switch's words, no device, the pipe hook leaving the draw,
# the loss rung, the --stats text.
# rd_mblur_gather_ab (test/rd_mblur_gather_ab.cmake): the fixtures of test/fixtures/lists/
# mblur_forms.txt at the Pixel 4 XL's setting without the local read, Enhanced 2x and without
# dual-source blending: the gathers off against on, byte for byte, every motion blur by
# fx_mblur_gather_ps where its self-test passed; rd_mblur_gather_sabotage: the self-test
# sabotaged at the Pixel 4 XL's setting, refused, none by it, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mblur_gather.c)

add_executable(rd_mblur_gather_test test/rd_mblur_gather_test.c)
target_compile_options(rd_mblur_gather_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_mblur_gather_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_mblur_gather_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_mblur_gather_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_mblur_gather_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_mblur_gather COMMAND rd_mblur_gather_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_mg ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mblur_gather_${_mg}")
        set(_mg_sab "")
        if(_mg STREQUAL "sabotage")
            set(_mg_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mblur_gather_${_mg}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mblur_forms.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mblur_gather_${_mg}"
                         ${_mg_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mblur_gather_ab.cmake")
        set_tests_properties(rd_mblur_gather_${_mg} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_mblur_gather_${_mg} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
