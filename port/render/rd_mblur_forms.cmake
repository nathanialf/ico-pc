# rd_mblur_forms.cmake: the motion blur's forms by fx_mblur_forms_ps (rd_mblur_forms.c,
# rd_mblur_forms.h; fx_sprite.hlsl ICO_FX_MB_FORMS; docs/port/RENDER_PERF_2.md, "The motion blur's
# forms"), included from rd_lamps.cmake after rd_fx_plain.cmake.
#
# rd_mblur_forms_test (rd_mblur_forms): the CPU parts: the gate on the motion blur's DrawCB, the
# direct taps' identity of fx_axis, the two taps' across step for every a, b, fu, the one tap
# within a level of gs_bilerp (the filter off by a quarter of a level), the shader's words, no
# device and the loss rung.
# rd_mblur_forms_ab (test/rd_mblur_forms_ab.cmake): the fixtures of test/fixtures/lists/
# mblur_forms.txt at the Pixel 4 XL's setting without the local read, Enhanced 2x and without
# dual-source blending: every form off against the direct taps (byte for byte, every motion blur
# by the twin), the two taps (byte for byte where their self-test passed) and the one tap (within
# a level where its self-test passed); rd_mblur_forms_sabotage: each form's self-test sabotaged at
# the Pixel 4 XL's setting, refused, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_mblur_forms.c)

add_executable(rd_mblur_forms_test test/rd_mblur_forms_test.c)
target_compile_options(rd_mblur_forms_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(rd_mblur_forms_test
                           PRIVATE "ICO_TEST_FX_SPRITE_HLSL=\"${CMAKE_SOURCE_DIR}/port/shaders/fx_sprite.hlsl\"")
target_include_directories(rd_mblur_forms_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_mblur_forms_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_mblur_forms_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_mblur_forms_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_mblur_forms COMMAND rd_mblur_forms_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_mf ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mblur_forms_${_mf}")
        set(_mf_sab "")
        if(_mf STREQUAL "sabotage")
            set(_mf_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_mblur_forms_${_mf}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/mblur_forms.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/mblur_forms_${_mf}"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                         "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_mblur_forms.h"
                         ${_mf_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_mblur_forms_ab.cmake")
        set_tests_properties(rd_mblur_forms_${_mf} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_mblur_forms_${_mf} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
