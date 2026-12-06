# rd_vtx_price.cmake: the rc bench's price of the vertex, binning and draw side of SCENE's two big
# passes (rd_vtx_price.c, rd_vtx_price.h; docs/port/RENDER_PERF_3.md "The vertex and binning side
# of the big passes, priced"), included from rd_post_lean.cmake.
#
# rd_vtx_price_test (rd_vtx_price, CPU): the rows' names (each ending "(vertex price)"), which are
# exact and which pass each changes, the half and split counts (whole triangles), the mesh vertex
# shaders, and the account's lines empty before it is armed.
target_sources(ico_render PRIVATE rd_vtx_price.c)

add_executable(rd_vtx_price_test test/rd_vtx_price_test.c)
target_compile_options(rd_vtx_price_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vtx_price_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                  "${CMAKE_SOURCE_DIR}/port/rhi"
                                                  "${CMAKE_SOURCE_DIR}/port/shaders"
                                                  "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_vtx_price_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_vtx_price_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vtx_price_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vtx_price COMMAND rd_vtx_price_test)
endif()
