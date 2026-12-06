# rd_native_selftest: the native draw's own start-up check (port/render/
# rd_native_selftest.c) through rd_replay_tool --game-selftests --stats on
# one committed fixture (FIXTURE) under the Arm fakes, four runs:
#   forced  ICO_RD_NATIVE_DRAW=1: the check's line "native draw: on
#           (start-up check: N draws native, K in the marks form, L lit, S skinned, G grid, X in
#           the exact cut form, U fused, the order case P pixels beyond the gate's levels, the largest by D of its bound B, the split case S beyond, the blend order case E beyond, the largest by Q of its bound R, the gate held: ..., 0 where the later triangles' order differs[; the differing pixels by case: ...]) on SCENE ..." (the by-case part when
#           pixels differ within the gate's levels; ";" reads "," in the log here) with N
#           at least its fourteen cases, K at least one (the later case's mesh
#           in the marks form), L and S at least one (the lit and skinned
#           cases), X at least two or U at least one (the cut case's cut and kick draws, or
#           the one fused draw), and the
#           frame's native draws after it;
#   nodual  =1 with ICO_VK_FAKE_NO_DUAL=1 (the Mali-G52's blend, no
#           dual-source blending): the same check passes, at least its cases;
#   held    ICO_RD_NATIVE_DRAW=held (as a release candidate's default): the
#           same line, and the frame drawn natively after the check (the
#           path held until it passed: "native draw: on: N draws", N >= 1);
#   failed  =held with ICO_RD_NATIVE_SELFTEST_SABOTAGE=missing (the native
#           replay leaves a case out): "native draw: off for the run
#           (start-up check: the gate failed: ...)" and the run's line
#           "native draw: off" (only the native path off); the failure's
#           diagnosis (rd_check_diag.h): its passes line, and the reference
#           drawn again through pipelines made again without the driver's
#           cache and through it, each 0 from the reference's picture and
#           as far from the native one as the gate counted, binds turned;
#   skin1/2 =held with ICO_RD_VU_SKIN_CHECK=1 and =2 (the skin check on, as
#           on an Adreno with a window): the check passes (its skinned case
#           is not held as the skin check's draw);
#   lost    =held with ICO_LOSS_ROW=1 (a start after a lost one): "native
#           draw: off for this start: the loss ladder ..." and "native draw:
#           off".
# And twice-dual, twice-nodual: =1 with ICO_RD_NATIVE_TWICE=1 (the one fused
# draw refused): the check passes, its cut case in the exact cut form's two
# draws (X >= 2, U 0).
# And onepass, opsabotage: =1 with ICO_VK_FAKE_NO_DUAL=1 (the one-pass
# blend's check puts the plain class in use: "one-pass blend: on (check: in
# use: the pairs outside code 36"), then the native draw's check's one-pass
# arm (rd_onepass.h, "the native draw's pairs"): "one-pass blend: native
# draws: on (start-up check: N pairs of native draws in one pass, the same
# bytes as their two passes, its control ... differed)" with N at least 1
# (its lerp case: corner alpha 40 to 120, so a colour and an alpha pass
# without dual-source blending); with ICO_RD_ONEPASS_SABOTAGE=native (the constant 64/255
# in the native draws' one-pass keys) the arm differs: "one-pass blend:
# native draws: off for the run (start-up check: N pairs of native draws in
# one pass, P pixels differ", the native draw itself still on.
# And keys: rd_replay_tool --keys with =1, with and without dual-source
# blending: the native keys line and the set under the cache's bound with
# them (second review M5).
# And the skinned and later-marked meshes' shared vertices
# (rd_native_share.h): the forced run's line "native draw: shared vertices of
# the skinned and later-marked meshes: on (start-up check: the same bytes
# through them as through each corner's own value: D draws through them, I
# vertex invocations of V index values)" with D at least 2 (the skinned case,
# a strip of four vertices, and the later case) and I below V (the skinned
# strip's two values shared); share-off (=1 with ICO_RD_NATIVE_SHARE=0): "off
# (the tests' ICO_RD_NATIVE_SHARE=0)" and the check passes; share-sabotage
# (=held with ICO_RD_NATIVE_SELFTEST_SABOTAGE=share): "off for the run
# (start-up check: the picture through them differs ..." and the native draw
# still on (its check's line, the frame drawn natively after it); lost: "off
# for this start: the loss ladder".
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<dir>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
# the game's start-up order with the table's checks but the volumes' entry's left out
# (ICO_RD_CHECKS_ONLY: the native draw's check, the blend's, the VU checks and the fog's are
# bracketed outside the table and run; the others cost about a minute a run and leave their
# units off in every run alike)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 "ICO_RD_CHECKS_ONLY=shadow volumes")
set(failures 0)

