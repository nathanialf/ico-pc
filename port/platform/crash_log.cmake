# crash_log.cmake: the app's own system log lines (system_log.c, Android's
# logcat at a device loss and at the start after a run that did not end
# cleanly) and Android's end boxes' words about the phone's own bug report
# (bugreport_words.c), included at the end of port/platform/CMakeLists.txt.
# docs/port/CRASH_LOGS.md.
target_sources(ico_platform PRIVATE system_log.c bugreport_words.c gsl_faults.c)

# system_log_test: the logcat command, the tail copy under its bound, nothing
# read off Android, the bug report words appended and cut (CPU only; it
# writes under the build folder).
add_executable(system_log_test test/system_log_test.c system_log.c bugreport_words.c)
target_include_directories(system_log_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(system_log_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(system_log_test PRIVATE ico_host_fs)
if(ICO_RUN_TESTS)
    add_test(NAME system_log COMMAND system_log_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# gsl_faults_test: the GPU driver's fault lines counted from logcat text
# (errno 71: a fault the kernel driver recovered; errno 35: the context given
# up, the loss), their times from the run's first stamped line, the words,
# and the previous process's end line (gsl_faults.c; CPU only).
add_executable(gsl_faults_test test/gsl_faults_test.c gsl_faults.c)
target_include_directories(gsl_faults_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(gsl_faults_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME gsl_faults COMMAND gsl_faults_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()
