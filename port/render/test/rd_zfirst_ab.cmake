# rd_zfirst_ab: an alpha-test split drawn by depth first (port/render/rd_zfirst.c;
# docs/port/RENDER_PERF_2.md "The alpha-test split by depth first") against its two passes, on every
# fixture of the list (port/render/test/fixtures/lists/zfirst.txt), rd_replay_tool DUMP OUT.png
# --stats at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height), run A ICO_RD_ZFIRST=0
# against run B ICO_RD_ZFIRST=1 (ICO_RD_ZFIRST=sabotage with -DSABOTAGE=1).
# A: "depth first: off (ICO_RD_ZFIRST=0)", no split drawn by it. B: its self-test passed
# ("depth first: on (self-test passed"), a split drawn by it ("depth first: an alpha-test split
# drawn as": the path ran) and the stats' count of them above 0, the two pictures byte for byte.
# Sabotage: B's self-test failed ("depth first: off for the run (self-test failed"), no split
# drawn by it, A's bytes.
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
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  file(MAKE_DIRECTORY "${OUT}/${name}/a" "${OUT}/${name}/b")
  set(bad FALSE)
  foreach(arm a b)
    if(arm STREQUAL "a")
      set(sw ICO_RD_ZFIRST=0)
    elseif(SABOTAGE)
      set(sw ICO_RD_ZFIRST=sabotage)
    else()
      set(sw ICO_RD_ZFIRST=1)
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
  string(FIND "${log_a}" "depth first: off (ICO_RD_ZFIRST=0)" atOffA)
  string(FIND "${log_a}" "depth first: an alpha-test split drawn as" atDrawnA)
  if(atOffA LESS 0 OR atDrawnA GREATER_EQUAL 0)
    message(SEND_ERROR "${name}: run A not off, or it drew a split by depth first "
                       "(${OUT}/${name}/a.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(FIND "${log_b}" "depth first: an alpha-test split drawn as" atDrawnB)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}/a/picture.png"
                          "${OUT}/${name}/b/picture.png" RESULT_VARIABLE same)
  if(SABOTAGE)
    string(FIND "${log_b}" "depth first: off for the run (self-test failed" atOffB)
    if(atOffB LESS 0 OR atDrawnB GREATER_EQUAL 0)
      message(SEND_ERROR "${name}: the sabotaged self-test was not refused, or a split was drawn "
                         "by depth first (${OUT}/${name}/b.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name}: the sabotaged run's picture is not A's bytes")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR i "${i} + 1")
    continue()
  endif()
  string(FIND "${log_b}" "depth first: on (self-test passed" atOnB)
  # the stats' words (rd_zfirst.c rd__zf_stats_text): "depth first on (self-test ...): N drawn
  # by it" with N above 0
  string(REGEX MATCH "depth first on \\(self-test passed[^\n]*\\): ([0-9]+) drawn by it" st
               "${log_b}")
  set(drawnN 0)
  if(st)
    set(drawnN ${CMAKE_MATCH_1})
  endif()
  if(atOnB LESS 0 OR atDrawnB LESS 0 OR drawnN EQUAL 0)
    message(SEND_ERROR "${name}: run B's self-test did not pass or no split was drawn by depth "
                       "first (${drawnN} in its stats; ${OUT}/${name}/b.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "${name}: ${drawnN} splits drawn by depth first")
  if(NOT same EQUAL 0)
    message(SEND_ERROR "${name}: the pictures differ (${OUT}/${name}/a/picture.png, b/)")
    math(EXPR failures "${failures} + 1")
  endif()
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_zfirst_ab: no fixture ran from ${LIST}")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_zfirst_ab: ${failures} failures")
endif()
