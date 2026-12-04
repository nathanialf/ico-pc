# rd_native_round_selftest: the blend's rounding in the native draw's
# start-up check (port/render/rd_native_selftest.c, rd_native_round.h)
# through rd_replay_tool --game-selftests --stats on one committed fixture
# (FIXTURE) under the Arm fakes, five runs:
#   measured  ICO_RD_NATIVE_DRAW=1: lavapipe's own blend measured, the line
#             "native draw: the blend rounds K in both replays (each: 36
#             samples, ...): the blend order case's bound B, the order
#             case's 192" with K to nearest or within a level (a float blend
#             rounding to nearest, or one of 8-bit products: never down, the
#             forest tint shows channels a level up in rd_pixel) and B 49,
#             the check passed with its blend order case's bound B;
#   nodual    the same without dual-source blending (ICO_VK_FAKE_NO_DUAL=1,
#             the Mali-G52's two-pass blend): to nearest or within a level,
#             bound 49, passed;
#   down      =1 with ICO_RD_NATIVE_ROUND_FAKE=down (a fake device whose
#             blend rounds down as the GS): "the blend rounds down in both
#             replays", bound 48, passed (lavapipe's blend order case
#             reaches 48);
#   swapped   =held with ICO_RD_NATIVE_ROUND_FAKE=nearest,down (the
#             reference to nearest, the native draw down: the blend order
#             case's bound 47, the order case's 191): the bound is the one
#             the check holds the case to, so the check fails on the order
#             cases ("past its bound 191" or "of its bound 47") and the run's
#             line is "native draw: off";
#   other     =held with ICO_RD_NATIVE_ROUND_FAKE=other (a sample a level
#             under the GS's floor): "the blend rounds otherwise in the
#             reference's replay: no bound for the order cases", the check
#             failed with that reason, "native draw: off".
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<dir>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1)
set(failures 0)

macro(round_run name words)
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
    message(SEND_ERROR "rd_native_round_selftest: ${name}: the tool exited ${rc}: ${OUT}/${name}.log")
    math(EXPR failures "${failures} + 1")
  endif()
endmacro()

set(passRe "native draw: on \\(start-up check: [0-9]+ draws native, [^\n]*the blend order case [0-9]+ beyond, the largest by ([0-9]+) of its bound ([0-9]+), the gate held: ")
set(lineRe "native draw: the blend rounds ([a-z ]+) in both replays \\(each: 36 samples, ([0-9]+) a level above the GS's floor, the exact halves ([0-9]+) down and ([0-9]+) up\\): the blend order case's bound ([0-9]+), the order case's ([0-9]+)")

# the device's own blend, with dual-source blending and without
foreach(mode measured nodual)
  set(words "ICO_RD_NATIVE_DRAW=1")
  if(mode STREQUAL "nodual")
    set(words "${words};ICO_VK_FAKE_NO_DUAL=1")
  endif()
  round_run(${mode} "${words}")
  if(NOT all MATCHES "${lineRe}")
    string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
    message(SEND_ERROR "rd_native_round_selftest: ${mode}: no line of the blend's rounding the same in both replays: ${line}")
    math(EXPR failures "${failures} + 1")
  else()
    set(kind "${CMAKE_MATCH_1}")
    set(above "${CMAKE_MATCH_2}")
    set(bound "${CMAKE_MATCH_5}")
    set(orderBound "${CMAKE_MATCH_6}")
    string(REGEX MATCH "native draw: the blend rounds [^\n]*" line "${all}")
    message(STATUS "rd_native_round_selftest: ${mode}: ${line}")
    if(NOT kind STREQUAL "to nearest" AND NOT kind STREQUAL "within a level")
      message(SEND_ERROR "rd_native_round_selftest: ${mode}: lavapipe's blend measured as rounding ${kind} (want to nearest or within a level: some of its samples a level above the GS's floor)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(above LESS 1 OR NOT bound EQUAL 49 OR NOT orderBound EQUAL 192)
      message(SEND_ERROR "rd_native_round_selftest: ${mode}: ${above} samples a level up (want some), the bounds ${bound} and ${orderBound} (want 49 and 192)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT all MATCHES "${passRe}" OR NOT CMAKE_MATCH_2 EQUAL bound)
      string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" vline "${all}")
      message(SEND_ERROR "rd_native_round_selftest: ${mode}: the check did not pass with the blend order case held to the measured bound ${bound}: ${vline}")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
endforeach()

# a fake device whose blend rounds down: the GS arithmetic's bound
round_run(down "ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_ROUND_FAKE=down")
if(NOT all MATCHES "native draw: the blend rounds down in both replays \\(each: 36 samples, 0 a level above the GS's floor, the exact halves 5 down and 0 up\\): the blend order case's bound 48, the order case's 192 \\(faked by the tests' ICO_RD_NATIVE_ROUND_FAKE=down\\)")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: down: no line of the fake's rounding down with the bound 48: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${passRe}" OR NOT CMAKE_MATCH_2 EQUAL 48)
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" vline "${all}")
  message(SEND_ERROR "rd_native_round_selftest: down: the check did not pass with the bound 48: ${vline}")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_round_selftest: down: the bound 48, the check passed (the largest ${CMAKE_MATCH_1})")
endif()

# the reference to nearest, the native draw down: bounds under what the
# device draws, so the check fails on them (the bound in force is the one
# computed from the kinds)
round_run(swapped "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_ROUND_FAKE=nearest,down")
if(NOT all MATCHES "native draw: the blend rounds to nearest in the reference's replay \\([^\n]*\\) and down in the native draw's \\([^\n]*\\): the blend order case's bound 47, the order case's 191")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: swapped: no line of the swapped kinds with the bounds 47 and 191: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "native draw: off for the run \\(start-up check: (the one fused draw's order case differs by [0-9]+ levels, past its bound 191|the blend order case: [0-9]+ pixels beyond the gate's levels, the largest by [0-9]+ of its bound 47)")
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" vline "${all}")
  message(SEND_ERROR "rd_native_round_selftest: swapped: the check was not refused on the bounds the kinds gave: ${vline}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "stats: native draw: off")
  message(SEND_ERROR "rd_native_round_selftest: swapped: the run's line is not \"native draw: off\"")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_round_selftest: swapped (caught): ${CMAKE_MATCH_1}")
endif()

# a blend of neither kind: refused
round_run(other "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_ROUND_FAKE=other")
if(NOT all MATCHES "native draw: the blend rounds otherwise in both replays \\(each: cell 0 R: 20 where the lerp gives 21 64/128, more than a level from it\\): no bound for the order cases \\(faked by the tests' ICO_RD_NATIVE_ROUND_FAKE=other\\)")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: other: no line of the blend rounding otherwise: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "native draw: off for the run \\(start-up check: the blend rounds otherwise in the reference's replay: no bound for the order cases: ")
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" vline "${all}")
  message(SEND_ERROR "rd_native_round_selftest: other: the check was not refused for the rounding: ${vline}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "stats: native draw: off")
  message(SEND_ERROR "rd_native_round_selftest: other: the run's line is not \"native draw: off\"")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_round_selftest: other (caught): refused, the native draw off")
endif()

if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_round_selftest: ${failures} failures")
endif()
message(STATUS "rd_native_round_selftest: the rounding measured and faked, its bounds held, a blend of neither kind refused")
