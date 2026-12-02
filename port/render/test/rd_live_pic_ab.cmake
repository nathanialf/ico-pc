# rd_live_pic_ab: the live picture check (port/render/rd_live_pic.h, the
# picture as play drew it; port/render/rd_bench_live.h, its quiet redraws)
# over a dump through rd_replay_tool --render-thread on --live-check DIR on
# lavapipe: the frame posted six times back to back with the render and
# submit threads on, the live picture (DISPLAY copied in its present's list,
# read at its frame slot's recycle with no wait) taken and compared with the
# frame's quiet redraws.  Each dump runs twice:
#   as it is   the run exits 0, says the picture was taken ("taken as play
#              drew it": the path ran), and its verdict is never "differs
#              from its quiet redraw"; over the dumps at least one verdict is
#              "the same bytes as its quiet redraw" (byte-identical with the
#              threads on)
#   the fake   ICO_RD_LIVE_FAKE=1 (a 16x16 block of the live picture
#              inverted at a third of its width and height): the verdict is
#              "differs from its quiet redraw" with exactly that box and 256
#              pixels, its two pictures written ("the difference saved:
#              written: A and B", both there), and the why's condition line
#              names no condition (none gives the live picture); on a
#              fixture the why may stop at the check's 40 s bound (exit 1)
#              with none of the conditions tried giving it, and DUMP's (when
#              there) must reach the verdict
# The dumps: DUMP (rd_pixel's, may be absent) at the tool's own setting with
# a 640x480 present, and the fixtures LIST names (a listed fixture that is
# absent or does not expand to its pinned SHA-256 FAILS) at the PowerVR
# phone's setting as they are, the fake at the tool's own setting with a
# 640x480 present: the why redraws the frame three times a condition (every
# exact row of the bench a condition), and at 2364x1080 on lavapipe that
# passed the bench's 40 s cap (ICO_LIVE_CAP_MS) before the last condition, so
# the run stopped there and exited 1 (fx-phone-4657); the fake's
# catch, box, save and why are the check's own, not the setting's.  No device
# (77): SKIP.
# -DTOOL=<rd_replay_tool> -DDUMP=<rddump> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
set(dumps "")
if(DUMP AND EXISTS "${DUMP}")
  list(APPEND dumps "${DUMP}")
