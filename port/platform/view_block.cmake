# view_block.cmake: who had the processor in a 10 s block (cpu_who.c,
# cpu_who_host.c) and what was in view in a slow one (view_block.c, pure;
# window_view_block.c feeds it in the executable), included at the end of
# port/platform/CMakeLists.txt.
target_sources(ico_platform PRIVATE cpu_who.c cpu_who_host.c)

# cpu_who_test: CPU only: the threads' names, /proc/stat's text with and
# without steal, the line word for word (a whole reading, no /proc/stat, no
# waited time, no thread found), when the thread list is searched, and on
# Linux a made-up /proc tree read by the real reader
add_executable(cpu_who_test test/cpu_who_test.c)
target_include_directories(cpu_who_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(cpu_who_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(cpu_who_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME cpu_who COMMAND cpu_who_test "${CMAKE_CURRENT_BINARY_DIR}/cpu_who_proc")
endif()

# view_block_test: CPU only: the line word for word, the cap and the sentence
# at it, the fits (exact lines, too few blocks, a player standing still, points
# with no relation, another stage or other settings),
# the camera's way, no camera, no models, no GPU times, a short buffer; which
# blocks are slow (a cap, Uncapped, Original, the 5 % margin)
add_executable(view_block_test test/view_block_test.c view_block.c slow_judge.c
                               "${CMAKE_SOURCE_DIR}/port/render/rd_perf_rank.c")
target_include_directories(view_block_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/render"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_definitions(view_block_test PRIVATE
    ICO_PERF_RANK_SRC="${CMAKE_CURRENT_SOURCE_DIR}/window_perf_rank.c")
target_compile_options(view_block_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(view_block_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME view_block COMMAND view_block_test)
endif()
