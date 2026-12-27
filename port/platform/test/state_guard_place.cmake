# state_guard_place: a build that guards its stack frames where save states do
# not know the guard's place does not compile (state_reloc.c's #error).
# Preprocesses the file with the protector on as this system (accepted), then
# as a system it does not know (refused by that message).
#   cmake -DCC=<compiler> -DSRC=<state_reloc.c> -P state_guard_place.cmake
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
set(cmd "${CC}" -E -fstack-protector-strong "${SRC}")
execute_process(COMMAND ${cmd} RESULT_VARIABLE rc OUTPUT_QUIET ERROR_VARIABLE err)
if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "this system, guarded: ${rc}\n${err}")
endif()
execute_process(COMMAND ${cmd} -U__linux__ RESULT_VARIABLE rc OUTPUT_QUIET ERROR_VARIABLE err)
if(rc STREQUAL "0" OR NOT err MATCHES "save states do not know where the guard is")
    message(FATAL_ERROR "an unknown system, guarded, was accepted (${rc})\n${err}")
endif()
