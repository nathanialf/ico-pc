# rd_blind_ab.cmake: the blind test's rows on frames (rd_blind.h; port/platform/blind_rows.h), the
# replay tool's test words ICO_RD_BLIND_TEST=ROW:ARMS setting the row's arm before each picture as
# the window's thread would.  Included from rd_tween.cmake (inside rd_replay_tool_fixtures.cmake's
# ICO_RUN_TESTS and rd_replay_tool block; _rtf_fx and _env are its).
#
# rd_blind_tweenholdany, rd_blind_tweenhold, rd_blind_v124pic (test/rd_blind_ab.cmake on
# lists/tween.txt, lavapipe): each row's arm B draws the bytes its environment switch draws, a
# flip asked at a picture between ticks waits for the next tick's first picture; see the script.
# pairsall on a frame: rd_blind_frames (rd_try_rows.cmake).
foreach(_bl_row tweenholdany tweenhold v124pic)
    add_test(NAME rd_blind_${_bl_row}
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool> ${_rtf_fx}
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/tween.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/rd_blind_${_bl_row}" -DMODE=${_bl_row}
                     "-DARGS=--enhanced|--aspect|4:3|--resolution|2x"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_blind_ab.cmake")
    set_tests_properties(rd_blind_${_bl_row} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                         TIMEOUT 300)
    if(_env)
        set_tests_properties(rd_blind_${_bl_row} PROPERTIES ENVIRONMENT "${_env}")
    endif()
endforeach()
