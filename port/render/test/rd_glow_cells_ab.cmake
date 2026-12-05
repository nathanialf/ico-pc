# rd_glow_cells_ab, rd_glow_cells_sabotage: the glow's paste over its live
# cells (rd_glow_cells.c, ICO_RD_GLOW_CELLS) and the glow's clean-up left out
# in a lamps picture (rd_glow_cleanup.c, ICO_RD_GLOW_CLEANUP_SKIP), each on
# against both off, the presented picture byte for byte.
# For every fixture the list names (port/render/test/fixtures/lists/
# glow_cells.txt; a line's word nocull replays that fixture with
# ICO_RD_CULL=off in every arm), rd_replay_tool --stats at the PowerVR
# phone's Resolution Auto (Enhanced 2364x1080, Full height) with the start-up checks
# (--game-selftests: the two units' self-tests are among them), four arms:
#   a  both 0;  c  cells 1;  k  clean-up 1;  b  both 1
# c, k and b: each self-test asked passed ("glow cells: on (self-test
# passed", "glow clean-up skip: on (self-test passed"), the picture the same
# bytes as a's; over the list at least one paste over cells (c, b: the
# --stats line "glow cells on: N pastes over cells", N > 0) and at least one
# clean-up sprite not drawn (k, b: "glow clean-up skip on: N sprites not
# drawn", N > 0): the paths ran.  SCENE's alpha is not compared: where the
# clean-up is left out and the cells collapse it keeps an alpha nothing reads
# (rd_glow_cleanup.h); the picture is what is seen.
# -DSABOTAGE=1 (rd_glow_cells_sabotage): one arm s with both words
# sabotage: each self-test refused ("off for the run (self-test failed"),
# none taken, a's bytes.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the
# list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --resolution 2364x1080 --full-height --present 2364x1080 --game-selftests)
set(env_a ICO_RD_GLOW_CELLS=0 ICO_RD_GLOW_CLEANUP_SKIP=0)
set(env_c ICO_RD_GLOW_CELLS=1 ICO_RD_GLOW_CLEANUP_SKIP=0)
set(env_k ICO_RD_GLOW_CELLS=0 ICO_RD_GLOW_CLEANUP_SKIP=1)
set(env_b ICO_RD_GLOW_CELLS=1 ICO_RD_GLOW_CLEANUP_SKIP=1)
set(env_s ICO_RD_GLOW_CELLS=sabotage ICO_RD_GLOW_CLEANUP_SKIP=sabotage)
set(arms a c k b)
if(SABOTAGE)
  set(arms a s)
endif()
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(gcRe "stats: glow cells (on|off): ([0-9]+) pastes over cells")
set(gnRe "stats: glow clean-up skip (on|off): ([0-9]+) sprites not drawn")
set(failures 0)
set(first TRUE)
set(cellsTotal 0)
set(skipTotal 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(cull "")
  if(" ${RDFX_FIELDS_${name}} " MATCHES " nocull ")
    set(cull ICO_RD_CULL=off)
  endif()
  foreach(arm IN LISTS arms)
    set(dir "${OUT}/${name}/${arm}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${arm}} ${cull} "${TOOL}" "${dump}"
                            "${dir}/picture.png" --stats ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(first AND rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(first FALSE)
    file(WRITE "${OUT}/${name}/${arm}.txt" "${out}\n--- stderr ---\n${err}")
    string(REPLACE ";" "," flat "${out}")
    if(NOT rc EQUAL 0 OR NOT flat MATCHES "${drawsRe}")
      message(SEND_ERROR "${name} ${arm}: exit ${rc} (${OUT}/${name}/${arm}.txt)")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    set(log "${out}${err}")
    set(cells 0)
    set(skipped 0)
    if(flat MATCHES "${gcRe}")
      set(cells "${CMAKE_MATCH_2}")
    endif()
    if(flat MATCHES "${gnRe}")
      set(skipped "${CMAKE_MATCH_2}")
    endif()
    message(STATUS "${name} ${arm}: ${cells} pastes over cells, ${skipped} clean-up sprites not drawn")
    if(arm STREQUAL "a" AND (cells GREATER 0 OR skipped GREATER 0))
      message(SEND_ERROR "${name} a: both off, yet ${cells} pastes over cells, ${skipped} sprites skipped")
      math(EXPR failures "${failures} + 1")
    endif()
    if(arm STREQUAL "c" OR arm STREQUAL "b")
      string(FIND "${log}" "glow cells: on (self-test passed" at)
      if(at EQUAL -1)
        message(SEND_ERROR "${name} ${arm}: the cells' self-test did not pass (${OUT}/${name}/${arm}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR cellsTotal "${cellsTotal} + ${cells}")
    endif()
    if(arm STREQUAL "k" OR arm STREQUAL "b")
      string(FIND "${log}" "glow clean-up skip: on (self-test passed" at)
      if(at EQUAL -1)
        message(SEND_ERROR "${name} ${arm}: the clean-up's self-test did not pass (${OUT}/${name}/${arm}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR skipTotal "${skipTotal} + ${skipped}")
    endif()
    if(arm STREQUAL "s")
      string(FIND "${log}" "glow cells: off for the run (self-test failed" atC)
      string(FIND "${log}" "glow clean-up skip: off for the run (self-test failed" atK)
      if(atC EQUAL -1 OR atK EQUAL -1 OR cells GREATER 0 OR skipped GREATER 0)
        message(SEND_ERROR "${name} s: a sabotaged self-test was not refused, or ${cells} pastes over "
                           "cells and ${skipped} sprites skipped (${OUT}/${name}/s.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT arm STREQUAL "a")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}/a/picture.png"
                              "${dir}/picture.png" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${name} ${arm}: the picture differs from both off's")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
endforeach()
if(NOT SABOTAGE AND (cellsTotal EQUAL 0 OR skipTotal EQUAL 0))
  message(SEND_ERROR "rd_glow_cells_ab: ${cellsTotal} pastes over cells and ${skipTotal} clean-up "
                     "sprites not drawn over the list: each path must run")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_glow_cells_ab: ${failures} failures")
endif()
message(STATUS "rd_glow_cells_ab: ${cellsTotal} pastes over cells, ${skipTotal} clean-up sprites "
               "not drawn, the same pictures")
