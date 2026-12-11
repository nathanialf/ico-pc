# rd_record_check_vk: the in-play record check (port/render/rd_plain_ab.h) on
# Vulkan under the validation layer, in any build.  A release candidate
# (ICO_RC_TOOLS) runs the check by default; the plain build runs it only
# under ICO_RD_RECORD_CHECK, so without this test the merge check never
# records its copies out of the VU record buffer, and a record made without
# the copy source usage (port/render/rd_replay_vu.c recEnsure) passed there
# while every Vulkan test of a release candidate that reached a checked
# picture failed on vkCmdCopyBuffer.  rd_replay_tool replays each frame of
# the list (lists/gles_record.txt, the plain scene's prelit commands)
# REPEAT times with ICO_RD_RECORD_CHECK=1 (every replay from the first
# checked).  The test fails on any validation error (each printed whole) or
# a non-zero exit.  The path ran: the layer loaded, the check's "on" line
# and a checked picture's line with prelit vertices and triangles read back
# and no word apart from the CPU's.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<folder>
# -DFIXTURE_HELPERS=<file> -DLIST=<list> -DOUT=<folder> -DREPEAT=<n>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(FATAL_ERROR "rd_record_check_vk: no frame in ${LIST}")
endif()
set(onRe "VU record check: on \\(ICO_RD_RECORD_CHECK\\)")
set(chkRe "VU record check [0-9]+ of [0-9]+ \\(replay [0-9]+, record path [a-z ]+\\): [1-9][0-9]* prelit vertices and [1-9][0-9]* triangles of [1-9][0-9]* windows read back after the record passes: 0 of [0-9]+ vertex words and 0 of [0-9]+ triangle words differ from the CPU's evaluation")
set(failures 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_RECORD_CHECK=1 "${TOOL}" "${dump}"
                          "${OUT}/${index}.png" --repeat ${REPEAT} --stats
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(all "${out}\n${err}")
  file(WRITE "${OUT}/${index}.log" "${all}")
  if(all MATCHES "VK_LAYER_KHRONOS_validation not installed")
    message(FATAL_ERROR "rd_record_check_vk: the validation layer did not load: the test "
                        "proves nothing")
  endif()
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${dump}: exit ${rc}:\n${err}")
    math(EXPR failures "${failures} + 1")
  endif()
  string(REPLACE "\r" "" lines "${err}")
  string(REPLACE ";" "\\;" lines "${lines}")
  string(REPLACE "\n" ";" lines "${lines}")
  set(n 0)
  foreach(l IN LISTS lines)
    if(l MATCHES "^rhi_vk validation error: ")
      math(EXPR n "${n} + 1")
      message(STATUS "${dump}: ${l}")
    endif()
  endforeach()
  if(n GREATER 0)
    message(SEND_ERROR "${dump}: ${n} validation errors (above)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT all MATCHES "${onRe}")
    message(SEND_ERROR "${dump}: no \"VU record check: on (ICO_RD_RECORD_CHECK)\" line")
    math(EXPR failures "${failures} + 1")
  endif()
  string(REGEX MATCHALL "${chkRe}" checks "${all}")
  list(LENGTH checks nchecks)
  if(nchecks EQUAL 0)
    message(SEND_ERROR "${dump}: no checked picture with every word the CPU's (the check did "
                       "not run or found words apart):\n${all}")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "${dump}: ${nchecks} checked pictures, ${n} validation errors")
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_record_check_vk: ${failures} failures")
endif()
