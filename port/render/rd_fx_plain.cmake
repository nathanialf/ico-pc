# rd_fx_plain.cmake: a staticBlur sprite without a blend or a destination read (the glow's WORK2
# into WORK0 above 1x) drawn by its own entry, fx_plain_ps (rd_fx_plain.c, rd_fx_plain.h;
# docs/port/RENDER_PERF.md, "Sprites without a blend by their own entry"), included from
# rd_lamps.cmake after rd_mask_spec.cmake.  _dc_env is rd_date_cut.cmake's validation layer env.
#
# rd_fx_plain_test: the pure parts (CPU).  rd_fx_plain_ab (test/rd_fx_plain_ab.cmake): the
# fixtures of test/fixtures/lists/fx_plain.txt (the glow's and the aura's frames) with those
# sprites by fx_plain_ps (ICO_RD_FX_PLAIN=1) against fx_sprite_ps (=0) at the Pixel 4 XL's window,
# Original 1x, Enhanced 2x and without dual-source blending: every PNG byte for byte, the same
# draws and passes, the path ran; rd_fx_plain_sabotage: refused, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_fx_plain.c)

add_executable(rd_fx_plain_test test/rd_fx_plain_test.c)
target_compile_options(rd_fx_plain_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fx_plain_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_fx_plain_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_fx_plain COMMAND rd_fx_plain_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_xp ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fx_plain_${_xp}")
        set(_xp_sab "")
        if(_xp STREQUAL "sabotage")
            set(_xp_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_fx_plain_${_xp}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fx_plain.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fx_plain_${_xp}"
                         ${_xp_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fx_plain_ab.cmake")
        set_tests_properties(rd_fx_plain_${_xp} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_fx_plain_${_xp} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
