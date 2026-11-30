# rd_lowfx.cmake: the low effects (rd_lowfx.c, rd_lowfx_gate.c, rd_lowfx_selftest.c,
# rd_lowfx.h; docs/port/RENDER_PERF.md, "The shadow levels at the PS2's sizes by the low effects'
# path"), included from rd_lamps.cmake after rd_soft_hw.cmake.
#
# rd_lowfx (test/rd_lowfx_test.c, pure: rd_lowfx_gate.c alone): the gate's cases (a shadow's edge
# moved within and beyond the reach, a wider ramp, a missing shadow, a bar 30 and 75 % lighter,
# the darkness 12 % lighter, the pictures without a base, a spot, the share), the rule at 2x,
# 2.8125 x 2.41 and 1x, the mode's decision for every word, row, release candidate and loss.
# rd_lowfx_gate_py: test/lowfx_gate.py --selftest, the same cases through the fixtures' gate.
# rd_lowfx_shadow_ab (test/rd_lowfx_shadow_ab.cmake): the fixtures of
# test/fixtures/lists/lowfx_shadow.txt with the path held until its start-up check passes
# (ICO_RD_LOWFX_SHADOW=held) against the levels at the scene's scale (the default) and the PS2's
# sizes (ICO_RD_SHADOW_FINE=0): the check passed, every PNG the PS2's sizes' bytes, the gate held
# on SCENE right after list 3 against the levels at the scene's scale, fewer passes; and
# rd_lowfx_shadow_sabotage: the check's low arm drawn wrong (ICO_RD_LOWFX_SHADOW=sabotage)
# refused and the loss ladder's start (ICO_LOSS_ROW=1) off, each with every PNG the default's
# bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_lowfx.c rd_lowfx_gate.c rd_lowfx_selftest.c)

add_executable(rd_lowfx_test test/rd_lowfx_test.c rd_lowfx_gate.c)
target_compile_options(rd_lowfx_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_lowfx_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT MSVC)
    target_link_libraries(rd_lowfx_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_lowfx COMMAND rd_lowfx_test)
    if(Python3_FOUND)
        add_test(NAME rd_lowfx_gate_py
                 COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_CURRENT_SOURCE_DIR}/test/lowfx_gate.py" --selftest)
    endif()
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    set(_lf_env "")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _lf_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    foreach(_lf ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lowfx_shadow_${_lf}")
        add_test(NAME rd_lowfx_shadow_${_lf}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/lowfx_shadow.txt"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DGATE=${CMAKE_CURRENT_SOURCE_DIR}/test/lowfx_gate.py"
                         "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_lowfx.h"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/lowfx_shadow_${_lf}" -DMODE=${_lf}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_lowfx_shadow_ab.cmake")
        set_tests_properties(rd_lowfx_shadow_${_lf} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 10800)
        if(_lf_env)
            set_tests_properties(rd_lowfx_shadow_${_lf} PROPERTIES ENVIRONMENT "${_lf_env}")
        endif()
    endforeach()
endif()
