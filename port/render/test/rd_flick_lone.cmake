# rd_flick_lone: the flicker watch's lone picture's rule end to end on each
# backend that offers the watch (port/platform/flick_watch.h, "the lone
# picture's rule"; port/render/rd_live_flick.h; rd_bench_live.h "the tests'
# flicker sequence"): rd_replay_tool --render-thread on --live-check DIR
# with ICO_RD_LIVE_FLICK over the first fixture LIST names (a listed
# fixture that is absent or does not expand to its pinned SHA-256 FAILS) at
# the PowerVR phone's setting with the native draw on (ICO_RD_NATIVE_DRAW=1),
# through lavapipe (Vulkan) and llvmpipe (OpenGL ES).  The frame is posted
# 21 times:
#   clean  no fault: no lone picture, no event
#   lone   the native draw's fault (a native draw of 64 triangles or more
#          draws nothing, rd_native.h rd__native_fault_frames) in picture 7
#          alone: lone picture 1 at the fault's frame, its tiles inside the
#          fault's box, one lone picture counted, and the jump's rule's one
#          event (back after 1 picture)
# Both: the watch read every picture but the last two (whose frame slots are
# not recycled) at 35 x 16 tiles.  A backend with no device (77): SKIP on
# it, FAIL when neither ran.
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
  message(FATAL_ERROR "the list ${LIST} names no fixture")
endif()
list(GET fxNames 0 name)
rd_fixture_expand(${name} "${OUT}/fixtures" dump)

set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(posts 21)
set(ran 0)
foreach(be vulkan opengles)
  set(skipped 0)
  foreach(mode clean lone)
    set(pics "${OUT}/${be}-${mode}")
    file(MAKE_DIRECTORY "${pics}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RHI_BACKEND=${be}
                            ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_NATIVE_DRAW=1
                            ICO_RD_LIVE_FLICK=${mode} ICO_RD_PRESENT_SCENE=0
                            "${TOOL}" "${dump}" "${OUT}/${be}-${mode}.png" ${args}
                            --render-thread on --live-check "${pics}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(mode STREQUAL "clean" AND rc EQUAL 77)
      message(STATUS "SKIP on ${be}: no device: ${err}")
      set(skipped 1)
      break()
    endif()
    set(log "${OUT}/${be}-${mode}.txt")
    file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "${dump} (${be}, ${mode}): the run exited ${rc} (${log})")
    endif()
    if(NOT out MATCHES "bench: live check: flicker watch in [0-9.]+ s: ([0-9]+) pictures watched \\(([0-9]+)x([0-9]+) tiles, [^\n]*; ([0-9]+) jumps \\([0-9]+ armed, [0-9]+ past the bounds\\), ([0-9]+) events")
      message(FATAL_ERROR "${dump} (${be}, ${mode}): no counts of the watch: it did not run (${log})")
    endif()
    set(watched ${CMAKE_MATCH_1})
    set(gx ${CMAKE_MATCH_2})
    set(gy ${CMAKE_MATCH_3})
    set(events ${CMAKE_MATCH_5})
    math(EXPR least "${posts} - 2")
    if(watched LESS least OR NOT gx EQUAL 35 OR NOT gy EQUAL 16)
      message(FATAL_ERROR "${dump} (${be}, ${mode}): ${watched} pictures watched of ${posts} "
                          "(at least ${least}) at ${gx}x${gy} tiles (35x16) (${log})")
    endif()
    if(NOT out MATCHES "bench: live check: flicker watch: lone pictures in [0-9.]+ s: ([0-9]+) of ([0-9]+) pictures looked at")
      message(FATAL_ERROR "${dump} (${be}, ${mode}): no lone pictures' counts (${log})")
    endif()
    set(lone ${CMAKE_MATCH_1})
    set(looked ${CMAKE_MATCH_2})
    math(EXPR leastLooked "${watched} - 2")
    if(looked LESS leastLooked)
      message(FATAL_ERROR "${dump} (${be}, ${mode}): ${looked} pictures looked at of ${watched} "
                          "watched (each between two watched) (${log})")
    endif()
    if(mode STREQUAL "clean")
      if(NOT lone EQUAL 0 OR NOT events EQUAL 0)
        message(FATAL_ERROR "${dump} (${be}, clean): ${lone} lone pictures and ${events} events "
                            "in a sequence of one frame with no fault (${log})")
      endif()
      continue()
    endif()
    if(NOT out MATCHES "the fault in frames ([0-9]+) to ([0-9]+) \\(pictures 7 to 7\\)")
      message(FATAL_ERROR "${dump} (${be}, lone): the fault was not set in one picture (${log})")
    endif()
    set(first ${CMAKE_MATCH_1})
    if(NOT lone EQUAL 1 OR NOT events EQUAL 1)
      message(FATAL_ERROR "${dump} (${be}, lone): ${lone} lone pictures and ${events} events (1 "
                          "each) (${log})")
    endif()
    if(NOT out MATCHES "bench: live check: flicker watch: lone picture 1: frame ([0-9]+) \\(replay [0-9]+, stage -?[0-9]+\\), ([0-9]+) tiles ([0-9]+),([0-9]+)-([0-9]+),([0-9]+) of 35x16, steps of ([0-9]+) levels each way")
      message(FATAL_ERROR "${dump} (${be}, lone): no lone picture line (${log})")
    endif()
    set(lf ${CMAKE_MATCH_1})
    set(lt ${CMAKE_MATCH_2})
    set(ljump ${CMAKE_MATCH_7})
    if(NOT lf EQUAL first OR lt LESS 6 OR ljump LESS 8)
      message(FATAL_ERROR "${dump} (${be}, lone): lone picture at frame ${lf} (the fault's "
                          "${first}), ${lt} tiles (6 at least), steps of ${ljump} (8 at least) "
                          "(${log})")
    endif()
    message(STATUS "${dump} (${be}, lone): lone picture 1 at frame ${lf}, ${lt} tiles, steps of "
                   "${ljump} levels; ${watched} pictures watched, ${looked} looked at")
  endforeach()
  if(NOT skipped)
    math(EXPR ran "${ran} + 1")
  endif()
endforeach()
if(ran EQUAL 0)
  message(FATAL_ERROR "rd_flick_lone: no backend ran")
endif()
