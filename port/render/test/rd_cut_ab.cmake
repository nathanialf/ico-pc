# rd_cut_ab: the cut watch end to end, on the host (port/render/
# rd_live_flick.h, port/platform/cut_watch.h, port/render/rd_bench_live.h
# "the tests' cut sequence"): rd_replay_tool --render-thread on --live-check
# DIR with ICO_RD_LIVE_CUT over a fixture pair (the first two names of LIST:
# the tool's frame and ICO_RD_LIVE_CUT_PAIR, the frame it cuts to; a listed
# fixture that is absent or does not expand to its pinned SHA-256 FAILS) at
# the PowerVR phone's setting with the native draw on (ICO_RD_NATIVE_DRAW=1),
# through lavapipe.  The two frames posted in turn, 16 posts a shot, a cut
# marked at each shot's first:
#   clean   3 shots, no fault: 2 cuts, every window watched to its end, no
#           event and no whole-picture run (a real cut between two places
#           is not a side of the picture wrong)
#   fault   3 shots, the last one's cut alone marked (the pair's frame back
#           to the tool's, whose quiet redraws reproduce it: rd_flick_ab's
#           frame), with the planted side fault (DISPLAY's right quarter
#           magenta, rd_live_cut_fault) in its first 3 pictures: one event,
#           in cut 1's line, a side differing from the pictures before and
#           after it at the right edge's columns over every row, 3 pictures
#           from the cut's own; its picture kept in the event's pictures
#           (the tool's frame); at its check the verdict
#           line says its picture differs from its quiet redraw in a box at
#           the right quarter (the fault is play's alone), and the pair is
#           saved and there
#   bisect  7 shots with the bisect on (one switch a window in turn) and
#           the fault planted only in the windows drawn under its second
#           switch (the native draw's shared vertices off), started by the
#           tests' word: the tally names that switch with the one event, 2
#           windows under none and 1 under each other switch with none, no
#           window under two
#   wait    7 shots with the bisect on and no word, the fault in the second
#           cut alone (to the tool's frame, which redraws the whole of
#           DISPLAY: the pair's 4:3 frame leaves its outer columns, so a
#           quarter cleared on it stays and is no side wrong for a few
#           pictures): the bisect waits under none through cuts 1 and 2,
#           then rotates (none 2 cuts 1 event, each other switch 1 cut 0)
# The watch read the pictures at 35 x 16 tiles (the flicker watch's counts).
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" fxNames)
list(LENGTH fxNames nfx)
if(nfx LESS 2)
  message(FATAL_ERROR "the list ${LIST} names ${nfx} fixtures, not a pair")
endif()
list(GET fxNames 0 nameA)
list(GET fxNames 1 nameB)
rd_fixture_expand(${nameA} "${OUT}/fixtures" dumpA)
rd_fixture_expand(${nameB} "${OUT}/fixtures" dumpB)

