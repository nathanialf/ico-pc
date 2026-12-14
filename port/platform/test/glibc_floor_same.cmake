# glibc_floor_same.cmake: ctest glibc_floor_same (port/platform/CMakeLists.txt).
# The two probe programs (test/glibc_floor_probe.c: one with
# port/platform/glibc_floor.h's bindings, one without) must print the same
# lines for the same calls, and at least the nine lines the program has.
#   -DBOUND=<glibc_floor_probe> -DUNBOUND=<glibc_floor_probe_unbound>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${BOUND}" RESULT_VARIABLE rc1 OUTPUT_VARIABLE out1)
execute_process(COMMAND "${UNBOUND}" RESULT_VARIABLE rc2 OUTPUT_VARIABLE out2)
if(NOT rc1 EQUAL 0 OR NOT rc2 EQUAL 0)
  message(FATAL_ERROR "glibc_floor_same: exit ${rc1} and ${rc2}, not 0 and 0")
endif()
string(REGEX MATCHALL "\n" lines "${out1}")
list(LENGTH lines n)
if(n LESS 9)
  message(FATAL_ERROR "glibc_floor_same: ${n} lines, fewer than the program prints:\n${out1}")
endif()
if(NOT out1 STREQUAL out2)
  message(FATAL_ERROR "glibc_floor_same: the two programs print different lines.\nbound:\n${out1}\nunbound:\n${out2}")
endif()
message(STATUS "glibc_floor_same: ${n} lines, the same from both programs")
