# rd_reduce_window_ab: the reduction drawn straight into the window's image
# (port/render/rd_reduce_window.c; docs/port/RENDER_PERF_4.md "The reduction into the window")
# against the reduction into DISPLAY, on every fixture of the list
# (port/render/test/fixtures/lists/reduce_window.txt), rd_replay_tool with --stats --traffic at the
# Pixel 4 XL's setting (Enhanced presented at 3040x1440, full height, Full pixel, the tile class's fakes, the
# VkRenderPass path), in two forms: upright, and turned (ICO_VK_FAKE_TRANSFORM=90 with the present
# turned in one pass, ICO_RD_TURN_ALL=1: the phone's pre-rotated swapchain).  Run A
# ICO_RD_REDUCE_WINDOW=0 against run B unset (the default).  Per fixture and form: the presented
# picture the same bytes, B's traffic at least one pass fewer than A's wherever B took the form (its line
# "reduce window: the reduction drawn into").  Over the list at least one take
# in each form (the path ran).  On the first fixture taken, run C ICO_RD_REDUCE_WINDOW=sabotage
# (the map moved one SCENE texel) must change the picture.  On the list's first fixture, in each
# form, run L is run A with --present-linear (the present of one texel a pixel read with the
# settings' linear filter, as before the nearest read; rd_present.c): its picture A's byte for byte
# (each pixel centre on a texel centre: the nearest read is the texel the linear one gave), and the
# tool's "present: N read linear at one texel a pixel" with N above 0 (the path ran).  No device:
# SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --full-height --full-pixel --present 3040x1440 --stats --traffic)
set(env ICO_VK_FAKE_VENDOR=0x5143 ICO_VK_FAKE_ADRENO=1 ICO_VK_FAKE_NO_DST=1 ICO_VK_LEGACY_PASSES=1)
set(env_up ICO_VK_FAKE_TRANSFORM=)
set(env_turn ICO_VK_FAKE_TRANSFORM=90 ICO_RD_TURN_ALL=1)
set(passRe "traffic: total \\(MB of 2\\^20 bytes\\): ([0-9]+) passes")
set(failures 0)
set(first TRUE)
set(sabDone FALSE)
foreach(form up turn)
  set(taken_${form} 0)
endforeach()
set(linearDone FALSE)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  foreach(form up turn)
    set(arms a b)
    if(NOT linearDone)
      list(APPEND arms l) # the linear read at one texel a pixel, on the first fixture
    endif()
    foreach(arm IN LISTS arms)
      set(extra "")
      if(arm STREQUAL "a")
        set(sw ICO_RD_REDUCE_WINDOW=0)
      elseif(arm STREQUAL "l")
        set(sw ICO_RD_REDUCE_WINDOW=0)
        set(extra --present-linear)
      elseif(arm STREQUAL "b")
        set(sw ICO_RD_REDUCE_WINDOW=)
      else()
        set(sw ICO_RD_REDUCE_WINDOW=sabotage)
      endif()
      set(png "${OUT}/${name}-${form}-${arm}.png")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${env_${form}} ${sw} "${TOOL}"
                              "${dump}" "${png}" ${args} ${extra}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(first AND rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      set(first FALSE)
      file(WRITE "${OUT}/${name}-${form}-${arm}.txt" "${out}\n--- stderr ---\n${err}")
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${name} ${form} ${arm}: exit ${rc} (${OUT}/${name}-${form}-${arm}.txt)")
        math(EXPR failures "${failures} + 1")
        break()
      endif()
      if(NOT "${out}" MATCHES "${passRe}")
        message(SEND_ERROR "${name} ${form} ${arm}: no traffic total")
        math(EXPR failures "${failures} + 1")
        break()
      endif()
      set(passes_${arm} "${CMAKE_MATCH_1}")
      set(err_${arm} "${err}")
      set(took_${arm} FALSE)
      if("${out}${err}" MATCHES "reduce window: the reduction drawn into")
        set(took_${arm} TRUE)
      endif()
      if(arm STREQUAL "b" AND took_b AND NOT sabDone)
        list(APPEND arms c) # the sabotage once, where the form was taken
      endif()
    endforeach()
    if("l" IN_LIST arms)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}-${form}-a.png"
                              "${OUT}/${name}-${form}-l.png" RESULT_VARIABLE same)
      if(NOT err_l MATCHES "present: ([0-9]+) read linear at one texel a pixel" OR
         CMAKE_MATCH_1 EQUAL 0)
        message(SEND_ERROR "${name} ${form}: --present-linear read no present linear at one "
                           "texel a pixel (the path did not run)")
        math(EXPR failures "${failures} + 1")
      elseif(NOT same EQUAL 0)
        message(SEND_ERROR "${name} ${form}: the nearest read at one texel a pixel differs from "
                           "the linear read")
        math(EXPR failures "${failures} + 1")
      else()
        message(STATUS "${name} ${form}: one texel a pixel: nearest and linear the same bytes")
      endif()
    endif()
    if(took_a)
      message(SEND_ERROR "${name} ${form}: taken with ICO_RD_REDUCE_WINDOW=0")
      math(EXPR failures "${failures} + 1")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}-${form}-a.png"
                            "${OUT}/${name}-${form}-b.png" RESULT_VARIABLE same)
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name} ${form}: the presented picture differs")
      math(EXPR failures "${failures} + 1")
    endif()
    # refused at the present, DISPLAY is drawn in the present's own list, which the ledger of the
    # replay does not hold: the passes are compared where the form was taken
    # (a black clear of DISPLAY flushed as a pass of its own goes with the reduction's pass)
    set(fewer TRUE)
    if(took_b)
      math(EXPR taken_${form} "${taken_${form}} + 1")
      math(EXPR want "${passes_a} - 1")
      if(passes_b GREATER want)
        set(fewer FALSE)
      endif()
    endif()
    if(NOT fewer)
      message(SEND_ERROR "${name} ${form}: ${passes_b} passes against ${passes_a} (taken: ${took_b})")
      math(EXPR failures "${failures} + 1")
    endif()
    if("c" IN_LIST arms)
      set(sabDone TRUE)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}-${form}-a.png"
                              "${OUT}/${name}-${form}-c.png" RESULT_VARIABLE same)
      if(same EQUAL 0)
        message(SEND_ERROR "${name} ${form}: the sabotage did not change the picture")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    message(STATUS "${name} ${form}: passes ${passes_a} -> ${passes_b}, taken ${took_b}")
  endforeach()
  set(linearDone TRUE)
endforeach()
foreach(form up turn)
  if(taken_${form} EQUAL 0)
    message(SEND_ERROR "${form}: no fixture took the form (the path did not run)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT sabDone)
  message(SEND_ERROR "the sabotage never ran")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_reduce_window_ab: ${failures} failure(s)")
endif()
message(STATUS "rd_reduce_window_ab: passed (taken up ${taken_up}, turned ${taken_turn})")
