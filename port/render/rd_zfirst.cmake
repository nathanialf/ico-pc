# rd_zfirst.cmake: an alpha-test split drawn by depth first (rd_zfirst.c, rd_zfirst.h;
# docs/port/RENDER_PERF_2.md, "The alpha-test split by depth first"), included from rd_lamps.cmake
# after rd_aa0_quads.cmake.
#
# rd_zfirst_test (rd_zfirst): the split's two passes against the form's three on a pixel model
# (every sequence of up to four fragments over four depths: the same colour and depth under
# GEQUAL and ALWAYS, a difference under GREATER and without the failing pass), the planner's own
# split of list 0's world state taken and expanded, the refusals by reason, the counts' words.
# rd_zfirst_ab (test/rd_zfirst_ab.cmake): the fixtures of test/fixtures/lists/zfirst.txt at the
# Pixel 4 XL's setting, ICO_RD_ZFIRST=1 against =0: B's self-test passed and its splits drawn by
# depth first (the path ran), A off with none, the pictures byte for byte;
# rd_zfirst_sabotage: ICO_RD_ZFIRST=sabotage refused, none drawn, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_zfirst.c)

add_executable(rd_zfirst_test test/rd_zfirst_test.c)
target_compile_options(rd_zfirst_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_zfirst_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                  "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                  "${CMAKE_SOURCE_DIR}/port/rhi"
                                                  "${CMAKE_SOURCE_DIR}/port/shaders"
                                                  "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_zfirst_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_zfirst_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_zfirst COMMAND rd_zfirst_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_zf ab sabotage)
        set(_zf_sab "")
        if(_zf STREQUAL "sabotage")
            set(_zf_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_zfirst_${_zf}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/zfirst.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/zfirst_${_zf}" ${_zf_sab}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_zfirst_ab.cmake")
        set_tests_properties(rd_zfirst_${_zf} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_zfirst_${_zf} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
