# rd_bench.cmake: the rc-only bench (docs/port/ANDROID_DIAGNOSTICS.md, "The
# bench"), included at the end of port/render/CMakeLists.txt (a file of its
# own: that file is near the 256 KiB cap, tools/check_no_rom.sh).
#   rd_bench.c      the frame kept, loaded, classified and its variants set
#                   (in ico_render: nothing calls it but the two below, so a
#                   release program does not link it)
#   rd_bench_why.c  the why's steps 1 and 2 (rd_bench_why.h): the first pass
#                   and draw that differ, and the draw's inputs
#   rd_bench_live.c the live picture check's quiet redraws (rd_bench_live.h),
#                   with ../platform/bench_live.c, beside rd_bench_run.c
#   rd_bench_run.c  the loop over one kept frame; with
#                   ../platform/bench_plan.c in rd_replay_tool (--bench K)
#                   here, and in the program with ICO_RC_TOOLS on Android
#                   alone (the root CMakeLists.txt)
#   rd_live_held.c  the held targets' bytes a live picture read, kept at its
#                   record (rd_live_pic.c) and written back at the head of
#                   its quiet redraws (rd_upload.c; every build, off unless
#                   the live check turns it on: rd_live_held.h)
#   rd_bench_pipes.c, rd_bench_undo.c  the lamp frames' undoings (the
#                   pipelines made again, the old arena's places, the held
#                   bytes once more: rd_bench_pipes.h), in ico_render beside
#                   rd_bench.c, which alone references them
#   rd_live_flick.c the flicker watch's reduce of every presented picture and
#                   its rule (../platform/flick_watch.c): in ico_render, set
#                   through rd_live_pic.c's hooks by the rc program's window
#                   and rd_replay_tool alone, so a release program links
#                   neither (rd_live_flick.h); with the cut watch's rule
#                   (../platform/cut_watch.c) over the same tile means
#   rd_post_cost.c  the motion blur's and the softening's cost split
#                   (rd_post_cost.h): the modes the bench's rows set, read by
#                   rd_replay.c and rd_fx_plan.c in every build (off but on
#                   the bench's rows)
#   rd_aura_cost.c  the aura's move's and list 11's cost split
#                   (rd_aura_cost.h): the modes the bench's rows set, read by
#                   rd_fx_plan.c, rd_late_pass.c, rd_replay.c, rd_aura_move.c
#                   and rd_pass_area.c in every build (off but on the bench's
#                   rows)
#   rd_zhide.c      the hook of the rows that leave out what SCENE's depth
#                   hides wholly (rd_zhide.h): read by rd_replay_vu.c in every
#                   build, off but on the bench's rows
#   rd_zhide_model.c their CPU model and switch, which rd_bench.c and
#                   rd_replay_tool --sheet-tris alone call
target_sources(ico_render PRIVATE rd_zhide.c rd_zhide_model.c)
target_sources(ico_render PRIVATE rd_bench.c rd_bench_pipes.c rd_bench_undo.c rd_live_held.c
                                  rd_live_flick.c ../platform/flick_watch.c
                                  ../platform/cut_watch.c rd_post_cost.c rd_aura_cost.c)
