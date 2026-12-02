# rd_walk_keep.cmake: a VU draw pass's DrawCB kept across pictures by its
# every input word (rd_walk_keep.c, rd_walk_keep.h; docs/port/RENDER_PERF.md
# "A VU pass's DrawCB kept by its inputs"), included from rd_vis_cost.cmake
# near the end of port/render/CMakeLists.txt (a file of its own:
# port/render/CMakeLists.txt is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_walk_keep.c)

# rd_walk_keep_test (test/rd_walk_keep_test.c, CPU only): the memo against
# fillDrawCB over random passes that repeat (the same DrawCBs byte for byte,
# fillDrawCB's counts added the same, none differing under the check mode);
# the words the key leaves out move no DrawCB; each key word fillDrawCB
# reads shown by a hand pair of passes, and with that word left out of the
# key (the tests' mutation) the check mode finds the pair's kept DrawCB
# differing; the passes out of the memo's reach filled every time; the
# start's check refusing the sabotage arm's DrawCB; the loss ladder's rung;
# the totals and the modes
add_executable(rd_walk_keep_test test/rd_walk_keep_test.c)
target_include_directories(rd_walk_keep_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders")
target_compile_options(rd_walk_keep_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_walk_keep_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_walk_keep COMMAND rd_walk_keep_test)
endif()

# rd_walk_keep_ab (test/rd_walk_keep_ab.cmake): issue 179's Mali-G52
# fixtures of test/fixtures/lists/walkkeep.txt under a phone's limits
# without dual-source blending, two pictures a run, the memo on, off and
# checked, and the other suites' fixtures of the list (`plain`: the tool's
# defaults) on and off: every target byte for byte, the tests' command fold
# and bytes fold (ICO_RHI_FOLD=1, port/rhi/rhi_fold.h) the same, the DrawCBs
# asked the same, the check run's 0 differ, each Mali fixture's kept
# DrawCBs at least its line's vu_cbs_kept and the VU blocks' copies outside
# the ring below the walk's form before (the counters' reduction); one key
# word left out (ICO_RD_WALKKEEP_DROP=0) caught by the check; the sabotage
# arm (ICO_RD_WALKKEEP_SABOTAGE=1) refused by the start's check, its
# pictures still the memo-off run's.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/walk_keep_ab")
    add_test(NAME rd_walk_keep_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/walkkeep.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/walk_keep_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_walk_keep_ab.cmake")
    set_tests_properties(rd_walk_keep_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600
                                                    LABELS mali)
endif()
