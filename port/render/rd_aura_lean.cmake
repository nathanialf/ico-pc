# rd_aura_lean.cmake: the aura's paste drawn whole with fx_straight_aura_ps's inside by
# fx_aura_lean_ps, its texel's arithmetic in exact floats (rd_aura_lean.c, rd_aura_lean.h;
# port/shaders/post_lean.hlsl POST_LEAN=3; docs/port/RENDER_PERF_3.md, "The aura's paste in
# floats"), included from rd_post_lean.cmake.
#
# rd_aura_lean_test (rd_aura_lean): the CPU parts: every float step against the integers it stands
# for over every value, the switch, the slot, the module in the table.  rd_aura_lean_ab
# (test/rd_aura_lean_ab.cmake): fx-vu-3086 (an aura object drawn, the paste drawn whole) at the
# Pixel 4 XL's setting without the local read (the phone's), the entry on (ICO_RD_AURA_LEAN=1)
# against off (=0) and sabotage: the same passes, draws and bytes, the path ran on, the self-test
# refused under sabotage.  No device: SKIP.
target_sources(ico_render PRIVATE rd_aura_lean.c)

add_executable(rd_aura_lean_test test/rd_aura_lean_test.c)
target_compile_options(rd_aura_lean_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_aura_lean_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aura_lean_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_aura_lean_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aura_lean_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aura_lean COMMAND rd_aura_lean_test)
endif()

if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/aura_lean_ab")
    add_test(NAME rd_aura_lean_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aura_lean_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aura_lean_ab.cmake")
    set_tests_properties(rd_aura_lean_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_aura_lean_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
