# rd_fx_blend.cmake: a staticBlur sprite that blends over its destination read from the snapshot
# (the aura's paste drawn whole, its AURA_WORK into WORK0, the glow's blended WORK sprites) drawn by
# its own entry, fx_blend_ps (rd_fx_blend.c, rd_fx_blend.h; docs/port/RENDER_PERF.md, "Blended
# sprites by their own entry"), included from rd_lamps.cmake after rd_fx_plain.cmake.  _dc_env is
# rd_date_cut.cmake's validation layer env.
#
# rd_fx_blend_test: the pure parts (CPU).  rd_fx_blend_ab (test/rd_fx_blend_ab.cmake): the
# fixtures of test/fixtures/lists/fx_blend.txt (frames with an aura object, and the aura's frames
# with its paste drawn whole) with those sprites by fx_blend_ps (ICO_RD_FX_BLEND=1) against
# fx_sprite_ps (=0) at the Pixel 4 XL's window, Original 1x, Enhanced 2x and without dual-source
# blending: every PNG byte for byte, the same draws and passes, the path ran; rd_fx_blend_sabotage:
# refused, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_fx_blend.c)

add_executable(rd_fx_blend_test test/rd_fx_blend_test.c)
target_compile_options(rd_fx_blend_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fx_blend_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_fx_blend_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_fx_blend COMMAND rd_fx_blend_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_xb ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fx_blend_${_xb}")
        set(_xb_sab "")
        if(_xb STREQUAL "sabotage")
            set(_xb_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_fx_blend_${_xb}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fx_blend.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fx_blend_${_xb}"
                         ${_xb_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fx_blend_ab.cmake")
        set_tests_properties(rd_fx_blend_${_xb} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_fx_blend_${_xb} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
