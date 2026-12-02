# rd_vu_pm.cmake: the premultiplied VU passes by lean pixel entries (rd_vu_pm.c, rd_vu_pm.h;
# docs/port/RENDER_PERF_2.md, "The premultiplied VU draws by lean entries"), included from
# rd_lamps.cmake after rd_vu_lean.cmake.
#
# rd_vu_pm (rd_vu_pm_test, no device): the entry a pass takes at its DrawCB (the factor, the GS
# levels, the four forms of the alpha test), the words read at run time, every refusal in its
# order, that the lean entries' set and this one never meet, the passes the entries do not exist
# for, the shader's VU_LEAN_PM_BITS and VU_LEAN_LOD_BITS lines (port/shaders/common.hlsli) and the
# held mask's bits, the names against the slots, the switch's words.
# rd_vu_pm_ab (test/rd_vu_pm_ab.cmake, MODE=ab): the fixtures of test/fixtures/lists/vu_pm.txt at
# the Pixel 4 XL's setting with the native draw, with and without dual-source blending and on the
# Mali reporter's class, ICO_RD_VU_PM=1 against =0: the pictures byte for byte, no more passes or
# draws, passes through the entries above 0 over the list with dual-source blending and without it
# (the _nodual builds: the path ran on both); rd_vu_pm_selftest
# (MODE=selftest): =held under --game-selftests, the self-test passed, the same bytes;
# rd_vu_pm_sabotage (MODE=sabotage): refused, nothing through the entries, the same bytes;
# rd_vu_pm_unmade (MODE=unmade): one fixture, the lean entries off and the tests'
# ICO_RD_TWIN_FAKE_UNMADE=once (the entries' pipelines not made yet when the check first draws):
# the check waits for them and passes; rd_vu_pm_nevermade (MODE=nevermade, =1): "held (self-test
# not run: pipelines not made", never failed, nothing through the entries.  No device: SKIP.
target_sources(ico_render PRIVATE rd_vu_pm.c)

add_executable(rd_vu_pm_test test/rd_vu_pm_test.c)
target_compile_options(rd_vu_pm_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vu_pm_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders"
                                                 "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_vu_pm_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vu_pm_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vu_pm COMMAND rd_vu_pm_test "${CMAKE_SOURCE_DIR}/port/shaders/common.hlsli")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_vpm ab selftest sabotage unmade nevermade)
        add_test(NAME rd_vu_pm_${_vpm}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/vu_pm.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vu_pm_${_vpm}" -DMODE=${_vpm}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vu_pm_ab.cmake")
        set_tests_properties(rd_vu_pm_${_vpm} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_vu_pm_${_vpm} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
