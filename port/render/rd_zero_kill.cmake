# rd_zero_kill.cmake: the premultiplied FIX passes' fragments whose colour term is 0 discarded where
# the CPU proves the discard changes no byte that is read (rd_zero_kill.c, rd_zero_kill.h;
# port/shaders vu_zk_pmfix_s_ps; docs/port/RENDER_PERF_3.md, "The zero-term discard"), included from
# rd_lamps.cmake after rd_sheet_add.cmake.
target_sources(ico_render PRIVATE rd_zero_kill.c)

# rd_zero_kill_test (rd_zero_kill): the term against its integers over every Cs and F, the blend
# with a term of 0, the rule's conditions one by one, and the proof against a pixel model over
# random command sequences classified by rd_adrop_effect (wherever the rule takes a candidate, the
# bytes read with its fragment drawn and discarded are the same).  rd_zero_kill_sabotage: the same
# with the rule not looking at the alpha, passing only where that is caught.
add_executable(rd_zero_kill_test test/rd_zero_kill_test.c)
target_compile_options(rd_zero_kill_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_zero_kill_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_zero_kill_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_zero_kill_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_zero_kill COMMAND rd_zero_kill_test)
    add_test(NAME rd_zero_kill_sabotage COMMAND rd_zero_kill_test --sabotage)
endif()

# rd_zero_kill_ab, rd_zero_kill_ab_sabotage (test/rd_zero_kill_ab.cmake): fx-deja at the game's
# own size, the discard against today's entries: the same bytes, its self-test passed, passes by
# the twin; under sabotage the self-test refused and no pass by the twin.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_zk ab sabotage)
        set(_n rd_zero_kill_ab)
        if(_zk STREQUAL "sabotage")
            set(_n rd_zero_kill_ab_sabotage)
        endif()
        add_test(NAME ${_n}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/zero_kill.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/zero_kill_${_zk}" -DMODE=${_zk}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_zero_kill_ab.cmake")
        set_tests_properties(${_n} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
        if(_dc_env)
            set_tests_properties(${_n} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
