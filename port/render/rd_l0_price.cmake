# rd_l0_price.cmake: the rc bench's price of list 0's fragment work (rd_l0_price.c, rd_l0_price.h;
# port/shaders/vu_common.hlsli vu_pixel_price; docs/port/RENDER_PERF_3.md "List 0's fragment work,
# priced"), included from rd_post_lean.cmake.
#
# rd_l0_price_test (rd_l0_price, CPU): the rows' names and words, the price entry each lean entry's
# slot and each early twin's slot takes (and none for any other slot), the entries' slot names.
target_sources(ico_render PRIVATE rd_l0_price.c)

add_executable(rd_l0_price_test test/rd_l0_price_test.c)
target_compile_options(rd_l0_price_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_l0_price_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders"
                                                 "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_l0_price_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_l0_price_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_l0_price_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_l0_price COMMAND rd_l0_price_test)
endif()
