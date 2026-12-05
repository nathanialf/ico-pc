# rd_sheet_add.cmake: lists 4-6's additive sheets that change the picture by at most 2 levels left
# undrawn (rd_sheet_add.c, rd_sheet_add_check.c, rd_sheet_add.h; docs/port/RENDER_PERF_2.md, "The
# additive sheets within 2 levels left out"), included from rd_lamps.cmake after rd_zero_cut.cmake.
#
# rd_sheet_add (rd_sheet_add_test, no device): the term's bound under each rounding kind against the
# GS's term for every Cs and FIX, the largest Cs, the probes' kinds, a box's cells, the choice
# (smallest bound first, the budget at every cell, bound 0 whatever the budget, a box not known on
# every cell, the sabotage's budget), the switch's words.
target_sources(ico_render PRIVATE rd_sheet_add.c rd_sheet_add_check.c)

add_executable(rd_sheet_add_test test/rd_sheet_add_test.c)
target_compile_options(rd_sheet_add_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sheet_add_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_sheet_add_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sheet_add_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sheet_add COMMAND rd_sheet_add_test)
endif()
