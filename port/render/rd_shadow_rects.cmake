# rd_shadow_rects.cmake: the shadow count and composites over the volumes' rectangles
# (rd_shadow_rects.c, rd_shadow_rects.h; docs/port/WORK_BUFFERS.md "The shadows over the volumes'
# rectangles"), included from rd_shadow_tile.cmake (its self-test draws the shadow tiles' frame).
#
# rd_shadow_rects (rd_shadow_rects_test cpu): ICO_RD_SHADOW_RECTS's words, the bands over 600
# random grids (at most RD_SRECT_MAX, every mark inside one, disjoint) and their texels at four
# scales (disjoint, every texel whose centre lies in a band drawn), the per-copy map against
# rd_sb_map_axis over 20000 maps.  No device.
# rd_shadow_rects_selftest (frames, ICO_RD_SHADOW_RECTS=1, ICO_RD_DATE_PATH=snapshot) and
# rd_shadow_rects_selftest_stencil (the same on DATE's stencil path where the device has it): the
# start-up self-test passed, then the shadow tiles' three frames with the B-spline composites off
# and on, SCENE byte for byte with the rectangles off and on, the two casters' count and composite
# over rectangles of fewer texels than their box; no validation error.  rd_shadow_rects_sabotage
# (ICO_RD_SHADOW_RECTS=sabotage): the self-test refused.  77 (SKIP) without a Vulkan device.
# rd_shadow_rects_ab (test/rd_shadow_rects_ab.cmake): the fixtures of
# test/fixtures/lists/shadow_rects.txt at the Pixel 4 XL's setting with DATE by the snapshot,
# ICO_RD_SHADOW_RECTS=0 against =1: every target byte for byte, the same passes, at least one count
# and one composite over rectangles over the list; rd_shadow_rects_ab_sabotage: =sabotage
# refused, none over rectangles, A's bytes.
# rd_shadow_cells (rd_shadow_cells_test cpu): ICO_RD_SHADOW_CELLS's words, the cells' edges over
# 20000 random areas and grids (no gap, no overlap) and the collapse arithmetic by the levels' mask
# over 1200 random levels and sprites (the exact rule's live cells kept; every bilinear tap of a
# collapsed cell's pixels, half a texel either way, reads alpha 0).  No device.  rd_shadow_cells_selftest (frames, ICO_RD_SHADOW_CELLS=1,
# ICO_RD_DATE_PATH=snapshot): the start-up self-test passed (exact, or within 1 level with no pixel
# changed outside the live cells) and its cover counted the collapsed cells; no validation error.
# rd_shadow_cells_sabotage (=sabotage): the self-test refused.  77 (SKIP) without a Vulkan device.
# rd_shadow_cells_ab (test/rd_shadow_cells_ab.cmake): the fixture of
# test/fixtures/lists/shadow_cells.txt at 1600x1440 with DATE by the snapshot and the start-up
# self-tests run,
# ICO_RD_SHADOW_CELLS=0 against =1: every target within 1 level (png_level_diff.py), A's passes
# plus the mask passes, at least one composite over cells over the list; rd_shadow_cells_ab_sabotage: =sabotage
# refused, none over cells, A's bytes.
target_sources(ico_render PRIVATE rd_shadow_rects.c rd_shadow_cells.c)

set(_srect_env "")
set(_srect_vvl "${ICO_DEPS_DIR}/vulkan-validation")
if(NOT WIN32 AND EXISTS "${_srect_vvl}/VkLayer_khronos_validation.json")
    set(_srect_env "VK_ADD_LAYER_PATH=${_srect_vvl}" "VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true"
                   "VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true"
                   "ICO_VK_VALIDATION=1")
endif()
if(ICO_SANITIZE MATCHES "address")
    list(APPEND _srect_env "ASAN_OPTIONS=detect_leaks=0")
endif()

add_executable(rd_shadow_rects_test test/rd_shadow_rects_test.c)
target_compile_options(rd_shadow_rects_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_shadow_rects_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_shadow_rects_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_shadow_rects_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_shadow_rects COMMAND rd_shadow_rects_test cpu)
    add_test(NAME rd_shadow_rects_selftest COMMAND rd_shadow_rects_test frames)
    set_tests_properties(rd_shadow_rects_selftest PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_srect_env};ICO_RD_DATE_PATH=snapshot;ICO_RD_SHADOW_RECTS=1")
    add_test(NAME rd_shadow_rects_selftest_stencil COMMAND rd_shadow_rects_test frames)
    set_tests_properties(rd_shadow_rects_selftest_stencil PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_srect_env};ICO_RD_DATE_PATH=stencil;ICO_RD_SHADOW_RECTS=1")
    add_test(NAME rd_shadow_rects_sabotage COMMAND rd_shadow_rects_test sabotage)
    set_tests_properties(rd_shadow_rects_sabotage PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_srect_env};ICO_RD_DATE_PATH=snapshot;ICO_RD_SHADOW_RECTS=sabotage")
endif()

add_executable(rd_shadow_cells_test test/rd_shadow_cells_test.c)
target_compile_options(rd_shadow_cells_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_shadow_cells_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_shadow_cells_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_shadow_cells_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_shadow_cells COMMAND rd_shadow_cells_test cpu)
    add_test(NAME rd_shadow_cells_selftest COMMAND rd_shadow_cells_test frames)
    set_tests_properties(rd_shadow_cells_selftest PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_srect_env};ICO_RD_DATE_PATH=snapshot;ICO_RD_SHADOW_CELLS=1")
    add_test(NAME rd_shadow_cells_sabotage COMMAND rd_shadow_cells_test sabotage)
    set_tests_properties(rd_shadow_cells_sabotage PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                         "${_srect_env};ICO_RD_DATE_PATH=snapshot;ICO_RD_SHADOW_CELLS=sabotage")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_srect ab ab_sabotage)
        set(_srect_sab "")
        if(_srect STREQUAL "ab_sabotage")
            set(_srect_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_shadow_rects_${_srect}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/shadow_rects.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/shadow_rects_${_srect}"
                         ${_srect_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_rects_ab.cmake")
        set_tests_properties(rd_shadow_rects_${_srect} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_srect_env)
            set_tests_properties(rd_shadow_rects_${_srect} PROPERTIES ENVIRONMENT "${_srect_env}")
        endif()
        add_test(NAME rd_shadow_cells_${_srect}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/shadow_cells.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/shadow_cells_${_srect}"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py" ${_srect_sab}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_cells_ab.cmake")
        set_tests_properties(rd_shadow_cells_${_srect} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_srect_env)
            set_tests_properties(rd_shadow_cells_${_srect} PROPERTIES ENVIRONMENT "${_srect_env}")
        endif()
    endforeach()
endif()
