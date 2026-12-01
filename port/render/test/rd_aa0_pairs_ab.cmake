# rd_aa0_pairs_ab: the softening's SCENE into AA0 with the area box's x axis fetched by bilinear
# pairs (port/render/rd_aa0_pairs.c; docs/port/RENDER_PERF_2.md "The softening's decimation by
# bilinear pairs") against the box's every tap loaded, on every fixture of the list
# (port/render/test/fixtures/lists/aa0_pairs.txt), rd_replay_tool DUMP OUT.png at the Pixel 4
# XL's setting (Enhanced 3040x1440 Full height), run A ICO_RD_AA0_PAIRS=0 against run B
# ICO_RD_AA0_PAIRS=1.
# A: "aa0 pairs: off (ICO_RD_AA0_PAIRS=0)", no draw with the pairs. B: its self-test passed
# ("aa0 pairs: on (self-test passed"), its pairs drawn ("aa0 pairs: the softening's SCENE into AA0
# (": the path ran), the two pictures within the gate (rd_aa0_pairs.h RD_A0P_GATE_LEVELS levels,
# tools/png_dirs_diff.py --gate).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DHEADER=<rd_aa0_pairs.h>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(READ "${HEADER}" hdr)
if(NOT hdr MATCHES "#define RD_A0P_GATE_LEVELS ([0-9]+)u")
  message(FATAL_ERROR "no RD_A0P_GATE_LEVELS in ${HEADER}")
endif()
set(gate ${CMAKE_MATCH_1} 0 0 1000000)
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
      set(sw ICO_RD_AA0_PAIRS=0)
    else()
      set(sw ICO_RD_AA0_PAIRS=1)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw} ICO_RD_AA0_ROWS=0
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
  string(FIND "${log_a}" "aa0 pairs: off (ICO_RD_AA0_PAIRS=0)" atOffA)
  string(FIND "${log_a}" "aa0 pairs: the softening's SCENE into AA0 (" atDrawnA)
  if(atOffA LESS 0 OR atDrawnA GREATER_EQUAL 0)
    message(SEND_ERROR "${name}: run A not off, or it drew the pairs (${OUT}/${name}/a.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(FIND "${log_b}" "aa0 pairs: on (self-test passed" atOnB)
  string(FIND "${log_b}" "aa0 pairs: the softening's SCENE into AA0 (" atDrawnB)
  if(atOnB LESS 0 OR atDrawnB LESS 0)
    message(SEND_ERROR "${name}: run B's self-test did not pass or no draw took the pairs "
                       "(${OUT}/${name}/b.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${OUT}/${name}/a"
                          "${OUT}/${name}/b"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
  string(REGEX MATCH "picture.png: [^\n]*" line "${diff}")
  message(STATUS "${name}: ${line}")
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${name}: outside the gate (${gate}):\n${diff}${derr}")
    math(EXPR failures "${failures} + 1")
  endif()
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_aa0_pairs_ab: no fixture ran from ${LIST}")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_aa0_pairs_ab: ${failures} failures")
endif()
