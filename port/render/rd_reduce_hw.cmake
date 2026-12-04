# rd_reduce_hw.cmake: the reduction above 1x drawn by its own entry, sprite_reduce_ps
# (rd_reduce_hw.c, rd_reduce_hw.h; docs/port/RENDER_PERF.md, "The reduction above 1x by its own
# entry"), included from rd_lamps.cmake after rd_reduce_spec.cmake (port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).  _dc_env is rd_date_cut.cmake's validation layer
# env.
target_sources(ico_render PRIVATE rd_reduce_hw.c)

# rd_reduce_hw_test: the pure parts (CPU): the key's form and every field that refuses it, the
# held flags, the twin, the start-up set's twins, the note and the turn outside and inside the
# window, the loss ladder's rung, the switch's words
add_executable(rd_reduce_hw_test test/rd_reduce_hw_test.c)
target_compile_options(rd_reduce_hw_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_reduce_hw_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_reduce_hw_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_reduce_hw COMMAND rd_reduce_hw_test)
endif()

# rd_reduce_hw_ab (test/rd_reduce_hw_ab.cmake): the fixtures of test/fixtures/lists/reduce_hw.txt
# with the reduction above 1x by sprite_reduce_ps (ICO_RD_REDUCE_HW=1) against sprite_ps
# (ICO_RD_REDUCE_HW=0) at the PowerVR phone's setting (Enhanced, 2364x1080, full height, Full
# pixel) and at Enhanced 2x and 3x 4:3: every PNG byte for byte, the same draws and passes, the
# self-test passed, every reduction above 1x drawn by it (the path ran);
# rd_reduce_hw_sabotage the phone's setting with the self-test sabotaged
# (ICO_RD_REDUCE_HW=sabotage): refused, the same bytes.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_rh ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/reduce_hw_${_rh}")
        set(_rh_sab "")
        if(_rh STREQUAL "sabotage")
            set(_rh_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_reduce_hw_${_rh}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/reduce_hw.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/reduce_hw_${_rh}"
                         ${_rh_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_reduce_hw_ab.cmake")
        set_tests_properties(rd_reduce_hw_${_rh} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_reduce_hw_${_rh} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()

# rd_png_diff: three pictures of a frame compared (a reference, a change, the frame without the
# work), a host tool kept for an A/B of a crack fill's form (its first reader, the crack fill
# inside the reduction, was removed: docs/port/RENDER_PERF_2.md)
add_executable(rd_png_diff tools/rd_png_diff.c)
target_compile_options(rd_png_diff PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_png_diff PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_png_diff)
endif()
