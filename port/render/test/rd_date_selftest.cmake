# rd_date_selftest: DATE's self-test (rd_date_selftest.c) through
# rd_fog_selftest_test, which runs rd_fog_selftest (its first run runs DATE's
# self-test first), with the DATE path the environment asks for
# (ICO_RD_DATE_PATH=stencil: the profile's flag on wherever the device has
# local read); its exit code checked and its log matched:
#   "DATE: <path> path (self-test: stencil <result>, snapshot <result>)"
#   exactly once.
# -DTOOL=<rd_fog_selftest_test> -DPATH=<stencil|snapshot>
# -DRESULTS=<regex of the self-test's results>
# -DEXTRA=, -DEXTRA2=<regex> (optional: each must match the log at least once;
#   rd_date_selftest_sabotage's switch line and "profile: DATE stencil off
#   (self-test)")
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${TOOL}" inplace RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
message(STATUS "${out}")
if(rc EQUAL 77)
  # ctest's SKIP_REGULAR_EXPRESSION maps this to Not Run
  message(STATUS "SKIP: no usable Vulkan device")
  return()
endif()
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "rd_fog_selftest_test exited ${rc}:\n${out}\n${err}")
endif()
string(REGEX MATCHALL "DATE: ${PATH} path \\(self-test: ${RESULTS}\\)" lines "${err}")
list(LENGTH lines nlines)
if(NOT nlines EQUAL 1)
  message(FATAL_ERROR "${nlines} \"DATE: ${PATH} path (self-test: ${RESULTS})\" lines, 1 "
                      "expected:\n${err}")
endif()
foreach(_x EXTRA EXTRA2)
  if(${_x})
    string(REGEX MATCHALL "${${_x}}" xs "${err}")
    list(LENGTH xs nx)
    if(nx EQUAL 0)
      message(FATAL_ERROR "no \"${${_x}}\" line:\n${err}")
    endif()
  endif()
endforeach()
message(STATUS "rd_date_selftest ${PATH}: the path and the self-test's results logged")
