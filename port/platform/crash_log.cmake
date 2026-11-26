# crash_log.cmake: the app's own system log lines (system_log.c, Android's
# logcat at a device loss and at the start after a run that did not end
# cleanly) and Android's end boxes' words about the phone's own bug report
# (bugreport_words.c), included at the end of port/platform/CMakeLists.txt.
# docs/port/CRASH_LOGS.md.
target_sources(ico_platform PRIVATE system_log.c bugreport_words.c)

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
