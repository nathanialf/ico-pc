# slice_watch.cmake: a game thread's long slice, sampled once by the
# watchdog's thread (slice_watch.c, slice_watch.h; diag_host.c
# slice_watch_poll), included from port/platform/CMakeLists.txt.
target_sources(ico_platform PRIVATE slice_watch.c)

# slice_watch_test: CPU only: a slice sampled once at SLICE_WATCH_MS and not
# before, not again, the next slice again, none running; the kernel's
# system-call text (inside a call, running, blocked outside one, malformed);
# the line word for word, cut short safely
add_executable(slice_watch_test test/slice_watch_test.c)
target_compile_options(slice_watch_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(slice_watch_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME slice_watch COMMAND slice_watch_test)
endif()
