# rd_mblur_pass.cmake: the motion blur drawn inside SCENE's open pass by a constant-factor
# blend (rd_mblur_pass.c, rd_mblur_pass.h; docs/port/RENDER_PERF.md, "The motion blur inside
# SCENE's pass"), included from rd_lamps.cmake after rd_turn_all.cmake.
#
# rd_mblur_pass_test: the pure parts (CPU): the reasons, the GS's floor against the blender
# models (every Cs, Cd and FIX up to 64 within one level), the feedback loop run 300 pictures
# on the CPU within the drift bound, the 10 s line's text.
# rd_mblur_pass_ab (test/rd_mblur_pass_ab.cmake): the fixtures of
# test/fixtures/lists/mblur_pass.txt at the Pixel 4 XL's setting without the local read (one
# picture, the picture gate) and at 1x with --repeat 300 (the drift gate), ICO_RD_MBLUR_PASS=1
# against =0; rd_mblur_pass_sabotage (ICO_RD_MBLUR_PASS=sabotage): the self-test refuses and the
# pictures are byte for byte.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mblur_pass.c)

add_executable(rd_mblur_pass_test test/rd_mblur_pass_test.c)
target_compile_options(rd_mblur_pass_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_mblur_pass_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_mblur_pass_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_mblur_pass_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_mblur_pass COMMAND rd_mblur_pass_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_mp ab sabotage)
        set(_mp_sab "")
        if(_mp STREQUAL "sabotage")
            set(_mp_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mblur_pass_${_mp}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mblur_pass.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mblur_pass_${_mp}"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                         "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_mblur_pass.h"
                         ${_mp_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mblur_pass_ab.cmake")
        set_tests_properties(rd_mblur_pass_${_mp} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_mblur_pass_${_mp} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
        # The unit is off in every build because its form does not hold the picture gate
        # (see test/rd_mblur_pass_ab.cmake): the ab leg is expected to fail until it does.
        # A fix that makes it pass must remove this property and may then turn the unit on.
        if(_mp STREQUAL "ab")
            set_tests_properties(rd_mblur_pass_${_mp} PROPERTIES WILL_FAIL TRUE)
        endif()
    endforeach()
endif()
