# rd_sprite_straight.cmake: the reduction, the shadow levels and composites, the softening's
# composites, the untextured sprites, the softening in the reduction and the present by
# straight-line entries, one a per-draw case (rd_sprite_straight.c, rd_sprite_straight.h;
# port/shaders/sprite_straight.hlsl, blit_straight.hlsl; docs/port/RENDER_PERF_2.md, "Straight-line
# entries"), included from rd_lamps.cmake after rd_fx_straight.cmake.
#
# rd_sprite_straight_test (rd_sprite_straight): the pure parts (CPU): the cases of the screen
# planner's DrawCBs for the fixtures' draw kinds, with and without dual-source blending, the
# refusals, the fold's and the present's cases, the slots, the shaders' text.
# rd_sprite_straight_ab (test/rd_sprite_straight_ab.cmake): the fixtures of
# test/fixtures/lists/sprite_straight.txt with the entries on (ICO_RD_SPRITE_STRAIGHT=1) against off
# (=0) at the Pixel 4 XL's setting, without the local read, with the softening in the reduction,
# Enhanced 2x and without dual-source blending, byte for byte (the present too), the path ran;
# rd_sprite_straight_sabotage: refused, none turned, the same bytes.  rd_sprite_straight_ab holds
# p4xl and p4xlnd, rd_sprite_straight_ab_nd p4xlfold, the no-dual and Enhanced 2x ones (one
# script, -DSETTINGS).  No device: SKIP.
# rd_sstr_own_run_ab (test/rd_sstr_own_run_ab.cmake): the fixtures of
# test/fixtures/lists/reduce_hw.txt at the Pixel 4 XL's setting, the reduction's sprite (its run
# flushed by its own command) by its straight-line entry through its own run
# (ICO_RD_SSTR_OWN_RUN=1) against its lean entry (=0), byte for byte, the path ran;
# rd_sstr_own_run_sabotage: the own run's draw by the untextured entry, the bytes must differ.
target_sources(ico_render PRIVATE rd_sprite_straight.c)

add_executable(rd_sprite_straight_test test/rd_sprite_straight_test.c)
target_compile_options(rd_sprite_straight_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sprite_straight_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                           "${CMAKE_SOURCE_DIR}/port/rhi"
                                                           "${CMAKE_SOURCE_DIR}/port/shaders"
                                                           "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(rd_sprite_straight_test PRIVATE
                           "ICO_SHADER_SRC_DIR=\"${CMAKE_SOURCE_DIR}/port/shaders\"")
target_link_libraries(rd_sprite_straight_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_sprite_straight_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sprite_straight_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sprite_straight COMMAND rd_sprite_straight_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    # rd_sprite_straight_ab and rd_sprite_straight_ab_nd: two shards over one script (the merge
    # check's two minutes a test), the Pixel 4 XL's with and without the local read, and the fold's, no-dual and desktop ones
    foreach(_sst ab ab_nd sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sprite_straight_${_sst}")
        set(_sst_sab "")
        if(_sst STREQUAL "sabotage")
            set(_sst_sab -DSABOTAGE=1)
        elseif(_sst STREQUAL "ab")
            set(_sst_sab "-DSETTINGS=p4xl p4xlnd")
        else()
            set(_sst_sab "-DSETTINGS=p4xlfold nodual desk2x")
        endif()
        add_test(NAME rd_sprite_straight_${_sst}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/sprite_straight.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/sprite_straight_${_sst}"
                         ${_sst_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_sprite_straight_ab.cmake")
        set_tests_properties(rd_sprite_straight_${_sst} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_sprite_straight_${_sst} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_sor ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sstr_own_run_${_sor}")
        set(_sor_sab "")
        if(_sor STREQUAL "sabotage")
            set(_sor_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_sstr_own_run_${_sor}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/reduce_hw.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/sstr_own_run_${_sor}"
                         ${_sor_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_sstr_own_run_ab.cmake")
        set_tests_properties(rd_sstr_own_run_${_sor} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_sstr_own_run_${_sor} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
