# rd_a1x_form.cmake: the softening's SCENE into AA0 by one entry a form of the area box
# (rd_a1x_form.c, rd_a1x_form.h; sprite.hlsl ICO_A1X_FORM; docs/port/RENDER_PERF_2.md, "One entry
# a form"), included from rd_lamps.cmake after rd_aa0_fixed.cmake.
#
# rd_a1x_form_ab (test/rd_a1x_form_ab.cmake): the fixtures of test/fixtures/lists/aa0_fixed.txt at
# the Pixel 4 XL's setting, ICO_RD_A1X_FORM=1 against =0 (the pairs, quads and fixed taps off in
# both): B's self-test passed and a draw by the loads entry (the path ran), A none, the pictures
# byte for byte; rd_a1x_form_sabotage: ICO_RD_A1X_FORM=sabotage refused, none drawn, A's bytes.
# No device: SKIP.
target_sources(ico_render PRIVATE rd_a1x_form.c)

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_fm ab sabotage)
        set(_fm_sab "")
        if(_fm STREQUAL "sabotage")
            set(_fm_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_a1x_form_${_fm}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aa0_fixed.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/a1x_form_${_fm}"
                         ${_fm_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_a1x_form_ab.cmake")
        set_tests_properties(rd_a1x_form_${_fm} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_a1x_form_${_fm} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
