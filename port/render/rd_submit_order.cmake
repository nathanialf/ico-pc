# rd_submit_order.cmake: the submit thread's order on a faked GPU and clock
# (rd_submit_thread.h "one picture on the GPU at a time"), included from
# port/render/CMakeLists.txt beside rd_submit_queue_test (that file is near
# the 256 KiB cap, tools/check_no_rom.sh).
#
# rd_submit_order_test: CPU only, no backend.  The real rd_submit_thread.c
# and rd_submit_queue.c on their own thread; the RHI calls they make are the
# test's (a GPU that runs its submissions one after another for G ms on a
# clock that moves only by the threads' own costs and the GPU ends waited
# for); the device the table's evaluation of a logged identity.  At G 9, 17,
# 20, 38 and 54 ms: Arm's GPU on Android (the Mali-G52) one picture on the
# GPU at a time at 0.9 x 1000 / (G + wake + submit) or more, the 10 s
# clause "0 in 200, 1 in 0, 2 in 0", the ahead order held off with its
# words; the owner's PowerVR, an Adreno, an Apple Silicon Mac and an RTX
# 3090 in v0.11.16's order (no hand-over wait, no backend wait, two pictures
# on the GPU, 0.9 x 1000 / G or more; the ahead order running with the
# verdict on); the present call alone (the gate's input) under mailbox and
# FIFO and cleared by a post behind it; a backend that cannot tell (not
# known) or makes no wait (not counted); and the gap in numbers
# (rd_overlap.h) at the hand-overs: every picture handed over while the one
# before ran where two are on the GPU, none one at a time
add_executable(rd_submit_order_test test/rd_submit_order_test.c rd_submit_thread.c
                                    rd_submit_queue.c rd_overlap.c rd_overlap_live.c)
target_include_directories(rd_submit_order_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(rd_submit_order_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_submit_order_test PRIVATE ico_thread ico_device_table)
if(ICO_RUN_TESTS)
    add_test(NAME rd_submit_order COMMAND rd_submit_order_test)
endif()
