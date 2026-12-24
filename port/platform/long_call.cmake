# long_call.cmake: the renderer's long calls and the swap by the window's
# state (long_call.h), included at the end of port/platform/CMakeLists.txt.

# long_call_test: CPU only: the limit from the run's own calls, the lines word
# for word, the block's cap, the time not selected
add_executable(long_call_test test/long_call_test.c long_call.c)
target_include_directories(long_call_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(long_call_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(UNIX)
    target_link_libraries(long_call_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME long_call COMMAND long_call_test)
endif()

# shot_note_test: CPU only: a capture's scene.txt, word for word
add_executable(shot_note_test test/shot_note_test.c shot_note.c)
target_include_directories(shot_note_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(shot_note_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME shot_note COMMAND shot_note_test)
endif()
