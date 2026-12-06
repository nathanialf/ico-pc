# rd_glow_cleanup_ab: the glow's clean-up left out in a lamps picture (rd_glow_cleanup.c,
# ICO_RD_GLOW_CLEANUP_SKIP) against drawn, the presented picture byte for byte.
# For every fixture the list names (port/render/test/fixtures/lists/glow_cleanup.txt; a line's word
# nocull replays that fixture with ICO_RD_CULL=off in both arms), rd_replay_tool --stats at the
# Pixel 4 XL's setting (Enhanced 3040x1440, Full height) with the start-up checks
# (--game-selftests: the skip's self-test is among them), two arms:
#   a  ICO_RD_GLOW_CLEANUP_SKIP=0;  k  ICO_RD_GLOW_CLEANUP_SKIP=1
# k: its self-test passed ("glow clean-up skip: on (self-test passed"), the picture the same bytes
# as a's; a: no sprite left out; over the list at least one clean-up sprite not drawn in k (the
# --stats line "glow clean-up skip on: N sprites not drawn", N > 0): the path ran.  SCENE's alpha
# is not compared: where the clean-up is left out it keeps an alpha nothing reads
# (rd_glow_cleanup.h); the picture is what is seen.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --present 3040x1440 --full-height --game-selftests)
set(env_a ICO_RD_GLOW_CLEANUP_SKIP=0)
set(env_k ICO_RD_GLOW_CLEANUP_SKIP=1)
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(gnRe "stats: glow clean-up skip (on|off): ([0-9]+) sprites not drawn")
set(failures 0)
set(first TRUE)
set(skipTotal 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(cull "")
  if(" ${RDFX_FIELDS_${name}} " MATCHES " nocull ")
    set(cull ICO_RD_CULL=off)
  endif()
  foreach(arm a k)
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
    set(skipped 0)
    if(flat MATCHES "${gnRe}")
      set(skipped "${CMAKE_MATCH_2}")
    endif()
    message(STATUS "${name} ${arm}: ${skipped} clean-up sprites not drawn")
    if(arm STREQUAL "a" AND skipped GREATER 0)
      message(SEND_ERROR "${name} a: off, yet ${skipped} sprites not drawn")
      math(EXPR failures "${failures} + 1")
    endif()
    if(arm STREQUAL "k")
      string(FIND "${out}${err}" "glow clean-up skip: on (self-test passed" at)
      if(at EQUAL -1)
        message(SEND_ERROR "${name} k: the clean-up's self-test did not pass (${OUT}/${name}/k.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR skipTotal "${skipTotal} + ${skipped}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}/a/picture.png"
                              "${dir}/picture.png" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${name} k: the picture differs from the clean-up drawn")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
endforeach()
if(skipTotal EQUAL 0)
  message(SEND_ERROR "rd_glow_cleanup_ab: no clean-up sprite left out over the list: the path must run")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_glow_cleanup_ab: ${failures} failures")
endif()
message(STATUS "rd_glow_cleanup_ab: ${skipTotal} clean-up sprites not drawn, the same pictures")
