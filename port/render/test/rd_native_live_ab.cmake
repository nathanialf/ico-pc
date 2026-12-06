# rd_native_live_ab: the native draw against the reference path on a release
# candidate's own frames, run on the host (port/render/rd_bench_live.h "The
# native draw against the reference"; port/render/rd_bench.h
# RD_BENCH_S_NATIVE; port/render/rd_native.h rd__native_hold_only,
# rd__native_fault) over the fixtures LIST names (a listed fixture that is
# absent or does not expand to its pinned SHA-256 FAILS) at the PowerVR
# phone's setting with the native draw on (ICO_RD_NATIVE_DRAW=1), through
# rd_replay_tool on lavapipe.  Each dump runs four times:
#   live          --render-thread on --live-check DIR: the run exits 0, the
#                 native draw's line is there ("the native draw against the
#                 reference path": the path ran) and the live picture holds
#                 the gate against the reference redraw ("inside the gate")
#   live, fault   the same with the tests' fault (ICO_RD_NATIVE_FAULT=64:
#                 every native draw of 64 triangles or more draws nothing):
#                 the fault said, the live picture outside the gate, the
#                 bisect's command line naming one command ("list L command
#                 C") whose native draw alone is outside the gate, its two
#                 pictures written, and the run's native line counting one
#                 picture outside the gate with its command found and saved
#   bench         --bench 1 --bench-candidates DIR: the candidate "the native
#                 draw off" ran ("bench: done; every variant ran") and its
#                 picture holds the gate against the baseline's
#   bench, fault  the same with the fault: its picture outside the gate and
#                 its difference saved (written)
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
set(dumps "")
rd_fixture_list("${LIST}" fxNames)
foreach(name IN LISTS fxNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(FATAL_ERROR "the list ${LIST} names no fixture")
endif()

set(off "the native draw off \\(the reference path; held to the native gate\\)")
set(gate "its picture against the baseline's by the native draw's gate: [0-9]+ of [0-9]+ pixels differ[^\n]*")
set(first TRUE)
math(EXPR last "${ndumps} - 1")
foreach(i RANGE ${last})
  list(GET dumps ${i} dump)
  set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
  foreach(fault 0 64)
    # the live check
    set(pics "${OUT}/live${i}-${fault}")
    file(MAKE_DIRECTORY "${pics}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_VK_FAKE_LIMITS=moltenvk
                            ICO_RD_NATIVE_DRAW=1 ICO_RD_NATIVE_FAULT=${fault}
                            "${TOOL}" "${dump}" "${OUT}/l${i}-${fault}.png" ${args}
                            --render-thread on --live-check "${pics}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(first AND rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    set(first FALSE)
    set(log "${OUT}/l${i}-${fault}.txt")
    file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "${dump} (live, fault ${fault}): the run exited ${rc} (${log})")
    endif()
    if(NOT out MATCHES "bench: live 1 \\| the native draw against the reference path \\(the frame drawn again quietly with the native draw held for every command\\), the gate's numbers: the live picture \\([^)]*\\) ([0-9]+ of [0-9]+ pixels differ[^;]*): (inside|OUTSIDE) the gate;")
      message(FATAL_ERROR "${dump} (live, fault ${fault}): no native draw line: the native "
                          "check did not run (${log})")
    endif()
    set(numbers "${CMAKE_MATCH_1}")
    set(verdict "${CMAKE_MATCH_2}")
    if(fault EQUAL 0)
      if(NOT verdict STREQUAL "inside")
        message(FATAL_ERROR "${dump}: the live picture with the native draw is outside the gate "
                            "against the reference redraw: ${numbers} (${log})")
      endif()
      message(STATUS "${dump}: live picture against the reference: ${numbers}: inside the gate")
      continue()
    endif()
    if(NOT "${out}${err}" MATCHES "the tests' fault \\(ICO_RD_NATIVE_FAULT=64\\)")
      message(FATAL_ERROR "${dump}: the fault was not said (${log})")
    endif()
    if(NOT verdict STREQUAL "OUTSIDE")
      message(FATAL_ERROR "${dump}: the fault not caught: ${numbers}, inside the gate (${log})")
    endif()
    if(NOT out MATCHES "bench: live 1 \\| the native draw's command: (list [0-9]+ command [0-9]+[^;]*); drawn natively through ([^ ]+) [^\n]*alone native against the reference: [^\n]*OUTSIDE the gate \\(")
      message(FATAL_ERROR "${dump}: the bisect named no single command outside the gate (${log})")
    endif()
    message(STATUS "${dump}: the fault's command: ${CMAKE_MATCH_1} (${CMAKE_MATCH_2})")
    if(NOT out MATCHES "bench: live 1 \\| the native draw's difference saved: written: ([^ ]+) and ([^ ]+), the frame")
      message(FATAL_ERROR "${dump}: the fault's pictures were not saved (${log})")
    endif()
    foreach(f "${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
      if(NOT EXISTS "${f}")
        message(FATAL_ERROR "${dump}: the saved picture ${f} is not there")
      endif()
    endforeach()
    if(NOT out MATCHES "the native draw against the reference path: 1 pictures held to the gate, 1 outside it \\(1 of them in the quiet redraw too, 1 with the command found\\), 1 saved")
      message(FATAL_ERROR "${dump}: the run's native draw line does not count the fault (${log})")
    endif()
  endforeach()
  foreach(fault 0 64)
    # the bench's candidate, alone (ICO_RD_BENCH_ROWS, the remote's bench-run ROWS: the
    # rows whose names hold "native draw off"), the baseline always run
    set(pics "${OUT}/bench${i}-${fault}")
    file(MAKE_DIRECTORY "${pics}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_VK_FAKE_LIMITS=moltenvk
                            ICO_RD_NATIVE_DRAW=1 ICO_RD_NATIVE_FAULT=${fault}
                            ICO_RD_BENCH_ROWS=native_draw_off
                            "${TOOL}" "${dump}" "${OUT}/b${i}-${fault}.png" ${args} --bench 1
                            --bench-candidates "${pics}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(log "${OUT}/b${i}-${fault}.txt")
    file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "${dump} (bench, fault ${fault}): the run exited ${rc} (${log})")
    endif()
    if(NOT out MATCHES "bench: done; every variant ran")
      message(FATAL_ERROR "${dump} (bench, fault ${fault}): not every variant ran (${log})")
    endif()
    if(NOT out MATCHES "bench: frame 1 \\| ${off} \\| (${gate}): (inside|OUTSIDE) the gate")
      message(FATAL_ERROR "${dump} (bench, fault ${fault}): no gate line of the native draw's "
                          "candidate (${log})")
    endif()
    set(numbers "${CMAKE_MATCH_1}")
    set(verdict "${CMAKE_MATCH_2}")
    if(fault EQUAL 0 AND NOT verdict STREQUAL "inside")
      message(FATAL_ERROR "${dump}: the reference path's picture is outside the gate against "
                          "the native draw's in the bench: ${numbers} (${log})")
    endif()
    if(NOT fault EQUAL 0)
      if(NOT verdict STREQUAL "OUTSIDE")
        message(FATAL_ERROR "${dump}: the bench's candidate missed the fault: ${numbers} (${log})")
      endif()
      if(NOT out MATCHES "first difference saved: written:")
        message(FATAL_ERROR "${dump}: the bench's fault picture was not saved (${log})")
      endif()
    endif()
    message(STATUS "${dump}: the bench's native draw off (fault ${fault}): ${numbers}: ${verdict} the gate")
  endforeach()
endforeach()
