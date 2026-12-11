# rd_tween.cmake: the pictures between ticks made cheaper (rd_tween.h; rd_tween_hold.c, the shadow
# levels held, rd_tween_warp.c, the stub warp, rd_tween_math.c its matrix), both pricing units off
# by default.  Included from rd_replay_tool_fixtures.cmake (inside its ICO_RUN_TESTS and
# rd_replay_tool block; _rtf_fx and _env are its).
#
# rd_tween_warp (rd_tween_warp_test, CPU): the stub's matrix: the same camera the identity rows
# exactly; a camera moved sideways, forward and turned maps points seen by both cameras to the
# copy's place within 1e-4 of a texel's share; a matrix that cannot be inverted refused.
# rd_tween_hold_still, rd_tween_hold_moving, rd_tween_hold_sabotage, rd_tween_warp_still
# (test/rd_tween_ab.cmake on lists/tween.txt, lavapipe): see the script.
add_executable(rd_tween_warp_test test/rd_tween_warp_test.c rd_tween_math.c)
target_compile_options(rd_tween_warp_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_tween_warp_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT MSVC)
    target_link_libraries(rd_tween_warp_test PRIVATE m)
endif()
add_test(NAME rd_tween_warp COMMAND rd_tween_warp_test)
foreach(_tw_mode hold_still hold_moving hold_sabotage warp_still)
    add_test(NAME rd_tween_${_tw_mode}
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool> ${_rtf_fx}
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/tween.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/rd_tween_${_tw_mode}" -DMODE=${_tw_mode}
                     "-DARGS=--enhanced|--aspect|4:3|--resolution|2x"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_tween_ab.cmake")
    set_tests_properties(rd_tween_${_tw_mode} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                          TIMEOUT 300)
    if(_env)
        set_tests_properties(rd_tween_${_tw_mode} PROPERTIES ENVIRONMENT "${_env}")
    endif()
endforeach()
# the blind test's rows on frames (rd_blind.h): rd_blind_ab.cmake
include(rd_blind_ab.cmake)
