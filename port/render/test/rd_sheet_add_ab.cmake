# rd_sheet_add_ab: lists 4-6's additive sheets within 2 levels left out (port/render/rd_sheet_add.c;
# docs/port/RENDER_PERF_2.md "The additive sheets within 2 levels left out") against every sheet
# drawn, on the fixtures of the list (port/render/test/fixtures/lists/sheet_add.txt), rd_replay_tool
# DUMP OUT.png --stats --game-selftests at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height),
# the zero cut off in both arms (its FIX 0 meshes are this unit's bound 0 sheets then).
# MODE=selftest: run A ICO_RD_SHEET_ADD=0 against run B ICO_RD_SHEET_ADD=held: B's self-test passed
# ("sheet add: ... on (self-test passed"), B's stats line "sheet add: N additive sheets left out"
# with N above 0 over the list (the path ran), the presented pictures within 2 levels
# (tools/png_level_diff.py: none over 2).  MODE=sabotage: B with ICO_RD_SHEET_ADD=sabotage:
# refused ("off for the run (self-test failed"), nothing left out, A's bytes.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> -DMODE=<mode>
# -DPYTHON=<python3> -DDIFF=<tools/png_level_diff.py>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --stats
         --game-selftests)
set(failures 0)
set(first TRUE)
set(total 0)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(dir "${OUT}/${name}")
  file(MAKE_DIRECTORY "${dir}/a" "${dir}/b")
  set(bad FALSE)
  foreach(arm a b)
    if(arm STREQUAL "a")
      set(sw ICO_RD_SHEET_ADD=0)
    elseif(MODE STREQUAL "sabotage")
      set(sw ICO_RD_SHEET_ADD=sabotage)
    else()
      set(sw ICO_RD_SHEET_ADD=held)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw} ICO_RD_ZERO_CUT=0
                            "${TOOL}" "${dump}" "${dir}/${arm}/picture.png" ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(first AND rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(first FALSE)
    file(WRITE "${dir}/${arm}.txt" "${out}\n--- stderr ---\n${err}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${name} ${arm}: exit ${rc} (${dir}/${arm}.txt)")
      math(EXPR failures "${failures} + 1")
      set(bad TRUE)
      break()
    endif()
    # rd_sheet_add.c rd__sadd_stats_text: "sheet add: N additive sheets left out (E exact, B by a
    # bound), ..."
    set(n_${arm} 0)
    if("${out}" MATCHES "stats: sheet add: ([0-9]+) additive sheets left out \\(([0-9]+) exact")
      set(n_${arm} ${CMAKE_MATCH_1})
      set(e_${arm} ${CMAKE_MATCH_2})
    endif()
    set(log_${arm} "${out}${err}")
  endforeach()
  if(bad)
    continue()
  endif()
  if(NOT n_a EQUAL 0)
    message(SEND_ERROR "${name}: run A left ${n_a} sheets out")
    math(EXPR failures "${failures} + 1")
  endif()
  if(MODE STREQUAL "sabotage")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dir}/a/picture.png"
                            "${dir}/b/picture.png" RESULT_VARIABLE same)
    if(NOT log_b MATCHES "sheet add: [^\n]*off for the run \\(self-test failed" OR
       NOT n_b EQUAL 0 OR NOT same EQUAL 0)
      message(SEND_ERROR "${name}: the sabotaged self-test was not refused, ${n_b} sheets were "
                         "left out, or the pictures differ (${dir}/b.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    if(NOT log_b MATCHES "sheet add: [^\n]*on \\(self-test passed")
      message(SEND_ERROR "${name}: the unit's self-test did not pass (${dir}/b.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" "${dir}/a/picture.png" "${dir}/b/picture.png"
                    RESULT_VARIABLE drc OUTPUT_VARIABLE dout)
    string(STRIP "${dout}" dout)
    if(NOT drc EQUAL 0 OR NOT dout MATCHES ", 0 of [0-9]+ pixels over 2 levels")
      message(SEND_ERROR "${name}: the pictures are more than 2 levels apart: ${dout}")
      math(EXPR failures "${failures} + 1")
    endif()
    message(STATUS "${name}: ${n_b} sheets left out (${e_b} exact); ${dout}")
    math(EXPR total "${total} + ${n_b}")
  endif()
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_sheet_add_ab: no fixture ran from ${LIST}")
endif()
if(MODE STREQUAL "selftest" AND total EQUAL 0)
  message(FATAL_ERROR "rd_sheet_add_ab: no sheet was left out over the list")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_sheet_add_ab: ${failures} failures")
endif()
