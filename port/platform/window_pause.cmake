# window_pause.cmake: ctest window_pause, what the renderer is told of each
# closed frame (window_pause.c, which ico_pc has with window_host.c),
# included at the end of port/platform/CMakeLists.txt.  CPU only; the game's
# words and the renderer's setters are the test's own.
add_executable(window_pause_test test/window_pause_test.c window_pause.c window_scene.c)
target_include_directories(window_pause_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/port/render" "${CMAKE_SOURCE_DIR}/port/core" "${CMAKE_SOURCE_DIR}/port/game"
    "${ICO_COMPAT_DIR}")
target_compile_options(window_pause_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(window_pause_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME window_pause COMMAND window_pause_test)
endif()
