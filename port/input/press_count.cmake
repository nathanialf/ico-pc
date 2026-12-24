# press_count.cmake: the presses that arrived against the game's reads of the
# pad (press_count.h), included at the end of port/input/CMakeLists.txt.
target_sources(ico_input PRIVATE press_count.c)

# press_count_test: CPU only: a tap lost between two reads and one kept for the
# next through the pad host's real reads, held ones, a press a menu had, two
# pads, which buttons a press is bound to, the line word for word
add_executable(press_count_test test/press_count_test.c ../platform/host_config.c)
target_include_directories(press_count_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${ICO_COMPAT_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(press_count_test PRIVATE ico_input)
target_compile_options(press_count_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME press_count COMMAND press_count_test)
endif()