set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(names0 "none")
set(names1 "the native draw's skinned and later-marked shared vertices off")
set(names2 "the descriptor sets bound one a call")
set(names3 "the driver's recording not timed")
set(names4 "the flicker watch's pass leaving DISPLAY as it found it")
foreach(mode clean fault bisect wait)
  set(pics "${OUT}/${mode}")
  file(MAKE_DIRECTORY "${pics}")
  set(shots 3)
  if(mode STREQUAL "bisect" OR mode STREQUAL "wait")
    set(shots 7)
  endif()
  # the reduction into the window off (ICO_RD_REDUCE_WINDOW=0, DISPLAY read
  # alone, as on a device whose table row holds the form back): at the
  # build's default the present samples SCENE on the tool's frame, the
  # watch reads SCENE as it does, and the planted fault, drawn on DISPLAY,
  # is never drawn (rd_live_flick.c cutFault: not on a picture read from
  # SCENE), so the fault run saw no event
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_VK_FAKE_LIMITS=moltenvk
                          ICO_RD_REDUCE_WINDOW=0
                          ICO_RD_NATIVE_DRAW=1 ICO_RD_LIVE_CUT=${mode}
                          "ICO_RD_LIVE_CUT_PAIR=${dumpB}"
                          "${TOOL}" "${dumpA}" "${OUT}/${mode}.png" ${args}
                          --render-thread on --live-check "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(mode STREQUAL "clean" AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(log "${OUT}/${mode}.txt")
  file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    # with the tool's "bench: live check:" lines: a CI log keeps no ${log}
    # (main's CI of 2026-12-03 failed this test with this line alone)
    string(REPLACE ";" "," outFlat "${out}")
    string(REGEX MATCHALL "bench: live check:[^\n]*" said "${outFlat}")
    string(REPLACE ";" "\n" said "${said}")
    message(FATAL_ERROR "${mode}: the run exited ${rc} (${log}):\n${said}")
  endif()
  # the watch read the pictures, at 35 x 16 tiles
  if(NOT out MATCHES "bench: live check: flicker watch in [0-9.]+ s: ([0-9]+) pictures watched \\(([0-9]+)x([0-9]+) tiles")
    message(FATAL_ERROR "${mode}: no counts of the watch: it did not run (${log})")
  endif()
  set(watched ${CMAKE_MATCH_1})
  if(NOT CMAKE_MATCH_2 EQUAL 35 OR NOT CMAKE_MATCH_3 EQUAL 16)
    message(FATAL_ERROR "${mode}: a grid of ${CMAKE_MATCH_2}x${CMAKE_MATCH_3}, not 35x16 (${log})")
  endif()
  math(EXPR posts "${shots} * 16")
  math(EXPR least "${posts} - 2")
  if(watched LESS least)
    message(FATAL_ERROR "${mode}: ${watched} pictures watched of ${posts} posted (${log})")
  endif()
  # the cut watch's counts over the sequence
  if(NOT out MATCHES "bench: live check: cut watch: the sequence: ([0-9]+) cuts? \\(([0-9]+) by the frame's cut snap, ([0-9]+) by its fade snap, ([0-9]+) by a stage change, ([0-9]+) by the tests' cut; ([0-9]+) watched to the window's end, ([0-9]+) to the next cut, ([0-9]+) to a picture not watched\\), ([0-9]+) events? ")
    message(FATAL_ERROR "${mode}: no counts of the cut watch (${log})")
  endif()
  set(windows ${CMAKE_MATCH_1})
  set(testCuts ${CMAKE_MATCH_5})
  set(full ${CMAKE_MATCH_6})
  set(events ${CMAKE_MATCH_9})
  # (CMake keeps nine groups: the line's second half by a match of its own)
  if(NOT out MATCHES "bench: live check: cut watch: the sequence: [^\n]* events? \\(([0-9]+) sides? differing from the pictures before and after it, ([0-9]+) held from the picture before the cut\\), ([0-9]+) whole-picture runs?; ([^\n]*)")
    message(FATAL_ERROR "${mode}: no counts of the cut watch's events (${log})")
  endif()
  set(side ${CMAKE_MATCH_1})
  set(whole ${CMAKE_MATCH_3})
  set(rest "${CMAKE_MATCH_4}")
  math(EXPR cuts "${shots} - 1")
  if(mode STREQUAL "fault")
    set(cuts 1)
  endif()
  if(NOT testCuts EQUAL cuts OR full LESS cuts)
    message(FATAL_ERROR "${mode}: ${testCuts} cuts marked (${cuts}), ${full} windows watched to "
                        "their end (at least ${cuts}) of ${windows} (${log})")
  endif()
  if(NOT out MATCHES "bench: live check: cut watch: cut 1: frame [0-9]+ \\(replay [0-9]+, stage -1, a cutscene; the tests' cut\\), 12 pictures watched from the picture before it \\(to the window's end\\), under none:")
    message(FATAL_ERROR "${mode}: no line of cut 1's window (${log})")
  endif()
  message(STATUS "${mode}: ${watched} pictures watched; ${windows} cuts (${testCuts} marked), "
                 "${events} events, ${whole} whole-picture runs; ${rest}")
  if(mode STREQUAL "clean")
    if(NOT events EQUAL 0 OR NOT whole EQUAL 0)
      message(FATAL_ERROR "clean: ${events} events and ${whole} whole-picture runs over cuts with "
                          "no fault (${log})")
    endif()
    continue()
  endif()
  if(mode STREQUAL "bisect")
    set(want "by the switch in force: ${names0} 2 cuts 0 events, ${names1} 1 cut 1 event, ${names2} 1 cut 0 events, ${names3} 1 cut 0 events, ${names4} 1 cut 0 events; 0 cuts with another switch inside; the bisect started after cut 0")
    string(FIND "${rest}" "${want}" at)
    if(at LESS 0 OR NOT events EQUAL 1)
      message(FATAL_ERROR "bisect: ${events} events; the tally is not the planted switch's alone: "
                          "${rest} (wanted: ${want}) (${log})")
    endif()
    continue()
  endif()
  if(mode STREQUAL "wait")
    # the bisect waits for the event under none (cut 2), then rotates
    set(want "by the switch in force: ${names0} 2 cuts 1 event, ${names1} 1 cut 0 events, ${names2} 1 cut 0 events, ${names3} 1 cut 0 events, ${names4} 1 cut 0 events; 0 cuts with another switch inside; the bisect started after cut 2")
    string(FIND "${rest}" "${want}" at)
    if(at LESS 0 OR NOT events EQUAL 1)
      message(FATAL_ERROR "wait: ${events} events; the bisect did not wait for the event under "
                          "none: ${rest} (wanted: ${want}) (${log})")
    endif()
    continue()
  endif()
  # the fault
  if(NOT events EQUAL 1 OR NOT side EQUAL 1)
    message(FATAL_ERROR "fault: ${events} events, ${side} sides (1 each) (${log})")
  endif()
  if(NOT out MATCHES "bench: live check: cut watch: cut 1: [^\n]*, under none: a side differing from the pictures before and after it: tile columns ([0-9]+)-34 of 35 \\(pixels [0-9]+-2364 of 2364\\), rows 0-15 of 16, 3 pictures from the cut's own [^\n]*; its picture: kept \\(replay [0-9]+, in the event's pictures\\)")
    message(FATAL_ERROR "fault: cut 1's line has no side at the right edge over 3 pictures with "
                        "its picture kept (${log})")
  endif()
  set(col0 ${CMAKE_MATCH_1})
  if(col0 LESS 24 OR col0 GREATER 27)
    message(FATAL_ERROR "fault: the side from column ${col0} (the right quarter: 26) (${log})")
  endif()
  if(NOT out MATCHES "the picture of frame [0-9]+ kept for cut 1: replay [0-9]+, 2364x1080 \\(the tool's frame\\)")
    message(FATAL_ERROR "fault: no picture of the tool's frame kept for cut 1 (${log})")
  endif()
  if(NOT out MATCHES "bench: live 1 \\| flicker event: cut 1: [^\n]*; its picture against its quiet redraw: differs: box ([0-9]+),([0-9]+)-([0-9]+),([0-9]+), ([0-9]+) pixels")
    message(FATAL_ERROR "fault: no verdict line with its picture differing from its quiet redraw "
                        "(${log})")
  endif()
  set(bx0 ${CMAKE_MATCH_1})
  set(bx1 ${CMAKE_MATCH_3})
  if(bx0 LESS 1700 OR bx1 LESS 2300)
    message(FATAL_ERROR "fault: the difference's box from x ${bx0} to ${bx1} (the right quarter: "
                        "1773 to 2364) (${log})")
  endif()
  if(NOT out MATCHES "bench: live 1 \\| the difference saved: written: ([^ ]+) and ([^ ]+), the frame")
    message(FATAL_ERROR "fault: the differing pair was not saved (${log})")
  endif()
  foreach(f "${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
    if(NOT EXISTS "${f}")
      message(FATAL_ERROR "fault: the saved picture ${f} is not there")
    endif()
  endforeach()
  message(STATUS "fault: the side from column ${col0}, its picture's box x ${bx0} to ${bx1}")
endforeach()
