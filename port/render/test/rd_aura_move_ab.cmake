# rd_aura_move_ab: the aura's small passes drawn at the shadow break and its paste inside SCENE's
# open pass by the As blend (port/render/rd_aura_move.c; docs/port/RENDER_PERF.md "The aura at
# the shadow break") against the aura's break, on every fixture of the list
# (port/render/test/fixtures/lists/aura_move.txt), rd_replay_tool DUMP OUT.png --stats, run A
# ICO_RD_AURA_MOVE=0 against run B ICO_RD_AURA_MOVE=1 (=sabotage with -DSABOTAGE=1), at:
#   p4xl   the Pixel 4 XL's setting (Enhanced, 3040x1440, full height) with the Vulkan fakes
#          without the local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1: with
#          lavapipe's local read the paste reads SCENE in the open pass and the form is not
#          reached), one picture: the picture gate (rd_aura_move.h RD_AM_GATE_LEVELS);
#   drift  the same fakes at Original 4:3 1x, --repeat 12: each picture's paste reads the
#          FEED128 the picture before left (SCENE's copy), the last picture held to
#          RD_AM_DRIFT_LEVELS.
# B: its self-test passed ("aura move: on (self-test passed"), every aura seen moved, at the
# p4xl setting the auras the fixture declares (aura_move_seen, aura_move_moved; and
# aura_move_break_list, the list of the break the range ran after, where declared: 7 for the
# glow's break) and as many passes as A ("stats: N draws, M passes": the paste begins its own
# pass on SCENE, FEED128 made readable there and the crack fill's pass before it, so the move
# saves no pass on these frames, rd_aura_move.h; a change that makes it land in the open pass
# must say so here and in its lines); A: off, none moved.
# With -DSABOTAGE=1 (rd_aura_move_sabotage) the p4xl setting alone: B's self-test failed ("off
# for the run (self-test failed at texel"), no aura moved, the two pictures the same bytes.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DHEADER=<rd_aura_move.h> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(READ "${HEADER}" hdr)
foreach(k GATE_LEVELS DRIFT_LEVELS)
  if(NOT hdr MATCHES "#define RD_AM_${k} ([0-9]+)u")
    message(FATAL_ERROR "no RD_AM_${k} in ${HEADER}")
  endif()
  set(g_${k} "${CMAKE_MATCH_1}")
endforeach()
rd_fixture_list("${LIST}" names)
# the sabotage twin on the list's first fixture alone: the mutation is the unit's own start-up
# check's, refused the same on every frame (the A/B holds the list)
if(SABOTAGE)
  list(GET names 0 names)
endif()
set(fakes ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(gate_p4xl ${g_GATE_LEVELS} 0 0 1000000)
set(args_drift --aspect 4:3 --repeat 12)
set(gate_drift ${g_DRIFT_LEVELS} 0 0 1000000)
if(SABOTAGE)
  set(settings p4xl)
  set(armB ICO_RD_AURA_MOVE=sabotage)
else()
  set(settings p4xl drift)
  set(armB ICO_RD_AURA_MOVE=1)
endif()
# the self-test's words taken greedily within the line: a failure's words hold brackets of
# their own ("(12 beyond 1 level, ...)"), which [^)]* stopped at, so no line matched
set(statRe "stats: aura move (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) auras moved to the shadow break")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(failures 0)
set(total 0)
set(first TRUE)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  foreach(s IN LISTS settings)
    set(tag "${name}-${s}")
    file(MAKE_DIRECTORY "${OUT}/${tag}/a" "${OUT}/${tag}/b")
    set(bad FALSE)
    foreach(arm a b)
      if(arm STREQUAL "a")
        set(sw ICO_RD_AURA_MOVE=0)
      else()
        set(sw ${armB})
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${fakes} ${sw}
                              "${TOOL}" "${dump}" "${OUT}/${tag}/${arm}/picture.png" --stats
                              ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(first AND rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      set(first FALSE)
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${statRe}")
        message(SEND_ERROR "${tag} ${arm}: exit ${rc}, no aura move line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(bad TRUE)
        break()
      endif()
      string(REGEX MATCH "${statRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(drawn_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
      set(passes_${arm} -1)
      if(flat MATCHES "${drawsRe}")
        set(passes_${arm} "${CMAKE_MATCH_2}")
      endif()
      set(out_${arm} "${out}")
      set(log_${arm} "${out}${err}")
    endforeach()
    if(bad)
      continue()
    endif()
    if(NOT word_a STREQUAL "off" OR NOT drawn_a EQUAL 0)
      message(SEND_ERROR "${tag}: run A (ICO_RD_AURA_MOVE=0) says ${word_a} with ${drawn_a} moved")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      rd_fixture_require(${name} "${out_b}" aura_move_seen)
      if(NOT word_b STREQUAL "off" OR NOT drawn_b EQUAL 0 OR NOT test_b MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged run says ${word_b} (self-test ${test_b}) with ${drawn_b} drawn (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${tag}/a/picture.png"
                              "${OUT}/${tag}/b/picture.png" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: the refused path's picture differs from the break's")
        math(EXPR failures "${failures} + 1")
      endif()
      continue()
    endif()
    if(s STREQUAL "p4xl")
      rd_fixture_require(${name} "${out_b}" aura_move_seen aura_move_moved aura_move_break_list)
      if(NOT passes_b EQUAL passes_a)
        message(SEND_ERROR "${tag}: run B drew ${passes_b} passes against run A's ${passes_a} (want as many: the paste's own pass, rd_aura_move.h)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT word_b STREQUAL "on" OR NOT test_b MATCHES "^passed" OR NOT drawn_b EQUAL seen_b OR seen_b EQUAL 0)
      message(SEND_ERROR "${tag}: run B says ${word_b} (self-test ${test_b}) with ${drawn_b} of ${seen_b} auras moved (want on, passed, every one)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR total "${total} + ${drawn_b}")
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate_${s}} "${OUT}/${tag}/a"
                            "${OUT}/${tag}/b"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "picture.png: [^\n]*" line "${diff}")
    message(STATUS "${tag}: ${line}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${tag}: outside the gate (${gate_${s}}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endforeach()
if(NOT SABOTAGE AND total EQUAL 0)
  message(SEND_ERROR "no aura moved over the run")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_aura_move_ab: ${failures} failures")
endif()
