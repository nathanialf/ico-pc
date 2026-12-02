# rd_glow_box.cmake: the glow's WORK2 into WORK0 above 1x in two passes (rd_glow_box.c,
# rd_glow_box.h; the passes rd_aura_box.c's; docs/port/WORK_BUFFERS.md, "The glow's reduction in
# two passes"), included from rd_lamps.cmake after rd_count_straight.cmake.
#
# rd_glow_box_ab (test/rd_glow_box_ab.cmake): the fixtures of test/fixtures/lists/glow_box.txt at
# the Pixel 4 XL's setting and the PowerVR phone's, ICO_RD_GLOW_BOX=1 against =0: at least one
# glow reduction in two passes over the list, every target byte for byte; rd_glow_box_sabotage:
# ICO_RD_GLOW_BOX=sabotage (the rows pass one GS texel of U on) must change a target;
# rd_glow_box_checksabotage: ICO_RD_GLOW_BOX=checksabotage (the start-up self-test's rows pass one
# GS texel of U on) must fail the self-test, so no reduction in two passes and every target the
# same bytes; run B of rd_glow_box_ab asserts the self-test passed.  No device: SKIP.
target_sources(ico_render PRIVATE rd_glow_box.c)

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_gb ab sabotage checksabotage)
        set(_gb_sab "")
        if(_gb STREQUAL "sabotage")
            set(_gb_sab -DSABOTAGE=1)
        elseif(_gb STREQUAL "checksabotage")
            set(_gb_sab -DCHECKSAB=1)
        endif()
        add_test(NAME rd_glow_box_${_gb}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_box.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_box_${_gb}"
                         ${_gb_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_box_ab.cmake")
        set_tests_properties(rd_glow_box_${_gb} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_glow_box_${_gb} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
