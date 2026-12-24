# rd_shot_draws.cmake: a capture's character draws in words (rd_shot_draws.h),
# included by port/render/CMakeLists.txt.
target_sources(ico_render PRIVATE rd_shot_draws.c)

# rd_shot_draws_test: CPU only, on made-up frames
add_executable(rd_shot_draws_test test/rd_shot_draws_test.c)
target_include_directories(rd_shot_draws_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_shot_draws_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_shot_draws_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_shot_draws COMMAND rd_shot_draws_test)
endif()
