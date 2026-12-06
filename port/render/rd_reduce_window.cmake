# rd_reduce_window.cmake: the reduction drawn straight into the window's image (rd_reduce_window.c,
# rd_reduce_window.h; docs/port/RENDER_PERF_4.md "The reduction into the window"), included from
# rd_post_lean.cmake.
#
# rd_reduce_window_test (rd_reduce_window): the map of the image's pixel to the reduction's SCENE
# texel against the box blit's own interpolated, nearest read (every quarter turn, four picture
# sizes, whole and inset boxes, source crops, mirrored or not, whole offsets), and the present's
# rule against its model.  rd_reduce_window_sabotage: the turn read the wrong way round, which must
# be caught.
target_sources(ico_render PRIVATE rd_reduce_window.c)

add_executable(rd_reduce_window_test test/rd_reduce_window_test.c)
target_compile_options(rd_reduce_window_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_reduce_window_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_reduce_window_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_reduce_window_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_reduce_window COMMAND rd_reduce_window_test)
    add_test(NAME rd_reduce_window_sabotage COMMAND rd_reduce_window_test --sabotage)
endif()

# rd_reduce_window_ab (test/rd_reduce_window_ab.cmake): the fixtures of
# test/fixtures/lists/reduce_window.txt at the Pixel 4 XL's setting, upright and turned (the
# pre-rotated swapchain's twin, the present turned in one pass): ICO_RD_REDUCE_WINDOW=0 against the
# default, the presented picture byte for byte, one pass fewer where taken, the sabotage seen.  No
# device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/reduce_window_ab")
    add_test(NAME rd_reduce_window_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/reduce_window.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/reduce_window_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_reduce_window_ab.cmake")
    set_tests_properties(rd_reduce_window_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_reduce_window_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
