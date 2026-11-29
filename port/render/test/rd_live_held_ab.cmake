# rd_live_held_ab: the live picture check's held targets (port/render/
# rd_live_held.h: the bytes a picture read from a target a tick's first
# present held for it, kept at its record and written back before each
# quiet redraw) over a synthetic sequence on lavapipe, no dump: the first
# fixture of LIST at the PowerVR phone's setting through rd_replay_tool
# --render-thread on --live-check DIR with ICO_RD_LIVE_HELD (rd_bench_live.h
# rd_bench_live_tool): the frame given a tick's head copy, its held input
# written with a pattern P1 before the posts (the live picture reads P1) and
# with P2 (P1 inverted) after the picture, as play's next tick leaves it.
# Each mode's run exits 0, says the sequence was set up ("the tests' held
# sequence: list 0 begins") and that the bytes were kept ("held targets'
# bytes kept with the picture: 1 (FEED_HELD"), and gives its verdict:
#   held          FEED_HELD -> FEED128 at the head (a later present): "the
#                 same bytes as its quiet redraw", with "written back before
#                 each quiet redraw"
#   held-skip     the bytes kept, none written back (the rc23 phone's case):
#                 "differs from its quiet redraw"
#   held-wrong    another sample's bytes (P2) written back: "differs from its
#                 quiet redraw"
#   carried       FEED128 -> FEED_HELD at the head (the tick's first
#                 present), FEED_HELD's bytes written back into FEED128 and
#                 FEED_HELD: "the same bytes as its quiet redraw"
#   carried-skip  none written back: not "the same bytes"
# A listed fixture that is absent or does not expand to its pinned SHA-256
# FAILS.  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" fxNames)
list(LENGTH fxNames nfx)
if(nfx EQUAL 0)
  message(FATAL_ERROR "${LIST} names no fixture")
endif()
list(GET fxNames 0 name)
rd_fixture_expand(${name} "${OUT}/fixtures" dump)

set(first TRUE)
foreach(mode held held-skip held-wrong carried carried-skip)
  set(pics "${OUT}/pics-${mode}")
  file(MAKE_DIRECTORY "${pics}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_VK_FAKE_LIMITS=moltenvk
                          ICO_RD_LIVE_HELD=${mode}
                          "${TOOL}" "${dump}" "${OUT}/${mode}.png" --enhanced
                          --resolution 2364x1080 --full-height --full-pixel --present 2364x1080
                          --render-thread on --live-check "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  set(log "${OUT}/${mode}.txt")
  file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${mode}: the run exited ${rc} (${log})")
  endif()
  if(NOT out MATCHES "bench: live check: the tests' held sequence: list 0 begins")
    message(FATAL_ERROR "${mode}: the held sequence was not set up (${log})")
  endif()
  if(NOT out MATCHES "bench: live check: held targets' bytes kept with the picture: 1 \\(FEED_HELD")
    message(FATAL_ERROR "${mode}: FEED_HELD's bytes were not kept with the picture (${log})")
  endif()
  if(NOT out MATCHES "bench: live 1 of 1: frame [0-9]+ \\(replay [0-9]+, [0-9]+x[0-9]+\\): ([^;\n]*)")
    message(FATAL_ERROR "${mode}: no verdict line (${log})")
  endif()
  set(verdict "${CMAKE_MATCH_1}")
  message(STATUS "${mode}: ${verdict}")
  if(mode STREQUAL "held" OR mode STREQUAL "carried")
    if(NOT verdict MATCHES "^the same bytes as its quiet redraw")
      message(FATAL_ERROR "${mode}: with the held bytes written back the quiet redraw is not the "
                          "live picture: ${verdict} (${log})")
    endif()
    if(NOT out MATCHES "bench: live 1 \\| written back before each quiet redraw: 1 held target's bytes its picture read \\(FEED_HELD")
      message(FATAL_ERROR "${mode}: no write back said (${log})")
    endif()
  elseif(mode STREQUAL "carried-skip")
    if(verdict MATCHES "^the same bytes as its quiet redraw")
      message(FATAL_ERROR "${mode}: the same bytes with nothing written back: the sequence does "
                          "not reach the picture (${log})")
    endif()
  else()
    if(NOT verdict MATCHES "^differs from its quiet redraw")
      message(FATAL_ERROR "${mode}: want \"differs from its quiet redraw\": ${verdict} (${log})")
    endif()
  endif()
endforeach()
