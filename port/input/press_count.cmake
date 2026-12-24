# press_count.cmake: the presses that arrived against the game's reads of the
# pad (press_count.h), included at the end of port/input/CMakeLists.txt.
target_sources(ico_input PRIVATE press_count.c)

# press_count_test: CPU only: taps between two reads, held ones, two pads,
# the line word for word, a block without a press
add_executable(press_count_test test/press_count_test.c press_count.c)
target_include_directories(press_count_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(press_count_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME press_count COMMAND press_count_test)
endif()
