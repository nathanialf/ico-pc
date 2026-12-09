# rd_flick_ab: the flicker watch end to end, on the host (port/render/
# rd_live_flick.h, port/platform/flick_watch.h, port/render/rd_bench_live.h
# "the tests' flicker sequence"): rd_replay_tool --render-thread on
# --live-check DIR with ICO_RD_LIVE_FLICK over the first fixture LIST names
# (a listed fixture that is absent or does not expand to its pinned SHA-256
# FAILS) at the PowerVR phone's setting with the native draw on
# (ICO_RD_NATIVE_DRAW=1), through lavapipe.  The frame is posted 21 times:
#   fault  the native draw's fault (a native draw of 64 triangles or more
#          draws nothing, rd_native.h rd__native_fault_frames) in pictures 7
#          to 9 alone: one event, its first picture the first of the
#          fault's frames, back after 3 pictures, its picture kept inside
#          the jump (one of the fault's frames); at its check the verdict
#          line names the native draw's command outside the gate in its
#          quiet redraw too (the frame carries the fault), both pictures
#          saved and there, and the end line counts 1 seen, 1 kept, 1 with
#          a verdict
#   clean  the same sequence without the fault: no jump and no event
#   (both with the reduction into the window off, ICO_RD_REDUCE_WINDOW=0,
#   as on a device whose table row holds it back: every picture's
#   reduction is drawn into DISPLAY and the watch reads DISPLAY alone)
#   window the fault's sequence at the build's default, the reduction
#          drawn straight into the window's image (rd_reduce_window.h,
#          RD_REDUCE_WINDOW_DEFAULT; the present from SCENE's exact form):
#          the watch reads SCENE through the reduction's steps as the
#          present does on those pictures (more than half the pictures
#          watched), and the fault is caught as in the fault run (the same
#          assertions)
#   scene  the fault's sequence with the present from SCENE on
#          (ICO_RD_PRESENT_SCENE=1, set here: off by default on every
#          device; rd_present_scene.c: the reduction not drawn, the present
#          sampling SCENE): the watch reads SCENE as the present does on
#          those pictures (the 10 s line's "of SCENE through the reduction's
#          steps" more than half the pictures watched; the clean and fault
#          runs none), at the same tiles and cost,
#          and the fault is caught as in the fault run (the same
#          assertions): the live check's picture is DISPLAY drawn from SCENE
#          in its present's list (rd_live_pic.c), the bytes its quiet
#          redraw's read of DISPLAY gets
# Both: the watch read every picture but the last two (whose frame slots
# are not recycled) at 35 x 16 tiles and at most 2560 bytes a picture
# (flick_watch.h ICO_FLICK_BYTES_MAX), the cost bound; its pass, by the
# RHI's traffic counters around it (rhi_traffic.h, the counters the perf
# lines' "stores" come from): one render pass and one draw a picture,
# storing the tile target's 2240 bytes and loading none, reading 35840
# texels (16 taps of four a tile, at most flick_watch.h
# ICO_FLICK_TEXELS_MAX's 40960); its GPU time is said as measured or not
# (lavapipe's timing is not the phone's: not asserted).  No device (77):
# SKIP.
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
foreach(mode clean fault window scene)
  set(pics "${OUT}/${mode}")
  file(MAKE_DIRECTORY "${pics}")
  set(flick ${mode})
  set(sceneOn 0)
  set(rwin 0)
  if(mode STREQUAL "scene")
    set(flick fault)
    set(sceneOn 1)
  elseif(mode STREQUAL "window")
    set(flick fault)
    set(rwin "")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_VK_FAKE_LIMITS=moltenvk
                          ICO_RD_NATIVE_DRAW=1 ICO_RD_LIVE_FLICK=${flick}
                          ICO_RD_PRESENT_SCENE=${sceneOn} ICO_RD_REDUCE_WINDOW=${rwin}
                          "${TOOL}" "${dump}" "${OUT}/${mode}.png" ${args}
                          --render-thread on --live-check "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(mode STREQUAL "clean" AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(log "${OUT}/${mode}.txt")
  file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${dump} (${mode}): the run exited ${rc} (${log})")
  endif()
  # the watch ran on the pictures, at its cost bound
  if(NOT out MATCHES "bench: live check: flicker watch in [0-9.]+ s: ([0-9]+) pictures watched \\(([0-9]+)x([0-9]+) tiles, ([0-9]+) bytes read back a picture, [0-9.]+ ms of the render thread a picture\\), [0-9]+ not watched; ([^\n]*)")
    message(FATAL_ERROR "${dump} (${mode}): no counts of the watch: it did not run (${log})")
  endif()
  set(watched ${CMAKE_MATCH_1})
  set(gx ${CMAKE_MATCH_2})
  set(gy ${CMAKE_MATCH_3})
  set(bytes ${CMAKE_MATCH_4})
  set(rest "${CMAKE_MATCH_5}")
  if(NOT rest MATCHES "^([0-9]+) jumps \\(([0-9]+) armed, [0-9]+ past the bounds\\), ([0-9]+) events, ([0-9]+) pictures kept in the jump")
    message(FATAL_ERROR "${dump} (${mode}): the watch's counts unread: ${rest} (${log})")
  endif()
  set(jumps ${CMAKE_MATCH_1})
  set(armed ${CMAKE_MATCH_2})
  set(events ${CMAKE_MATCH_3})
  set(kept ${CMAKE_MATCH_4})
  math(EXPR least "${posts} - 2")
  if(watched LESS least)
    message(FATAL_ERROR "${dump} (${mode}): ${watched} pictures watched of ${posts} posted (at "
                        "least ${least}: every one whose frame slot was recycled) (${log})")
  endif()
  if(NOT gx EQUAL 35 OR NOT gy EQUAL 16)
    message(FATAL_ERROR "${dump} (${mode}): a grid of ${gx}x${gy}, not 35x16 at 2364x1080 (${log})")
  endif()
  math(EXPR want "${gx} * ${gy} * 4")
  if(NOT bytes EQUAL want OR bytes GREATER 2560)
    message(FATAL_ERROR "${dump} (${mode}): ${bytes} bytes read back a picture (the bound 2560, "
                        "the grid's ${want}) (${log})")
  endif()
  # the pass's own counters, a picture watched, and the pictures' sources
  if(NOT rest MATCHES "; its pass a picture: ([0-9.]+) render passes, ([0-9.]+) draws, ([0-9]+) bytes stored, ([0-9]+) loaded, ([0-9]+) texels read \\(of DISPLAY ([0-9]+) pictures, of SCENE through the reduction's steps ([0-9]+)\\); on the GPU ([^\n]*)")
    message(FATAL_ERROR "${dump} (${mode}): the watch's pass counters unread: ${rest} (${log})")
  endif()
  set(passes "${CMAKE_MATCH_1}")
  set(draws "${CMAKE_MATCH_2}")
  set(stored ${CMAKE_MATCH_3})
  set(loaded ${CMAKE_MATCH_4})
  set(texels ${CMAKE_MATCH_5})
  set(fromDisplay ${CMAKE_MATCH_6})
  set(fromScene ${CMAKE_MATCH_7})
  set(gpu "${CMAKE_MATCH_8}")
  math(EXPR wantTexels "${gx} * ${gy} * 16 * 4")
  if(NOT passes STREQUAL "1.0" OR NOT draws STREQUAL "1.0" OR NOT stored EQUAL want OR
     NOT loaded EQUAL 0 OR NOT texels EQUAL wantTexels OR texels GREATER 40960)
    message(FATAL_ERROR "${dump} (${mode}): the watch's pass a picture: ${passes} render passes, "
                        "${draws} draws, ${stored} bytes stored (the tile target's ${want}), "
                        "${loaded} loaded (none), ${texels} texels read (${wantTexels}, at most "
                        "40960) (${log})")
  endif()
  math(EXPR sources "${fromDisplay} + ${fromScene}")
  if(NOT sources EQUAL watched)
    message(FATAL_ERROR "${dump} (${mode}): ${fromDisplay} pictures read from DISPLAY and "
                        "${fromScene} from SCENE, not the ${watched} watched (${log})")
  endif()
  if(mode STREQUAL "scene")
    # (the renderer's lines on either stream)
    if(NOT "${out}${err}" MATCHES "present from SCENE: on \\(ICO_RD_PRESENT_SCENE=1\\)" OR
       NOT "${out}${err}" MATCHES "present from SCENE: the reduction not drawn \\(frame")
      message(FATAL_ERROR "${dump} (scene): the present from SCENE was not on or never taken "
                          "(${log})")
    endif()
    math(EXPR twice "${fromScene} * 2")
    if(NOT twice GREATER watched)
      message(FATAL_ERROR "${dump} (scene): ${fromScene} of ${watched} pictures watched read "
                          "from SCENE (more than half: the present from SCENE's pictures are "
                          "watched) (${log})")
    endif()
  elseif(mode STREQUAL "window")
    if(NOT "${out}${err}" MATCHES "reduce window: [^\n]*: on \\(the build's default\\)" OR
       NOT "${out}${err}" MATCHES "present from SCENE: the reduction not drawn \\(frame")
      message(FATAL_ERROR "${dump} (window): the reduction into the window was not on by the "
                          "build's default or never taken (${log})")
    endif()
    math(EXPR twice "${fromScene} * 2")
    if(NOT twice GREATER watched)
      message(FATAL_ERROR "${dump} (window): ${fromScene} of ${watched} pictures watched read "
                          "from SCENE (more than half: the reduction into the window's pictures "
                          "are watched) (${log})")
    endif()
  elseif(NOT fromScene EQUAL 0)
    message(FATAL_ERROR "${dump} (${mode}): ${fromScene} pictures read from SCENE with the "
                        "present from SCENE and the reduction into the window off (${log})")
  endif()
  message(STATUS "${dump} (${mode}): ${watched} pictures watched (${fromDisplay} from DISPLAY, "
                 "${fromScene} from SCENE) at ${gx}x${gy} tiles, ${bytes} "
                 "bytes a picture; its pass ${stored} bytes stored, ${texels} texels read, on "
                 "the GPU ${gpu}; ${jumps} jumps, ${events} events")
  if(mode STREQUAL "clean")
    if(NOT jumps EQUAL 0 OR NOT events EQUAL 0)
      message(FATAL_ERROR "${dump} (clean): ${jumps} jumps and ${events} events in a sequence of "
                          "one frame with no fault (${log})")
    endif()
    if(out MATCHES "flicker watch: event ")
      message(FATAL_ERROR "${dump} (clean): an event said (${log})")
    endif()
    continue()
  endif()
  # the fault (the fault, window and scene runs)
  if(NOT out MATCHES "the fault in frames ([0-9]+) to ([0-9]+) \\(pictures 7 to 9\\)")
    message(FATAL_ERROR "${dump} (${mode}): the fault was not set (${log})")
  endif()
  set(first ${CMAKE_MATCH_1})
  set(last ${CMAKE_MATCH_2})
  if(NOT events EQUAL 1 OR NOT armed EQUAL 1 OR NOT kept EQUAL 1)
    message(FATAL_ERROR "${dump} (${mode}): ${events} events, ${armed} armed, ${kept} kept in the "
                        "jump (1 each) (${log})")
  endif()
  if(NOT out MATCHES "bench: live check: flicker watch: event 1: frame ([0-9]+) \\(replay [0-9]+\\), tiles [0-9]+,[0-9]+-[0-9]+,[0-9]+ of 35x16 \\(pixels [^)]*\\), ([0-9]+) tiles?, a jump of ([0-9]+) levels [^\n]*, back after ([0-9]+) pictures? \\(replay [0-9]+\\); [^\n]*; its picture: kept \\(replay [0-9]+, in the jump: the picture shows it\\)")
    message(FATAL_ERROR "${dump} (${mode}): no event line with its picture kept in the jump (${log})")
  endif()
  set(evFrame ${CMAKE_MATCH_1})
  set(evTiles ${CMAKE_MATCH_2})
  set(evJump ${CMAKE_MATCH_3})
  set(evBack ${CMAKE_MATCH_4})
  if(NOT evFrame EQUAL first OR NOT evBack EQUAL 3)
    message(FATAL_ERROR "${dump} (${mode}): the event begins at frame ${evFrame} and is back after "
                        "${evBack} pictures (the fault: frames ${first} to ${last}) (${log})")
  endif()
  if(evJump LESS 6)
    message(FATAL_ERROR "${dump} (${mode}): a jump of ${evJump} levels, under the rule's 6 (${log})")
  endif()
  if(NOT out MATCHES "the picture of frame ([0-9]+) kept for flicker event 1")
    message(FATAL_ERROR "${dump} (${mode}): no picture kept for the event (${log})")
  endif()
  set(keptFrame ${CMAKE_MATCH_1})
  if(keptFrame LESS first OR keptFrame GREATER last)
    message(FATAL_ERROR "${dump} (${mode}): the kept picture is frame ${keptFrame}, outside the "
                        "fault's ${first} to ${last} (${log})")
  endif()
  if(NOT out MATCHES "bench: live 1 \\| flicker event: event 1: [^\n]*; its picture against its quiet redraw: ([^;]*); the native draw against the reference path: OUTSIDE the gate in its quiet redraw too: the command: (list [0-9]+ command [0-9]+[^\n]*)")
    message(FATAL_ERROR "${dump} (${mode}): no verdict line naming the native draw's command "
                        "(${log})")
  endif()
  set(picVerdict "${CMAKE_MATCH_1}")
  set(command "${CMAKE_MATCH_2}")
  if(NOT picVerdict STREQUAL "the same bytes (the frame draws it so)")
    message(FATAL_ERROR "${dump} (${mode}): its picture against its quiet redraw: ${picVerdict} "
                        "(the frame carries the fault: the same bytes) (${log})")
  endif()
  if(NOT out MATCHES "bench: live 1 \\| the native draw's difference saved: written: ([^ ]+) and ([^ ]+), the frame")
    message(FATAL_ERROR "${dump} (${mode}): the differing pair was not saved (${log})")
  endif()
  foreach(f "${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
    if(NOT EXISTS "${f}")
      message(FATAL_ERROR "${dump} (${mode}): the saved picture ${f} is not there")
    endif()
  endforeach()
  if(NOT out MATCHES "bench: live check: done: [^\n]*; flicker events: 1 seen in play, 1 with a picture kept, 1 with a verdict")
    message(FATAL_ERROR "${dump} (${mode}): the end line does not count the event (${log})")
  endif()
  message(STATUS "${dump} (${mode}): event 1 at frame ${evFrame}, ${evTiles} tiles, a jump of "
                 "${evJump} levels, back after 3; its picture frame ${keptFrame}; the command: "
                 "${command}")
endforeach()
