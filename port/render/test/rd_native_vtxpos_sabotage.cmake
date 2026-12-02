# rd_native_vtxpos_sabotage: the position-only stream's and the grids'
# shared values' sabotage shows in a dumped target (port/render/rd_vtx_pos.h,
# rd_native_vtxpos_ab's twin): one frame, FIXTURE, through rd_replay_tool
# --pass-dump --stats under the Arm fakes without dual-source blending, the
# native draw on (ICO_RD_NATIVE_DRAW=1): A with ICO_RD_VTX_POS=0, S with
# ICO_RD_VTX_POS=sabotage (forced on, every mesh's position stream written
# one vertex on and every grid value a neighbour's).  S's start line "native
# draw: the position-only stream and the grids' shared vertices: on (the
# tests' ICO_RD_VTX_POS=sabotage)", its part "...: on: D draws through the
# position stream" with D above 0, and SCENE.png differing from A's: so
# rd_native_vtxpos_ab's byte-for-byte targets would see a wrong stream.  No
# device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DOUT=<dir> -DFIXTURE=<name> -DFIXTURE_TOOL=...
# -DFIXTURES=... -DFIXTURE_HELPERS=...
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 ICO_RD_NATIVE_DRAW=1 ICO_VK_FAKE_NO_DUAL=1)
set(dirA "${OUT}/whole")
set(dirS "${OUT}/sabotage")
file(REMOVE_RECURSE "${dirA}" "${dirS}")
file(MAKE_DIRECTORY "${dirA}" "${dirS}")
# (under --pass-dump the tool writes <dir>/PRESENT.png, not the argv PNG)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ICO_RD_VTX_POS=0 "${TOOL}" "${dump}"
                        /dev/null --pass-dump "${dirA}" --stats --aspect 21:9
                RESULT_VARIABLE rcA OUTPUT_VARIABLE outA ERROR_VARIABLE errA)
if(rcA EQUAL 77)
  message(STATUS "SKIP: no device: ${errA}")
  return()
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ICO_RD_VTX_POS=sabotage "${TOOL}"
                        "${dump}" /dev/null --pass-dump "${dirS}" --stats --aspect 21:9
                RESULT_VARIABLE rcS OUTPUT_VARIABLE outS ERROR_VARIABLE errS)
if(NOT rcA EQUAL 0 OR NOT rcS EQUAL 0)
  message(FATAL_ERROR "rd_native_vtxpos_sabotage: exit ${rcA} (the whole vertex) and ${rcS} (the sabotage):\n${errA}\n${errS}")
endif()
string(REPLACE ";" "," flatS "${outS}\n${errS}")
if(NOT flatS MATCHES "native draw: the position-only stream and the grids' shared vertices: on \\(the tests' ICO_RD_VTX_POS=sabotage\\)")
  message(SEND_ERROR "rd_native_vtxpos_sabotage: no start line of the sabotage's word")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT flatS MATCHES "the position-only stream and the grids' shared vertices: on: ([0-9]+) draws through the position stream")
  message(SEND_ERROR "rd_native_vtxpos_sabotage: the sabotage's run has no part of the stream's draws")
  math(EXPR failures "${failures} + 1")
elseif(CMAKE_MATCH_1 EQUAL 0)
  message(SEND_ERROR "rd_native_vtxpos_sabotage: no draw through the sabotaged stream (it did not run)")
  math(EXPR failures "${failures} + 1")
else()
  set(d "${CMAKE_MATCH_1}")
endif()
foreach(png SCENE.png DISPLAY.png)
  if(NOT EXISTS "${dirA}/${png}" OR NOT EXISTS "${dirS}/${png}")
    message(SEND_ERROR "rd_native_vtxpos_sabotage: ${png} not written by both runs")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dirA}/SCENE.png"
                        "${dirS}/SCENE.png" RESULT_VARIABLE same)
if(same EQUAL 0)
  message(SEND_ERROR "rd_native_vtxpos_sabotage: SCENE.png the same through the sabotaged stream: the A/B would not see a wrong one")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_vtxpos_sabotage: ${failures} failures")
endif()
message(STATUS "rd_native_vtxpos_sabotage: SCENE.png differs through the sabotaged stream (${d} draws through it)")
file(REMOVE_RECURSE "${dirA}" "${dirS}")
