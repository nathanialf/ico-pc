# rd_vis_cost.cmake: what the scene draws' visibility test costs the render
# thread (rd_vis_cost.h: the early verdict's corners and the 10 s render CPU
# line; rd_vis_cost.c the line, pure; the sums in rd_vis.c), included near
# the end of port/render/CMakeLists.txt (a file of its own:
# port/render/CMakeLists.txt is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_vis_cost.c)
# rd_walk_cost.h: the walk's CPU counts (the pre-pass's parts and its
# pipelines' memo) and their clauses of the same line; pure
target_sources(ico_render PRIVATE rd_walk_cost.c)
# rd_batch_cull.h: the batches left out of the kept commands, and its tests
include(rd_batch_cull.cmake)
# rd_cmd_skip.h: a VU draw's plan kept by its every input word, and its tests
include(rd_cmd_skip.cmake)
# rd_walk_keep.h: a VU pass's DrawCB kept by its every input word, and its tests
include(rd_walk_keep.cmake)

# rd_vis_cost_test (test/rd_vis_cost_test.c, CPU only): the plane tests'
# early verdict (rd_vis.c rd__vis_test, rd__vis_test_skin) against every
# corner worked out (rd__vis_every_corner): random cameras, boxes, code 36's
# w range and frame sizes, and random skins (bone slots, weights' error,
# bones not finite): the same verdict every time, every verdict seen, the
# corners counted (a box inside the frame decided at its first corner of 8,
# a skipped one at all 8, a skin inside at its first slot's first corner,
# the corners left out over the random draws); the line's text on fixed
# sums under each hint state, without a walk, and cut short
add_executable(rd_vis_cost_test test/rd_vis_cost_test.c)
target_include_directories(rd_vis_cost_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders")
target_compile_options(rd_vis_cost_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_vis_cost_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_vis_cost COMMAND rd_vis_cost_test)
endif()
