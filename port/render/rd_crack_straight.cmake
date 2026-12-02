# rd_crack_straight.cmake: the crack fill's inside by straight-line entries of its own, one a reach,
# crack_straight_22_ps and crack_straight_32_ps (rd_crack_straight.c, rd_crack_straight.h;
# port/shaders/crack_straight.hlsl; docs/port/RENDER_PERF_2.md, "Straight-line entries"), included
# from rd_crack_work.cmake.
#
# rd_crack_straight_test (rd_crack_straight): the pure parts and a C mirror of crack_at against the
# straight-line form (CPU).  rd_crack_straight_ab (test/rd_crack_straight_ab.cmake): the fixtures of
# test/fixtures/lists/crack_straight.txt with the entries on (ICO_RD_CRACK_STRAIGHT=1) against off
# (=0) at the Pixel 4 XL's setting without the local read, the PowerVR phone's and Enhanced 3x,
# byte for byte, the path ran; rd_crack_straight_sabotage: refused, none split, the same bytes.
# No device: SKIP.
target_sources(ico_render PRIVATE rd_crack_straight.c)

add_executable(rd_crack_straight_test test/rd_crack_straight_test.c)
target_compile_options(rd_crack_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_crack_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                          "${CMAKE_SOURCE_DIR}/port/rhi"
                                                          "${CMAKE_SOURCE_DIR}/port/shaders"
                                                          "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_crack_straight_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_crack_straight_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_crack_straight_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_crack_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_crack_straight COMMAND rd_crack_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_crs ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/crack_straight_${_crs}")
        set(_crs_sab "")
        if(_crs STREQUAL "sabotage")
            set(_crs_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_crack_straight_${_crs}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/crack_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/crack_straight_${_crs}"
                         ${_crs_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_crack_straight_ab.cmake")
        set_tests_properties(rd_crack_straight_${_crs} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_crack_straight_${_crs} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
