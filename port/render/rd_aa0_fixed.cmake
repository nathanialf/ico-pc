# rd_aa0_fixed.cmake: the softening's SCENE into AA0 by the area box's taps loaded at fixed
# offsets over a window of a fixed size (rd_aa0_fixed.c, rd_aa0_fixed.h; sprite.hlsl ICO_A1X_FORM
# A1XF_FIXED, its entries at the phone's steps, rd_a1x_form.c; docs/port/RENDER_PERF_2.md, "The softening's decimation at
# fixed taps"), included from rd_lamps.cmake after rd_aa0_quads.cmake.
#
# rd_aa0_fixed_test (rd_aa0_fixed): each fixed-taps entry on the CPU (the shader's path written out
# in C) against the box of test/above1x_ref.c: the window holds the box at its steps; every texel
# the box's bytes, inside the image and at its edges (clamped); the offsets inside -8 .. 7; the
# shader's row lists.
# rd_aa0_fixed_ab (test/rd_aa0_fixed_ab.cmake): the fixtures of test/fixtures/lists/aa0_fixed.txt
# at the Pixel 4 XL's setting, ICO_RD_AA0_FIXED=1 against =0 (the pairs and quads off in both):
# B's self-test passed (it draws each entry on the device), the pictures byte for byte;
# rd_aa0_fixed_sabotage: ICO_RD_AA0_FIXED=sabotage refused, none drawn, A's bytes.  No device:
# SKIP.
target_sources(ico_render PRIVATE rd_aa0_fixed.c)

add_executable(rd_aa0_fixed_test test/rd_aa0_fixed_test.c test/above1x_ref.c)
target_compile_options(rd_aa0_fixed_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(rd_aa0_fixed_test
                           PRIVATE "ICO_TEST_SPRITE_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/sprite.hlsl\"")
target_include_directories(rd_aa0_fixed_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aa0_fixed_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aa0_fixed_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aa0_fixed COMMAND rd_aa0_fixed_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_af ab sabotage)
        set(_af_sab "")
        if(_af STREQUAL "sabotage")
            set(_af_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aa0_fixed_${_af}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aa0_fixed.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aa0_fixed_${_af}"
                         ${_af_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aa0_fixed_ab.cmake")
        set_tests_properties(rd_aa0_fixed_${_af} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_aa0_fixed_${_af} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
