# rd_soft_fold.cmake: the screen softening's composite applied in the reduction, its own pass on
# SCENE not drawn (rd_soft_fold.c, rd_soft_fold.h; docs/port/RENDER_PERF.md, "The softening in the
# reduction"), included from rd_lamps.cmake after rd_soft_hw.cmake.
#
# rd_soft_fold_test: the pure parts and the plan (CPU, rd__init_record_only): the lerp against a
# model of the fixed-function blender (8-bit factor, one rounding) and the GS's floor, the start-up
# check's FIX pairs over every level, the composite's map against rd_post.c's corners worked by
# hand and against the snapped sprite's line at the phones' scales, the gate's levels and mean, the plan on recorded frames (both composites, AA0 alone, none,
# a menu between, a clear after, FIX above 0x80, scale 1, a keep frame), the switch's words.
# rd_soft_fold_ab (test/rd_soft_fold_ab.cmake): the fixtures of test/fixtures/lists/soft_fold.txt
# with the fold (ICO_RD_SOFT_FOLD=1) against without (=0) at the Pixel 4 XL's Enhanced window, the
# same without dual-source blending, Original 1x and Enhanced 2x: the start-up check passed, the
# softenings the fixture declares applied in the reduction at the Pixel 4 XL's setting with fewer
# passes and draws, every target within the gate (png_level_diff.py: RD_SOFT_FOLD_TINT_LEVELS),
# byte for byte where nothing was folded (Original, 2x: each refusal's reason counted);
# rd_soft_fold_sabotage: the Pixel 4 XL's setting with and without dual-source blending, the
# start-up check sabotaged (ICO_RD_SOFT_FOLD=sabotage): refused, every target byte for byte;
# rd_soft_fold_drift: twelve replays of each fixture with its motion blur (DISPLAY its history)
# at the Pixel 4 XL's setting, the fold against without: DISPLAY and PRESENT within
# RD_SOFT_FOLD_DRIFT_LEVELS; rd_soft_fold_gl: rd_soft_fold_ab's rules at the Pixel 4 XL's resolution
# on OpenGL (llvmpipe: the AA targets at t2 and t3 sampled through s1).  No device: SKIP.
target_sources(ico_render PRIVATE rd_soft_fold.c)

add_executable(rd_soft_fold_test test/rd_soft_fold_test.c)
target_compile_options(rd_soft_fold_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_soft_fold_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_SOURCE_DIR}/port/shaders"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_soft_fold_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_soft_fold COMMAND rd_soft_fold_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_sf ab sabotage drift)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/soft_fold_${_sf}")
        add_test(NAME rd_soft_fold_${_sf}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/soft_fold.txt"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/soft_fold_${_sf}" -DMODE=${_sf}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_soft_fold_ab.cmake")
        set_tests_properties(rd_soft_fold_${_sf} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_soft_fold_${_sf} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    # rd_soft_fold_gl: rd_soft_fold_ab's rules at the Pixel 4 XL's resolution on OpenGL (llvmpipe)
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gl/soft_fold_ab")
        add_test(NAME rd_soft_fold_gl
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/soft_fold.txt"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gl/soft_fold_ab" -DMODE=gl
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_soft_fold_ab.cmake")
        set_tests_properties(rd_soft_fold_gl PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
    endif()
endif()
