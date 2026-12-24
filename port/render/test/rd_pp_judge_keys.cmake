# rd_pp_judge_keys: where the VU pre-pass is timed in play (rd_pp_judge.h), on a
# virtual graphics device whose driver compiles at the first draw
# (ICO_GL_FAKE_LATE_COMPILE_MS), no pipeline a picture waits for is made while
# the game is played: rd_replay_tool --keys over every frame of LIST with the
# pre-pass (ICO_RD_AB=on) and without it (off), at Original 4:3 1x and Enhanced
# 4:3 2x, and at the first again after the game's own start-up tests
# (--game-selftests: the paths only they turn on): exit 0, none missing.  With
# it the start-up set alone holds what the frames draw with ("later" only the
# lean, premultiplied and early entries of the VU passes, which a stand-in
# draws meanwhile); without it the programs' own entries are "later" too, the
# second set's (rd__vu_second_keys), and some are.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DOUT=<a folder the test may write> -DLIST=<list>
# -DFIXTURE_TOOL=... -DFIXTURES=... -DFIXTURE_HELPERS=...
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_inputs.cmake")
rd_vu_inputs("${LIST}")
set(args_orig --aspect 4:3)
set(args_game --aspect 4:3 --game-selftests)
set(args_enh2 --enhanced --aspect 4:3 --resolution 2x)
set(failures 0)
set(runs 0)
foreach(dump IN LISTS vuDumps)
  foreach(s orig enh2 game)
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
      # a program's own entry (vertex shader 4 to 13) is the second set's: asked
      # for without the pre-pass, never with it (the start-up tests made the
      # few of these frames before)
      string(REGEX MATCH "key: LATER[^\n]* vs ([4-9]|1[0-3]) fs [^\n]*" own "${out}")
      if((form STREQUAL "on" AND own) OR (form STREQUAL "off" AND NOT own AND NOT s STREQUAL "game"))
        message(SEND_ERROR "${dump} ${s} ICO_RD_AB=${form}: a program's own entry: \"${own}\"")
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
