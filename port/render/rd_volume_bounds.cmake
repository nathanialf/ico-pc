# rd_volume_bounds.cmake: the shadow volumes' closed groups under the depth bounds test
# (rd_volume_bounds.c, rd_volume_bounds_plan.c; docs/port/RENDER_PERF_2.md, "The shadow
# volumes' depth bounds"), included from rd_volume_fs.cmake (port/render/CMakeLists.txt
# is near the 256 KiB cap).
#
# rd_volume_bounds (rd_volume_bounds_test cpu): the closure rules on hand-made prisms
# (closed both ways round, a sign flipped, a crack, a missing triangle, degenerate and
# thin triangles), the plan over 200 random strips (every triangle once, whole, with its
# sign; the closed groups' Z ranges; untagged strips one open group), and 400 random
# scenes on a CPU rasterizer with the GPU's rules (snapped corners at 0.5x to 3.75x,
# one owner a shared edge, GEQUAL, INCR / DECR mod 64, the bounds on the stored depth):
# the stencil the same drawn as recorded and by the plan with the bounds, fragments left
# out; sabotaged (each group's upper bound cut to its middle) some scene differs.  No
# device.
# rd_volume_bounds_selftest (frames) and rd_volume_bounds_sabotage
# (ICO_RD_VOLUME_BOUNDS=sabotage): the start-up self-test passed, or refused, on the
# device; 77 (SKIP) without one or without depthBounds.  rd_volume_bounds_fake_selftest
# and rd_volume_bounds_fake_sabotage: the same with ICO_RD_VOLUME_BOUNDS_FAKE=1 (the
# plan, its order and its draws with no range set, so lavapipe checks the glue; its
# sabotage leaves the bounded groups' decrements out).
target_sources(ico_render PRIVATE rd_volume_bounds.c rd_volume_bounds_plan.c)

set(_vb_env "")
set(_vb_vvl "${ICO_DEPS_DIR}/vulkan-validation")
if(NOT WIN32 AND EXISTS "${_vb_vvl}/VkLayer_khronos_validation.json")
    set(_vb_env "VK_ADD_LAYER_PATH=${_vb_vvl}" "ICO_VK_VALIDATION=1")
endif()
if(ICO_SANITIZE MATCHES "address")
    list(APPEND _vb_env "ASAN_OPTIONS=detect_leaks=0")
endif()

add_executable(rd_volume_bounds_test test/rd_volume_bounds_test.c)
target_compile_definitions(rd_volume_bounds_test PRIVATE RD_VB_TEST_DEVICE=1)
target_compile_options(rd_volume_bounds_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_volume_bounds_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                         "${CMAKE_SOURCE_DIR}/port/rhi"
                                                         "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_volume_bounds_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_volume_bounds_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_volume_bounds COMMAND rd_volume_bounds_test cpu)
    add_test(NAME rd_volume_bounds_selftest COMMAND rd_volume_bounds_test frames)
    add_test(NAME rd_volume_bounds_sabotage COMMAND rd_volume_bounds_test sabotage)
    add_test(NAME rd_volume_bounds_fake_selftest COMMAND rd_volume_bounds_test frames)
    add_test(NAME rd_volume_bounds_fake_sabotage COMMAND rd_volume_bounds_test sabotage)
    set_tests_properties(rd_volume_bounds_selftest rd_volume_bounds_sabotage
                         rd_volume_bounds_fake_selftest rd_volume_bounds_fake_sabotage
                         PROPERTIES SKIP_RETURN_CODE 77)
    set_tests_properties(rd_volume_bounds_selftest PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_BOUNDS=1")
    set_tests_properties(rd_volume_bounds_sabotage PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_BOUNDS=sabotage")
    set_tests_properties(rd_volume_bounds_fake_selftest PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_BOUNDS=1;ICO_RD_VOLUME_BOUNDS_FAKE=1")
    set_tests_properties(rd_volume_bounds_fake_sabotage PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_BOUNDS=sabotage;ICO_RD_VOLUME_BOUNDS_FAKE=1")
endif()
include(rd_volume_pairs.cmake) # the volumes' shared side quads left out
include(rd_volume_zfail.cmake) # the volumes counted on depth fail, the composites' last box
include(rd_vol_empty.cmake) # the prisms that hold no scene point left out (a pricing unit)
