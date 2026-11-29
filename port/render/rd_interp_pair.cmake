# rd_interp_pair.cmake: what an in-between picture keeps from its tick pair
# (rd_interp_pair.c, rd_interp_pair.h: the pairing of the two ticks' keyed
# draws made once a pair, the skinned bones' turns' part the blend weight does
# not change), included from rd_cpu_phase.cmake (port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_interp_pair.c)

# rd_interp_pair_test: record only, no device: the kept turn against
# rdcb_blend_affine_turn bit for bit; synthetic tick pairs (screen prims by
# ordinal, instances paired by place, rigid meshes and skinned bones turning)
# built at several alphas with the pairing kept and with ICO_RD_PAIR_EVERY's
# path, the frames byte for byte the same; one pairing a pair, not one a
# picture; a new tick, a snap (cut, keep frame, history), a shutdown, an
# unstamped frame and a paused game's repeated tick each pair again; a stale
# pairing reused (the test's mutation) is caught; the rigid centroids kept per
# stream serial
add_executable(rd_interp_pair_test test/rd_interp_pair_test.c)
target_compile_options(rd_interp_pair_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_interp_pair_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi")
target_link_libraries(rd_interp_pair_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_interp_pair_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_interp_pair COMMAND rd_interp_pair_test)
endif()
