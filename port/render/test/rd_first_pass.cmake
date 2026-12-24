# rd_first_pass_gles: the Adreno 640's OpenGL ES fault, faked (ICO_GL_FAKE_FIRST_PASS_DUAL,
# port/rhi/gl/gl_cmd.c: a list's first render pass, without a depth, blends with the second
# source read as the first output), the back end's second-source guard the flat self-test asks
# for (rhi.h rhi_guard_dual_no_depth: its remedies tried from level 1) and what the checks do
# where no level makes it right: one play fixture (fx-phone-4657) through rd_replay_tool --stats
# --game-selftests at Original 1x on OpenGL ES, in five arms and a second start.
# Arm F (=1f: every level cures a list's first pass; a pass on a target 1100 to 1600 texels wide
# is wrong anywhere in its list below level 3, the phone's fold check): the flat self-test fails
# drawn once, its probe's four lines and verdict, the guard on at level 1 with the cases drawn
# once the same; the fold's check fails under level 1 and the guard is raised to level 3 (level 2
# is passed over: llvmpipe draws the one arm it gives a depth a level apart, so the flat cases do
# not hold under it), and the check holds without its second way; a pass given the scratch depth; the entry drawing.
# Arm G: arm F's second start on its record: the flat check asks for level 3 again (the raised
# level, kept under the flat check's own key), no raise, no level 1, the fold's check holds.
# Arm T (=5: no level cures): each level's "does not make it right" line, the guard off, the flat
# self-test passed with each arm drawn twice, the fold's check and list 11's run a second time.
# Arm P (no fake): no probe line, no guard line, the flat self-test's plain pass, no second run
# of the fold's check.
# Arms W and V: arms P and T without the word that has the fold's check run at 1x
# (ICO_RD_ABOVE1X_WAIT=0): what a player's start does there, the check named as waiting, not
# run, and the same final picture.
# All: the fold's check holds its gate; arm T's numbers are arm P's (arm F's are not asked to be:
# llvmpipe draws a pass with a depth attached through another of its rasterisers, a level or two
# apart at a few texels, and the guard's scratch depth is one); the final pictures are the same
# bytes.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DOUT=<a folder>; the test's environment chooses
# OpenGL ES
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(index fx-phone-4657)
rd_fixture_expand(${index} "${OUT}/fixtures" dump)
set(env_F ICO_GL_FAKE_FIRST_PASS_DUAL=1f)
# at 1x the fold's check waits for a picture above 1x (rd_start_checks.c kAbove1x) but where the
# guard is on: arms F and G run it as the game does, T and P are told not to leave it
set(env_T ICO_GL_FAKE_FIRST_PASS_DUAL=5 ICO_RD_ABOVE1X_WAIT=0)
set(env_P ICO_GL_FAKE_FIRST_PASS_DUAL=0 ICO_RD_ABOVE1X_WAIT=0)
# arms W and V: P and T as the game starts them at 1x, without the word
set(env_W ICO_GL_FAKE_FIRST_PASS_DUAL=0)
set(env_V ICO_GL_FAKE_FIRST_PASS_DUAL=5)
# arm F keeps the self-tests' record (rd_check_record.h) and starts a second time on it (arm G):
# the flat check must ask for the raised level again, and no check be taken at another level
file(REMOVE "${OUT}/F-checks.txt")
set(env_F ${env_F} "ICO_CHECKS_FILE=${OUT}/F-checks.txt" ICO_RATECARD_VERSION=test-1)
set(env_G ${env_F})
foreach(arm F G T P W V)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${arm}}
                          "${TOOL}" "${dump}" "${OUT}/${arm}.png" --stats --aspect 4:3
                          --game-selftests
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "arm ${arm}: exit ${rc}:\n${out}\n${err}")
  endif()
  string(REPLACE ";" "," text_${arm} "${out}\n${err}")
endforeach()
set(same "the two arms the same at every texel")
set(probe
    "flat: self-test failed at texel 0 "
    "flat: self-test probe, the twins' arm drawn first: bands 0 to 2 apart at [1-9]"
    "flat: self-test probe, every band with a depth attached: ${same}"
    "flat: self-test probe, each arm drawn twice, the second read: ${same}"
    "flat: self-test probe, after a list of its own not waited for: bands 0 to 2 apart at [1-9]"
    "flat: self-test probe: the first pass's fault")
