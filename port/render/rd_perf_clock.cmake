# rd_perf_clock.cmake: a replay's GPU clock against the CPU's (rd_perf_clock.h,
# issue 123) and the performance lines by scene (rd_perf_rank.h, issues 179,
# 211 and 123), included from port/render/CMakeLists.txt after ico_render (a
# file of its own: port/render/CMakeLists.txt is at the 256 KiB cap,
# tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_perf_clock.c rd_perf_rank.c rd_perf_rare.c rd_perf_more.c
                                  rd_perf_hooks.c rd_perf_where.c rd_perf_split.c rd_overlap.c
                                  rd_overlap_live.c rd_perf_tick.c)

# rd_perf_clock_test: the verdict and its line from made-up slot clocks: the
# issue 123 stall (stale stamps at the wait's start, nothing for 250 ms, the
# stamps written and reset again, a restarted counter), the calibrated and
# the estimated start, the single submission wait's long wait (no trace) and
# the time from the last submit to the work done, stamps the GPU never wrote
# (the first and the last written named), the stalls' limiter apart from the
# idle restarts', a quiet replay (CPU only)
add_executable(rd_perf_clock_test test/rd_perf_clock_test.c rd_perf_clock.c)
target_include_directories(rd_perf_clock_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_perf_clock_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_clock COMMAND rd_perf_clock_test)
endif()

# rd_perf_rare_test: a stalled replay's list 0 named by its pipelines
# (rd_perf_rare.h, issue 123): a replay's distinct pipelines and lookups, the
# block's replays each was seen in, the line word for word with a pipeline
# seen in 2 of 100 replays named first (CPU only)
add_executable(rd_perf_rare_test test/rd_perf_rare_test.c rd_perf_rare.c)
target_include_directories(rd_perf_rare_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_perf_rare_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_rare COMMAND rd_perf_rare_test)
endif()

# rd_perf_rank_test: the 10 s block's performance lines and the run's
# profile from made-up records and pieces of issue 179's stage 3 play shape:
# the bound (GPU, render thread, game thread, at the rate, not measured),
# the byte-bound passes' fit and the copies' rate recovering their made-up
# constants, the ranked line word for word, the scene, classes, rates and
# slowest lines, the profile by scene with a full table; the Pixel 10 Pro
# Fold's stage 4 block (the vertex estimate refused, the glow first, an
# earlier block's rate), the vertex fit's floor and pre-pass cap, the submit
# thread's CPU apart, every candidate kept, the block in progress (CPU only);
# issue 179's v0.11.7 repairs: the vertex fit's spread rule from its own
# conditioning (the base's error against the mean work), the stamps' cost
# paired with each stamped picture's plain neighbours, the keep frames' GPU
# work apart in a block bound by waits elsewhere
add_executable(rd_perf_rank_test test/rd_perf_rank_test.c rd_perf_rank.c)
target_include_directories(rd_perf_rank_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_perf_rank_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_perf_rank_test PRIVATE m) # the spread rule's sqrt
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_rank COMMAND rd_perf_rank_test)
endif()

# rd_perf_where_test: where the time went, one table a block
# (rd_perf_where.h, issue 179): the seven lines word for word from a made-up
# block of the boat scene's shape, a piece of 0 ms left out, a list not
# timed pass by pass, an effect without a name, the window's texts absent,
# no timed picture, a short buffer; the rate card's clause with hand-computed
# numbers and "no rate card figure" each way the card has none (CPU only)
add_executable(rd_perf_where_test test/rd_perf_where_test.c rd_perf_where.c rd_perf_rank.c)
target_include_directories(rd_perf_where_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_perf_where_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_perf_where_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_where COMMAND rd_perf_where_test)
endif()

# rd_perf_more_test: the cost counters' block sums and lines (rd_perf_more.h,
# issue 179): the breaks of SCENE's pass by the piece between, each break's
# names (the first piece, what the pass begun again changed, the effect), a VU draw's
# screen box (inside, clipped, behind the eye, the scissor mode's w range),
# the costs and compare lines word for word from made-up stage 42 records
# (CPU only; rd_perf_hooks.c, the renderer's side, is not in it)
add_executable(rd_perf_more_test test/rd_perf_more_test.c rd_perf_more.c)
target_include_directories(rd_perf_more_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_perf_more_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_perf_more_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_more COMMAND rd_perf_more_test)
endif()

