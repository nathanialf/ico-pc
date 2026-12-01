# rd_menu_lean.cmake: the pause menu's textured screen draws by straight-line entries of their own
# (rd_menu_lean.c, rd_menu_lean.h; port/shaders/menu_lean.hlsl; docs/port/RENDER_PERF_2.md, "The
# pause menu's draws by their own entries"), included from rd_lamps.cmake after rd_aura_rows.cmake.
#
# rd_menu_lean_test (rd_menu_lean): the gate on the paused frame's forms (an RGBA32 image by
# sprite_ps, a sheet's strip at scale 2 to 4 by font_sheet_ps, dual-source and the two-pass passes)
# and its refusals with their reasons; the names and slots; menu_lean.hlsl's entries take
# font_sheet_ps's sheet_scaled and hold no loop or discard.
# rd_menu_lean_ab (test/rd_menu_lean_ab.cmake): the fixtures of test/fixtures/lists/menu_lean.txt
# at the Pixel 4 XL's setting, ICO_RD_MENU_LEAN=1 against =0: B's self-test passed, at least one
# draw by menu_tex_ps and one by a menu_sheet entry over the list, every target byte for byte;
# rd_menu_lean_sabotage: ICO_RD_MENU_LEAN=sabotage refused, none by the entries, A's bytes.  No
# device: SKIP.
target_sources(ico_render PRIVATE rd_menu_lean.c)

add_executable(rd_menu_lean_test test/rd_menu_lean_test.c)
target_compile_options(rd_menu_lean_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(
    rd_menu_lean_test
    PRIVATE "ICO_TEST_MENU_LEAN_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/menu_lean.hlsl\"")
target_include_directories(rd_menu_lean_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_CURRENT_SOURCE_DIR}/test"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_menu_lean_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_menu_lean_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_menu_lean COMMAND rd_menu_lean_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_mlr ab sabotage)
        set(_mlr_sab "")
        if(_mlr STREQUAL "sabotage")
            set(_mlr_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_menu_lean_${_mlr}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/menu_lean.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/menu_lean_${_mlr}"
                         ${_mlr_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_menu_lean_ab.cmake")
        set_tests_properties(rd_menu_lean_${_mlr} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_menu_lean_${_mlr} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
