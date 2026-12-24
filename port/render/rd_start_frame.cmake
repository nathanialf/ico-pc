# rd_start_frame.cmake: the start-up checks at the size play has (rd_fog_path.c
# rd__scene_checks_note; docs/port/RENDER_PERF_2.md, "The start-up checks' order").
# _dc_env is rd_date_cut.cmake's validation layer env.

# rd_start_frame_test (test/rd_start_frame_test.c; lavapipe): the renderer made at the game's
# first frame runs its checks at play's SCENE size, and the game's first latch then runs none
# again (rd_start_frame); made at 512 x 512, the same latch is a new SCENE size and runs the
# checks that depend on it (rd_start_frame_base: the test of the test).  The lines are matched
# by test/rd_start_frame.cmake.  No device: SKIP.
add_executable(rd_start_frame_test test/rd_start_frame_test.c)
target_compile_options(rd_start_frame_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_start_frame_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
target_link_libraries(rd_start_frame_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_start_frame_test)
endif()
if(ICO_RUN_TESTS)
    foreach(_sf play base)
        set(_sf_name rd_start_frame)
        if(_sf STREQUAL "base")
            set(_sf_name rd_start_frame_base)
        endif()
        add_test(NAME ${_sf_name}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_start_frame_test> -DMODE=${_sf}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_start_frame.cmake")
        set_tests_properties(${_sf_name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
        if(_dc_env)
            set_tests_properties(${_sf_name} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