endif()
rd_fixture_list("${LIST}" fxNames)
foreach(name IN LISTS fxNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(STATUS "SKIP: no dump is here")
  return()
endif()

set(first TRUE)
set(sameSeen 0)
set(fullWhy 0)
math(EXPR last "${ndumps} - 1")
foreach(i RANGE ${last})
  list(GET dumps ${i} dump)
  if(dump STREQUAL "${DUMP}")
    set(envs "")
    set(args --present 640x480)
  else()
    set(envs ICO_VK_FAKE_LIMITS=moltenvk)
    set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
  endif()
  foreach(fake 0 1)
    if(fake EQUAL 1 AND NOT dump STREQUAL "${DUMP}")
      set(args --present 640x480) # the why inside the bench's cap (above)
    endif()
    set(pics "${OUT}/pics${i}-${fake}")
    file(MAKE_DIRECTORY "${pics}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${envs} ICO_RD_LIVE_FAKE=${fake}
                            "${TOOL}" "${dump}" "${OUT}/d${i}-${fake}.png" ${args}
                            --render-thread on --live-check "${pics}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(first AND rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(first FALSE)
    set(log "${OUT}/d${i}-${fake}.txt")
    file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
    # the fake on a fixture: the why may stop at the check's own time bound (ICO_LIVE_CAP_MS,
    # 40 s, fixed): fx-phone-4657's redraw takes about 0.5 s on lavapipe at any present size, so
    # three rounds of its 43 conditions do not fit (26 tried); the tool then exits 1.  Taken
    # there alone, with no tried condition giving the live picture; the full verdict is
    # required of DUMP's fake below
    set(capped FALSE)
    if(NOT rc EQUAL 0 AND fake EQUAL 1 AND NOT dump STREQUAL "${DUMP}" AND
       out MATCHES "bench: live check: stopped at the bench's time cap")
      set(capped TRUE)
    elseif(NOT rc EQUAL 0)
      message(FATAL_ERROR "${dump} (fake ${fake}): the run exited ${rc} (${log}):\n${out}")
    endif()
    if(NOT out MATCHES "bench: live check: the picture of frame [0-9]+ taken as play drew it: replay [0-9]+, ([0-9]+)x([0-9]+)")
      message(FATAL_ERROR "${dump} (fake ${fake}): no live picture taken (${log})")
    endif()
    set(w ${CMAKE_MATCH_1})
    set(h ${CMAKE_MATCH_2})
    if(NOT out MATCHES "bench: live 1 of 1: frame [0-9]+ \\(replay [0-9]+, [0-9]+x[0-9]+\\): ([^;\n]*)")
      message(FATAL_ERROR "${dump} (fake ${fake}): no verdict line (${log})")
    endif()
    set(verdict "${CMAKE_MATCH_1}")
    if(fake EQUAL 0)
      if(verdict MATCHES "^differs from its quiet redraw")
        message(FATAL_ERROR "${dump}: the live picture differs from its quiet redraw with "
                            "nothing faked: ${verdict} (${log})")
      endif()
      if(verdict MATCHES "^the same bytes as its quiet redraw")
        math(EXPR sameSeen "${sameSeen} + 1")
      endif()
      message(STATUS "${dump}: the live picture against its quiet redraw: ${verdict}")
      continue()
    endif()
    if(NOT out MATCHES "\\(the tests' fake: a 16x16 block inverted")
      message(FATAL_ERROR "${dump}: the fake was not applied (${log})")
    endif()
    math(EXPR x0 "${w} / 3")
    math(EXPR y0 "${h} / 3")
    math(EXPR x1 "${x0} + 16")
    math(EXPR y1 "${y0} + 16")
    if(NOT verdict STREQUAL "differs from its quiet redraw: box ${x0},${y0}-${x1},${y1}, 256 pixels")
      message(FATAL_ERROR "${dump}: the fake not caught and boxed: ${verdict}, want the box "
                          "${x0},${y0}-${x1},${y1} and 256 pixels (${log})")
    endif()
    if(NOT out MATCHES "bench: live 1 \\| the difference saved: written: ([^ ]+) and ([^ ]+), the frame")
      message(FATAL_ERROR "${dump}: the fake's difference was not saved (${log})")
    endif()
    foreach(f "${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
      if(NOT EXISTS "${f}")
        message(FATAL_ERROR "${dump}: the saved picture ${f} is not there")
      endif()
    endforeach()
    if(capped)
      if(NOT out MATCHES "bench: live 1 \\| why \\(which condition gives the live picture, [0-9]+ rounds each\\): stopped at the bench's time cap after ([0-9]+) of [0-9]+ conditions: no verdict \\(of those tried: 0 give the live picture every round, 0 in some\\)" OR CMAKE_MATCH_1 LESS 1)
        message(FATAL_ERROR "${dump}: the fake's why, stopped at the time cap, named a condition "
                            "or tried none (${log})")
      endif()
      message(STATUS "${dump}: the fake's why stopped at the time cap after ${CMAKE_MATCH_1} "
                     "conditions, none of them the live picture")
    elseif(NOT out MATCHES "bench: live 1 \\| why \\(which condition gives the live picture, [0-9]+ rounds each\\): [^\n]*none of them gives the live picture")
      message(FATAL_ERROR "${dump}: the fake's why named a condition or did not run (${log})")
    else()
      math(EXPR fullWhy "${fullWhy} + 1")
    endif()
    message(STATUS "${dump}: the fake caught, boxed (${x0},${y0}-${x1},${y1}) and saved")
  endforeach()
endforeach()
if(DUMP AND EXISTS "${DUMP}" AND fullWhy EQUAL 0)
  message(FATAL_ERROR "no fake's why ran to its verdict (DUMP's must)")
endif()
if(sameSeen EQUAL 0)
  message(FATAL_ERROR "no dump's live picture was compared byte for byte with its quiet redraw "
                      "(every verdict above is a \"not compared\")")
endif()
