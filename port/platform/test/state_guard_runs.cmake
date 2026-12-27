# state_guard_runs: suspended fibers saved by one run of state_guard_test and
# resumed by two later ones, each a process with a stack guard of its own
# (state_reloc.h "The saving process's own values"): a guarded frame that
# keeps the saving run's guard ends the program ("stack smashing detected").
#   cmake -DTEST=<state_guard_test> -DDIR=<scratch folder> -P state_guard_runs.cmake
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
file(MAKE_DIRECTORY "${DIR}")
foreach(mode --save --load --load-unrecorded)
    execute_process(COMMAND "${TEST}" ${mode} "${DIR}/fibers.bin"
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
    message(STATUS "${mode}: ${rc}\n${out}")
    if(NOT rc STREQUAL "0")
        message(FATAL_ERROR "state_guard_test ${mode}: ${rc}")
    endif()
endforeach()
file(REMOVE_RECURSE "${DIR}")
