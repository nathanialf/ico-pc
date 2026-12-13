# rd_depth_alone.cmake: SCENE's depth copied without its stencil (rd_depth_alone.c,
# rd_depth_alone.h; port/rhi/rhi.h RHI_TEX_DEPTH_ALONE; docs/port/WORK_BUFFERS.md, "The depth
# copied without its stencil"), included from rd_lamps.cmake after rd_vu_pm.cmake.
#
# rd_depth_alone_test (rd_depth_alone): the gate, ICO_RD_DEPTH_ALONE's words, a copy picked
# without a device (both aspects, counted), the --stats words.
# rd_depth_alone_ab (test/rd_depth_alone_ab.cmake): the fixtures of
# test/fixtures/lists/depth_alone.txt at the Pixel 4 XL's setting (the fog's copy at the pass
# after the shadow window) and desk2x (the fog's copy path), ICO_RD_DEPTH_ALONE=1 against =0: B's
# self-test passed, at least one copy without its stencil over the list, every target byte for
# byte; rd_depth_alone_sabotage (the list's first fixture alone): ICO_RD_DEPTH_ALONE=sabotage
# refused, none without the stencil, A's bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_depth_alone.c)

add_executable(rd_depth_alone_test test/rd_depth_alone_test.c)
target_compile_options(rd_depth_alone_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_depth_alone_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_depth_alone_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_depth_alone_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_depth_alone COMMAND rd_depth_alone_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_dal ab sabotage)
        set(_dal_sab "")
        if(_dal STREQUAL "sabotage")
            set(_dal_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_depth_alone_${_dal}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/depth_alone.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/depth_alone_${_dal}"
                         ${_dal_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_depth_alone_ab.cmake")
        set_tests_properties(rd_depth_alone_${_dal} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_depth_alone_${_dal} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
