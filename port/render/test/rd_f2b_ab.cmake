# rd_f2b_ab: list 0's opaque draws front to back (port/render/rd_f2b.c; docs/port/RENDER_PERF_2.md
# "List 0's opaque draws front to back") against the game's order, on every fixture of the list
# (port/render/test/fixtures/lists/f2b.txt), rd_replay_tool DUMP OUT.png --stats at the Pixel 4
# XL's setting (Enhanced 3040x1440 Full height), run A ICO_RD_F2B=0 against run B ICO_RD_F2B=1
# (ICO_RD_F2B=sabotage with -DSABOTAGE=1).
# A: "front to back: off (ICO_RD_F2B=0)", no draw moved. B: "front to back: on (ICO_RD_F2B=1)",
# its stats' count of draws moved above 0 (the path ran), the two pictures byte for byte.
# Sabotage: each reordered run's last draw left out: draws moved and the pictures differ.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --stats)
set(failures 0)
set(first TRUE)
set(i 0)
set(movedAll 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  file(MAKE_DIRECTORY "${OUT}/${name}/a" "${OUT}/${name}/b")
  set(bad FALSE)
  foreach(arm a b)
    if(arm STREQUAL "a")
      set(sw ICO_RD_F2B=0)
    elseif(SABOTAGE)
      set(sw ICO_RD_F2B=sabotage)
    else()
      set(sw ICO_RD_F2B=1)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw}
                            "${TOOL}" "${dump}" "${OUT}/${name}/${arm}/picture.png" ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(first AND rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(first FALSE)
    file(WRITE "${OUT}/${name}/${arm}.txt" "${out}\n--- stderr ---\n${err}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${name} ${arm}: exit ${rc} (${OUT}/${name}/${arm}.txt)")
      math(EXPR failures "${failures} + 1")
      set(bad TRUE)
      break()
    endif()
    set(log_${arm} "${out}${err}")
  endforeach()
  if(bad)
    continue()
  endif()
  string(FIND "${log_a}" "front to back: off (ICO_RD_F2B=0)" atOffA)
  # the stats' words (rd_f2b.c rd__f2b_stats_text): "front to back on: N draws moved in M runs"
  string(REGEX MATCH "front to back off: ([0-9]+) draws moved" sta "${log_a}")
  if(atOffA LESS 0 OR NOT sta OR NOT CMAKE_MATCH_1 EQUAL 0)
    message(SEND_ERROR "${name}: run A not off, or it moved a draw (${OUT}/${name}/a.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(REGEX MATCH "front to back on: ([0-9]+) draws moved in ([0-9]+) runs" st "${log_b}")
  set(movedN 0)
  set(runsN 0)
  if(st)
    set(movedN ${CMAKE_MATCH_1})
    set(runsN ${CMAKE_MATCH_2})
  endif()
  if(SABOTAGE)
    string(FIND "${log_b}" "front to back: on (ICO_RD_F2B=sabotage)" atOnB)
  else()
    string(FIND "${log_b}" "front to back: on (ICO_RD_F2B=1)" atOnB)
  endif()
  if(atOnB LESS 0 OR NOT st)
    message(SEND_ERROR "${name}: run B not on, or no stats line (${OUT}/${name}/b.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "${name}: ${movedN} draws moved in ${runsN} runs")
  math(EXPR movedAll "${movedAll} + ${movedN}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}/a/picture.png"
                          "${OUT}/${name}/b/picture.png" RESULT_VARIABLE same)
  if(movedN EQUAL 0)
    # the unit took no draw of this frame (its bound or its alpha proof
    # refused every opaque draw): nothing moved, nothing for the sabotage
    # to reverse, so the picture must be A's bytes either way
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name}: no draw moved and the pictures differ "
                         "(${OUT}/${name}/a/picture.png, b/)")
      math(EXPR failures "${failures} + 1")
    endif()
  elseif(SABOTAGE AND same EQUAL 0)
    message(SEND_ERROR "${name}: the sabotaged run's picture is A's bytes: the check does not "
                       "see the unit")
    math(EXPR failures "${failures} + 1")
  elseif(NOT SABOTAGE AND NOT same EQUAL 0)
    message(SEND_ERROR "${name}: the pictures differ (${OUT}/${name}/a/picture.png, b/)")
    math(EXPR failures "${failures} + 1")
  endif()
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_f2b_ab: no fixture ran from ${LIST}")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_f2b_ab: ${failures} failures")
endif()
if(movedAll EQUAL 0)
  # v0.12.1: the unit takes no draw on any fixture tried (twelve: every
  # opaque draw of list 0 refused as not bounded or its alpha test not
  # proven), so the list holds no frame that shows it at work; the unit is
  # off in play and priced by the rc bench alone.  Reported as a skip, not
  # a pass: the A/B has measured nothing
  message(STATUS "SKIP: the unit moved no draw on any fixture of ${LIST}: nothing to compare")
endif()
