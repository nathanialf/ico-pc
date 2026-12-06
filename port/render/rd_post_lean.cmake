# rd_post_lean.cmake: the glow's paste and the motion blur by lean entries over their straight-line
# entries' inside, fx_paste_lean_ps and fx_mblur_lean_ps (rd_post_lean.c, rd_post_lean.h;
# port/shaders/post_lean.hlsl; docs/port/RENDER_PERF_2.md, "The paste's and the motion blur's lean
# entries"), included from rd_crack_work.cmake.
#
# rd_post_lean_test (rd_post_lean): the pure parts (CPU): the gate, the entries' float arithmetic
# against the integers it stands for over every value.  rd_post_lean_ab (test/rd_post_lean_ab.cmake):
# the fixtures of test/fixtures/lists/post_lean.txt with the entries on (ICO_RD_POST_LEAN=1) against
# off (=0) at the Pixel 4 XL's setting with and without the local read, Enhanced 2x and without
# dual-source blending, byte for byte, the path ran; rd_post_lean_sabotage: refused, none lean, the
# same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_post_lean.c)

add_executable(rd_post_lean_test test/rd_post_lean_test.c)
target_compile_options(rd_post_lean_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_post_lean_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_post_lean_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_post_lean_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_post_lean_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_post_lean_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_post_lean COMMAND rd_post_lean_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_pl ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/post_lean_${_pl}")
        set(_pl_sab "")
        if(_pl STREQUAL "sabotage")
            set(_pl_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_post_lean_${_pl}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/post_lean.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/post_lean_${_pl}"
                         ${_pl_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_post_lean_ab.cmake")
        set_tests_properties(rd_post_lean_${_pl} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_post_lean_${_pl} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()

include(rd_l0_price.cmake)
include(rd_try_rows.cmake)
include(rd_vtx_price.cmake) # VTXPRICE: the vertex and binning side priced
include(rd_fold_dead.cmake)
include(rd_reduce_window.cmake) # STRUCT: the reduction into the window