# rd_bench_fx.c: the classes of a frame the ring still holds (rd_bench_fx.h),
# for the rc window's pick of a play picture with the effects
target_sources(ico_render PRIVATE rd_bench_fx.c)
# rd_bench_skip.c: the rc bench's pinned rows' actions passed over at the walk, every plan the
# baseline's (rd_bench_skip.h); read by rd_replay.c in every build (off but on those rows)
target_sources(ico_render PRIVATE rd_bench_skip.c)
# rd_cost_split.c: the rc bench's rows that split list 3, list 0 and the glow, and the
# baseline's traffic by piece (rd_cost_split.h); its sites read it in every build (off
# but on the bench's rows)
target_sources(ico_render PRIVATE rd_cost_split.c)
# rd_floor.c: the rc bench's floor rows, a top-down account of a picture (rd_floor.h),
# called by rd_bench.c, rd_replay.c and rd_pass_area.c (one test each outside the bench)
target_sources(ico_render PRIVATE rd_floor.c)
# rd_adreno_rows.c: the rc bench's adreno rows, one mechanism of a tile-based GPU each
# (rd_adreno_rows.h), called by rd_bench.c, rd_replay.c and rd_fx_plan.c (one test each outside
# the bench)
target_sources(ico_render PRIVATE rd_adreno_rows.c)
# rd_gpuclock.c: the rc bench's calibration pass at every bench replay's walk end and the GPU
# clock's files (rd_gpuclock.h), called by rd_replay.c, rd_perf.c and rd_bench_run.c
target_sources(ico_render PRIVATE rd_gpuclock.c)
# rd_gpuclock_test (CPU): the calibration's stamps' span and what it takes out of the picture's
# time, the GPU clock files' line (none reads on a host) and the sample that then reads nothing
add_executable(rd_gpuclock_test test/rd_gpuclock_test.c)
target_compile_options(rd_gpuclock_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_gpuclock_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                               "${CMAKE_SOURCE_DIR}/port/rhi"
                                               "${CMAKE_SOURCE_DIR}/port/shaders"
                                               "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_gpuclock_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_gpuclock_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_gpuclock_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_gpuclock COMMAND rd_gpuclock_test)
endif()
# rd_pass_order.c: a picture's pieces of GPU work in their order with their median times
# (rd_pass_order.h), read by rd_bench_run.c (the baseline's line a frame) and the window's summary
target_sources(ico_render PRIVATE rd_pass_order.c)
# rd_pass_order_test (CPU): the table from synthetic timed replays (medians, like pieces kept
# apart, a piece some replays lack, the order, the bytes, the line's words)
add_executable(rd_pass_order_test test/rd_pass_order_test.c)
target_compile_options(rd_pass_order_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_pass_order_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders"
                                                 "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_pass_order_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_pass_order_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_pass_order_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_pass_order COMMAND rd_pass_order_test)
endif()
# rd_sheet_price.c: the rc bench's price of a fold of stacked additive sheets (rd_sheet_price.h),
# called by rd_bench.c, rd_replay_vu.c and rd_adreno_rows.c (one test each outside the bench)
target_sources(ico_render PRIVATE rd_sheet_price.c)
# rd_sheet_price_test (rd_sheet_price, CPU): its run finder on synthetic command streams (the
# boat's shape, the breaks, the member's rule) and its rows' words
add_executable(rd_sheet_price_test test/rd_sheet_price_test.c)
target_compile_options(rd_sheet_price_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sheet_price_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                  "${CMAKE_SOURCE_DIR}/port/rhi"
                                                  "${CMAKE_SOURCE_DIR}/port/shaders"
                                                  "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_sheet_price_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_sheet_price_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sheet_price_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sheet_price COMMAND rd_sheet_price_test)
endif()
# rd_reduce_rows.c: the rc bench's reduction rows, the reduction's draw by other bodies
# (rd_reduce_rows.h), called by rd_bench.c, rd_pixel_plan.c and rd_sprite_straight.c (one test
# each outside the bench)
target_sources(ico_render PRIVATE rd_reduce_rows.c)
# rd_nodual_bench.c: the bench's rows without dual-source blending
# (rd_nodual_bench.h), called by rd_bench.c alone
target_sources(ico_render PRIVATE rd_nodual_bench.c)
if(ICO_DIAG179)
    # issue 179's test build: its pure parts (the compaction's filter reads
    # them in rd_vu_compact.c), in the renderer's library (the program and
    # the host tool take them from there)
    target_sources(ico_render PRIVATE ../platform/diag179_plan.c)
endif()
if(TARGET rd_replay_tool)
    target_sources(rd_replay_tool PRIVATE rd_bench_run.c rd_bench_live.c rd_bench_why.c
                                          ../platform/bench_plan.c ../platform/bench_rows.c
                                          ../platform/bench_pic.c ../platform/bench_live.c)
    if(ICO_DIAG179)
        target_sources(rd_replay_tool PRIVATE rd_diag179_tool.c) # --diag179 SPEC
    endif()
endif()

# rd_bench_test: the classes over a frame built by hand (no device): each
# knock-out's mask makes exactly its class's commands NOPs and every other
# command is left as it was; a list's knock-out takes its actions and none of
# its state; the commands are whole again after the baseline's mask
add_executable(rd_bench_test test/rd_bench_test.c)
target_compile_options(rd_bench_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_bench_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders"
                                                 "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_bench_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_bench COMMAND rd_bench_test)
endif()

# rd_bench_ab (test/rd_bench_ab.cmake): rd_replay_tool --bench 1 on lavapipe
# over the fixtures of test/fixtures/lists/bench.txt (the PowerVR phone's
# opening: a lamps and a sun picture, at the phone's path at half size; the
# first again at the tool's own setting;
# a listed fixture that is absent fails): every variant ran (the path ran:
# bench_variants), and the presented picture of a baseline replay
# after the bench is byte for byte the one before it (every switch and
# command restored).  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bench_ab")
    add_test(NAME rd_bench_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/bench_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_bench_ab.cmake")
    set_tests_properties(rd_bench_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                TIMEOUT 7200)
    if(_env)
        set_tests_properties(rd_bench_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_bench_pic_ab (test/rd_bench_pic_ab.cmake): rd_replay_tool --bench 1
# --bench-candidates on lavapipe over the fixtures of
# test/fixtures/lists/bench_pic.txt (not rd_pixel's dump: its run at the
# tool's own setting asserted nothing the fixture's does not, and the
# fixture rd_dump left the test Not Run in a build without rd_pixel_test) (the PowerVR phone's aura frame, the clear
# skip on): the phone's candidates and the picture check (bench_pic.h); every
# exact candidate's picture the baseline's where the baseline reproduces its
# own, and the tests' fake (ICO_RD_BENCH_FAKE=1) caught in some rounds and
# not all, boxed, and its two pictures written.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bench_pic_ab")
    add_test(NAME rd_bench_pic_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_pic.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/bench_pic_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_bench_pic_ab.cmake")
    set_tests_properties(rd_bench_pic_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 7200)
    if(_env)
        set_tests_properties(rd_bench_pic_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_bench_hist_ab (test/rd_bench_hist_ab.cmake): rd_replay_tool --bench 1
# --bench-candidates on lavapipe over the fixtures of
# test/fixtures/lists/bench_hist.txt (a motion blur reading DISPLAY) at
# Original 4:3, with the tests' fake: the picture check's history (the
# targets the frame reads before it writes them, rd_live_held_take) written
# back before each compared replay, the baseline against itself 0 differing
# and every exact candidate but the fake 0; the mutant ICO_RD_BENCH_HIST=0
# must show a difference.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bench_hist_ab")
    add_test(NAME rd_bench_hist_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_hist.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/bench_hist_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_bench_hist_ab.cmake")
    set_tests_properties(rd_bench_hist_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 10800)
    if(_env)
        set_tests_properties(rd_bench_hist_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_bench_lamp_undo_ab (test/rd_bench_lamp_undo_ab.cmake): rd_replay_tool
# --bench 1 --bench-candidates on lavapipe over the fixtures of
# test/fixtures/lists/bench_lamp_undo.txt (the PowerVR phone's lamps frame,
# the lamps' 4-sample pass on, the tests' held bytes): the lamp frames'
# undoings (rd_bench_pipes.h) offered, each the baseline's picture, each
# line saying it did what it says, the picture after the bench the one
# before it.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bench_lamp_undo_ab")
    add_test(NAME rd_bench_lamp_undo_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_lamp_undo.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/bench_lamp_undo_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_bench_lamp_undo_ab.cmake")
    set_tests_properties(rd_bench_lamp_undo_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                          TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_bench_lamp_undo_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_post_cost_ab (test/rd_post_cost_ab.cmake): rd_replay_tool --bench 1
# --bench-candidates on lavapipe over the fixtures of
# test/fixtures/lists/post_cost.txt (the motion blur and the softening) at the
# Pixel 4 XL's setting without the local read: the cost split's rows
# (rd_post_cost.h) offered, each mode's "post cost:" line (it changed a draw),
# the exact rows the baseline's bytes, the picture after the bench the one
# before it.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/post_cost_ab")
    add_test(NAME rd_post_cost_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/post_cost.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/post_cost_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_post_cost_ab.cmake")
    set_tests_properties(rd_post_cost_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 10800)
    if(_env)
        set_tests_properties(rd_post_cost_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_aura_cost_ab (test/rd_aura_cost_ab.cmake): rd_replay_tool --bench 1
# --bench-candidates on lavapipe over the fixtures of
# test/fixtures/lists/aura_cost.txt (the aura moved, list 11) at the Pixel 4
# XL's setting without the local read: the aura's move's and list 11's split
# rows (rd_aura_cost.h) offered, each move row's "aura cost:" line (it changed
# the paste), the picture after the bench the one before it.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/aura_cost_ab")
    add_test(NAME rd_aura_cost_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/aura_cost.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aura_cost_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aura_cost_ab.cmake")
    set_tests_properties(rd_aura_cost_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_aura_cost_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_cost_split_ab, rd_cost_split_glow_ab, rd_cost_split_lamps_ab (test/rd_cost_split_ab.cmake): rd_replay_tool
# --bench 1 --bench-candidates on lavapipe over the fixtures of test/fixtures/lists/cost_split.txt
# (list 3's and list 0's rows), cost_split_glow.txt (the glow's) and cost_split_lamps.txt (a
# lamps frame's glow rows; three tests for the time budget) at the Pixel 4 XL's setting without the local read: the rows that split list 3, list 0
# and the glow (rd_cost_split.h) offered by family, each knock-out removing commands and each
# mode's "cost split:" line (it changed something), the baseline's traffic by piece printed, the
# picture after the bench the one before it.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_cs cost_split cost_split_glow cost_split_lamps)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${_cs}_ab")
        add_test(NAME rd_${_cs}_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/${_cs}.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/${_cs}_ab"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_cost_split_ab.cmake")
        set_tests_properties(rd_${_cs}_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
        if(_env)
            set_tests_properties(rd_${_cs}_ab PROPERTIES ENVIRONMENT "${_env}")
        endif()
    endforeach()
endif()

# rd_floor_ab (test/rd_floor_ab.cmake): rd_replay_tool --bench 1 --bench-candidates on lavapipe
# over the fixtures of test/fixtures/lists/floor.txt at the Pixel 4 XL's setting without the local
# read, the pass area on and the floor's rows alone (ICO_RD_BENCH_ROWS=floor): the rows of the
# floor's account (rd_floor.h) offered, each one's "floor:" line (it took effect), floor A's
# actions passed over and floor D's draws left out, the extra passes' pictures the baseline's,
# floor E with fewer passes than the baseline, the account printed, the picture after the bench
# the one before it.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/floor_ab")
    add_test(NAME rd_floor_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/floor.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/floor_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_floor_ab.cmake")
    set_tests_properties(rd_floor_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_floor_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_gpuclock_ab (test/rd_gpuclock_ab.cmake): rd_replay_tool --bench 1 on lavapipe over one
# fixture at 640x480, the baseline alone, with the calibration pass (ICO_RD_BENCH_CAL=1) and
# without it (the tool's default): its line, its time in the row line and the CSV, one pass and
# its draws more, none without it, the picture after the bench the one before it.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gpuclock_ab")
    add_test(NAME rd_gpuclock_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-shadow-wide "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gpuclock_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gpuclock_ab.cmake")
    set_tests_properties(rd_gpuclock_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_env)
        set_tests_properties(rd_gpuclock_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_adreno_ab (test/rd_adreno_ab.cmake): rd_replay_tool --bench 1 --bench-candidates on
# lavapipe over the fixtures of test/fixtures/lists/adreno.txt at the Pixel 4 XL's setting without
# the local read and the adreno rows alone (ICO_RD_BENCH_ROWS=adreno), twice a fixture: the
# motion blur by its swap (the module, LRZ and Z write rows) and by the constant form
# (ICO_RD_MBLUR_PASS=1: its blend's row): each row offered as the list declares, its "adreno:"
# line (it took effect), the exact rows' pictures the baseline's.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    # four shards over one script (-DPART; the merge check's two minutes a test): rd_adreno_ab
    # the module's, LRZ and Z write rows; rd_adreno_edge_ab MBEDGE's run; rd_adreno_probes_ab the nine probe
    # draws; rd_adreno_mbprobes_ab the motion blur's eight and the constant form's run
    foreach(_adr "rd_adreno_ab;main" "rd_adreno_edge_ab;edge" "rd_adreno_probes_ab;probes"
                 "rd_adreno_mbprobes_ab;mbprobes")
        list(GET _adr 0 _adr_name)
        list(GET _adr 1 _adr_part)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${_adr_name}")
        add_test(NAME ${_adr_name}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/adreno.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/${_adr_name}" "-DPART=${_adr_part}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_adreno_ab.cmake")
        set_tests_properties(${_adr_name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
        if(_env)
            set_tests_properties(${_adr_name} PROPERTIES ENVIRONMENT "${_env}")
        endif()
    endforeach()
endif()
# rd_adreno_rej_ab: the same script on lists/adreno_rej.txt with the four rejection rows alone
# (ICO_RD_BENCH_ROWS naming them: rd_adreno_rows.h REJ_*): offered, their lines, the exact
# ones' pictures the baseline's.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/adreno_rej_ab")
    add_test(NAME rd_adreno_rej_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/adreno_rej.txt"
                     "-DROWS=4_layers_failing,4_failing_layers"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/adreno_rej_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_adreno_ab.cmake")
    set_tests_properties(rd_adreno_rej_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_env)
        set_tests_properties(rd_adreno_rej_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_live_pic_ab (test/rd_live_pic_ab.cmake): rd_replay_tool --render-thread
# on --live-check on lavapipe over rd_pixel's dump and the fixtures of
# test/fixtures/lists/bench_pic.txt: the live picture check (rd_live_pic.h,
# rd_bench_live.h): the picture as play drew it, with the render and submit
# threads on, the same bytes as its quiet redraw; the tests' fake
# (ICO_RD_LIVE_FAKE=1) caught, boxed, saved, its why naming no condition.
# No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/live_pic_ab")
    add_test(NAME rd_live_pic_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     "-DDUMP=${CMAKE_CURRENT_BINARY_DIR}/rd_pixel_frame.rddump"
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_pic.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/live_pic_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_live_pic_ab.cmake")
    set_tests_properties(rd_live_pic_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                   FIXTURES_REQUIRED rd_dump TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_live_pic_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_live_held_ab (test/rd_live_held_ab.cmake): rd_replay_tool --render-thread
# on --live-check with ICO_RD_LIVE_HELD on lavapipe over the first fixture of
# test/fixtures/lists/bench_pic.txt at the PowerVR phone's setting: a frame
# given a tick's head copy, and the held target copied into DISPLAY, reads a
# held target another pattern was written into after its picture (the
# dependence held first: that pattern changes the picture); with the bytes
# kept at the record and written back
# (rd_live_held.h) the quiet redraw is the live picture byte for byte, with
# none written back or another sample's it differs.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/live_held_ab")
    add_test(NAME rd_live_held_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_pic.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/live_held_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_live_held_ab.cmake")
    set_tests_properties(rd_live_held_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                    TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_live_held_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_native_live_ab (test/rd_native_live_ab.cmake): rd_replay_tool
# --live-check and --bench 1 --bench-candidates on lavapipe over the fixtures
# of test/fixtures/lists/native_live.txt at the PowerVR phone's setting with
# the native draw on: the live check's native draw against the reference
# path (rd_bench_live.h) and the bench's "the native draw off" candidate
# (rd_bench.h RD_BENCH_S_NATIVE) inside the gate, and with the tests' fault
# (ICO_RD_NATIVE_FAULT=64) outside it: the live check's bisect naming one
# command, both pictures saved.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_live_ab")
    add_test(NAME rd_native_live_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/native_live.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_live_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_live_ab.cmake")
    set_tests_properties(rd_native_live_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                      TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_native_live_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_flick_ab (test/rd_flick_ab.cmake): rd_replay_tool --render-thread on
# --live-check with ICO_RD_LIVE_FLICK on lavapipe over the first fixture of
# test/fixtures/lists/native_live.txt at the PowerVR phone's setting with the
# native draw on: the flicker watch (rd_live_flick.h) over 21 pictures of one
# frame; with the native draw's fault in pictures 7 to 9 alone one event,
# its picture kept in the jump, a verdict naming the command, the pair
# saved; without it no jump (both with the reduction into the window off,
# ICO_RD_REDUCE_WINDOW=0: DISPLAY read alone); the fault again at the
# build's default (the reduction into the window) and with the present from
# SCENE on (ICO_RD_PRESENT_SCENE=1): its pictures read from SCENE and the
# fault caught; all at 35 x 16 tiles and 2560 bytes a picture at most.  No
# device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/flick_ab")
    add_test(NAME rd_flick_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/native_live.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/flick_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_flick_ab.cmake")
    set_tests_properties(rd_flick_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_flick_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_flick_lone (test/rd_flick_lone.cmake): the flicker watch's lone
# picture's rule (../platform/flick_watch.h) end to end on lavapipe
# (Vulkan) and llvmpipe (OpenGL ES, where the watch reads its tiles back at
# the frame slot's recycle too): rd_replay_tool --render-thread on
# --live-check with ICO_RD_LIVE_FLICK=clean and lone over the first fixture
# of test/fixtures/lists/native_live.txt at the PowerVR phone's setting
# with the native draw on, 21 pictures of one frame; no lone picture
# without a fault; the native draw's fault in one picture alone: lone
# picture 1 at its frame; on llvmpipe also the fault in every other picture
# (alt: lone pictures, each two shown in turn) and the watch's read panned
# about a tile a picture (pan: none lone).  No device on a backend: SKIP
# there.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/flick_lone")
    add_test(NAME rd_flick_lone
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/native_live.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/flick_lone"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_flick_lone.cmake")
    set_tests_properties(rd_flick_lone PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                         ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;${_env}")
endif()

# rd_cut_ab (test/rd_cut_ab.cmake): rd_replay_tool --render-thread on
# --live-check with ICO_RD_LIVE_CUT on lavapipe over the fixture pair of
# test/fixtures/lists/cut_watch.txt at the PowerVR phone's setting with the
# native draw on: the cut watch (rd_live_flick.h, ../platform/cut_watch.h)
# over the two frames posted in turn with a cut marked at each shot's
# first; no event over the cuts alone; with the planted side fault in the
# first cut's first pictures one event at the right edge, its picture
# kept, its verdict (differing from its quiet redraw in the right quarter)
# and the pair saved; under the bisect the tally names the one switch the
# fault was planted under; all with the reduction into the window off
# (ICO_RD_REDUCE_WINDOW=0: DISPLAY read alone, where the fault is drawn).
# No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cut_ab")
    add_test(NAME rd_cut_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/cut_watch.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/cut_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_cut_ab.cmake")
    set_tests_properties(rd_cut_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    if(_env)
        set_tests_properties(rd_cut_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_why_ab (test/rd_why_ab.cmake): rd_replay_tool --bench 1
# --bench-candidates on lavapipe over the first fixture of
# test/fixtures/lists/bench_pic.txt with each planted fault of
# rd_why_fake.h (ICO_RD_WHY_FAKE=upload, state, overlap): the why's steps
# name the pass and the draw of the target mesh, and the corrupted upload,
# the changed pipeline or the back-to-back condition.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/why_ab")
    add_test(NAME rd_why_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_pic.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/why_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_why_ab.cmake")
    set_tests_properties(rd_why_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                              FIXTURES_REQUIRED rd_dump TIMEOUT 7200)
    if(_env)
        set_tests_properties(rd_why_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# rd_diag179_* (test/rd_diag179.cmake): issue 179's test build on lavapipe, in
# an ICO_DIAG179_HOST_TEST build folder alone (the root CMakeLists.txt): the
# forces, the breadcrumbs (with and without synchronisation validation), the
# live toggles under the render and submit threads, and the whole run over
# simulated process starts with planted faults.  No device: SKIP.
if(ICO_DIAG179_HOST_TEST AND ICO_RUN_TESTS AND TARGET rd_replay_tool AND TARGET diag179_seq_env_test)
    set(_d179_modes forces crumbs crumbs_sync live seq blank)
    foreach(_d179 IN LISTS _d179_modes)
        set(_d179_mode ${_d179})
        set(_d179_val 0)
        set(_d179_env "")
        if(_d179 STREQUAL "crumbs_sync")
            set(_d179_mode crumbs)
            set(_d179_val 1)
            set(_d179_env ${_env} "VK_KHRONOS_VALIDATION_SYNCVAL_SUBMIT_TIME_VALIDATION=true")
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/rd_diag179_${_d179}")
        add_test(NAME rd_diag179_${_d179}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DSEQENV=$<TARGET_FILE:diag179_seq_env_test>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/bench_pic.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/rd_diag179_${_d179}"
                         -DMODE=${_d179_mode} -DVALIDATE=${_d179_val}
                         -DDRY=$<BOOL:${ICO_DIAG179_DRYLOSS}>
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_diag179.cmake")
        set_tests_properties(rd_diag179_${_d179} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                             TIMEOUT 7200)
        if(_d179_env)
            set_tests_properties(rd_diag179_${_d179} PROPERTIES ENVIRONMENT "${_d179_env}")
        endif()
    endforeach()
endif()

# rd_nodual_bench_ab_local and rd_nodual_bench_ab_plain (test/rd_nodual_bench_ab.cmake):
# rd_replay_tool --bench 1 --bench-candidates on lavapipe (which has dual-source blending)
# with the tests' ICO_RD_BENCH_NODUAL_ONLY=1 over the fixtures of
# test/fixtures/lists/nodual_bench.txt: the bench's rows without dual-source blending
# (rd_nodual_bench.h) offered and run, each the dual-source picture's bytes, the plain and
# the whole form changing the draws and passes as the device without the feature
# (ICO_VK_FAKE_NO_DUAL=1) does, whose pictures are the dual-source ones; at the PowerVR
# phone's class with the local read on (local) and without it (plain).  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_ndb local plain)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/nodual_bench_ab_${_ndb}")
        add_test(NAME rd_nodual_bench_ab_${_ndb}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/nodual_bench.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/nodual_bench_ab_${_ndb}"
                         -DSETTING=${_ndb}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_nodual_bench_ab.cmake")
        set_tests_properties(rd_nodual_bench_ab_${_ndb} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                                   TIMEOUT 10800)
        if(_env)
            set_tests_properties(rd_nodual_bench_ab_${_ndb} PROPERTIES ENVIRONMENT "${_env}")
        endif()
    endforeach()
endif()

# The label "bench": the tests that hold only the rc bench's own bookkeeping
# (its rows, variants, cost splits, the live check's held bytes, the flicker
# and cut watches), none of a release's path on a player's device (the owner,
# 2026-12-03: the bench is not part of a release; docs/port/TESTING.md "The
# bench's tests", which gives each one's reason).  CI's gating shards leave
# them out (tools/ci_shard.py split --exclude-label bench) and the `bench`
# job runs them without gating; a local whole check runs them as every test.
# The bench's tests that hold a player's path keep no label: rd_bench_pic_ab,
# rd_bench_hist_ab, rd_live_pic_ab, rd_native_live_ab, rd_nodual_bench_ab_*.
foreach(_bt rd_bench rd_bench_ab rd_bench_lamp_undo_ab rd_post_cost_ab rd_aura_cost_ab
            rd_cost_split_ab rd_cost_split_glow_ab rd_cost_split_lamps_ab rd_floor_ab
            rd_adreno_ab rd_adreno_edge_ab rd_adreno_probes_ab
            rd_adreno_mbprobes_ab rd_adreno_rej_ab rd_why_ab rd_live_held_ab rd_flick_ab rd_cut_ab)
    if(TEST ${_bt})
        set_property(TEST ${_bt} APPEND PROPERTY LABELS bench)
    endif()
endforeach()

# rd_vu_pp_rows.c: the VU pre-pass priced on the rc bench (off, on, recorded twice, its record the
# other buffered way) and its records' content key (rd_vu_pp_rows.h; docs/port/RENDER_PERF_3.md,
# "The VU pre-pass's passes")
target_sources(ico_render PRIVATE rd_vu_pp_rows.c)
# rd_vu_pp_rows_test (CPU): the content key (equal inputs one key, a byte changed or moved between
# parts another; the sabotage twin: a key without the parts' lengths collides on a moved byte) and
# the unchanged count between two pictures' keys (a multiset match; the sabotage twin: a match that
# reuses a key counts too many); the rows' words and names
add_executable(rd_vu_pp_rows_test test/rd_vu_pp_rows_test.c)
target_compile_options(rd_vu_pp_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vu_pp_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                  "${CMAKE_SOURCE_DIR}/port/rhi"
                                                  "${CMAKE_SOURCE_DIR}/port/shaders"
                                                  "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_vu_pp_rows_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vu_pp_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vu_pp_rows COMMAND rd_vu_pp_rows_test)
endif()

include(rd_vfetch_rows.cmake) # the vertex fetch rows: one synthetic scene read six ways
