# rd_start_checks.cmake: the start-up checks' one order, each check's time and SCENE size, and the
# rule that no unit makes or draws anything outside its turn (rd_start_checks.c, rd_start_checks.h;
# docs/port/RENDER_PERF_2.md, "The start-up checks' order"), included from rd_lamps.cmake after
# rd_vu_lean.cmake (_dc_env is rd_date_cut.cmake's validation layer env).
#
# rd_start_checks (rd_start_checks_test, no device): the order and its out-of-order count, the
# units' modules and pixel entries, the turns (outside every check, during another unit's check,
# between a unit's own checks, nested checks), the round's lines word for word, the second round's,
# the watch off, and the bench's repeated lines written once.
# rd_start_checks_order (test/rd_start_checks_order.cmake): rd_replay_tool --game-selftests on
# fx-mali-frame at the Pixel 4 XL's setting with ICO_RD_CHECKS_WATCH=1: the round's line with 0
# out of order and 0 made or drawn by a unit during another's check, the times line naming the
# checks the tool runs; the mutant ICO_RD_VU_LEAN=leak named by its line.  No device: SKIP.
target_sources(ico_render PRIVATE rd_start_checks.c rd_log_repeat.c rd_check_kept.c
                                  rd_change_line.c rd_change_plan.c rd_check_state.c
                                  rd_layout_epoch.c)

add_executable(rd_start_checks_test test/rd_start_checks_test.c)
target_compile_options(rd_start_checks_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_start_checks_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_start_checks_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_start_checks_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_start_checks
             COMMAND rd_start_checks_test "${CMAKE_CURRENT_BINARY_DIR}/rd_start_checks_test.log")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    add_test(NAME rd_start_checks_order
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-mali-frame "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/start_checks_order"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_start_checks_order.cmake")
    set_tests_properties(rd_start_checks_order PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 3600)
    if(_dc_env)
        set_tests_properties(rd_start_checks_order PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()

# scene_rerun_gate (tools/check_scene_rerun.py): every check of the table that draws at SCENE's
# size runs again at a new SCENE size (rd_fog_path.c kSceneRerun) or has its reason in the gate's
# NOT_SCALED (its verdict holds at every size), kSceneRerun in the table's order;
# scene_rerun_gate_selftest: the rule finds a left-out check, a list out of order, a stale row and
# a row in both lists on synthetic sources, and passes a whole list
if(ICO_RUN_TESTS AND Python3_FOUND)
    add_test(NAME scene_rerun_gate
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_scene_rerun.py"
                     "${CMAKE_SOURCE_DIR}")
    add_test(NAME scene_rerun_gate_selftest
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_scene_rerun.py"
                     --selftest)
endif()
