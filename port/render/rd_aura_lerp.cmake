# rd_aura_lerp.cmake: the aura's moved paste by its own entry, fx_aura_lerp_ps (rd_aura_lerp.c,
# rd_aura_lerp_why.c, rd_aura_lerp.h; port/shaders/aura_lerp.hlsl; docs/port/RENDER_PERF.md, "The
# aura's moved paste by its own entry"), included from rd_lamps.cmake after rd_aura_alpha.cmake.
# _dc_env is rd_date_cut.cmake's validation layer env.
#
# rd_aura_lerp_test (rd_aura_lerp): fx_frame_ps's path for the moved paste (the coverage, U and V,
# fx_axis under CLAMP or REPEAT with a crop and TEX0 sizes, the GS bilinear, the texture function,
# fx_sprite_out's As factor) against the entry's (fx_axis's two clamps as one), written out in C,
# texel by texel at the Pixel 4 XL's sprite and at random sizes, scales, UVs, colours and
# sources: the same output wherever the gate takes the sprite; the gate's refusals each counted,
# and each refused form shown to differ somewhere (so the gate is needed); the shader's
# statements.
# rd_aura_lerp_ab (test/rd_aura_lerp_ab.cmake): the fixtures of test/fixtures/lists/aura_move.txt
# at the Pixel 4 XL's setting without the local read, the move on, ICO_RD_AURA_LERP=1 against =0:
# B's self-test passed, at least one moved paste by fx_aura_lerp_ps over the list, every target
# byte for byte, the same passes and draws; rd_aura_lerp_sabotage: ICO_RD_AURA_LERP=sabotage
# refused, none by the entry, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_aura_lerp.c rd_aura_lerp_why.c)

add_executable(rd_aura_lerp_test test/rd_aura_lerp_test.c)
target_compile_options(rd_aura_lerp_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(
    rd_aura_lerp_test
    PRIVATE "ICO_TEST_AURA_LERP_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/aura_lerp.hlsl\"")
target_include_directories(rd_aura_lerp_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aura_lerp_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aura_lerp_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aura_lerp COMMAND rd_aura_lerp_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_alp ab sabotage)
        set(_alp_sab "")
        if(_alp STREQUAL "sabotage")
            set(_alp_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aura_lerp_${_alp}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aura_move.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aura_lerp_${_alp}"
                         ${_alp_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aura_lerp_ab.cmake")
        set_tests_properties(rd_aura_lerp_${_alp} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_aura_lerp_${_alp} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
