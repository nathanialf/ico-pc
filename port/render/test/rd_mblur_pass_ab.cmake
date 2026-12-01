# rd_mblur_pass_ab: the motion blur drawn inside SCENE's open pass by the constant-factor blend
# (port/render/rd_mblur_pass.c; docs/port/RENDER_PERF.md "The motion blur inside SCENE's pass")
# against its swap, on every fixture of the list (port/render/test/fixtures/lists/mblur_pass.txt),
# rd_replay_tool DUMP OUT.png --stats, run A ICO_RD_MBLUR_PASS=0 against run B
# ICO_RD_MBLUR_PASS=bench (drawn as the rc bench's row draws it, behind its self-test's SCENE case:
# its shown-picture case refuses it, so =1 would draw nothing; =sabotage with -DSABOTAGE=1), at:
#   p4xl   the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile class's
#          fakes without the local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1: with
#          lavapipe's local read fx_local_ps draws the motion blur in the open pass and the form
#          is not reached), one picture: the picture gate (rd_mblur_pass.h RD_MP_GATE_LEVELS:
#          every channel within 1 level, tools/png_dirs_diff.py --gate L 0 0 1000000);
#   drift  the same fakes at Original 4:3 1x, --repeat 300: each picture's motion blur reads the
#          DISPLAY the one before left, so the error goes round the loop 300 times; the last
#          picture held to RD_MP_DRIFT_LEVELS (2: the steady state's bound at FIX <= 64).
# B: its self-test passed or failed on the shown picture alone ("mblur pass on (self-test passed"
# or "(self-test failed on the shown picture"), every motion blur seen drawn by
# the blend, at the p4xl setting the motion blurs the fixture declares (mblur_pass_seen,
# mblur_pass_drawn) and as many passes as A ("stats: N draws, M passes": the sprite's key has
# no depth, so SCENE's open pass with its depth is ended for it and it draws in a pass of its
# own, as the swap did, rd_mblur_pass.h; a change that makes it land in the open pass must say
# so here and in its lines); A: off, none drawn.  The picture gate is not loosened: the form's
# one-sided level grows through the effects after it (up to +3 on fx-cards-189 and
# fx-lightning-0300, rd_mblur_pass.h), so this test fails there while the form is as it is, and
# a self-test that passed where the picture is outside the gate is an error of its own (the
# self-test must refuse where this test does).
# With -DSABOTAGE=1 (rd_mblur_pass_sabotage) the p4xl setting alone: B's self-test failed ("off
# for the run (self-test failed at texel"), no motion blur drawn by the blend, the two pictures
# byte for byte.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DHEADER=<rd_mblur_pass.h> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
file(READ "${HEADER}" hdr)
foreach(k GATE_LEVELS DRIFT_LEVELS)
  if(NOT hdr MATCHES "#define RD_MP_${k} ([0-9]+)u")
    message(FATAL_ERROR "no RD_MP_${k} in ${HEADER}")
  endif()
  set(g_${k} "${CMAKE_MATCH_1}")
endforeach()
rd_fixture_list("${LIST}" names)
set(fakes ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(gate_p4xl ${g_GATE_LEVELS} 0 0 1000000)
set(args_drift --aspect 4:3 --repeat 300)
set(gate_drift ${g_DRIFT_LEVELS} 0 0 1000000)
if(SABOTAGE)
  set(settings p4xl)
  set(armB ICO_RD_MBLUR_PASS=sabotage)
else()
  set(settings p4xl drift)
  set(armB ICO_RD_MBLUR_PASS=bench)
endif()
# the self-test's words taken greedily within the line: a failure's words hold brackets of
# their own ("(12 beyond 1 level, ...)"), which [^)]* stopped at, so no line matched
set(statRe "stats: mblur pass (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) motion blurs in SCENE's open pass")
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
        set(sw ICO_RD_MBLUR_PASS=0)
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
        message(SEND_ERROR "${tag} ${arm}: exit ${rc}, no mblur pass line:\n${out}\n${err}")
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
      message(SEND_ERROR "${tag}: run A (ICO_RD_MBLUR_PASS=0) says ${word_a} with ${drawn_a} drawn by the blend")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      rd_fixture_require(${name} "${out_b}" mblur_pass_seen)
      if(NOT word_b STREQUAL "off" OR NOT drawn_b EQUAL 0 OR NOT test_b MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged run says ${word_b} (self-test ${test_b}) with ${drawn_b} drawn (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${tag}/a/picture.png"
                              "${OUT}/${tag}/b/picture.png" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: the refused path's picture differs from the swap's")
        math(EXPR failures "${failures} + 1")
      endif()
      continue()
    endif()
    if(s STREQUAL "p4xl")
      rd_fixture_require(${name} "${out_b}" mblur_pass_seen mblur_pass_drawn)
      if(NOT passes_b EQUAL passes_a)
        message(SEND_ERROR "${tag}: run B drew ${passes_b} passes against run A's ${passes_a} (want as many: the sprite's own pass, rd_mblur_pass.h)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT word_b STREQUAL "on" OR NOT test_b MATCHES "^(passed|failed on the shown picture)" OR
       NOT drawn_b EQUAL seen_b OR seen_b EQUAL 0)
      message(SEND_ERROR "${tag}: run B says ${word_b} (self-test ${test_b}) with ${drawn_b} of ${seen_b} motion blurs by the blend (want on, passed or failed on the shown picture alone, every one)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR total "${total} + ${drawn_b}")
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate_${s}} "${OUT}/${tag}/a"
                            "${OUT}/${tag}/b"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "picture.png: [^\n]*" line "${diff}")
    message(STATUS "${tag}: ${line}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${tag}: outside the gate (${gate_${s}}), the form's open defect (self-test ${test_b}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
      if(test_b MATCHES "^passed")
        message(SEND_ERROR "${tag}: the self-test passed where the picture is outside the gate (it must refuse where this test does)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
endforeach()
if(NOT SABOTAGE AND total EQUAL 0)
  message(SEND_ERROR "no motion blur drawn by the constant blend over the run")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_mblur_pass_ab: ${failures} failures")
endif()
