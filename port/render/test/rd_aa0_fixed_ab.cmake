# rd_aa0_fixed_ab: the softening's SCENE into AA0 by the area box's taps at fixed offsets
# (port/render/rd_aa0_fixed.c; docs/port/RENDER_PERF_2.md "The softening's decimation at fixed
# taps") against the box by its loops, on every fixture of the list
# (port/render/test/fixtures/lists/aa0_fixed.txt), rd_replay_tool DUMP OUT.png at the Pixel 4
# XL's setting (Enhanced 3040x1440 Full height), run A ICO_RD_AA0_FIXED=0 against run B
# ICO_RD_AA0_FIXED=1 (ICO_RD_AA0_FIXED=sabotage with -DSABOTAGE=1), both with the pairs and the
# quads off (ICO_RD_AA0_PAIRS=0, ICO_RD_AA0_QUADS=0: the loops by loads, the box's bytes).
# A: "aa0 fixed: off (ICO_RD_AA0_FIXED=0)", no draw given the fixed taps.  B: its self-test passed
# ("aa0 fixed: on (self-test passed", which holds the fixed taps drawn at every inner texel of its
# cases on this device: the path ran), its draws given them ("aa0 fixed: the softening's SCENE
# into AA0 ("), the two pictures byte for byte.  Sabotage: B's self-test failed ("aa0 fixed: off
# for the run (self-test failed"), no draw given them, A's bytes.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(failures 0)
set(first TRUE)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  file(MAKE_DIRECTORY "${OUT}/${name}/a" "${OUT}/${name}/b")
  set(bad FALSE)
  foreach(arm a b)
    if(arm STREQUAL "a")
      set(sw ICO_RD_AA0_FIXED=0)
    elseif(SABOTAGE)
      set(sw ICO_RD_AA0_FIXED=sabotage)
    else()
      set(sw ICO_RD_AA0_FIXED=1)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw} ICO_RD_AA0_PAIRS=0 ICO_RD_AA0_QUADS=0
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
  string(FIND "${log_a}" "aa0 fixed: off (ICO_RD_AA0_FIXED=0)" atOffA)
  string(FIND "${log_a}" "aa0 fixed: the softening's SCENE into AA0 (" atDrawnA)
  if(atOffA LESS 0 OR atDrawnA GREATER_EQUAL 0)
    message(SEND_ERROR "${name}: run A not off, or it drew the fixed taps (${OUT}/${name}/a.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(FIND "${log_b}" "aa0 fixed: the softening's SCENE into AA0 (" atDrawnB)
  if(SABOTAGE)
    string(FIND "${log_b}" "aa0 fixed: off for the run (self-test failed" atOffB)
    if(atOffB LESS 0 OR atDrawnB GREATER_EQUAL 0)
      message(SEND_ERROR "${name}: the sabotaged self-test was not refused, or the fixed taps "
                         "were drawn (${OUT}/${name}/b.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    string(FIND "${log_b}" "aa0 fixed: on (self-test passed" atOnB)
    if(atOnB LESS 0 OR atDrawnB LESS 0)
      message(SEND_ERROR "${name}: run B's self-test did not pass or no draw took the fixed taps "
                         "(${OUT}/${name}/b.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}/a/picture.png"
                          "${OUT}/${name}/b/picture.png" RESULT_VARIABLE same)
  if(NOT same EQUAL 0)
    message(SEND_ERROR "${name}: run B's picture is not A's bytes")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "${name}: the same bytes")
  endif()
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_aa0_fixed_ab: no fixture ran from ${LIST}")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_aa0_fixed_ab: ${failures} failures")
endif()
