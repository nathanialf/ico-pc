# rd_occ_pay.cmake: the occlusion test kept only where it pays (issue 230;
# rd_occ_pay.c the decision, pure; rd_occ_pay_run.c the renderer's side;
# rd_occ_pay.h; docs/port/RENDER.md, "Culling"), included near the end of
# port/render/CMakeLists.txt (a file of its own: port/render/CMakeLists.txt
# is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_occ_pay.c rd_occ_pay_run.c)

# rd_occ_pay_test (test/rd_occ_pay_test.c, CPU): made-up windows of the 10 s
# block: the measure's arithmetic (cost, hidden, the GPU's and the walk's
# rate a draw) and its refusals (not in play, two stages, too few replays
# with the test, under three quarters, no GPU times); the bridge's window
# (3.02 ms, 6 hidden: left out after two windows, the line's words and
# numbers); the elevator's best (2.85 ms, 56 hidden at a rate that pays:
# kept); alternating costly and paying windows for 200 windows: no change;
# the windows between the margins: no change either way; the measure every
# RD_OCC_PAY_RECHECK windows of play (not the pause's), left out again when
# it still costs, back on when it pays; each stage's verdict kept for the
# run (RdOccPay.kept): another stage on while the one left keeps its
# verdict, back in it left out at once with its line and numbers, its
# count towards the measure going on, measured on schedule and flipped by
# a paying measure, a due measure taken at the re-entry; rd_occ_pay_forget
# clearing every verdict; stages outside the table (128 and over) as
# before it: back on at once, measured again; at most two changes in
# RD_OCC_PAY_WINDOWS + RD_OCC_PAY_RECHECK + 1 windows over random inputs, of
# one stage and of three visited at random; a window outside the rule
# changes nothing; the state's text in each state
add_executable(rd_occ_pay_test test/rd_occ_pay_test.c rd_occ_pay.c)
target_include_directories(rd_occ_pay_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_occ_pay_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_occ_pay_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_occ_pay COMMAND rd_occ_pay_test)
endif()

# rd_occ_pay_run_test: the renderer's half of the rule (rd_occ_pay_run.c,
# with rd_occ_pay.c), CPU only: records summed into the 10 s window
# through rd__occ_pay_add and decided by rd__occ_pay_block; the bridge's
# costly records left out at the second block, and each record or window
# the rule must not measure (no play bit, no rule bit, no ran bit, two
# stages) keeping it on; the walk's part of the saving, the window cleared
# at each block's end, the block's sums rather than its last record; each
# stage's verdict as the render thread reads it (rd__occ_pay_runs: kept,
# restored, measured on schedule), rd__occ_pay_forget (the test at once in
# every stage, the next block's line, its window not measured), the
# table's bounds, OpenGL's GPU times (the waits for the walk not counted
# twice) and the one line of a device without any
add_executable(rd_occ_pay_run_test test/rd_occ_pay_run_test.c rd_occ_pay_run.c rd_occ_pay.c)
target_include_directories(rd_occ_pay_run_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_occ_pay_run_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_occ_pay_run_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_occ_pay_run COMMAND rd_occ_pay_run_test)
endif()
