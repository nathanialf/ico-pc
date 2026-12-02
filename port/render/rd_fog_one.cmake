# rd_fog_one.cmake: the fog in one pass on a GPU without the local read (rd_fog_one.c,
# rd_fog_one.h; the tile-based order in rd_fog_path.c; docs/port/RENDER_PERF.md, "The fog in one
# pass"), included from rd_const_spec.cmake (port/render/CMakeLists.txt is near the 256 KiB cap,
# tools/check_no_rom.sh).  _dc_env is rd_date_cut.cmake's validation layer env.
target_sources(ico_render PRIVATE rd_fog_one.c)

# rd_fog_one_test: the pure parts (CPU): the tile-based order's switch and its loss rung, the
# switches' words, the fill's gate in its order, fog_crack_ps's twin of a fog key, the start-up
# set's twins with and without the module, a fog kept out before the self-test (counted), the
# DrawCB words
add_executable(rd_fog_one_test test/rd_fog_one_test.c)
target_compile_options(rd_fog_one_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fog_one_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_fog_one_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_fog_one COMMAND rd_fog_one_test)
endif()

# rd_fog_one_ab and rd_fog_one_sabotage (test/rd_fog_one_ab.cmake): the fixtures of
# test/fixtures/lists/fog_one.txt at the Pixel 4 XL's setting (the tile fakes without the local
# read, 3040x1440, the game's self-tests): the depth read in place against its copy byte for
# byte, the crack fill in the fog's pass against its own pass within the gate (rd_fog_one.h
# RD_FOG_FILL_GATE_*), each path seen to run; the sabotage: the in-place read giving 0 refused by
# the fog's self-test, fog_crack_ps's shift left out refused by its own, both pictures the
# copy's byte for byte.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_fo ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fog_one_${_fo}")
        set(_fo_sab "")
        if(_fo STREQUAL "sabotage")
            set(_fo_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_fog_one_${_fo}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fog_one.txt"
                         "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_fog_one.h"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fog_one_${_fo}"
                         ${_fo_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fog_one_ab.cmake")
        set_tests_properties(rd_fog_one_${_fo} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_fog_one_${_fo} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
        # The unit is off in every build because its form does not hold the picture gate
        # (see test/rd_fog_one_ab.cmake): the ab leg is expected to fail until it does.
        # A fix that makes it pass must remove this property and may then turn the unit on.
        if(_fo STREQUAL "ab")
            set_tests_properties(rd_fog_one_${_fo} PROPERTIES WILL_FAIL TRUE)
        endif()
    endforeach()
endif()