macro(native_run name words)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${words} "${TOOL}" "${dump}" "${OUT}/${name}.png"
                          --stats --game-selftests --aspect 21:9
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  string(REPLACE ";" "," all "${o}\n${e}")
  file(WRITE "${OUT}/${name}.log" "${all}")
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${e}")
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "rd_native_selftest: ${name}: the tool exited ${rc}: ${OUT}/${name}.log")
    math(EXPR failures "${failures} + 1")
  endif()
endmacro()

set(onRe "native draw: on \\(start-up check: ([0-9]+) draws native, ([0-9]+) in the marks form, ([0-9]+) lit, ([0-9]+) skinned, ([0-9]+) grid, ([0-9]+) in the exact cut form, ([0-9]+) fused, the order case ([0-9]+) pixels beyond the gate's levels, the largest by [0-9]+ of its bound [0-9]+, the split case [0-9]+ beyond, the blend order case [0-9]+ beyond, the largest by [0-9]+ of its bound [0-9]+, the gate held: [^)]*, 0 where the later triangles' order differs(, the differing pixels by case: [^\n]*)?\\) on SCENE")
set(drawsRe "native draw: on: ([0-9]+) draws of mesh commands")

native_run(forced "ICO_RD_NATIVE_DRAW=1")
if(all MATCHES "${onRe}")
  string(REGEX MATCH "native draw: on \\(start-up check: [^\n]*" line "${all}")
  message(STATUS "rd_native_selftest: forced: ${line}")
  set(nMarks "${CMAKE_MATCH_2}")
  set(nLit "${CMAKE_MATCH_3}")
  set(nSkin "${CMAKE_MATCH_4}")
  set(nGrid "${CMAKE_MATCH_5}")
  set(nCut "${CMAKE_MATCH_6}")
  set(nFused "${CMAKE_MATCH_7}")
  if(nCut LESS 2 AND nFused LESS 1)
    message(SEND_ERROR "rd_native_selftest: forced: ${nCut} draws of the check in the exact cut form and ${nFused} fused (its cut case: a cut and a kick draw, or the one fused draw)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(nGrid LESS 1)
    message(SEND_ERROR "rd_native_selftest: forced: no draw of the check of the grid kind (its grid case)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(nSkin LESS 1)
    message(SEND_ERROR "rd_native_selftest: forced: no draw of the check of the skinned kind (its skinned case)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(CMAKE_MATCH_1 LESS 14)
    message(SEND_ERROR "rd_native_selftest: forced: ${CMAKE_MATCH_1} native draws in the check, its cases are 14")
    math(EXPR failures "${failures} + 1")
  endif()
  if(nLit LESS 1)
    message(SEND_ERROR "rd_native_selftest: forced: no draw of the check of the lit kind (its lit case)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(nMarks LESS 1)
    message(SEND_ERROR "rd_native_selftest: forced: no draw of the check in the marks form (its later case)")
    math(EXPR failures "${failures} + 1")
  endif()
  # the skinned and later-marked meshes' shared vertices: the same bytes,
  # and fewer invocations than values (the skinned strip)
  if(NOT all MATCHES "native draw: shared vertices of the skinned and later-marked meshes: on \\(start-up check: the same bytes through them as through each corner's own value: ([0-9]+) draws through them, ([0-9]+) vertex invocations of ([0-9]+) index values\\)")
    message(SEND_ERROR "rd_native_selftest: forced: no line of the shared vertices' check passed")
    math(EXPR failures "${failures} + 1")
  elseif(CMAKE_MATCH_1 LESS 2 OR NOT CMAKE_MATCH_2 LESS CMAKE_MATCH_3)
    message(SEND_ERROR "rd_native_selftest: forced: the shared vertices' check: ${CMAKE_MATCH_1} draws (want 2 or more), ${CMAKE_MATCH_2} invocations of ${CMAKE_MATCH_3} values (want fewer)")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "rd_native_selftest: forced: the shared vertices: ${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} invocations of ${CMAKE_MATCH_3} values")
  endif()
else()
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: forced: the check did not pass: ${line}")
  math(EXPR failures "${failures} + 1")
endif()

# the start-up set's native keys (rd_mesh.c; second review M5): the set
# enumerated as rd_precreate_pipelines makes it (rd_replay_tool --keys, the
# native draw on) in both blend modes: its native keys line and the set
# within the cache with them (no family after them pushed out; the frame's
# keys against the reference run's: rd_native_ab's keys)
foreach(mode dual nodual)
  set(modeWords ICO_RD_NATIVE_DRAW=1)
  if(mode STREQUAL "nodual")
    list(APPEND modeWords ICO_VK_FAKE_NO_DUAL=1)
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${modeWords} "${TOOL}" "${dump}" -
                          --keys --aspect 21:9
                  RESULT_VARIABLE krc OUTPUT_VARIABLE ko ERROR_VARIABLE ke)
  string(REPLACE ";" "," kall "${ko}\n${ke}")
  file(WRITE "${OUT}/keys-${mode}.log" "${kall}")
  string(REGEX MATCH "keys: [0-9]+ asked in [0-9]+ rounds, [0-9]+ in the set of [0-9]+, [0-9]+ missing" ksum "${kall}")
  if(NOT kall MATCHES "native draw: ([0-9]+) keys in the start-up set from its ([0-9]+) reference VU keys [^\n]*the set ([0-9]+) keys of ([0-9]+) at most")
    message(SEND_ERROR "rd_native_selftest: keys ${mode}: no native keys line (exit ${krc}): ${OUT}/keys-${mode}.log")
    math(EXPR failures "${failures} + 1")
  else()
    set(nNative "${CMAKE_MATCH_1}")
    set(nSet "${CMAKE_MATCH_3}")
    set(nMax "${CMAKE_MATCH_4}")
    string(REGEX MATCH "native draw: [0-9]+ keys in the start-up set[^\n]*" setLine "${kall}")
    message(STATUS "rd_native_selftest: keys ${mode}: ${setLine}; ${ksum}")
    if(nNative LESS 1 OR NOT nSet LESS nMax)
      message(SEND_ERROR "rd_native_selftest: keys ${mode}: ${nNative} native keys, the set ${nSet} of ${nMax} (full: the families after the VU keys pushed out)")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
endforeach()

# the check in the Mali-G52's own blend mode (ICO_VK_FAKE_NO_DUAL=1: no
# dual-source blending, the reporter's phone): it runs on the device in that
# mode, so it must pass in it, its cut and order cases taken
native_run(nodual "ICO_RD_NATIVE_DRAW=1;ICO_VK_FAKE_NO_DUAL=1")
if(NOT all MATCHES "${onRe}")
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: nodual: the check did not pass without dual-source blending: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "no dualSrcBlend \\(ICO_VK_FAKE_NO_DUAL\\)")
  message(SEND_ERROR "rd_native_selftest: nodual: the run did not take the fake (no \"no dualSrcBlend\" line)")
  math(EXPR failures "${failures} + 1")
else()
  string(REGEX MATCH "native draw: on \\(start-up check: [^\n]*" line "${all}")
  message(STATUS "rd_native_selftest: nodual: ${line}")
  string(REGEX MATCH "${onRe}" nodualLine "${all}")
  if(CMAKE_MATCH_1 LESS 14)
    message(SEND_ERROR "rd_native_selftest: nodual: fewer native draws than its 14 cases")
    math(EXPR failures "${failures} + 1")
  endif()
endif()

# the one-pass blend on the native draws: the native draw's check's arm
# (the plain class in use by the one-pass check first), and its sabotage
set(opInUse "one-pass blend: on \\(check: in use: the pairs outside code 36")
set(opNatOn "one-pass blend: native draws: on \\(start-up check: ([0-9]+) pairs of native draws in one pass, the same bytes as their two passes, its control \\(the constant's alpha 127/255\\) differed\\)")
native_run(onepass "ICO_RD_NATIVE_DRAW=1;ICO_VK_FAKE_NO_DUAL=1")
if(NOT all MATCHES "${opInUse}")
  string(REGEX MATCH "one-pass blend: [^\n]*check[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: onepass: the one-pass check did not put the plain class in use, so the native draws' arm did not run: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${opNatOn}" OR CMAKE_MATCH_1 LESS 1)
  string(REGEX MATCH "one-pass blend: native draws: [^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: onepass: the native draws' one-pass arm did not pass with a pair: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${onRe}")
  message(SEND_ERROR "rd_native_selftest: onepass: the native draw's check did not pass beside its one-pass arm")
  math(EXPR failures "${failures} + 1")
else()
  string(REGEX MATCH "one-pass blend: native draws: on [^\n]*" line "${all}")
  message(STATUS "rd_native_selftest: onepass: ${line}")
endif()
native_run(opsabotage "ICO_RD_NATIVE_DRAW=1;ICO_VK_FAKE_NO_DUAL=1;ICO_RD_ONEPASS_SABOTAGE=native")
if(NOT all MATCHES "one-pass blend: native draws: off for the run \\(start-up check: [1-9][0-9]* pairs of native draws in one pass, [1-9][0-9]* pixels differ from their two passes'")
  string(REGEX MATCH "one-pass blend: native draws: [^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: opsabotage: the sabotaged arm did not turn the native draws' pairs off: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${onRe}")
  message(SEND_ERROR "rd_native_selftest: opsabotage: the native draw itself did not stay on")
  math(EXPR failures "${failures} + 1")
else()
  string(REGEX MATCH "one-pass blend: native draws: off [^\n]*" line "${all}")
  message(STATUS "rd_native_selftest: opsabotage (caught): ${line}")
endif()

# the check with the one fused draw refused (the tests' ICO_RD_NATIVE_TWICE=1,
# second review M4): its cut case by the exact cut form's two draws (X at
# least 2, U 0) on the device's compiler, the order case by them holding
# the gate, in both blend modes (a swapped cut and kick fate, or a kick draw
# armed with the cut's flags, fails the cut case's gate)
foreach(mode dual nodual)
  set(twiceWords "ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_TWICE=1")
  if(mode STREQUAL "nodual")
    set(twiceWords "${twiceWords};ICO_VK_FAKE_NO_DUAL=1")
  endif()
  native_run(twice-${mode} "${twiceWords}")
  if(NOT all MATCHES "${onRe}")
    string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" line "${all}")
    message(SEND_ERROR "rd_native_selftest: twice ${mode}: the check did not pass: ${line}")
    math(EXPR failures "${failures} + 1")
  elseif(CMAKE_MATCH_6 LESS 2 OR NOT CMAKE_MATCH_7 EQUAL 0)
    message(SEND_ERROR "rd_native_selftest: twice ${mode}: ${CMAKE_MATCH_6} draws in the exact cut form and ${CMAKE_MATCH_7} fused (want at least 2 and none)")
    math(EXPR failures "${failures} + 1")
  else()
    string(REGEX MATCH "native draw: on \\(start-up check: [^\n]*" line "${all}")
    message(STATUS "rd_native_selftest: twice ${mode}: ${line}")
  endif()
endforeach()

native_run(held "ICO_RD_NATIVE_DRAW=held")
if(NOT all MATCHES "${onRe}")
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: held: the check did not pass: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${drawsRe}" OR CMAKE_MATCH_1 LESS 1)
  message(SEND_ERROR "rd_native_selftest: held: the frame drew no native draw after the check passed")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_selftest: held: the check passed, the frame drew ${CMAKE_MATCH_1} native draws")
endif()
# the 10 s line (the game's own log line, rd_native.c replaySeen): the
# same text as the tool's, its parts by kind, the commands seen, the
# pre-pass left and the draws kept by kind and why
if(NOT all MATCHES "rd: native draw: on: [^\n]*\\| by kind \\(draws, triangles, vertex invocations\\): prelit [^\n]*\\| commands seen by kind: prelit [0-9]+, lit [0-9]+, skinned [0-9]+, grid [0-9]+ [^\n]*\\| the pre-pass left a replay:[^\n]*\\| kept on the reference path:")
  message(SEND_ERROR "rd_native_selftest: held: no 10 s line (rd: native draw: on: ...) with the parts by kind, the commands seen, the pre-pass left and the draws kept")
  math(EXPR failures "${failures} + 1")
endif()

# the skin check on, as on an Adreno with a window (the device table's
# SKIN_CHECK_DEFAULT): its picks never reach the check's replays, so the
# skinned case is drawn natively and the check passes; once thinned (1) and
# every skinned command (2)
foreach(mode 1 2)
  native_run(skin${mode} "ICO_RD_NATIVE_DRAW=held;ICO_RD_VU_SKIN_CHECK=${mode}")
  if(NOT all MATCHES "${onRe}")
    string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" line "${all}")
    message(SEND_ERROR "rd_native_selftest: skin check ${mode}: the check did not pass: ${line}")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "rd_native_selftest: skin check ${mode}: the check passed")
  endif()
