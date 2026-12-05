# rd_fog_straight.cmake: the fog's one case by its own entry, fog_straight_ps (rd_fog_straight.c,
# rd_fog_straight.h; port/shaders/fog_straight.hlsl; docs/port/RENDER_PERF_2.md, "The fog by one
# entry for its one case"), included from rd_crack_work.cmake.
#
# rd_fog_straight_test (rd_fog_straight): the pure parts and a C mirror of fog_lut_ps's Z against
# the entry's selects (CPU).  rd_fog_straight_ab (test/rd_fog_straight_ab.cmake): the fixtures of
# test/fixtures/lists/fog_straight.txt with the entry on (ICO_RD_FOG_STRAIGHT=1) against off (=0)
# at the Pixel 4 XL's setting without the local read, Enhanced 3x and without dual-source blending
# (in place, on the Mali class, and with the local read: not run, its reason), byte for byte, the
# path ran; rd_fog_straight_sabotage: refused with the entry drawn in its check, none drawn by it
# in play, the same bytes.  The list's first fixture; rd_fog_straight_ab holds p4xl and desk3x,
# rd_fog_straight_ab_nd nodual and ndlocal, rd_fog_straight_ab_mali mali (-DSETTINGS).
# No device: SKIP.
target_sources(ico_render PRIVATE rd_fog_straight.c)

add_executable(rd_fog_straight_test test/rd_fog_straight_test.c)
target_compile_options(rd_fog_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fog_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_fog_straight_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_fog_straight_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_fog_straight_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_fog_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_fog_straight COMMAND rd_fog_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    # rd_fog_straight_ab, _ab_nd and _ab_mali: three shards over one script (the merge check's
    # two minutes a test): p4xl and desk3x, nodual and ndlocal, mali
    foreach(_fst ab ab_nd ab_mali sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fog_straight_${_fst}")
        set(_fst_sab "")
        if(_fst STREQUAL "sabotage")
            set(_fst_sab -DSABOTAGE=1)
        elseif(_fst STREQUAL "ab")
            set(_fst_sab "-DSETTINGS=p4xl desk3x")
        elseif(_fst STREQUAL "ab_nd")
            set(_fst_sab "-DSETTINGS=nodual ndlocal")
        else()
            set(_fst_sab "-DSETTINGS=mali")
        endif()
        add_test(NAME rd_fog_straight_${_fst}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fog_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fog_straight_${_fst}"
                         ${_fst_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fog_straight_ab.cmake")
        set_tests_properties(rd_fog_straight_${_fst} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_fog_straight_${_fst} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