# rd_perf_split_test: the 10 s block's split lines (rd_perf_split.h): the VU
# pre-pass's end at the compute stage against the replay before's (records
# with and without the stamp), the shadow levels' step and tent by level (a
# missing stamp, the count's check left out), the stores by class and target
# (the largest first, more entries than kept), each line word for word from
# made-up records and pieces (CPU only)
add_executable(rd_perf_split_test test/rd_perf_split_test.c rd_perf_split.c)
target_include_directories(rd_perf_split_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_perf_split_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_split COMMAND rd_perf_split_test)
endif()

# rd_perf_tick_test: the 10 s block's tick split line (rd_perf_tick.h) word
# for word from made-up records: a tick's first pictures and the pictures
# between ticks apart, each side's GPU work (span less the display wait) and
# picture time (start to the next shown picture's) with their medians, a
# replay not shown passed over, the keep frames and the pictures with no
# alpha counted apart, a gap over the cap left out, no line without a
# picture with an alpha (CPU only)
add_executable(rd_perf_tick_test test/rd_perf_tick_test.c rd_perf_tick.c)
target_include_directories(rd_perf_tick_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_perf_tick_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_perf_tick COMMAND rd_perf_tick_test)
endif()

# rd_replay_tool_traffic_stats: --stats names one picture's attachment
# traffic (rhi_traffic.c, the perf scene line's figures), so a dump A/B can
# assert MB a picture; a copy counted once (lavapipe, the pixel frame dump)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    add_test(NAME rd_replay_tool_traffic_stats
             COMMAND rd_replay_tool "${CMAKE_CURRENT_BINARY_DIR}/rd_pixel_frame.rddump"
                     "${CMAKE_CURRENT_BINARY_DIR}/rd_replay_tool_traffic.png" --present 640x480
                     --stats)
    set_tests_properties(rd_replay_tool_traffic_stats PROPERTIES
                         PASS_REGULAR_EXPRESSION
                         "stats: traffic: colour [0-9]+\\.[0-9][0-9] MB loaded [0-9]+\\.[0-9][0-9] MB stored, depth and stencil [0-9.]+/[0-9.]+ MB loaded/stored, [0-9.]+ MB cleared, [0-9.]+ MB copied \\(each copy counted once: as many MB read as written\\), [1-9][0-9]* passes"
                         SKIP_RETURN_CODE 77 FIXTURES_REQUIRED rd_dump)
endif()

# DATE's passes without the depth (rd_date_cut.c in ico_render) and their tests
include(rd_date_cut.cmake)

# the stencil outside the shadow window (rd_stencil_selftest.c in ico_render) and its tests
include(rd_stencil.cmake)

# the shadows over the volumes' box (rd_shadow_box.c in ico_render) and its tests
include(rd_shadow_box.cmake)

# the shadow composites over the tile mask (rd_shadow_tile.c in ico_render) and its tests
include(rd_shadow_tile.cmake)

# a shadow window with no volume (rd_no_volume.c in ico_render) and its tests
include(rd_no_volume.cmake)

# the shadow volumes' stencil-only entry (rd_volume_fs.c in ico_render) and its tests
include(rd_volume_fs.cmake)
# the shadow composites and levels by their own entry (rd_comp_spec.c)
include(rd_comp_spec.cmake)

# the per-draw lookups' hash (rd_hash.c in ico_render) and its test
include(rd_hash.cmake)

# the render thread's CPU phases (rd_cpu_phase.c in ico_render) and its test
include(rd_cpu_phase.cmake)

# the pictures' evenness (rd_even.c in ico_render) and its test
include(rd_even.cmake)

# rd_overlap_test: the gap in numbers (rd_overlap.h), its pure rule over a
# faked GPU's submission ends: pictures handed over while the one before
# runs, a record begun with the picture before still queued, the writes of
# each kind (a mesh range again, a texture in place, the VU record of the
# same frame slot) over an unfinished reader and not, the ends seen by a
# blocked wait and by a read (the samples and their shortest and median),
# a backend that cannot read an end (not known), a picture pushed out
# before its reader ended; the line word for word (CPU only)
add_executable(rd_overlap_test test/rd_overlap_test.c rd_overlap.c)
target_include_directories(rd_overlap_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_overlap_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_overlap COMMAND rd_overlap_test)
endif()
