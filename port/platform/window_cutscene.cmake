# window_cutscene.cmake: which cutscene the perf scene line's block was in
# (window_cutscene.c), included at the end of port/platform/CMakeLists.txt.
target_sources(ico_platform PRIVATE window_cutscene.c)

# window_cutscene_test: CPU only: two cutscenes of a stage, a pause in one,
# their subtitles and the next stage, the clause word for word
add_executable(window_cutscene_test test/window_cutscene_test.c)
target_include_directories(window_cutscene_test PRIVATE "${ICO_COMPAT_DIR}")
target_compile_options(window_cutscene_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(window_cutscene_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME window_cutscene COMMAND window_cutscene_test)
endif()
