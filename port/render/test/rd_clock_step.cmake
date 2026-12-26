# rd_clock_step: the graphics driver's clock steps while pictures are drawn
# (rd_perf_clock.h, rd_perf_gap.h; docs/port/PIPELINES.md, "What ends the
# trials"): rd_replay_tool --stats --gpu-repeat 12 over the frame of LIST on
# llvmpipe's OpenGL with ICO_GL_FAKE_CLOCK_STEP, once as a virtual graphics
# device (ICO_GL_FAKE_LATE_COMPILE_MS) and once as one with a driver of its own.
#   back    the time goes back between two pictures: the virtual device says "not
#           taken as a reset" and stops nothing, the other "every trial stopped"
#           for the reset's sign
#   ahead   the time goes 3.94 s ahead between two pictures: on the virtual
#           device no gap has it, on the other the longest gap does
#   inside  the same within a picture: on the virtual device no picture's GPU time
#           has it, on the other the longest picture does
# The other device's arm shows that the step was made.  The step back is longer
# than the replays of a loaded machine or of a sanitizer's build take, since only
# a picture that begins before the one before it began tells of one.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DOUT=<a folder the test may write> -DLIST=<list>
# -DFIXTURE_TOOL=... -DFIXTURES=... -DFIXTURE_HELPERS=...
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_inputs.cmake")
rd_vu_inputs("${LIST}")
list(GET vuDumps 0 dump)
set(step_back "-20000,6")
set(step_ahead "3940,6")
set(step_inside "3940,6,1")
set(failures 0)
foreach(step back ahead inside)
  foreach(device virtual own)
    set(env "ICO_GL_FAKE_CLOCK_STEP=${step_${step}}")
    if(device STREQUAL "virtual")
      list(APPEND env "ICO_GL_FAKE_LATE_COMPILE_MS=1")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} "${TOOL}" "${dump}" - --stats
                            --gpu-repeat 12 --aspect 4:3
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(all "${out}${err}")
    set(why "")
    string(REGEX MATCH "gpu longest of ([0-9]+) replays: total ([0-9]+)[.0-9]* ms, gap ([0-9]+)[.0-9]* ms"
           longest "${all}")
    set(count "${CMAKE_MATCH_1}")
    set(total "${CMAKE_MATCH_2}")
    set(gap "${CMAKE_MATCH_3}")
    if(NOT rc EQUAL 0 OR longest STREQUAL "" OR count LESS 8)
      set(why "exit ${rc}, or too few timed replays")
    elseif(step STREQUAL "back")
      set(said FALSE)
      set(stopped FALSE)
      if(all MATCHES "the clock went back [0-9.]+ ms at replay [^\n]*not taken as a reset")
        set(said TRUE)
      endif()
      if(all MATCHES "every trial stopped for the run .the GPU's own sign of a reset")
        set(stopped TRUE)
      endif()
      if(NOT all MATCHES "the clock went back")
        set(why "no step seen")
      elseif(device STREQUAL "virtual" AND (stopped OR NOT said))
        set(why "taken as a reset")
      elseif(device STREQUAL "own" AND (said OR NOT stopped))
        set(why "not taken as a reset")
      endif()
    else()
      set(value "${gap}")
      if(step STREQUAL "inside")
        set(value "${total}")
      endif()
      if(device STREQUAL "virtual" AND NOT (gap LESS 3900 AND total LESS 3900))
        set(why "the step is in a time")
      elseif(device STREQUAL "own" AND value LESS 3900)
        set(why "the step was not made")
      endif()
    endif()
    message(STATUS "${step}, ${device}: ${longest}")
    if(why)
      message(SEND_ERROR "${step}, a ${device} device: ${why}:\n${all}")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_clock_step: ${failures} failures")
endif()
message(STATUS "rd_clock_step: 6 runs as they should be")
