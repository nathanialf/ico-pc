# rd_fog_ro_narrow_ab: the fog's depth read in place by the narrowed tests (port/render/rd_fog_ro.c:
# a DATE draw is a stencil write only where the profile's DATE path is the stencil bit, list 5's Z
# write judged as drawn, a pass that would end before the fog refused) against today's wider tests
# (ICO_RD_FOG_RO=wide), on one committed frame with no art (-DFIXTURE, docs/port/TESTING_FIXTURES.md)
# whose shadow composites draw with DATE between fog early's copy point and the fog, at the Pixel 4
# XL's Enhanced window under the tile class's fakes without the local read (the R8 snapshot DATE),
# rd_replay_tool --stats --repeat 2, fog early on in both arms. It asserts:
#   - the presented picture the same bytes in both arms, the same draws, arm 1 no more passes;
#   - arm 0 the fog by a copy (0 read in place), by "a stencil write" (today's DATE test ran);
#   - arm 1 the fog read in place (held) and the narrowed tests' line "where today's tests copy
#     the depth" (the narrowed path ran), and fewer copies than arm 0;
#   - neither arm logs "error: a pass with the Z write planned inside the read-only pass" nor
#     arm 1 "met the read-only pass".
# Two replays of the presented picture an arm: under two minutes on lavapipe. No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --repeat 2 --stats)
set(env_all ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_FOG_EARLY=1)
set(arm0 ICO_RD_FOG_RO=wide)
set(arm1 ICO_RD_FOG_RO=1)
# (the output's semicolons read as commas)
set(roRe "stats: fog in place (on|off|not applicable) \\(self-test ([^\n]*)\\): ([0-9]+) held, ([0-9]+) here, ([0-9]+) by a copy or its own pass([^\n]*)")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes[^\n]* ([0-9]+) copies")
foreach(arm 0 1)
  set(png "${OUT}/${FIXTURE}-${arm}.png")
  file(REMOVE "${png}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_all} ${arm${arm}}
                          "${TOOL}" "${dump}" "${png}" ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  string(REPLACE ";" "," flat "${out}${err}")
  if(NOT rc EQUAL 0 OR NOT flat MATCHES "${roRe}" OR NOT flat MATCHES "${drawsRe}")
    message(FATAL_ERROR "arm ${arm} (${arm${arm}}): exit ${rc}, no fog in place or draws line:\n${out}\n${err}")
  endif()
  string(REGEX MATCH "${drawsRe}" m "${flat}")
  set(draws_${arm} "${CMAKE_MATCH_1}")
  set(passes_${arm} "${CMAKE_MATCH_2}")
  set(copies_${arm} "${CMAKE_MATCH_3}")
  string(REGEX MATCH "${roRe}" m "${flat}")
  set(word_${arm} "${CMAKE_MATCH_1}")
  set(held_${arm} "${CMAKE_MATCH_3}")
  set(here_${arm} "${CMAKE_MATCH_4}")
  set(last_${arm} "${CMAKE_MATCH_6}")
  set(flat_${arm} "${flat}")
  if(flat MATCHES "error: a pass with the Z write planned inside the read-only pass")
    message(SEND_ERROR "arm ${arm}: a pass with the Z write planned inside the read-only pass")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR read0 "${held_0} + ${here_0}")
if(NOT word_0 STREQUAL "on" OR NOT read0 EQUAL 0 OR NOT last_0 MATCHES "a stencil write")
  message(SEND_ERROR "arm 0 (${arm0}): ${word_0}, ${read0} read in place, last${last_0} (want on, 0, a stencil write)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT word_1 STREQUAL "on" OR NOT held_1 GREATER 0 OR NOT flat_1 MATCHES "where today's tests copy the depth")
  message(SEND_ERROR "arm 1 (${arm1}): ${word_1}, ${held_1} held, the narrowed line missing (want on, held, the line)")
  math(EXPR failures "${failures} + 1")
endif()
if(flat_1 MATCHES "met the read-only pass")
  message(SEND_ERROR "arm 1: a draw met the read-only pass")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT draws_0 EQUAL draws_1 OR passes_1 GREATER passes_0 OR NOT copies_1 LESS copies_0)
  message(SEND_ERROR "draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1}, copies ${copies_0}/${copies_1} (want equal, no more, fewer)")
  math(EXPR failures "${failures} + 1")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${FIXTURE}-0.png" "${OUT}/${FIXTURE}-1.png"
                RESULT_VARIABLE same)
if(NOT same EQUAL 0)
  message(SEND_ERROR "${FIXTURE}: the presented picture differs (${arm0} against ${arm1})")
  math(EXPR failures "${failures} + 1")
endif()
message(STATUS "rd_fog_ro_narrow_ab ${FIXTURE}: ${draws_1} draws, passes ${passes_0} -> ${passes_1}, copies ${copies_0} -> ${copies_1}, held ${held_0} -> ${held_1}")
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fog_ro_narrow_ab: ${failures} failures")
endif()
