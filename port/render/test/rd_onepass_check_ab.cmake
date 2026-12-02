# rd_onepass_check_ab: the one-pass blend's device check of the screen draws' and the fog's pairs
# (port/render/rd_onepass_check.c, its start-up check RD_CHECK_ONEPASS_SCREEN), on the list's first
# fixture (port/render/test/fixtures/lists/comp_spec.txt) at the Mali reporter's class
# (docs/port/TESTING.md's mali fakes: no dual-source blending) at 1x presented at 1612x720,
# rd_replay_tool DUMP OUT.png --stats --game-selftests (the game's start-up checks: the one-pass
# blend's own VU check, then the fog's round with this one at its end), the one-pass blend not
# forced.
# MODE=ab: run B as the game starts; run A the same with ICO_RD_ONEPASS_SCREEN=0 (the pairs left
# in two passes). B: both arms' lines "the device check's screen arm ... : the same bytes (N pairs
# in one pass, the control 127/255 differed at M texels" with N and M above 0, ": in use", and
# the summary "screen in use, fog in use"; the pictures of A and B byte for byte; A and B the
# same passes ("stats: N draws, M passes": B's draws no more than A's).
# MODE=sabotage: run B with ICO_RD_ONEPASS_SABOTAGE=screen (the check's taking arm drawn as its
# control): both arms "failed: N of ... texels differ", "its pairs two-pass for the run", the
# summary "screen two-pass, fog two-pass", and B's stats "0 of P screen draws' pairs and 0 of Q
# fog pairs in one pass" (kept two-pass as "its device check not passed" where P or Q is above
# 0); the pictures of A and B byte for byte.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> -DMODE=<mode>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
list(GET names 0 name)
rd_fixture_expand(${name} "${OUT}/fixtures" dump)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1 ICO_VK_FAKE_NO_DUAL=1
        ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DYNAMIC=1)
set(args --resolution 1x --present 1612x720 --stats --game-selftests)
set(failures 0)
set(armA ICO_RD_ONEPASS_SCREEN=0)
set(armB "")
if(MODE STREQUAL "sabotage")
  set(armB ICO_RD_ONEPASS_SABOTAGE=screen)
endif()
foreach(arm A B)
  file(MAKE_DIRECTORY "${OUT}/${arm}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${arm${arm}}
                          "${TOOL}" "${dump}" "${OUT}/${arm}/picture.png" ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  file(WRITE "${OUT}/${arm}.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${name} run ${arm}: exit ${rc} (${OUT}/${arm}.txt)")
  endif()
  string(REPLACE ";" "," log_${arm} "${out}${err}")
  set(draws_${arm} -1)
  set(passes_${arm} -1)
  if(log_${arm} MATCHES "stats: ([0-9]+) draws, ([0-9]+) passes")
    set(draws_${arm} ${CMAKE_MATCH_1})
    set(passes_${arm} ${CMAKE_MATCH_2})
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/A/picture.png"
                        "${OUT}/B/picture.png" RESULT_VARIABLE same)
if(NOT same EQUAL 0)
  message(SEND_ERROR "${name}: the pictures differ (${OUT}/A/picture.png, B/)")
  math(EXPR failures "${failures} + 1")
endif()
if(draws_A LESS 0 OR passes_A LESS 0 OR draws_B GREATER draws_A OR passes_B GREATER passes_A)
  message(SEND_ERROR "${name}: draws ${draws_A} -> ${draws_B}, passes ${passes_A} -> ${passes_B} "
                     "(run B no more of either; no stats line: -1)")
  math(EXPR failures "${failures} + 1")
endif()
foreach(kind screen fog)
  set(re "rd: one-pass blend: the device check's ${kind} arm [^\n]* on SCENE [0-9]+x[0-9]+ at [0-9]+x[0-9]+ texels: ([^\n]*)")
  if(NOT log_B MATCHES "${re}")
    message(SEND_ERROR "${name}: no line of the device check's ${kind} arm (${OUT}/B.txt)")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(words "${CMAKE_MATCH_1}")
  if(MODE STREQUAL "sabotage")
    if(NOT words MATCHES "^failed: [1-9][0-9]* of [0-9]+x[0-9]+ texels differ.*its pairs two-pass for the run")
      message(SEND_ERROR "${name}: the sabotaged ${kind} arm not refused: ${words}")
      math(EXPR failures "${failures} + 1")
    endif()
  elseif(NOT words MATCHES "^the same bytes \\(([1-9][0-9]*) pairs in one pass, the control 127/255 differed at ([1-9][0-9]*) texels.*: in use$")
    message(SEND_ERROR "${name}: the ${kind} arm did not pass: ${words} (${OUT}/B.txt)")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "${name}: the ${kind} arm: ${CMAKE_MATCH_1} pairs in one pass, its control "
                   "${CMAKE_MATCH_2} texels")
  endif()
endforeach()
if(MODE STREQUAL "sabotage")
  set(sumWant "screen two-pass, fog two-pass")
else()
  set(sumWant "screen in use, fog in use")
endif()
string(FIND "${log_B}" "the device check of the screen draws' and the fog's pairs: ${sumWant}" sumAt)
if(sumAt LESS 0)
  message(SEND_ERROR "${name}: no summary \"${sumWant}\" (${OUT}/B.txt)")
  math(EXPR failures "${failures} + 1")
endif()
if(MODE STREQUAL "sabotage" AND log_B MATCHES "stats: one-pass screen draws: ([0-9]+) of [0-9]+ screen draws' pairs and ([0-9]+) of [0-9]+ fog pairs")
  if(NOT CMAKE_MATCH_1 EQUAL 0 OR NOT CMAKE_MATCH_2 EQUAL 0)
    message(SEND_ERROR "${name}: after a failed check ${CMAKE_MATCH_1} screen and "
                       "${CMAKE_MATCH_2} fog pairs in one pass in play")
    math(EXPR failures "${failures} + 1")
  endif()
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_onepass_check_ab: ${failures} failures")
endif()
