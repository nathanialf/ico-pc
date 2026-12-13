# rd_first_pass_gles: the Adreno 640's OpenGL ES first-pass fault, faked
# (ICO_GL_FAKE_FIRST_PASS_DUAL=1, port/rhi/gl/gl_cmd.c: the first render pass of the first list
# after a wait, without a depth, blends with the second source read as the first output), and
# what the three start-up checks it failed there do about it: one play fixture (fx-phone-4657)
# through rd_replay_tool --stats --game-selftests at Original 1x on OpenGL ES, with the fake (arm
# F) and without (arm P).
# Arm F asserts: the flat self-test fails drawn once, its probe's four lines (the twins' arm first
# apart, a depth attached the same, each arm twice the same, after a list not waited for the same)
# and verdict (the first pass's), then passes with each arm drawn twice and the entry draws the
# untextured screen draws; the softening's fold fails drawn once and holds its gate with each
# list's passes made twice; list 11's check without the depth is apart at texel 0 drawn once and
# run again drawn twice.
# Arm P asserts the unchanged path: no probe line, the flat self-test's plain pass, no second run
# of the fold's check.
# Both: the fold's numbers of arm F's second run are arm P's, and the two arms' final pictures are
# the same bytes.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DOUT=<a folder>; the test's environment chooses
# OpenGL ES
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(index fx-phone-4657)
rd_fixture_expand(${index} "${OUT}/fixtures" dump)
set(env_F ICO_GL_FAKE_FIRST_PASS_DUAL=1)
set(env_P ICO_GL_FAKE_FIRST_PASS_DUAL=0)
foreach(arm F P)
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
foreach(re
        "ICO_GL_FAKE_FIRST_PASS_DUAL=1: the first pass after a wait"
        "flat: self-test failed at texel 0 "
        "flat: self-test probe, the twins' arm drawn first: bands 0 to 2 apart at [1-9]"
        "flat: self-test probe, every band with a depth attached: ${same}"
        "flat: self-test probe, each arm drawn twice, the second read: ${same}"
        "flat: self-test probe, after a list of its own not waited for: ${same}"
        "flat: self-test probe: the first pass's fault"
        "stats: flat hw on \\(self-test passed: [^\n]*each arm drawn twice[^\n]*\\): [1-9][0-9]* untextured screen draws by sprite_flat_ps"
        "soft fold: start-up check drawn once: failed in case "
        "soft fold: start-up check: the composites and the reduction against soft_fold_ps"
        "list 11's own pass without the depth: drawn once, apart at texel 0 of case [^\n]*each arm drawn twice")
  if(NOT text_F MATCHES "${re}")
    message(SEND_ERROR "arm F: no line matching ${re}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(re "flat: self-test probe" "flat: self-test failed" "soft fold: start-up check drawn once"
        "each arm drawn twice: the first pass")
  if(text_P MATCHES "${re}")
    message(SEND_ERROR "arm P: a line matching ${re} on a device without the fault")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT text_P MATCHES "stats: flat hw on \\(self-test passed: [^\n]*\\): [1-9][0-9]* untextured screen draws by sprite_flat_ps")
  message(SEND_ERROR "arm P: the flat entry not on with a draw by it")
  math(EXPR failures "${failures} + 1")
endif()
# the fold's numbers: arm F's second run the same as arm P's only run
set(foldRe "soft fold: start-up check: the composites and the reduction against soft_fold_ps [^:]*: ([0-9]+ of [0-9]+ channels apart, the largest by [0-9]+)")
set(fold_F "")
set(fold_P "")
if(text_F MATCHES "${foldRe}")
  set(fold_F "${CMAKE_MATCH_1}")
endif()
if(text_P MATCHES "${foldRe}")
  set(fold_P "${CMAKE_MATCH_1}")
endif()
if(fold_P STREQUAL "" OR NOT fold_F STREQUAL fold_P)
  message(SEND_ERROR "the fold's check: arm F \"${fold_F}\", arm P \"${fold_P}\" (want the same, not empty)")
  math(EXPR failures "${failures} + 1")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/F.png" "${OUT}/P.png"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
  message(SEND_ERROR "the two arms' final pictures differ")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_first_pass_gles: ${failures} failures; arm F's output:\n${text_F}")
endif()
message(STATUS "rd_first_pass_gles: the fault found and drawn round (${fold_F}); without it the unchanged path; the same final picture")
