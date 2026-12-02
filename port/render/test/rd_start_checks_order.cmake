# rd_start_checks_order: the start-up checks in the game's order (rd_replay_tool --game-selftests:
# the blend's, the VU checks, rd_fog_selftest's with the crack fill's and the lamps' lists) on the
# fixture of FIXTURE at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height), with the turn
# rule watched (ICO_RD_CHECKS_WATCH=1) and the native draw held until its own check
# (ICO_RD_NATIVE_DRAW=held).  Two runs: ICO_RD_VU_LEAN=held (the build's way) and =leak (the
# tests' mutant: the lean entries taken during the other start-up checks).  Held to: the held
# run's round line ("start-up checks: N of 72 in the fixed order ... | 0 out of order | 0 made or
# run's round line ("start-up checks: N of M in the fixed order ... | 0 out of order | 0 made or
# run's round line ("start-up checks: N of 73 in the fixed order ... | 0 out of order | 0 made or
# drawn by a unit during another's check, ...") and its times line naming the checks the tool
# runs (blend, VU skin check, native draw, DATE, crack fill swap, lamps, fog, fog fill, and the
# table's last ones: mblur axis, tail depth, vu early, glow band), and no "never begun" line (a
# table check no rd__checks_run range reaches: the tail depth's was so, its unit held for ever);
# the mutant's line naming the lean entries during another check ("start-up checks: vu lean ...
# vu_np_lean_... during the ... check").  The lines are printed.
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
foreach(run held leak)
  file(MAKE_DIRECTORY "${OUT}/${run}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_NATIVE_DRAW=held ICO_RD_VU_LEAN=${run}
                          ICO_RD_CHECKS_WATCH=1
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
  if(run STREQUAL "held")
    if(log MATCHES "rd: start-up checks: ([0-9]+) of 72 in the fixed order[^\n]*")
endif()
    # M is the table's own count (RD_CHECK_COUNT), never typed here: a check added to
    # rd_start_checks.h changes no line of this script
    if(log MATCHES "rd: start-up checks: ([0-9]+) of ([0-9]+) in the fixed order[^\n]*")
endif()
    if(log MATCHES "rd: start-up checks: ([0-9]+) of 73 in the fixed order[^\n]*")
      set(round "${CMAKE_MATCH_0}")
      message(STATUS "held: ${round}")
      if(NOT round MATCHES "\\| 0 out of order \\| 0 made or drawn by a unit during another's check")
        message(SEND_ERROR "held: a check out of order or a unit outside its turn: ${round} "
                           "(${OUT}/held.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      message(SEND_ERROR "held: no round line (${OUT}/held.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(log MATCHES "rd: start-up checks: their times [^\n]*")
      set(times "${CMAKE_MATCH_0}")
      message(STATUS "held: ${times}")
      foreach(name "blend " "VU skin check " "native draw " "DATE " "crack fill swap " "lamps "
                   "fog " "fog fill " "mblur axis " "tail depth " "vu early " "glow band ")
        string(FIND "${times}" ": ${name}" at1)
        string(FIND "${times}" ", ${name}" at2)
        if(at1 LESS 0 AND at2 LESS 0)
          message(SEND_ERROR "held: the times line does not name ${name}")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
    else()
      message(SEND_ERROR "held: no times line (${OUT}/held.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    # every check the table runs by its function was begun (rd_start_checks.c: the tail depth's
    # check sat in the table outside every range and never ran)
    if(log MATCHES "rd: start-up checks: never begun in the start's round[^\n]*")
      message(SEND_ERROR "held: ${CMAKE_MATCH_0} (${OUT}/held.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(log MATCHES "rd: start-up checks: made or drawn before the unit's turn outside every check[^\n]*")
      message(STATUS "held: ${CMAKE_MATCH_0}")
    else()
      message(SEND_ERROR "held: no line of what was made before its turn (${OUT}/held.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    if(log MATCHES "rd: start-up checks: vu lean [a-z ]+ vu_np_lean_[a-z_]+ during the [^\n]*")
      message(STATUS "leak: ${CMAKE_MATCH_0}")
    else()
      message(SEND_ERROR "leak: the mutant (ICO_RD_VU_LEAN=leak) was not named by a line "
                         "(${OUT}/leak.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_start_checks_order: ${failures} failures")
endif()
