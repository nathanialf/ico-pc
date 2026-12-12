# rd_fog_ztest.cmake: the fog's Z test by the depth test, fog_straight_zt_ps (rd_fog_ztest.c,
# rd_fog_ztest.h; port/shaders/fog_straight.hlsl FOG_ZTEST; docs/port/RENDER_PERF_4.md, "The fog by
# the depth test"), included from rd_crack_work.cmake after rd_fog_straight.cmake.
#
# Off by default in every build (a test switch, RD_FOG_ZTEST_DEFAULT 0).
#
# rd_fog_ztest_test (rd_fog_ztest): the pure parts, a C mirror of the depth test GEQUAL at the
# sprite's depth against fog_straight_ps's discard, the shader's text, the default off (no key, the
# draw uncounted, the start's state line off) (CPU).  rd_fog_ztest_ab
# (test/rd_fog_ztest_ab.cmake): fx-lightning-0300 with the form on (ICO_RD_FOG_ZTEST=1) against off
# (=0), the fog inside SCENE's pass and fog_straight_ps on in both arms, at a 960x672 window (1.5x,
# above 1x as on the phone) and without dual-source blending, every target byte for byte, the path ran;
# rd_fog_ztest_sabotage: refused with the form drawn in its check, none drawn by it in play, the
# same bytes; rd_fog_ztest_default: no word set, the game's start-up checks (--game-selftests): the
# state line off by the build's default, its self-test not run, no fog by it or counted by it while
# fog_straight_ps draws the fog.  No device: SKIP.
target_sources(ico_render PRIVATE rd_fog_ztest.c)

add_executable(rd_fog_ztest_test test/rd_fog_ztest_test.c)
target_compile_options(rd_fog_ztest_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fog_ztest_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_fog_ztest_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_fog_ztest_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_fog_ztest_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_fog_ztest_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_fog_ztest
             COMMAND rd_fog_ztest_test "${CMAKE_CURRENT_BINARY_DIR}/rd_fog_ztest_test.log")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_fzt ab sabotage default)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fog_ztest_${_fzt}")
        set(_fzt_sab "")
        if(_fzt STREQUAL "sabotage")
            set(_fzt_sab -DSABOTAGE=1)
        elseif(_fzt STREQUAL "default")
            set(_fzt_sab -DDEFAULT=1)
        endif()
        add_test(NAME rd_fog_ztest_${_fzt}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         -DFIXTURE=fx-lightning-0300
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fog_ztest_${_fzt}"
                         ${_fzt_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fog_ztest_ab.cmake")
        set_tests_properties(rd_fog_ztest_${_fzt} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 600)
        if(_dc_env)
            set_tests_properties(rd_fog_ztest_${_fzt} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