set(want_F ${probe}
    "ICO_GL_FAKE_FIRST_PASS_DUAL=1f: a list's first pass"
    "second-source guard: level 1: a scratch pass"
    "flat: second-source guard on at level 1: under it the cases drawn once are the same bytes"
    "flat: second-source guard raised from level 1 to level 3: the softening's fold's check failed under level 1"
    "soft fold: start-up check: [^\n]*"
    "second-source guard: level 3's first pass: the depth attached at "
    "stats: flat hw on \\(self-test passed: [^\n]*second-source guard at level 1[^\n]*\\): [1-9][0-9]* untextured screen draws by sprite_flat_ps")
set(want_T ${probe}
    "ICO_GL_FAKE_FIRST_PASS_DUAL=5: a list's first pass"
    "flat: second-source guard: level 1 does not make it right: case p4xl is still apart"
    "flat: second-source guard: level 4 does not make it right: case p4xl is still apart"
    "flat: second-source guard off: no level of it makes the cases drawn once the same"
    "second-source guard: off"
    "stats: flat hw on \\(self-test passed: [^\n]*each arm drawn twice[^\n]*\\): [1-9][0-9]* untextured screen draws by sprite_flat_ps"
    "soft fold: start-up check drawn once: failed in case "
    "list 11's own pass without the depth: drawn once, apart at texel 0 of case [^\n]*each arm drawn twice")
set(want_P
    "stats: flat hw on \\(self-test passed: [^\n]*\\): [1-9][0-9]* untextured screen draws by sprite_flat_ps")
set(not_F "soft fold: start-up check drawn once" "second-source guard: off"
    "apart at texel 0 of case" "does not make it right")
set(not_T "flat: second-source guard on" "second-source guard raised")
set(want_G
    "flat: the back end's second-source guard asked for again at level 3 \\(the kept self-test passed under it\\): on"
    "second-source guard: level 3: every pass"
    "soft fold: start-up check: the composites and the reduction against soft_fold_ps")
set(not_G "second-source guard raised" "second-source guard: level 1" "flat: self-test probe"
    "soft fold: start-up check failed" "soft fold: start-up check drawn once")
set(not_P "flat: self-test probe" "flat: self-test failed" "soft fold: start-up check drawn once"
    "second-source guard" "each arm drawn twice: a list")
set(waits
    "start-up checks: [0-9]+ not run at 1x, where nothing they decide is drawn \\([^\n)]*soft fold")
set(want_W ${waits} ${want_P})
set(want_V ${waits} "flat: second-source guard off: no level of it makes the cases drawn once the same"
    "stats: flat hw on \\(self-test passed: [^\n]*each arm drawn twice")
set(not_W ${not_P} "soft fold: start-up check")
set(not_V ${not_T} "soft fold: start-up check")
foreach(arm F G T P W V)
  foreach(re ${want_${arm}})
    if(NOT text_${arm} MATCHES "${re}")
      message(SEND_ERROR "arm ${arm}: no line matching ${re}")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  foreach(re ${not_${arm}})
    if(text_${arm} MATCHES "${re}")
      message(SEND_ERROR "arm ${arm}: a line matching ${re}")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endforeach()
# the fold's numbers: arm F's second run the same as arm P's only run
set(foldRe "soft fold: start-up check: the composites and the reduction against soft_fold_ps [^:]*: ([0-9]+ of [0-9]+ channels apart, the largest by [0-9]+)")
foreach(arm F T P)
  set(fold_${arm} "")
  if(text_${arm} MATCHES "${foldRe}")
    set(fold_${arm} "${CMAKE_MATCH_1}")
  endif()
endforeach()
if(fold_P STREQUAL "" OR fold_F STREQUAL "" OR NOT fold_T STREQUAL fold_P)
  message(SEND_ERROR "the fold's check: arm F \"${fold_F}\", arm T \"${fold_T}\", arm P \"${fold_P}\" (want arm T's the same as arm P's, none empty)")
  math(EXPR failures "${failures} + 1")
endif()
foreach(arm F T W V)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${arm}.png" "${OUT}/P.png"
                  RESULT_VARIABLE differs)
  if(NOT differs EQUAL 0)
    message(SEND_ERROR "arm ${arm}'s final picture differs from arm P's")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_first_pass_gles: ${failures} failures; arm F's output:\n${text_F}")
endif()
message(STATUS "rd_first_pass_gles: the fault found, the guard on at level 1 and raised to 3 by the fold's check (${fold_F}); no level curing, each arm drawn twice; without the fault the unchanged path; the same final pictures")
