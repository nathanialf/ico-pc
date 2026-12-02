# rd_snap_tile.cmake: the shadow composites over the live tiles on DATE's snapshot path
# (rd_snap_tile.c, rd_snap_tile.h, snap_tile.hlsl snap_tile_quad_vs, sprite_straight.hlsl's
# SS_EARLY twin snap_tile_comp_ps; docs/port/RENDER_POST.md "The shadow tiles on the snapshot
# path"), included from rd_shadow_tile.cmake (its masks are that file's).
#
# rd_snap_tile (rd_snap_tile_test cpu): the gate, ICO_RD_SNAP_TILE's words, and the live quads'
# arithmetic against shadow_tile_mark_ps's rule over 4000 random maps (every pixel the mark keeps
# live lies under its block's quad).  No device.
# rd_snap_tile_selftest (frames, ICO_RD_SNAP_TILE=1, ICO_RD_DATE_PATH=snapshot): the start-up
# self-test passed, then its three frames with the B-spline composites off and on, SCENE byte for
# byte with the tiles off and on; no validation error.  rd_snap_tile_sabotage
# (ICO_RD_SNAP_TILE=sabotage): the self-test refused.  77 (SKIP) without a Vulkan device.
# rd_snap_tile_ab (test/rd_snap_tile_ab.cmake): the fixtures of
# test/fixtures/lists/snap_tile.txt at the Pixel 4 XL's setting with DATE by the snapshot,
# ICO_RD_SNAP_TILE=0 against =1: every target byte for byte, at least one composite over the live
# tiles over the list; rd_snap_tile_ab_sabotage: =sabotage refused, none tiled, A's bytes.
target_sources(ico_render PRIVATE rd_snap_tile.c)

set(_snt_env "")
set(_snt_vvl "${ICO_DEPS_DIR}/vulkan-validation")
if(NOT WIN32 AND EXISTS "${_snt_vvl}/VkLayer_khronos_validation.json")
    set(_snt_env "VK_ADD_LAYER_PATH=${_snt_vvl}" "VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true"
                 "VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true"
                 "ICO_VK_VALIDATION=1")
endif()
if(ICO_SANITIZE MATCHES "address")
    list(APPEND _snt_env "ASAN_OPTIONS=detect_leaks=0")
endif()

add_executable(rd_snap_tile_test test/rd_snap_tile_test.c)
target_compile_options(rd_snap_tile_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_snap_tile_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_snap_tile_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_snap_tile_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_snap_tile COMMAND rd_snap_tile_test cpu)
    add_test(NAME rd_snap_tile_selftest COMMAND rd_snap_tile_test frames)
    set_tests_properties(rd_snap_tile_selftest PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_snt_env};ICO_RD_DATE_PATH=snapshot;ICO_RD_SNAP_TILE=1")
    add_test(NAME rd_snap_tile_sabotage COMMAND rd_snap_tile_test sabotage)
    set_tests_properties(rd_snap_tile_sabotage PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_snt_env};ICO_RD_DATE_PATH=snapshot;ICO_RD_SNAP_TILE=sabotage")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_snt ab ab_sabotage)
        set(_snt_sab "")
        if(_snt STREQUAL "ab_sabotage")
            set(_snt_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_snap_tile_${_snt}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/snap_tile.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/snap_tile_${_snt}"
                         ${_snt_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_snap_tile_ab.cmake")
        set_tests_properties(rd_snap_tile_${_snt} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_snt_env)
            set_tests_properties(rd_snap_tile_${_snt} PROPERTIES ENVIRONMENT "${_snt_env}")
        endif()
    endforeach()
endif()
