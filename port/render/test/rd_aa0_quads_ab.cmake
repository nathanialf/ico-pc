# rd_aa0_quads_ab: the softening's SCENE into AA0 with the area box's whole-weight 2 x 2 blocks
# fetched by bilinear quads (port/render/rd_aa0_quads.c; docs/port/RENDER_PERF_2.md "The softening's
# decimation by bilinear quads") against the box by pairs and loads, on every fixture of the list
# (port/render/test/fixtures/lists/aa0_quads.txt), rd_replay_tool DUMP - --pass-dump DIR at the
# Pixel 4 XL's setting (Enhanced 3040x1440 Full height), run A ICO_RD_AA0_QUADS=0 against run B
# ICO_RD_AA0_QUADS=1 (ICO_RD_AA0_QUADS=sabotage with -DSABOTAGE=1).
# A: "aa0 quads: off (ICO_RD_AA0_QUADS=0)", no draw with the quads. B: its self-test passed
# ("aa0 quads: on (self-test passed"), its quads drawn ("aa0 quads: the softening's SCENE into AA0
# (": the path ran), the two runs' AA0 within the gate (rd_aa0_quads.h RD_A0Q_GATE_LEVELS levels,
# tools/png_dirs_diff.py --gate: the target the claim is about); the presented picture's
# difference said, not gated (the later steps can carry a level of AA0 into more).
# Sabotage: B's self-test failed ("aa0 quads: off for the run (self-test failed"), no quads drawn,
# A's bytes (AA0 and the presented picture).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DHEADER=<rd_aa0_quads.h> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(READ "${HEADER}" hdr)
if(NOT hdr MATCHES "#define RD_A0Q_GATE_LEVELS ([0-9]+)u")
  message(FATAL_ERROR "no RD_A0Q_GATE_LEVELS in ${HEADER}")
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
      set(sw ICO_RD_AA0_QUADS=0)
    elseif(SABOTAGE)
      set(sw ICO_RD_AA0_QUADS=sabotage)
    else()
      set(sw ICO_RD_AA0_QUADS=1)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw} ICO_RD_AA0_ROWS=0
                            "${TOOL}" "${dump}" - --pass-dump "${OUT}/${name}/${arm}" ${args}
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
  string(FIND "${log_a}" "aa0 quads: off (ICO_RD_AA0_QUADS=0)" atOffA)
  string(FIND "${log_a}" "aa0 quads: the softening's SCENE into AA0 (" atDrawnA)
  if(atOffA LESS 0 OR atDrawnA GREATER_EQUAL 0)
    message(SEND_ERROR "${name}: run A not off, or it drew the quads (${OUT}/${name}/a.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(FIND "${log_b}" "aa0 quads: the softening's SCENE into AA0 (" atDrawnB)
  if(SABOTAGE)
    string(FIND "${log_b}" "aa0 quads: off for the run (self-test failed" atOffB)
    if(atOffB LESS 0 OR atDrawnB GREATER_EQUAL 0)
      message(SEND_ERROR "${name}: the sabotaged self-test was not refused, or quads were drawn "
                         "(${OUT}/${name}/b.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png AA0.png PRESENT.png)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}/a/${png}"
                              "${OUT}/${name}/b/${png}" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${name}: the sabotaged run's ${png} is not A's bytes")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    math(EXPR i "${i} + 1")
    continue()
  endif()
  string(FIND "${log_b}" "aa0 quads: on (self-test passed" atOnB)
  if(atOnB LESS 0 OR atDrawnB LESS 0)
    message(SEND_ERROR "${name}: run B's self-test did not pass or no draw took the quads "
                       "(${OUT}/${name}/b.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  # the gate on AA0, the target the decimation writes (its claim: within the gate's levels of the
  # box's on every channel of AA0); the shown picture's difference said, not gated: the
  # softening's composites and the reduction's tint after AA0 can carry a level of AA0 into more
  # than a level of the picture
  foreach(arm a b)
    file(REMOVE_RECURSE "${OUT}/${name}/aa0_${arm}")
    file(MAKE_DIRECTORY "${OUT}/${name}/aa0_${arm}")
    if(EXISTS "${OUT}/${name}/${arm}/AA0.png")
      file(COPY "${OUT}/${name}/${arm}/AA0.png" DESTINATION "${OUT}/${name}/aa0_${arm}")
    endif()
  endforeach()
  if(NOT EXISTS "${OUT}/${name}/aa0_a/AA0.png" OR NOT EXISTS "${OUT}/${name}/aa0_b/AA0.png")
    message(SEND_ERROR "${name}: no AA0.png in a run's --pass-dump (${OUT}/${name}/a, b)")
    math(EXPR failures "${failures} + 1")
  else()
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${OUT}/${name}/aa0_a"
                            "${OUT}/${name}/aa0_b"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "AA0.png[^\n]*" line "${diff}")
    message(STATUS "${name}: ${line}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${name}: AA0 outside the gate (${gate}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
  execute_process(COMMAND "${PYTHON}" -I "${DIFF}" "${OUT}/${name}/a" "${OUT}/${name}/b"
                  OUTPUT_VARIABLE shown ERROR_QUIET)
  string(REGEX MATCH "PRESENT.png: [^\n]*" line "${shown}")
  message(STATUS "${name}: the shown picture (not gated): ${line}")
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_aa0_quads_ab: no fixture ran from ${LIST}")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_aa0_quads_ab: ${failures} failures")
endif()
