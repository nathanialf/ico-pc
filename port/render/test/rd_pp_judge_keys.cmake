# rd_pp_judge_keys: where the VU pre-pass is timed in play (rd_pp_judge.h), the
# start-up set holds the pipelines of both forms, so changing the form makes
# none while the game is played: rd_replay_tool --keys over every frame of
# LIST with the pre-pass (ICO_RD_AB=on) and without it (off), at Original
# 4:3 1x and Enhanced 4:3 2x: exit 0, none missing, and more than one key
# asked for.  The device is the test's environment's: llvmpipe as a virtual
# graphics device whose driver compiles at the first draw
# (ICO_GL_FAKE_LATE_COMPILE_MS).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DOUT=<a folder the test may write> -DLIST=<list>
# -DFIXTURE_TOOL=... -DFIXTURES=... -DFIXTURE_HELPERS=...
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_inputs.cmake")
rd_vu_inputs("${LIST}")
set(args_orig --aspect 4:3)
set(args_enh2 --enhanced --aspect 4:3 --resolution 2x)
set(failures 0)
set(runs 0)
foreach(dump IN LISTS vuDumps)
  foreach(s orig enh2)
    foreach(form on off)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_AB=${form}
                              "${TOOL}" "${dump}" - --keys ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      math(EXPR runs "${runs} + 1")
      string(REGEX MATCHALL "[^\n]*MISSING[^\n]*" missing "${out}")
      if(NOT rc EQUAL 0 OR NOT out MATCHES "keys: [1-9][0-9]* asked in [^\n]* 0 missing")
        message(SEND_ERROR "${dump} ${s} ICO_RD_AB=${form}: exit ${rc}: ${missing}\n${err}")
        math(EXPR failures "${failures} + 1")
      endif()
      string(REGEX MATCH "keys: [0-9]+ asked[^\n]*" line "${out}")
      message(STATUS "${dump} ${s} ${form}: ${line}")
    endforeach()
  endforeach()
endforeach()
if(failures GREATER 0 OR runs EQUAL 0)
  message(FATAL_ERROR "rd_pp_judge_keys: ${failures} failures over ${runs} runs")
endif()
message(STATUS "rd_pp_judge_keys: nothing missing over ${runs} runs")
