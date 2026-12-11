# rd_volume_zfail.cmake: the shadow volumes counted on depth fail (rd_volume_zfail.c;
# docs/port/RENDER_PERF_4.md, "The shadow volumes counted on depth fail") and the shadow
# composites over the last shadow box (rd_comp_box.c, a release candidate's pricing unit),
# included from rd_volume_bounds.cmake (port/render/CMakeLists.txt is near the 256 KiB cap).
#
# rd_volume_zfail (rd_volume_zfail_test cpu): the switches' words, the bench's rows' modes,
# the read-back count's box; 300 random strips of mixed winding on a CPU rasterizer with
# the GPU's rules (snapped corners at 0.5x to 3.75x, one owner a shared edge, GEQUAL across
# the volumes, INCR / DECR mod 64): all 300 strips closed and the same byte for byte on
# depth fail, cut by the exact pairs or not; an open prism, the cut's pair split between
# the forms and the ops the wrong way round differ exactly where the proof predicts, strip
# by strip.  No device.
# rd_volume_zfail_selftest (frames, ICO_RD_VOLUME_ZFAIL=1) and rd_volume_zfail_sabotage
# (ICO_RD_VOLUME_ZFAIL=sabotage): the start-up self-test passed, or failed, on the device;
# 77 (SKIP) without one.
target_sources(ico_render PRIVATE rd_volume_zfail.c rd_comp_box.c)

add_executable(rd_volume_zfail_test test/rd_volume_zfail_test.c)
target_compile_definitions(rd_volume_zfail_test PRIVATE RD_VZF_TEST_DEVICE=1)
target_compile_options(rd_volume_zfail_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_volume_zfail_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_volume_zfail_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_volume_zfail_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_volume_zfail COMMAND rd_volume_zfail_test cpu)
    add_test(NAME rd_volume_zfail_selftest COMMAND rd_volume_zfail_test frames)
    add_test(NAME rd_volume_zfail_sabotage COMMAND rd_volume_zfail_test sabotage)
    set_tests_properties(rd_volume_zfail_selftest rd_volume_zfail_sabotage
                         PROPERTIES SKIP_RETURN_CODE 77)
    # _vb_env: rd_volume_bounds.cmake's (the validation layer where present)
    set_tests_properties(rd_volume_zfail_selftest PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_ZFAIL=1")
    set_tests_properties(rd_volume_zfail_sabotage PROPERTIES ENVIRONMENT
                         "${_vb_env};ICO_RD_VOLUME_ZFAIL=sabotage")
endif()
