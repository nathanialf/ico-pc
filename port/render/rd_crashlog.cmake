# rd_crashlog.cmake: what a device loss names of what was being drawn (issue
# 179): the draw shape audit of the optional GPU paths (rd_shape.c, its pure
# part; rd_shape_live.c, the renderer's hooks) and the loss dump's copies of
# the start-up checks' frames (rd_loss_test.c; rd_loss_test_pick.c, pure),
# included at the end of port/render/CMakeLists.txt (a file of its own:
# port/render/CMakeLists.txt is near the 256 KiB cap). docs/port/CRASH_LOGS.md.
target_sources(ico_render PRIVATE rd_shape.c rd_shape_live.c rd_loss_test.c rd_loss_test_pick.c)

# rd_shape_test: the shapes of issue 179's v0.11.16 start (the compaction's
# own test, the twins' test's replay 28, play's frames): the coverage lines,
# the 10 s line, the ring's pass lines, the fillers from counts texels, the
# other checks' replays in no tally, every text cut (CPU only).
add_executable(rd_shape_test test/rd_shape_test.c rd_shape.c)
target_include_directories(rd_shape_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_shape_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_shape COMMAND rd_shape_test)
endif()

# rd_loss_test_pick_test: which start-up check copy a loss names: the wait's
# submission, the first open one, the newest when the backend names none
# (CPU only).
add_executable(rd_loss_test_pick_test test/rd_loss_test_pick_test.c rd_loss_test_pick.c)
target_include_directories(rd_loss_test_pick_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_loss_test_pick_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_loss_test_pick COMMAND rd_loss_test_pick_test)
endif()
