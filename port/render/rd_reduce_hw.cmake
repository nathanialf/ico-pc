# rd_reduce_hw.cmake: the reduction above 1x drawn by its own entry, sprite_reduce_ps
# (rd_reduce_hw.c, rd_reduce_hw.h; docs/port/RENDER_PERF.md, "The reduction above 1x by its own
# entry"), included from rd_lamps.cmake after rd_reduce_spec.cmake (port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).  _dc_env is rd_date_cut.cmake's validation layer
# env.
target_sources(ico_render PRIVATE rd_reduce_hw.c)
# rd_reduce_float.c: the reduction's draw at one SCENE texel a pixel in float (rd_reduce_float.h;
# port/shaders/reduce_float.hlsl), its turn after rd_reduce_hw.c's
target_sources(ico_render PRIVATE rd_reduce_float.c)
# rd_fold_float.c: the present fold's read of SCENE with g in float (rd_fold_float.h;
# port/shaders/blit_straight.hlsl blit_fold_float_ps), made and tested with rd_reduce_float.c
target_sources(ico_render PRIVATE rd_fold_float.c)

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

# rd_reduce_float_test: the reduction's texel function in float (reduce_float.hlsli) mirrored in C
# float against the uint form (gs_math.hlsli): one fold step exhaustive (every cs, cd, k 0..128,
# both roundings), MODULATE exhaustive, the steps' factors against gs_fold_applies, 2^20 drawn
# chains with the edges, the body's choice (the identity's copy) and the switch's words;
# rd_reduce_float_sabotage: the float step's floor made a rounding, which it must catch
add_executable(rd_reduce_float_test test/rd_reduce_float_test.c)
target_compile_options(rd_reduce_float_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_reduce_float_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_reduce_float_test PRIVATE ico_render m)
if(ICO_RUN_TESTS)
    add_test(NAME rd_reduce_float COMMAND rd_reduce_float_test)
    add_test(NAME rd_reduce_float_sabotage COMMAND rd_reduce_float_test --sabotage)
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
# rd_reduce_float_ab (test/rd_reduce_float_ab.cmake): the fixtures of
# test/fixtures/lists/reduce_float.txt (three of reduce_hw.txt's) at the Pixel 4 XL's
# Enhanced window with the reduction's draw by its float bodies (ICO_RD_REDUCE_FLOAT=1) against
# today's entry (=0), the picture byte for byte, the self-test passed, a body named (the path ran);
# rd_reduce_float_ab_sabotage: every taken draw by the copy, a picture must differ.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_rf ab ab_sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/reduce_float_${_rf}")
        set(_rf_sab "")
        if(_rf STREQUAL "ab_sabotage")
            set(_rf_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_reduce_float_${_rf}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/reduce_float.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/reduce_float_${_rf}"
                         ${_rf_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_reduce_float_ab.cmake")
        set_tests_properties(rd_reduce_float_${_rf} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_reduce_float_${_rf} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
