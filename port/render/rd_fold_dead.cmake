# rd_fold_dead.cmake: list 11's dead last sprites, left out where the fades fold is refused
# (rd_fold_dead.c, rd_fold_dead.h; docs/port/RENDER_PERF_3.md "The letterboxed first room,
# accounted"), included from rd_post_lean.cmake.
#
# rd_fold_dead_test (rd_fold_dead): the rule against a model of the run drawn (random runs of
# full-frame and bar lerps over each kind of row, the GS's floor and the blender's nearest level,
# colour and alpha), and the cutscene's own run.  rd_fold_dead_sabotage: the rule's twin (a
# factor-0 sprite taken with no later sprite over its rows), which must be caught.
target_sources(ico_render PRIVATE rd_fold_dead.c)

add_executable(rd_fold_dead_test test/rd_fold_dead_test.c)
target_compile_options(rd_fold_dead_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_fold_dead_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_fold_dead_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_fold_dead_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_fold_dead COMMAND rd_fold_dead_test)
    add_test(NAME rd_fold_dead_sabotage COMMAND rd_fold_dead_test --sabotage)
endif()
