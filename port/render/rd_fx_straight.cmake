# rd_fx_straight.cmake: the aura's paste drawn whole and the motion blur by straight-line entries over
# their inside, fx_straight_aura_ps and fx_straight_mblur_ps (rd_fx_straight.c, rd_fx_straight.h;
# port/shaders/fx_straight.hlsl; docs/port/RENDER_PERF_2.md, "Straight-line entries"), included from
# rd_lamps.cmake after rd_mblur_gather.cmake.
#
# rd_fx_straight_test (rd_fx_straight): the pure parts (CPU).  rd_fx_straight_ab
# (test/rd_fx_straight_ab.cmake): the fixtures of test/fixtures/lists/fx_straight.txt with the
# entries on (ICO_RD_FX_STRAIGHT=1) against off (=0) at the Pixel 4 XL's setting without the local
# read, Enhanced 2x and without dual-source blending, byte for byte, the path ran;
# rd_fx_straight_sabotage: refused, none split, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_fx_straight.c)

add_executable(rd_fx_straight_test test/rd_fx_straight_test.c)
target_compile_options(rd_fx_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fx_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_fx_straight_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_fx_straight_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_fx_straight_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_fx_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_fx_straight COMMAND rd_fx_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_fxs ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fx_straight_${_fxs}")
        set(_fxs_sab "")
        if(_fxs STREQUAL "sabotage")
            set(_fxs_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_fx_straight_${_fxs}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fx_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fx_straight_${_fxs}"
                         ${_fxs_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fx_straight_ab.cmake")
        set_tests_properties(rd_fx_straight_${_fxs} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_fx_straight_${_fxs} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
