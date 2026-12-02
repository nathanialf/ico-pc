# rd_aa0_rows_later_checks: the aa0 pairs' and quads' start-up checks after the two steps' own
# (port/render/rd_aa0_rows.c; rd_start_checks.h: RD_CHECK_AA0_ROWS runs in the lamps' list, the
# pairs' and quads' in rd_fog_selftest's after it).  Once the two steps' check passed, their
# column takes the softening's decimation before every other form (rd_a1x_form.c
# rd__a1x_form_note), so a later check whose arms draw the decimation must hold them off (rc48 on
# the Pixel 4 XL: "aa0 quads: off for the run (self-test failed: the quads not drawn as asked (0
# draws with them on, 0 off))", and the pairs "passed" with 0 texels apart, both arms drawn by
# aa0_col8_ps).  rd_replay_tool --game-selftests on FIXTURE (GS 512 x 512, AA0 256 x 256: the
# phone's title, steps 380 x 180) at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height),
# ICO_RD_AA0_PAIRS=1 ICO_RD_AA0_QUADS=1, two runs:
#   held  ICO_RD_AA0_ROWS=1: "aa0 rows: on (self-test passed", "aa0 pairs: on (self-test
#         passed", "aa0 quads: on (self-test passed", and no check refused for the two steps;
#   leak  ICO_RD_AA0_ROWS=leak (the tests' mutant: the two steps not held off for the later
#         checks): the two steps' check passed and both later checks refuse ("aa0 pairs: off for
#         the run (self-test failed: the decimation drawn in two steps in its arms", the same for
#         the quads), so the test is known to see a column that takes their arms.
# The lines are printed.  No device: SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<a fixture's name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(failures 0)
set(first TRUE)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(took "the decimation drawn in two steps in its arms")
foreach(run held leak)
  if(run STREQUAL "held")
    set(sw ICO_RD_AA0_ROWS=1)
  else()
    set(sw ICO_RD_AA0_ROWS=leak)
  endif()
  file(MAKE_DIRECTORY "${OUT}/${run}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw} ICO_RD_AA0_PAIRS=1 ICO_RD_AA0_QUADS=1
                          "${TOOL}" "${dump}" "${OUT}/${run}/picture.png" ${args} --game-selftests
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  file(WRITE "${OUT}/${run}.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${run}: exit ${rc} (${OUT}/${run}.txt)")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(log "${out}${err}")
  foreach(unit rows pairs quads)
    if(log MATCHES "aa0 ${unit}: o[nf]+[^\n]*self-test [^\n]*")
      message(STATUS "${run}: ${CMAKE_MATCH_0}")
    else()
      message(SEND_ERROR "${run}: no verdict line of aa0 ${unit} (${OUT}/${run}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  string(FIND "${log}" "aa0 rows: on (self-test passed" atRows)
  if(atRows LESS 0)
    message(SEND_ERROR "${run}: the two steps' own check did not pass, so nothing here is "
                       "tested (${OUT}/${run}.txt)")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  if(run STREQUAL "held")
    foreach(unit pairs quads)
      string(FIND "${log}" "aa0 ${unit}: on (self-test passed" atOn)
      if(atOn LESS 0)
        message(SEND_ERROR "held: the ${unit}' check did not pass after the two steps' "
                           "(${OUT}/held.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    string(FIND "${log}" "${took}" atTook)
    if(atTook GREATER_EQUAL 0)
      message(SEND_ERROR "held: a later check's arms drawn in two steps (${OUT}/held.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    foreach(unit pairs quads)
      string(FIND "${log}" "aa0 ${unit}: off for the run (self-test failed: ${took}" atOff)
      if(atOff LESS 0)
        message(SEND_ERROR "leak: the ${unit}' check did not refuse arms the two steps drew "
                           "(${OUT}/leak.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_aa0_rows_later_checks: ${failures} failures")
endif()
