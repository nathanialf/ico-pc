# rd_volume_pairs.cmake: the shadow volumes' shared side quads left out (rd_volume_pairs.c,
# rd_volume_pairs_plan.c; docs/port/RENDER_PERF_2.md, "The shadow volumes' shared side
# quads"), included from rd_volume_bounds.cmake (port/render/CMakeLists.txt is near the
# 256 KiB cap).
#
# rd_volume_pairs (rd_volume_pairs_test cpu): hand-made pairs (one pair on a shared edge;
# none with a sign flipped, a corner one unit off, a thin quad, untagged), the cut over 300
# random meshes (every kept triangle once in its list's order, four triangles a pair), the
# same meshes on a CPU rasterizer with the GPU's rules (snapped corners at 0.5x to 3.75x,
# one owner a shared edge, GEQUAL, INCR / DECR mod 64): the stencil the same drawn whole
# and cut where every fragment passes or every one fails, and every differing sample in a
# sliver where the depth lies across; the sabotaged cut differs; the cut's time on a
# lamps-size strip.  No device.
# rd_volume_pairs_selftest (frames) and rd_volume_pairs_sabotage
# (ICO_RD_VOLUME_PAIRS=sabotage): the start-up self-test passed, or refused, on the
# device; 77 (SKIP) without one.
target_sources(ico_render PRIVATE rd_volume_pairs.c rd_volume_pairs_plan.c)

add_executable(rd_volume_pairs_test test/rd_volume_pairs_test.c)
target_compile_definitions(rd_volume_pairs_test PRIVATE RD_VP_TEST_DEVICE=1)
target_compile_options(rd_volume_pairs_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_volume_pairs_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_volume_pairs_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_volume_pairs_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_volume_pairs COMMAND rd_volume_pairs_test cpu)
    add_test(NAME rd_volume_pairs_selftest COMMAND rd_volume_pairs_test frames)
    add_test(NAME rd_volume_pairs_sabotage COMMAND rd_volume_pairs_test sabotage)
    set_tests_properties(rd_volume_pairs_selftest rd_volume_pairs_sabotage
                         PROPERTIES SKIP_RETURN_CODE 77)
    # _vb_env: rd_volume_bounds.cmake's (the validation layer where present)
    set_tests_properties(rd_volume_pairs_selftest PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_PAIRS=1")
    set_tests_properties(rd_volume_pairs_sabotage PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_PAIRS=sabotage")
endif()
