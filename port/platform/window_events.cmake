# window_events.cmake: included by the top CMakeLists.txt after port/rhi, which
# brings SDL (port/platform is read before it).

# window_events_test: the window system's events that get a line, and their
# words (window_events.h); no video driver is started
if(NOT ICO_HEADLESS AND TARGET SDL3::SDL3)
    add_executable(window_events_test "${CMAKE_CURRENT_LIST_DIR}/test/window_events_test.c"
                   "${CMAKE_CURRENT_LIST_DIR}/window_events.c")
    target_include_directories(window_events_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_compile_options(window_events_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(window_events_test PRIVATE SDL3::SDL3)
    ico_copy_sdl3_dll(window_events_test)
    if(ICO_RUN_TESTS)
        add_test(NAME window_events COMMAND window_events_test)
    endif()
endif()

