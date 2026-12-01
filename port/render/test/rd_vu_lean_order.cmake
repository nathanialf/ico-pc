# rd_vu_lean_order: the lean pixel entries (port/render/rd_vu_lean.c) and the other start-up checks
# in the game's order (rd_replay_tool --game-selftests: the VU pre-pass's, the native draw's, the
# depth-first split's, then the entries'), on the fixture of FIXTURE with the native draw held until
# its own check (ICO_RD_NATIVE_DRAW=held), at the Pixel 4 XL's setting (Enhanced 3040x1440 Full
# height: the scene at a fractional scale) and at the Original preset's 1x.  Each setting three
# runs: ICO_RD_VU_LEAN=0 (the unit not asked), =held (asked, the build's default) and =leak (the
# tests' mutant: its entries taken during the other checks).  Held to: the native draw's verdict
# line the same words in the first two runs (its timing left out) and its check passed; the
# second run's "vu lean: 0 passes through the entries during the other start-up checks"; the
# mutant's count above 0 (the test catches a leak).  The held run also asks for the two-way line
# (ICO_RD_VU_LEAN_TWOWAY=1: the native draw's check drawn without and with this unit's modules made,
# before its own run): the line must be there; its two verdicts are printed (a difference there is
# the mechanism the phone's rc39 showed: the native check failing with the unit asked).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<a fixture's name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(failures 0)
set(first TRUE)
foreach(setting phone 1x)
  if(setting STREQUAL "phone")
    set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
  else()
    set(args)
  endif()
  foreach(run off held leak)
    if(run STREQUAL "off")
      set(sw ICO_RD_VU_LEAN=0)
    elseif(run STREQUAL "held")
      set(sw ICO_RD_VU_LEAN=held ICO_RD_VU_LEAN_TWOWAY=1)
    else()
      set(sw ICO_RD_VU_LEAN=${run})
    endif()
    file(MAKE_DIRECTORY "${OUT}/${setting}/${run}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_NATIVE_DRAW=held ${sw}
                            "${TOOL}" "${dump}" "${OUT}/${setting}/${run}/picture.png" ${args}
                            --game-selftests --stats
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(first AND rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(first FALSE)
    file(WRITE "${OUT}/${setting}/${run}.txt" "${out}\n--- stderr ---\n${err}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${setting} ${run}: exit ${rc} (${OUT}/${setting}/${run}.txt)")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    set(log "${out}${err}")
    # the native draw's verdict (rd_native_selftest.c): "native draw: on (start-up check: ..." or
    # "native draw: off for the run (start-up check: ...", its timing taken off
    set(nv_${run} "")
    if(log MATCHES "native draw: (on|off for the run) \\(start-up check: [^\n]*")
      string(REGEX REPLACE " in [0-9.]+ ms" "" nv "${CMAKE_MATCH_0}")
      set(nv_${run} "${nv}")
    endif()
    set(tw_${run} "")
    if(log MATCHES "vu lean: two-way: [^\n]*")
      set(tw_${run} "${CMAKE_MATCH_0}")
    endif()
    set(n_${run} -1)
    if(log MATCHES "vu lean: ([0-9]+) passes through the entries during the other start-up checks")
      set(n_${run} ${CMAKE_MATCH_1})
    endif()
  endforeach()
  if(nv_off STREQUAL "" OR NOT nv_off STREQUAL nv_held)
    message(SEND_ERROR "${setting}: the native draw's verdict changed with the lean entries asked:\n"
                       "  not asked: ${nv_off}\n  asked:     ${nv_held}")
    math(EXPR failures "${failures} + 1")
  endif()
  string(FIND "${nv_off}" "native draw: on (start-up check" nativeOn)
  if(nativeOn LESS 0)
    message(SEND_ERROR "${setting}: the native draw's check did not pass without the unit: ${nv_off}")
    math(EXPR failures "${failures} + 1")
  endif()
  if(tw_held STREQUAL "")
    message(SEND_ERROR "${setting}: no two-way line in the held run (${OUT}/${setting}/held.txt)")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "${setting}: ${tw_held}")
  endif()
  if(NOT n_held EQUAL 0)
    message(SEND_ERROR "${setting}: ${n_held} passes through the entries during the other start-up "
                       "checks (${OUT}/${setting}/held.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT n_leak GREATER 0)
    message(SEND_ERROR "${setting}: the mutant (ICO_RD_VU_LEAN=leak) was not caught: ${n_leak} "
                       "passes counted (${OUT}/${setting}/leak.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "${setting}: the native draw's verdict the same (${nv_held}); 0 passes leaked; "
                 "the mutant caught (${n_leak} passes)")
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_vu_lean_order: ${failures} failures")
endif()
