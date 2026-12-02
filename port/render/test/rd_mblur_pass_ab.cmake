# rd_mblur_pass_ab: the motion blur drawn inside SCENE's open pass by the constant-factor blend
# (port/render/rd_mblur_pass.c; docs/port/RENDER_PERF.md "The motion blur inside SCENE's pass")
# against its swap, on every fixture of the list (port/render/test/fixtures/lists/mblur_pass.txt),
# rd_replay_tool DUMP OUT.png --stats, run A with no ICO_RD_MBLUR_PASS (the build's default;
# ICO_RD_MBLUR_PASS=0 with -DSABOTAGE=1) against run B ICO_RD_MBLUR_PASS=bench (drawn as the rc
# bench's row draws it, behind its self-test's SCENE case: its shown-picture case refuses it, so
# =1 would draw nothing; =sabotage with -DSABOTAGE=1), at:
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
# so here and in its lines); A: the unit off by default, none drawn ("mblur pass: off (the
# build's default" in its log, "stats: mblur pass off", 0 of the motion blurs B saw).
# The picture gate is not loosened, and it is held per fixture and setting by the list line's
# outside:SETTING:LEVELS:WIDE:FAILING word (rd_fixture_list_props.cmake
# rd_fixture_gate_outside): a fixture without one must hold the gate; a fixture with one is
# where the form's picture is outside the gate, the reason the unit is off by default (the
# form's one-sided level grows through the effects after it, rd_mblur_pass.h), and must stay
# outside it within the recorded bound (the largest channel difference, the most wide pixels in
# an image, the images failing, as measured and cited in the list): worse fails, and within the
# gate fails too, telling the author to take the word off (the fixture then holds) and to
# reconsider the default.  A self-test that passed where the picture is outside the gate is an
# error of its own (the self-test must refuse where the gate does not hold).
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
  set(armA ICO_RD_MBLUR_PASS=0)
  set(armB ICO_RD_MBLUR_PASS=sabotage)
else()
  set(settings p4xl drift)
  # the build's default: no word (an inherited one taken out)
  set(armA --unset=ICO_RD_MBLUR_PASS)
  set(armB ICO_RD_MBLUR_PASS=bench)
endif()
# the default's log line (rd_mblur_pass.c rd__mblur_pass_asked; a release candidate's adds that
# its self-test is still run for the bench's priced row)
set(defaultRe "mblur pass: off (\\(its self-test still run for the bench's priced row\\) )?\\(the build's default")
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
        set(sw ${armA})
      else()
        set(sw ${armB})
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${sw} ${fakes}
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
      message(SEND_ERROR "${tag}: run A (${armA}) says ${word_a} with ${drawn_a} drawn by the blend")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT SABOTAGE)
      # off by default: the default's reason said, every motion blur B saw kept by A
      if(NOT log_a MATCHES "${defaultRe}" OR NOT seen_a EQUAL seen_b)
        message(SEND_ERROR "${tag}: run A (no ICO_RD_MBLUR_PASS) is not the unit off by the build's default with every motion blur kept (${drawn_a} of ${seen_a} drawn, B saw ${seen_b}; want the line \"mblur pass: off (the build's default\"):\n${log_a}")
        math(EXPR failures "${failures} + 1")
      endif()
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
    # (the image's line is "picture.png (work): ...", the total "png_dirs_diff: gate ...")
    string(REGEX MATCH "picture.png[^\n]*" line "${diff}")
    rd_fixture_gate_outside(${name} ${s} "${rc}" "${diff}" gstate gerr)
    message(STATUS "${tag}: ${gstate}: ${line}")
    if(NOT gerr STREQUAL "")
      message(SEND_ERROR "${tag}: ${gerr} (the gate ${gate_${s}}, self-test ${test_b}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    elseif(gstate STREQUAL "outside")
      message(STATUS "${tag}: outside the gate within its recorded bound, the reason the unit is off by default")
    endif()
    if(NOT rc EQUAL 0)
      if(test_b MATCHES "^passed")
        message(SEND_ERROR "${tag}: the self-test passed where the picture is outside the gate (it must refuse where the gate does not hold)")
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
