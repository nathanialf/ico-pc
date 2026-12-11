# rd_vol_empty.cmake: the shadow prisms that hold no scene point left out (rd_vol_empty.c,
# rd_vol_empty_plan.c; docs/port/RENDER_PERF_4.md, "The shadow prisms that hold no scene
# point"), a release candidate's pricing unit, included from rd_volume_bounds.cmake
# (port/render/CMakeLists.txt is near the 256 KiB cap).
#
# rd_vol_empty (rd_vol_empty_test cpu): the switch's words, the strip's signature and tags;
# 240 random closed prisms in front of, across and behind a stepped depth at 2.5 texels a GS
# pixel, measured, and a CPU rasterizer with the GPU's rules at five placements of the
# corners: every marked prism adds 0 everywhere, the strip without them leaves the same
# count, those across are never marked, most in front and behind are, the sabotage shows.
# No device.
# rd_vol_empty_selftest (frames, ICO_RD_VOL_EMPTY=1) and rd_vol_empty_sabotage
# (ICO_RD_VOL_EMPTY=sabotage): the start-up self-test passed, or failed, on the device;
# 77 (SKIP) without one.
target_sources(ico_render PRIVATE rd_vol_empty.c rd_vol_empty_plan.c)

add_executable(rd_vol_empty_test test/rd_vol_empty_test.c)
target_compile_definitions(rd_vol_empty_test PRIVATE RD_VE_TEST_DEVICE=1)
target_compile_options(rd_vol_empty_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vol_empty_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_vol_empty_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vol_empty_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vol_empty COMMAND rd_vol_empty_test cpu)
    add_test(NAME rd_vol_empty_selftest COMMAND rd_vol_empty_test frames)
    add_test(NAME rd_vol_empty_sabotage COMMAND rd_vol_empty_test sabotage)
    set_tests_properties(rd_vol_empty_selftest rd_vol_empty_sabotage
                         PROPERTIES SKIP_RETURN_CODE 77)
    # _vb_env: rd_volume_bounds.cmake's (the validation layer where present)
    set_tests_properties(rd_vol_empty_selftest PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOL_EMPTY=1")
    set_tests_properties(rd_vol_empty_sabotage PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOL_EMPTY=sabotage")
endif()
