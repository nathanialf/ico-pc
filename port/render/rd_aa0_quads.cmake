# rd_aa0_quads.cmake: the softening's SCENE into AA0 with the area box's whole-weight 2 x 2 blocks
# fetched by one bilinear tap each (rd_aa0_quads.c, rd_aa0_quads.h; sprite.hlsl sprite_a1x_quads,
# sprite_a1x_ps alone; docs/port/RENDER_PERF_2.md, "The softening's decimation by bilinear quads"),
# included from rd_lamps.cmake after rd_mblur_forms.cmake.
#
# rd_aa0_quads_test (rd_aa0_quads): the quads on the CPU (the shader's path written out in C)
# against the box of test/above1x_ref.c: within one level with the filter's mean exact, floored,
# ceiled, rounded and each axis truncated or rounded, at the Pixel 4 XL's steps and a sweep, on
# random images and single-texel stripes; under half the box's loads, the counts printed; the
# shader's word.
# rd_aa0_quads_ab (test/rd_aa0_quads_ab.cmake): the fixtures of test/fixtures/lists/aa0_quads.txt
# at the Pixel 4 XL's setting, ICO_RD_AA0_QUADS=1 against =0: B's self-test passed and its quads
# drawn (the path ran), A off with none drawn, the pictures within one level;
# rd_aa0_quads_sabotage: ICO_RD_AA0_QUADS=sabotage refused, none drawn, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_aa0_quads.c)

add_executable(rd_aa0_quads_test test/rd_aa0_quads_test.c test/above1x_ref.c)
target_compile_options(rd_aa0_quads_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(rd_aa0_quads_test
                           PRIVATE "ICO_TEST_SPRITE_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/sprite.hlsl\"")
target_include_directories(rd_aa0_quads_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aa0_quads_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aa0_quads_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aa0_quads COMMAND rd_aa0_quads_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_aq ab sabotage)
        set(_aq_sab "")
        if(_aq STREQUAL "sabotage")
            set(_aq_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aa0_quads_${_aq}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aa0_quads.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aa0_quads_${_aq}"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                         "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_aa0_quads.h"
                         ${_aq_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aa0_quads_ab.cmake")
        set_tests_properties(rd_aa0_quads_${_aq} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_aa0_quads_${_aq} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
