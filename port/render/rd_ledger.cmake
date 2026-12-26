# rd_ledger.cmake: the scene ledger, what each stage contained and what was
# left out of its pictures by model and reason (rd_ledger.c the tally, the text
# and the kept stages; rd_ledger_live.c the renderer's hooks; rd_ledger.h,
# rd_ledger_live.h; docs/port/SCENE_LEDGER.md; issue 221), included at the end
# of port/render/CMakeLists.txt (a file of its own: that file is near the
# 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_ledger.c rd_ledger_live.c rd_ledger_block.c
                                  rd_view_dir.c rd_view_dir_math.c)

# rd_ledger_test: CPU only, synthetic scenes: a model left out by each reason
# in the text with that reason, its ticks or pictures and its count; built and
# never drawn said so, and carried into the next stage; a drawn row read back;
# the replay's half added; the table full; the effects line; the text's
# bounds; the kept stages oldest first; a draw's tally against a control loop
add_executable(rd_ledger_test test/rd_ledger_test.c rd_ledger.c)
target_include_directories(rd_ledger_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_ledger_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_ledger COMMAND rd_ledger_test)
endif()

# drop_ledger_gate (tools/check_drop_ledger.py): every place that leaves a
# model's draw out names a ledger reason: the reasons and their words match,
# every reason has a hook call, the ledgered functions' early returns each
# follow a hook call, the counted drop sites (the box cull's tests, the
# packet box test, the draw filter's callers, the visibility test's skip)
# keep their counts; drop_ledger_gate_selftest: the rule finds an unledgered
# return in a synthetic function and passes a ledgered one
if(ICO_RUN_TESTS AND Python3_FOUND)
    add_test(NAME drop_ledger_gate
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_drop_ledger.py"
                     "${CMAKE_SOURCE_DIR}")
    add_test(NAME drop_ledger_gate_selftest
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_drop_ledger.py"
                     --selftest)
endif()

# rd_ledger_block_test: CPU only, made-up ledgers: a block's models by the
# triangles drawn a picture (recorded less left out by the port's visibility
# test), the largest first and at most RD_LEDGER_BLOCK_TOP, a model wholly
# out of the picture not listed, a model of the block before not counted
# again, a new stage's first block not valid; the camera's eye and direction
# from a view matrix (rd_view_dir.h)
add_executable(rd_ledger_block_test test/rd_ledger_block_test.c rd_ledger_block.c rd_ledger.c
                                    rd_view_dir_math.c)
target_include_directories(rd_ledger_block_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_ledger_block_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_ledger_block_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_ledger_block COMMAND rd_ledger_block_test)
endif()
