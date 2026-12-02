# rd_aa0_pairs.cmake: the softening's SCENE into AA0 with the area box's x axis fetched by
# bilinear pairs (rd_aa0_pairs.c, rd_aa0_pairs.h; sprite.hlsl sprite_above1x DF_A1X_PAIRS;
# docs/port/RENDER_PERF_2.md, "The softening's decimation by bilinear pairs"), included from
# rd_lamps.cmake after rd_mblur_local.cmake.
#
# rd_aa0_pairs_test (rd_aa0_pairs): the pairs on the CPU (the shader's path written out in C)
# against the box of test/above1x_ref.c: the box's bytes with the exact mean, within one level
# with a mean rounded down, up or to the nearest level, at the Pixel 4 XL's steps and a sweep;
# fewer fetches than loads, the counts printed.
# rd_aa0_pairs_ab (test/rd_aa0_pairs_ab.cmake): the fixtures of test/fixtures/lists/aa0_pairs.txt
# at the Pixel 4 XL's setting, ICO_RD_AA0_PAIRS=1 against =0: B's self-test passed and its pairs
# drawn (the path ran), A off with none drawn, the pictures within one level.  No device: SKIP.
target_sources(ico_render PRIVATE rd_aa0_pairs.c)

add_executable(rd_aa0_pairs_test test/rd_aa0_pairs_test.c test/above1x_ref.c)
target_compile_options(rd_aa0_pairs_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_aa0_pairs_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aa0_pairs_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aa0_pairs_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aa0_pairs COMMAND rd_aa0_pairs_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    add_test(NAME rd_aa0_pairs_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/aa0_pairs.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aa0_pairs_ab"
                     "-DPYTHON=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                     "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_aa0_pairs.h"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aa0_pairs_ab.cmake")
    set_tests_properties(rd_aa0_pairs_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    if(_dc_env)
        set_tests_properties(rd_aa0_pairs_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
