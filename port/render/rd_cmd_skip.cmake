# rd_cmd_skip.cmake: a VU draw's plan kept by its every input word
# (rd_cmd_skip.c, rd_cmd_skip.h; docs/port/RENDER_PERF.md "A VU draw's plan
# kept by its inputs"), included from rd_vis_cost.cmake near the end of
# port/render/CMakeLists.txt (a file of its own: port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_cmd_skip.c)

# rd_cmd_skip_test (test/rd_cmd_skip_test.c, CPU only): the memo against the
# planner over random calls that repeat (the same plans, the planner's
# counts added the same, none differing under the check mode); the words the
# key leaves out move no plan; each key word the plan reads shown by a hand
# pair of calls, and with that word left out of the key (the tests'
# mutation) the check mode finds the pair's kept plan differing; the totals
# and the modes
add_executable(rd_cmd_skip_test test/rd_cmd_skip_test.c)
target_include_directories(rd_cmd_skip_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders")
target_compile_options(rd_cmd_skip_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_cmd_skip_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_cmd_skip COMMAND rd_cmd_skip_test)
endif()

# rd_cmd_skip_ab (test/rd_cmd_skip_ab.cmake): every fixture of fixtures.txt at
# the tool's defaults with the memo on and off, and issue 179's Mali-G52
# fixtures of test/fixtures/lists/cmdskip.txt under a phone's limits without
# dual-source blending, two pictures a run, on, off and checked: every target
# byte for byte, the tests' command fold and the fold of the bytes written
# for the GPU (ICO_RHI_FOLD=1, port/rhi/rhi_fold.h) the same, the plans asked
# the same, the check run's 0 differ, each Mali fixture's kept plans at least
# its line's vu_plans_kept, and one key word left out (ICO_RD_CMDSKIP_DROP=2)
# caught by the check.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cmd_skip_ab")
    add_test(NAME rd_cmd_skip_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/cmdskip.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/cmd_skip_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_cmd_skip_ab.cmake")
    set_tests_properties(rd_cmd_skip_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 7200
                                                   LABELS mali)
endif()
