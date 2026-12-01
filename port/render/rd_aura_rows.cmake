# rd_aura_rows.cmake: the aura's SCENE into ROWBOX by a fixed window of loads (rd_aura_rows.c,
# rd_aura_rows.h; port/shaders/aura_rows.hlsl; docs/port/RENDER_PERF_2.md, "The aura's rows at
# fixed taps"), included from rd_lamps.cmake after rd_aa0_rows.cmake.
#
# rd_aura_rows_test (rd_aura_rows): the rows on the CPU (fx_aura_rows_ps's loop under CLAMP with a
# crop and the fixed window's clamped weights, written out in C) at random steps, sample points and
# widths, the phone's play column by column; the windows hold the box; the gate and its refusals;
# the shader's tap lists.
# rd_aura_rows_ab (test/rd_aura_rows_ab.cmake): the fixtures of test/fixtures/lists/aura_rows.txt at
# the Pixel 4 XL's setting and the PowerVR phone's Auto, ICO_RD_AURA_ROWS=1 against =0 (the aura
# box on in both): B's self-test passed, at least one rows pass at fixed taps over the list, every
# target byte for byte; rd_aura_rows_sabotage: ICO_RD_AURA_ROWS=sabotage refused, none at fixed
# taps, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_aura_rows.c)

add_executable(rd_aura_rows_test test/rd_aura_rows_test.c)
target_compile_options(rd_aura_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(
    rd_aura_rows_test
    PRIVATE "ICO_TEST_AURA_ROWS_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/aura_rows.hlsl\"")
target_include_directories(rd_aura_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aura_rows_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aura_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aura_rows COMMAND rd_aura_rows_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_afr ab sabotage)
        set(_afr_sab "")
        if(_afr STREQUAL "sabotage")
            set(_afr_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aura_rows_${_afr}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aura_rows.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aura_rows_${_afr}"
                         ${_afr_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aura_rows_ab.cmake")
        set_tests_properties(rd_aura_rows_${_afr} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_aura_rows_${_afr} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
