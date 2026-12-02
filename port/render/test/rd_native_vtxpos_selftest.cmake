# rd_native_vtxpos_selftest: the position-only stream's and the grids' shared
# values' part of the native draw's start-up check (port/render/
# rd_native_selftest.c, rd_vtx_pos.h) through rd_replay_tool --game-selftests
# --stats on one committed fixture (FIXTURE) under the Arm fakes without
# dual-source blending (the Mali-G52's), three runs:
#   forced    ICO_RD_NATIVE_DRAW=1: the check's line "native draw: the
#             position-only stream and the grids' shared vertices: on
#             (start-up check: the same bytes through them as through the
#             whole vertex and each corner's own value: D draws through the
#             position stream, G grid draws through shared values)" with D at
#             least 3 (its prelit, lit and skinned cases) and G at least 1
#             (its grid case), the native draw's own check passed, and the
#             frame's part after it "...: on: N draws through the position
#             stream" with N at least 1;
#   sabotage  ICO_RD_NATIVE_DRAW=held with ICO_RD_NATIVE_SELFTEST_SABOTAGE=
#             vtxpos (every mesh's position stream written one vertex on, the
#             grids' values a neighbour's): "...: off for the run (start-up
#             check: the picture through them differs from the one through
#             the whole vertex and each corner's own value: P of M pixels"
#             with P at least 1, the native draw's own check passed and the
#             frame drawn natively after it, its part "...: off for the run
#             (its start-up check): 0 draws through the position stream";
#   lost      =held with ICO_LOSS_ROW=1 (a start after a lost one): "...: off
#             for this start: the loss ladder".
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<dir>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 ICO_VK_FAKE_NO_DUAL=1)
set(failures 0)

macro(vp_run name words)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${words} "${TOOL}" "${dump}" "${OUT}/${name}.png"
                          --stats --game-selftests --aspect 21:9
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  # (the output's semicolons are commas here: a CMake list's separator)
  string(REPLACE ";" "," all "${o}\n${e}")
  file(WRITE "${OUT}/${name}.log" "${all}")
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${e}")
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "rd_native_vtxpos_selftest: ${name}: the tool exited ${rc}: ${OUT}/${name}.log")
    math(EXPR failures "${failures} + 1")
  endif()
endmacro()

set(name "the position-only stream and the grids' shared vertices")
set(nativeOnRe "native draw: on \\(start-up check: [0-9]+ draws native")
set(drawsRe "native draw: on: ([0-9]+) draws of mesh commands")

vp_run(forced "ICO_RD_NATIVE_DRAW=1")
if(NOT all MATCHES "${nativeOnRe}")
  message(SEND_ERROR "rd_native_vtxpos_selftest: forced: the native draw's own check did not pass: ${OUT}/forced.log")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "native draw: ${name}: on \\(start-up check: the same bytes through them as through the whole vertex and each corner's own value: ([0-9]+) draws through the position stream, ([0-9]+) grid draws through shared values\\)")
  string(REGEX MATCH "native draw: ${name}: [^\n]*start-up check[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_vtxpos_selftest: forced: their check did not pass: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(CMAKE_MATCH_1 LESS 3 OR CMAKE_MATCH_2 LESS 1)
  message(SEND_ERROR "rd_native_vtxpos_selftest: forced: ${CMAKE_MATCH_1} draws of the check through the position stream (want 3: the prelit, lit and skinned cases), ${CMAKE_MATCH_2} grid draws (want 1)")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_vtxpos_selftest: forced: ${CMAKE_MATCH_1} draws through the position stream, ${CMAKE_MATCH_2} grid draws through shared values, the same bytes")
  if(NOT all MATCHES "stats: [^\n]*${name}: on: ([0-9]+) draws through the position stream" OR CMAKE_MATCH_1 LESS 1)
    message(SEND_ERROR "rd_native_vtxpos_selftest: forced: the frame drew nothing through the position stream after the check")
    math(EXPR failures "${failures} + 1")
  endif()
endif()

vp_run(sabotage "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_SELFTEST_SABOTAGE=vtxpos")
if(NOT all MATCHES "native draw: ${name}: off for the run \\(start-up check: the picture through them differs from the one through the whole vertex and each corner's own value: [1-9][0-9]* of [0-9]+ pixels")
  message(SEND_ERROR "rd_native_vtxpos_selftest: sabotage: they were not turned off for the run: ${OUT}/sabotage.log")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${nativeOnRe}")
  message(SEND_ERROR "rd_native_vtxpos_selftest: sabotage: the native draw's own check did not pass")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${drawsRe}" OR CMAKE_MATCH_1 LESS 1)
  message(SEND_ERROR "rd_native_vtxpos_selftest: sabotage: the frame drew no native draw after the check")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${name}: off for the run \\(its start-up check\\): 0 draws through the position stream")
  message(SEND_ERROR "rd_native_vtxpos_selftest: sabotage: the run's line drew through the position stream after the check turned it off")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_vtxpos_selftest: sabotage: off for the run, the native draw on")
endif()

vp_run(lost "ICO_RD_NATIVE_DRAW=held;ICO_LOSS_ROW=1")
if(NOT all MATCHES "native draw: ${name}: off for this start: the loss ladder \\(ICO_LOSS_ROW 1")
  message(SEND_ERROR "rd_native_vtxpos_selftest: lost: their rung not said")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_vtxpos_selftest: lost: off for this start")
endif()

if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_vtxpos_selftest: ${failures} failures")
endif()
