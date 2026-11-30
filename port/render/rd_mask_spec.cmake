# rd_mask_spec.cmake: the glow's mask drawn by its own entry, fx_mask_ps (rd_mask_spec.c,
# rd_mask_spec.h; docs/port/RENDER_PERF.md, "The glow's mask by its own entry"), included from
# rd_lamps.cmake after rd_const_spec.cmake.  _dc_env is rd_date_cut.cmake's validation layer env.
#
# rd_mask_spec_test: the pure parts (CPU): the gate on the DrawCB's first word (the fixed and free
# flags, each held flag refused) and the key (each field that refuses it), the twin, the start-up
# set's twins of the alpha-alone keys, the draw's counting, the loss ladder's rung, the switch's
# words.
# rd_mask_spec_ab (test/rd_mask_spec_ab.cmake): the fixtures of test/fixtures/lists/mask_spec.txt
# with the glow's mask by fx_mask_ps (ICO_RD_MASK_SPEC=1) against fx_frame_ps
# (ICO_RD_MASK_SPEC=0) at the Pixel 4 XL's Enhanced window (the tile class's fakes: the fx plan
# on, the glow fold off) with and without dual-source blending: every PNG byte for byte, the same
# draws and passes, the self-test passed, every mask by it (the path ran); rd_mask_spec_sabotage
# the same settings with the self-test sabotaged (ICO_RD_MASK_SPEC=sabotage): refused, the same
# bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mask_spec.c)

add_executable(rd_mask_spec_test test/rd_mask_spec_test.c)
target_compile_options(rd_mask_spec_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_mask_spec_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_mask_spec_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_mask_spec COMMAND rd_mask_spec_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_ms ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mask_spec_${_ms}")
        set(_ms_sab "")
        if(_ms STREQUAL "sabotage")
            set(_ms_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mask_spec_${_ms}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mask_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mask_spec_${_ms}"
                         ${_ms_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mask_spec_ab.cmake")
        set_tests_properties(rd_mask_spec_${_ms} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_mask_spec_${_ms} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
