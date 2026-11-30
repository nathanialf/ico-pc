# rd_drv_share.cmake: the driver's recording time on the render thread in the
# 10 s block and the replay tool's stats (rd_drv_share.c, rd_drv_share.h;
# port/rhi/vk/vk_drv_time.h times the calls; docs/port/RHI.md "The driver's
# recording time"), included near the end of port/render/CMakeLists.txt (a
# file of its own: port/render/CMakeLists.txt is near the 256 KiB cap,
# tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_drv_share.c)

# rd_drv_share_test (test/rd_drv_share_test.c, CPU only): the words from
# made-up sums: nothing with no picture seen, "none of the N pictures timed"
# with none timed; a picture's milliseconds, calls and time a call by kind
# with the timer's own cost a call taken off each call (and a kind whose
# calls took less than the timer's cost at 0.00, a kind without calls left
# out); the text cut to fit and ended; the sums of two reads, a new
# device's (a count below its earlier read) taken whole; two replays'
# notes summed into the block's words, the block cleared after them (the
# next block says nothing)
add_executable(rd_drv_share_test test/rd_drv_share_test.c rd_drv_share.c)
target_include_directories(rd_drv_share_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_drv_share_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rd_drv_share COMMAND rd_drv_share_test)
endif()
