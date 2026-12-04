# rd_reduce_hw.cmake: the reduction above 1x drawn by its own entry, sprite_reduce_ps
# (rd_reduce_hw.c, rd_reduce_hw.h; docs/port/RENDER_PERF.md, "The reduction above 1x by its own
# entry"), included from rd_lamps.cmake after rd_reduce_spec.cmake (port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).  _dc_env is rd_date_cut.cmake's validation layer
# env.
target_sources(ico_render PRIVATE rd_reduce_hw.c rd_crack_reduce.c)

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

# rd_crack_reduce_test: the crack fill inside the reduction (rd_crack_reduce.c), CPU: the switch's
# words, the classes of the commands after the fill's place, crack_at in C, and the host A/B on
# frames built in the test (today's fill, the new one and none; softening, motion blur, 1x, a
# reduction not 1:1, a translucent draw and a 2D sprite over the cracks)
add_executable(rd_crack_reduce_test test/rd_crack_reduce_test.c)
target_compile_options(rd_crack_reduce_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_crack_reduce_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_crack_reduce_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_crack_reduce_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_crack_reduce_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_crack_reduce COMMAND rd_crack_reduce_test)
endif()

# rd_png_diff: three pictures of a frame compared (today's fill, the new one, none), the A/B's
# reader (a host tool)
add_executable(rd_png_diff tools/rd_png_diff.c)
target_compile_options(rd_png_diff PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_png_diff PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_png_diff)
endif()

# rd_crack_reduce_ab (test/rd_crack_reduce_ab.cmake): the fixtures of
# test/fixtures/lists/crack_reduce.txt with the fill inside the reduction against today's fill
# and none at the phone's setting, 3x and 2x: no crack pixel left, nothing changed where
# today's fill changed nothing, a refused frame today's bytes, the path ran;
# rd_crack_reduce_sabotage the phone's setting with the self-test sabotaged: refused, today's
# bytes.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_cr ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/crack_reduce_${_cr}")
        set(_cr_sab "")
        if(_cr STREQUAL "sabotage")
            set(_cr_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_crack_reduce_${_cr}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DDIFF=$<TARGET_FILE:rd_png_diff>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/crack_reduce.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/crack_reduce_${_cr}"
                         ${_cr_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_crack_reduce_ab.cmake")
        set_tests_properties(rd_crack_reduce_${_cr} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_crack_reduce_${_cr} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
