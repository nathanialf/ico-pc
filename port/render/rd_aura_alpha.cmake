# rd_aura_alpha.cmake: the aura's AURA_WORK into WORK0 by a fixed window of loads (rd_aura_alpha.c,
# rd_aura_alpha.h; port/shaders/aura_alpha.hlsl; docs/port/RENDER_PERF_2.md, "The aura's alpha into
# WORK0 at fixed taps"), included from rd_lamps.cmake after rd_glow_band.cmake.  _dc_env is
# rd_date_cut.cmake's validation layer env.
#
# rd_aura_alpha_test (rd_aura_alpha): fx_frame_ps's above-1x box on the sprite (two loops under
# CLAMP with a crop and TEX0 sizes, each row's rounding, MODULATE with TCC, FBA) against the fixed
# window's clamped weights, written out in C, at random steps, sample points, sizes and alphas, the
# phone's sprite texel by texel; the window holds the box; the gate and its refusals; the shader's
# tap lists and the window's placement.
# rd_aura_alpha_ab (test/rd_aura_alpha_ab.cmake): the fixtures of test/fixtures/lists/
# aura_alpha.txt (an aura object drawn into AURA_WORK) at the Pixel 4 XL's setting and at 2x,
# ICO_RD_AURA_ALPHA=1 against =0: B's self-test passed, at least one sprite by fx_aura_alpha_ps
# over the list and the settings, every target byte for byte, the same passes and draws;
# rd_aura_alpha_sabotage: ICO_RD_AURA_ALPHA=sabotage refused, none by the entry, A's bytes.
# No device: SKIP.
target_sources(ico_render PRIVATE rd_aura_alpha.c)

add_executable(rd_aura_alpha_test test/rd_aura_alpha_test.c)
target_compile_options(rd_aura_alpha_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(
    rd_aura_alpha_test
    PRIVATE "ICO_TEST_AURA_ALPHA_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/aura_alpha.hlsl\"")
target_include_directories(rd_aura_alpha_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aura_alpha_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aura_alpha_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aura_alpha COMMAND rd_aura_alpha_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_aal ab sabotage)
        set(_aal_sab "")
        if(_aal STREQUAL "sabotage")
            set(_aal_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aura_alpha_${_aal}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aura_alpha.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aura_alpha_${_aal}"
                         ${_aal_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aura_alpha_ab.cmake")
        set_tests_properties(rd_aura_alpha_${_aal} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_aura_alpha_${_aal} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
