# rd_upload_grow: a texture whose draws reach further mip levels from one
# frame to the next (plain, MXL 1, MXL 3, plain, two MXL in one frame, then
# rewritten) draws what it draws with every chain made whole at its creation
# (issue 243).  rd_upload_count_test --grow twice, the second time with
# ICO_RD_FAKE_ALL_LEVELS=1: the pictures of every frame the same bytes, the
# levels made not.  -DTEST=<rd_upload_count_test> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
file(MAKE_DIRECTORY "${OUT}")
foreach(v reach whole)
  set(all 0)
  if(v STREQUAL "whole")
    set(all 1)
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_FAKE_ALL_LEVELS=${all} "${TEST}" --grow
                          "${OUT}/${v}.raw"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device")
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "rd_upload_grow ${v}: exit ${rc}:\n${out}\n${err}")
  endif()
  string(REGEX MATCHALL "levels [0-9]+ and [0-9]+" levels_${v} "${out}")
endforeach()
message(STATUS "rd_upload_grow: ${levels_reach} against ${levels_whole}")
if(NOT levels_reach STREQUAL
   "levels 1 and 1;levels 2 and 1;levels 4 and 1;levels 4 and 1;levels 4 and 3;levels 4 and 3")
  message(FATAL_ERROR "rd_upload_grow: the levels did not grow as the draws reach them")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/reach.raw" "${OUT}/whole.raw"
                RESULT_VARIABLE same)
if(NOT same EQUAL 0)
  message(FATAL_ERROR "rd_upload_grow: a frame's picture differs from the whole chains'")
endif()
