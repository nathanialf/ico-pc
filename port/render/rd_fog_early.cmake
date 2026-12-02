# rd_fog_early.cmake: the fog drawn inside SCENE's open pass from a copy of the depth taken where
# SCENE's pass is ended anyway (rd_fog_early.c, rd_fog_early.h; docs/port/RENDER_PERF.md, "The
# fog inside SCENE's pass"), included from rd_lamps.cmake after rd_soft_hw.cmake.
#
# rd_fog_early_test: the pure parts (CPU): the scan (the last write of SCENE's depth before the
# fog, its list, the fog's place; each command kind), when the copy is due, the 10 s line's
# text, the keys with SCENE's depth bound, the reasons' words.
# rd_fog_early_ab (test/rd_fog_early_ab.cmake): the fixtures of test/fixtures/lists/fog_early.txt
# with the fog in SCENE's pass (ICO_RD_FOG_EARLY=1) against its own pass (ICO_RD_FOG_EARLY=0) at
# the Pixel 4 XL's Enhanced window, Original 1x (both under the tile fakes without the local
# read), Enhanced 2x with the depth copied and without dual-source blending: every PNG byte for
# byte, the same draws, fewer passes, the self-test passed, every fog in the pass;
# rd_fog_early_sabotage the Pixel 4 XL's setting with and without dual-source blending, the
# self-test sabotaged (ICO_RD_FOG_EARLY=sabotage): refused, the same bytes and passes.
# No device: SKIP.
target_sources(ico_render PRIVATE rd_fog_early.c)

add_executable(rd_fog_early_test test/rd_fog_early_test.c)
target_compile_options(rd_fog_early_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fog_early_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_fog_early_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_fog_early_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_fog_early COMMAND rd_fog_early_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_fe ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fog_early_${_fe}")
        set(_fe_sab "")
        if(_fe STREQUAL "sabotage")
            set(_fe_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_fog_early_${_fe}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fog_early.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fog_early_${_fe}"
                         ${_fe_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fog_early_ab.cmake")
        set_tests_properties(rd_fog_early_${_fe} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_fog_early_${_fe} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
