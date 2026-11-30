# rd_const_spec.cmake: the constant fold's alpha alone drawn by its own entry, fx_const_ps
# (rd_const_spec.c, rd_const_spec.h; docs/port/RENDER_PERF.md, "The constant fold by its own
# entry"), included from rd_lamps.cmake after rd_reduce_spec.cmake (port/render/CMakeLists.txt
# is near the 256 KiB cap, tools/check_no_rom.sh).  _dc_env is rd_date_cut.cmake's validation
# layer env.
target_sources(ico_render PRIVATE rd_const_spec.c)
# the shadow composites' alpha passes not drawn (rd_alpha_drop.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_alpha_drop.cmake")
# the fog in one pass on a GPU without the local read (rd_fog_one.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_fog_one.cmake")

# rd_const_spec_test: the pure parts (CPU): the flags fx_const_ps holds clear, the gate on the
# sprite's DrawCB and key (each held word refused with its reason, the free words any value),
# the start-up set's alpha-alone keys and their twins, the draw's counting, the loss ladder's
# rung, the switch's words
add_executable(rd_const_spec_test test/rd_const_spec_test.c)
target_compile_options(rd_const_spec_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_const_spec_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_const_spec_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_const_spec COMMAND rd_const_spec_test)
endif()

# rd_const_spec_ab (test/rd_const_spec_ab.cmake): the fixtures of
# test/fixtures/lists/const_spec.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails) with the alpha alone by
# fx_const_ps (ICO_RD_CONST_SPEC=1) against fx_sprite_ps (ICO_RD_CONST_SPEC=0) at the Mali-G52's
# setting (Original 1x, half height, the aura's paste split by the band's snapshot) and the
# PowerVR phone's (the split by the local read): every PNG byte for byte, the same draws and
# passes, the self-test passed, every alpha alone drawn by it (the path ran);
# rd_const_spec_sabotage both settings with the self-test sabotaged (ICO_RD_CONST_SPEC=sabotage):
# refused, the same bytes.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_cs ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/const_spec_${_cs}")
        set(_cs_sab "")
        if(_cs STREQUAL "sabotage")
            set(_cs_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_const_spec_${_cs}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/const_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/const_spec_${_cs}"
                         ${_cs_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_const_spec_ab.cmake")
        set_tests_properties(rd_const_spec_${_cs} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_const_spec_${_cs} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
