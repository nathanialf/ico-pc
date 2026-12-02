# rd_vu_lean.cmake: list 0's no-planes passes by lean pixel entries (rd_vu_lean.c, rd_vu_lean.h;
# docs/port/RENDER_PERF_2.md, "The scene's own fragments by lean entries"), included from
# rd_lamps.cmake after rd_zfirst.cmake.
#
# rd_vu_lean_test (rd_vu_lean): the entry a pass takes at its DrawCB (the four forms of the alpha
# test by FBA), the words read at run time, every refusal in its order, the passes the entries do
# not exist for, the bits the CPU checks against the shader's own VU_LEAN_FIXED_MASK and
# VU_LEAN_FIXED lines (port/shaders/common.hlsli), the reasons', entries' and switch's words.
# rd_vu_lean_ab (test/rd_vu_lean_ab.cmake, MODE=ab): the fixtures of
# test/fixtures/lists/vu_lean.txt at the Pixel 4 XL's setting with the native draw, with
# dual-source blending, with the two-pass blend forced, on a device without the feature and on the
# Mali reporter's class with the one-pass blend on, ICO_RD_VU_LEAN=1 against =0: the pictures byte
# for byte, no more passes or draws, passes through the entries above 0 over the list (the path
# ran), the Mali class's colour-role passes (the one-pass carry's module) above 0; rd_vu_lean_selftest (MODE=selftest):
# =held under --game-selftests, the self-test passed, the same bytes; rd_vu_lean_sabotage
# (MODE=sabotage): refused, nothing through the entries, the same bytes, and the failure's
# diagnosis (rd_check_diag.h) said: the arm's passes alike both ways, the frame without the entries
# drawn again with its own pipelines after the frame without the probe (the picture without, 0
# from it) and through pipelines made again (without the driver's cache and through it) as far
# from the picture with the entries as the failure counted, binds turned; rd_vu_lean_unmade
# (MODE=unmade): one fixture, the tests' ICO_RD_TWIN_FAKE_UNMADE=once (the entries' pipelines not
# made yet when the check first draws): the check waits for them and passes; rd_vu_lean_nevermade
# (MODE=nevermade, =1): "held (self-test not run: pipelines not made", never failed, nothing
# through the entries.  No device: SKIP.
# rd_check_diag (rd_check_diag_test, no device): a failed check's diagnosis's CPU part (rd_check_diag.c):
# the passes recorded (off, on, a replay's begin, the bound, the turn beside the given), kept in
# slots, two replays compared (alike but the entry; a DrawCB word apart; a key's Z write apart; one
# pipeline id for two keys), and its words.
target_sources(ico_render PRIVATE rd_vu_lean.c rd_check_diag.c)

add_executable(rd_check_diag_test test/rd_check_diag_test.c)
target_compile_options(rd_check_diag_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_check_diag_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_check_diag_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_check_diag_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_check_diag COMMAND rd_check_diag_test)
endif()

add_executable(rd_vu_lean_test test/rd_vu_lean_test.c)
target_compile_options(rd_vu_lean_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vu_lean_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_vu_lean_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vu_lean_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vu_lean
             COMMAND rd_vu_lean_test "${CMAKE_SOURCE_DIR}/port/shaders/common.hlsli")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_vl ab selftest sabotage unmade nevermade)
        add_test(NAME rd_vu_lean_${_vl}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/vu_lean.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vu_lean_${_vl}" -DMODE=${_vl}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vu_lean_ab.cmake")
        set_tests_properties(rd_vu_lean_${_vl} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_vu_lean_${_vl} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    # rd_vu_lean_order (test/rd_vu_lean_order.cmake): the native draw's start-up check and the
    # entries' in the game's order (--game-selftests) on fx-mali-frame, at the phone's scale and
    # at 1x: the native draw's verdict unchanged with the unit asked, 0 passes turned during the
    # other checks, the mutant ICO_RD_VU_LEAN=leak caught.  No device: SKIP.
    add_test(NAME rd_vu_lean_order
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-mali-frame "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vu_lean_order"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vu_lean_order.cmake")
    set_tests_properties(rd_vu_lean_order PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    if(_dc_env)
        set_tests_properties(rd_vu_lean_order PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
