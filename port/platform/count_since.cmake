# count_since.cmake: the window's lines' counts across a renderer made again
# (count_since.h, header only; issue 233), included at the end of
# port/platform/CMakeLists.txt.

# count_since_test: CPU only: the difference while a counter runs on, the
# count itself when it started again inside the span (the report's
# 4294965789 texture decodes, 4294966744 pipelines and 4294966438 frame
# numbers after a switch to OpenGL)
add_executable(count_since_test test/count_since_test.c)
target_include_directories(count_since_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(count_since_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME count_since COMMAND count_since_test)
endif()
