# rd_native_round_selftest: the blend's rounding in the native draw's
# start-up check (port/render/rd_native_selftest.c, rd_native_round.h)
# through rd_replay_tool --game-selftests --stats on one committed fixture
# (FIXTURE) under the Arm fakes, six runs.  The rule they hold: the measure
# only widens what passes; every run passes where the GS arithmetic's bounds
# (48 and 192) pass, and the line after the verdict says so ("under the GS
# arithmetic's bounds alone the check would have passed"):
#   measured  ICO_RD_NATIVE_DRAW=1: lavapipe's own blend measured, the line
#             "native draw: the blend rounds K in both replays (each: 36
#             samples, ...): the blend order case's bound B, the order
#             case's 193" with K to nearest (B 49) or within a level (B 50)
#             (a float blend rounding to nearest, or one of 8-bit products:
#             never down, the forest tint shows channels a level up in
#             rd_pixel), the check passed with its blend order case's bound
#             B;
#   nodual    the same without dual-source blending (ICO_VK_FAKE_NO_DUAL=1,
#             the Mali-G52's two-pass blend);
#   down      =1 with ICO_RD_NATIVE_ROUND_FAKE=down (a fake device whose
#             blend rounds down as the GS): "the blend rounds down in both
#             replays", bounds 48 and 192, passed (lavapipe's blend order
#             case reaches 48);
#   swapped   =held with ICO_RD_NATIVE_ROUND_FAKE=nearest,down (the
#             reference to nearest, the native draw down): bounds 48 and 192,
#             never under the GS arithmetic's (47 and 191 alone), passed and
#             the native draw on;
#   other     =held with ICO_RD_NATIVE_ROUND_FAKE=other (a sample a level
#             under the GS's floor): "no bound in that arithmetic, the GS
#             arithmetic's held: ... 48, ... 192", passed and on (not
#             refused for the class);
#   unread    =held with ICO_RD_NATIVE_ROUND_FAKE=unread (a device whose
#             rounding cannot be measured): "the blend's rounding not
#             measured: ...: the GS arithmetic's bounds held", passed and
#             on.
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
# (the line's semicolons are commas in all)
set(gsRe "native draw: the blend's rounding: the reference's replay ([a-z ]+), the native draw's ([a-z ]+), the bounds held: the blend order case ([0-9]+) \\(the GS arithmetic's 48\\), the order case ([0-9]+) \\(192\\)[^\n]*, under the GS arithmetic's bounds alone the check would have passed")

# the check passed with its blend order case held to bound, the native draw
# not refused (=held: "stats: native draw: off" where the check failed), and
# the line after the verdict: each replay's class, the bounds, passed under
# the GS arithmetic's alone
macro(round_passed name bound kinds)
  # (each match's groups read after it: a quoted ${} is expanded before
  # if() evaluates)
  set(vBound "")
  if(all MATCHES "${passRe}")
    set(vBound "${CMAKE_MATCH_2}")
  endif()
  set(gKinds "")
  set(gBound "")
  if(all MATCHES "${gsRe}")
    set(gKinds "${CMAKE_MATCH_1},${CMAKE_MATCH_2}")
    set(gBound "${CMAKE_MATCH_3}")
  endif()
  string(REGEX MATCH "native draw: the blend's rounding: [^\n]*" gline "${all}")
  if(NOT vBound STREQUAL "${bound}")
    string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" vline "${all}")
    message(SEND_ERROR "rd_native_round_selftest: ${name}: the check did not pass with the blend order case held to ${bound}: ${vline}")
    math(EXPR failures "${failures} + 1")
  elseif(all MATCHES "stats: native draw: off")
    message(SEND_ERROR "rd_native_round_selftest: ${name}: the run's line is \"native draw: off\"")
    math(EXPR failures "${failures} + 1")
  elseif(NOT gKinds STREQUAL "${kinds}" OR NOT gBound STREQUAL "${bound}")
    message(SEND_ERROR "rd_native_round_selftest: ${name}: no line after the verdict with the classes ${kinds}, the bound ${bound} and passed under the GS arithmetic's bounds: ${gline}")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "rd_native_round_selftest: ${name}: ${gline}")
  endif()
endmacro()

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
    set(want 0)
    if(kind STREQUAL "to nearest")
      set(want 49)
    elseif(kind STREQUAL "within a level")
      set(want 50)
    else()
      message(SEND_ERROR "rd_native_round_selftest: ${mode}: lavapipe's blend measured as rounding ${kind} (want to nearest or within a level: some of its samples a level above the GS's floor)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(above LESS 1 OR NOT bound EQUAL want OR NOT orderBound EQUAL 193)
      message(SEND_ERROR "rd_native_round_selftest: ${mode}: ${above} samples a level up (want some), the bounds ${bound} and ${orderBound} (want ${want} and 193)")
      math(EXPR failures "${failures} + 1")
    endif()
    round_passed(${mode} ${bound} "${kind},${kind}")
  endif()
endforeach()

# a fake device whose blend rounds down: the GS arithmetic's bounds
round_run(down "ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_ROUND_FAKE=down")
if(NOT all MATCHES "native draw: the blend rounds down in both replays \\(each: 36 samples, 0 a level above the GS's floor, the exact halves 5 down and 0 up\\): the blend order case's bound 48, the order case's 192 \\(faked by the tests' ICO_RD_NATIVE_ROUND_FAKE=down\\)")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: down: no line of the fake's rounding down with the bound 48: ${line}")
  math(EXPR failures "${failures} + 1")
else()
  round_passed(down 48 "down,down")
endif()

# the reference to nearest, the native draw down: never under the GS
# arithmetic's bounds (47 and 191 in that pair alone)
round_run(swapped "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_ROUND_FAKE=nearest,down")
if(NOT all MATCHES "native draw: the blend rounds to nearest in the reference's replay \\([^\n]*\\) and down in the native draw's \\([^\n]*\\): the blend order case's bound 48, the order case's 192")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: swapped: no line of the swapped kinds with the bounds 48 and 192: ${line}")
  math(EXPR failures "${failures} + 1")
else()
  round_passed(swapped 48 "to nearest,down")
endif()

# a blend of neither kind: logged, held to the GS arithmetic's bounds, not
# refused
round_run(other "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_ROUND_FAKE=other")
if(NOT all MATCHES "native draw: the blend rounds otherwise in both replays \\(each: cell 0 R: 20 where the lerp gives 21 64/128, more than a level from it\\): no bound in that arithmetic, the GS arithmetic's held: the blend order case's bound 48, the order case's 192 \\(faked by the tests' ICO_RD_NATIVE_ROUND_FAKE=other\\)")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: other: no line of the blend rounding otherwise held to the GS arithmetic's bounds: ${line}")
  math(EXPR failures "${failures} + 1")
else()
  round_passed(other 48 "otherwise,otherwise")
endif()

# a rounding that cannot be measured: the same
round_run(unread "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_ROUND_FAKE=unread")
if(NOT all MATCHES "native draw: the blend's rounding not measured: the read faked away by the tests' ICO_RD_NATIVE_ROUND_FAKE=unread: the GS arithmetic's bounds held: the blend order case's 48, the order case's 192")
  string(REGEX MATCH "native draw: [^\n]*the blend[^\n]*round[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_round_selftest: unread: no line of the rounding not measured: ${line}")
  math(EXPR failures "${failures} + 1")
else()
  round_passed(unread 48 "not measured,not measured")
endif()

if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_round_selftest: ${failures} failures")
endif()
message(STATUS "rd_native_round_selftest: the rounding measured and faked, its bounds never under the GS arithmetic's, every run passed as under them")