endforeach()

native_run(failed "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_SELFTEST_SABOTAGE=missing")
if(NOT all MATCHES "native draw: off for the run \\(start-up check: the gate failed: ")
  string(REGEX MATCH "native draw: [^\n]*start-up check[^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: failed: the sabotage did not turn the path off: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "stats: native draw: off")
  message(SEND_ERROR "rd_native_selftest: failed: the run's line is not \"native draw: off\"")
  math(EXPR failures "${failures} + 1")
else()
  string(REGEX MATCH "native draw: off for the run \\(start-up check: [^\n]*" line "${all}")
  message(STATUS "rd_native_selftest: failed (sabotage): ${line}")
endif()
# the failure's diagnosis (rd_check_diag.h): the two replays' passes (each
# with how its pipeline was made), and the reference drawn again with its own
# pipelines, again after a gathering replay as the check's own, then through
# pipelines made again without the driver's cache and through it; the
# sabotage is no pipeline's and no replay order's, so each is the reference's
# own picture (0 from it) and as far from the native replay's as the gate's
# count, with binds turned to pipelines made again (the path ran)
set(diagRe "native draw: start-up check failed: ([0-9]+) of [0-9]+ pixels apart \\| the reference drawn again with its own pipelines: ([0-9]+) of [0-9]+ texels apart from the native replay's picture, 0 from the reference's first \\| after a gathering replay as the check's own: ([0-9]+) of [0-9]+ texels apart from the native replay's picture, 0 from the reference's first \\| without the driver's cache: ([0-9]+) of [0-9]+ texels apart from the native replay's picture \\(([0-9]+) binds turned to ([0-9]+) pipelines made again, 0 failed\\), 0 from the reference's first \\| through the driver's cache: ([0-9]+) of [0-9]+ texels apart from the native replay's picture \\([0-9]+ binds turned to [0-9]+ pipelines made again, 0 failed\\), 0 from the reference's first")
if(NOT all MATCHES "native draw: start-up check failed: its replays' passes, the reference's and the native draw's: [0-9]+ and [0-9]+ passes, [0-9]+ apart[^\n]* made (in a batch of [0-9]+ on [0-9]+ threads?|alone at its first use)")
  message(SEND_ERROR "rd_native_selftest: failed: no line of the two replays' passes, or a pass without how its pipeline was made")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${diagRe}")
  string(REGEX MATCH "native draw: start-up check failed: [0-9][^\n]*" line "${all}")
  message(SEND_ERROR "rd_native_selftest: failed: no diagnosis line, or the reference drawn again was not its own picture: ${line}")
  math(EXPR failures "${failures} + 1")
elseif(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2 OR NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_3 OR
       NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_4 OR NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_7 OR
       CMAKE_MATCH_5 LESS 1 OR CMAKE_MATCH_6 LESS 1)
  message(SEND_ERROR "rd_native_selftest: failed: the diagnosis's counts (${CMAKE_MATCH_1} apart; ${CMAKE_MATCH_2} with its own pipelines, ${CMAKE_MATCH_3} after a gathering replay, ${CMAKE_MATCH_4} and ${CMAKE_MATCH_7} through pipelines made again; ${CMAKE_MATCH_5} binds turned to ${CMAKE_MATCH_6} pipelines)")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_selftest: failed: the diagnosis: ${CMAKE_MATCH_0}")
endif()

# the shared vertices off by the tests' word: the check passes without them
native_run(share-off "ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_SHARE=0")
if(NOT all MATCHES "${onRe}" OR NOT all MATCHES "native draw: shared vertices of the skinned and later-marked meshes: off \\(the tests' ICO_RD_NATIVE_SHARE=0\\)")
  message(SEND_ERROR "rd_native_selftest: share-off: the check did not pass, or the shared vertices were not off")
  math(EXPR failures "${failures} + 1")
elseif(all MATCHES "shared vertices of the skinned and later-marked meshes: on \\(start-up check")
  message(SEND_ERROR "rd_native_selftest: share-off: the shared vertices' check ran with them off")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_selftest: share-off: the check passed without the shared vertices")
endif()

# the shared vertices' way back: their picture made to differ, they are off
# for the run and the native draw stays on
native_run(share-sabotage "ICO_RD_NATIVE_DRAW=held;ICO_RD_NATIVE_SELFTEST_SABOTAGE=share")
if(NOT all MATCHES "native draw: shared vertices of the skinned and later-marked meshes: off for the run \\(start-up check: the picture through them differs from the one through each corner's own value: [1-9][0-9]* of [0-9]+ pixels")
  message(SEND_ERROR "rd_native_selftest: share-sabotage: the shared vertices were not turned off for the run")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${onRe}")
  message(SEND_ERROR "rd_native_selftest: share-sabotage: the native draw's own check did not pass")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "${drawsRe}" OR CMAKE_MATCH_1 LESS 1)
  message(SEND_ERROR "rd_native_selftest: share-sabotage: the frame drew no native draw after the check")
  math(EXPR failures "${failures} + 1")
elseif(NOT all MATCHES "shared vertices of the skinned and later-marked meshes: off for the run \\(its start-up check\\): 0 draws")
  message(SEND_ERROR "rd_native_selftest: share-sabotage: the run's line drew through the shared vertices after the check turned them off")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_selftest: share-sabotage: off for the run, the native draw on")
endif()

native_run(lost "ICO_RD_NATIVE_DRAW=held;ICO_LOSS_ROW=1")
if(NOT all MATCHES "native draw: shared vertices of the skinned and later-marked meshes: off for this start: the loss ladder")
  message(SEND_ERROR "rd_native_selftest: lost: the shared vertices' rung not said")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT all MATCHES "native draw: off for this start: the loss ladder \\(1 start in a row" OR
   NOT all MATCHES "stats: native draw: off")
  message(SEND_ERROR "rd_native_selftest: lost: a start after a lost one did not draw without the native path")
  math(EXPR failures "${failures} + 1")
else()
  message(STATUS "rd_native_selftest: lost: the loss ladder's start drew without the native path")
endif()

if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_selftest: ${failures} failures")
endif()
message(STATUS "rd_native_selftest: the check passes forced and held, and a failed check turns only the native path off")
