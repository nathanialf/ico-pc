# rd_try_rows.cmake: the rc bench's experiment rows (rd_try_rows.c, rd_try_rows.h;
# docs/port/RENDER_PERF_3.md "Experiments priced by rows"), included from rd_post_lean.cmake.
#
# rd_try_rows_test (rd_try_rows, CPU): every row's name begins "tryrev:", "v124:" or "v125:" and
# says it is priced (the fog by the depth test's pair: exact), the offers on a frame without a
# device, the scale rows' factors under the tests' word, the tint's test and the one-draw passes'
# rule; the v125 rows' offers and list 2's choice on frames built by the test (a mesh table of its
# own, no device), the blended second passes' rule and the frame rate counter's rows. About 5 ms.
target_sources(ico_render PRIVATE rd_try_rows.c rd_try_fog_half.c)

add_executable(rd_try_rows_test test/rd_try_rows_test.c)
target_compile_options(rd_try_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_try_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders"
                                                 "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_try_rows_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_try_rows_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_try_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_try_rows COMMAND rd_try_rows_test)
endif()

# rd_price_env.c: a release candidate's pricing switch (rd_price_env.h: OpenGL's textures first),
# read only under ICO_RC_TOOLS. rd_price_env_test (rd_price_env, CPU): the word, nothing in force
# outside a release candidate's build.
target_sources(ico_render PRIVATE rd_price_env.c)

add_executable(rd_price_env_test test/rd_price_env_test.c rd_price_env.c)
target_compile_options(rd_price_env_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_price_env_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(ICO_RUN_TESTS)
    add_test(NAME rd_price_env COMMAND rd_price_env_test)
endif()
