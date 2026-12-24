# rd_start_frame, rd_start_frame_base: rd_start_frame_test run, its exit code checked and its
# log matched (rd_fog_path.c rd__scene_checks_note, rd_start_checks.c):
#   play  the start's round at play's SCENE size ("start-up checks: N of M in the fixed order
#         ... at SCENE 1522x720 texels (every one)"), then at the game's first latch exactly
#         one "start-up checks: SCENE made again at 1522x720 texels for 816x448 GS pixels, the
#         size they ran at: none runs again" and, before the test's own change of the frame,
#         no "start-up checks again" round; after that change (a real new size in play) one
#         such round;
#   base  the start's round at the 512 frame's SCENE (1520x720), no "none runs again" line,
#         and one "start-up checks again: a new SCENE size, 1522x720 texels" round.
# -DTOOL=<rd_start_frame_test> -DMODE=play|base
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${TOOL}" "${MODE}" RESULT_VARIABLE rc OUTPUT_VARIABLE out
                ERROR_VARIABLE err)
message(STATUS "${out}")
if(rc EQUAL 77)
  # ctest's SKIP_REGULAR_EXPRESSION maps this to Not Run
  message(STATUS "SKIP: no usable Vulkan device")
  return()
endif()
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "rd_start_frame_test ${MODE} exited ${rc}:\n${out}\n${err}")
endif()
function(count_lines regex want what)
  string(REGEX MATCHALL "${regex}" found "${err}")
  list(LENGTH found n)
  if(NOT n EQUAL want)
    message(FATAL_ERROR "${n} ${what}, ${want} expected:\n${err}")
  endif()
endfunction()
set(same "rd: start-up checks: SCENE made again at 1522x720 texels for 816x448 GS pixels, the size they ran at: none runs again")
set(again "rd: start-up checks again: a new SCENE size, ")
if(MODE STREQUAL "play")
  count_lines("rd: start-up checks: [0-9]+ of [0-9]+ in the fixed order [^\n]* at SCENE 1522x720 texels \\(every one\\)"
              1 "start's rounds at play's SCENE size")
  count_lines("${same}" 1 "\"none runs again\" lines")
  # the one round of re-runs is the test's own change of the frame, after the first latch
  count_lines("${again}[0-9]+x[0-9]+ texels: [0-9]+ of " 1 "rounds of re-runs (the test's own new size)")
  count_lines("${again}1522x720 texels" 0 "rounds of re-runs at play's own size")
  string(FIND "${err}" "${same}" atSame)
  string(FIND "${err}" "${again}" atAgain)
  if(atAgain LESS atSame)
    message(FATAL_ERROR "a round of re-runs before the game's first latch:\n${err}")
  endif()
else()
  count_lines("rd: start-up checks: [0-9]+ of [0-9]+ in the fixed order [^\n]* at SCENE 1520x720 texels \\(every one\\)"
              1 "start's rounds at the 512 frame's SCENE size")
  count_lines("none runs again" 0 "\"none runs again\" lines")
  count_lines("${again}1522x720 texels: [0-9]+ of " 1 "rounds of re-runs at play's size")
endif()
message(STATUS "rd_start_frame ${MODE}: the rounds and the first latch's line as expected")
