# rd_try_rows.cmake: the rc bench's experiment rows (rd_try_rows.c, rd_try_rows.h;
# docs/port/RENDER_PERF_3.md "Experiments priced by rows"), included from rd_post_lean.cmake.
#
# rd_try_rows_test (rd_try_rows, CPU): every row's name begins "try:" and says it is priced, the
# offers on a frame without a device, the scale rows' factors under the tests' word.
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
