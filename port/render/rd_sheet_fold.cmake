# rd_sheet_fold.cmake: the arithmetic of lists 4-6's stacked additive sheets folded into one draw
# (rd_sheet_fold.c, rd_sheet_fold.h; docs/port/RENDER_PERF_3.md, "The boat's stacked sheets,
# accounted for a fold"), included from rd_lamps.cmake after rd_zero_kill.cmake.
#
# rd_sheet_fold (rd_sheet_fold_test, no device): the per-layer term against the GS's product over
# every Cs and FIX, then 200,000 random stacks of 1 to 32 layers (depth on both sides, clamps at
# 255) drawn one by one against the folded form: the same bytes. rd_sheet_fold_sabotage: the real
# products floored once must differ, within the single rounding's bound.
target_sources(ico_render PRIVATE rd_sheet_fold.c)
# rd_sheet_fold_draw.c: the fold drawn (rd_sheet_fold_draw.h, port/shaders/sheet_fold.hlsl)
target_sources(ico_render PRIVATE rd_sheet_fold_draw.c rd_sheet_fold_check.c)

add_executable(rd_sheet_fold_test test/rd_sheet_fold_test.c)
target_compile_options(rd_sheet_fold_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sheet_fold_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_sheet_fold_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sheet_fold_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sheet_fold COMMAND rd_sheet_fold_test)
    add_test(NAME rd_sheet_fold_sabotage COMMAND rd_sheet_fold_test sabotage)
endif()

# rd_sheet_fold_draw (rd_sheet_fold_draw_test, no device): the fold's gate on the frames' runs and
# at its edges, a triangle's table texels (its planes give its corners back), and coverage as
# sheet_fold.hlsl evaluates it (a quad and a 2 x 2 grid of eight triangles sampled on a 1/16 GS
# pixel grid: every sample inside covered once, none outside). rd_sheet_fold_draw_sabotage: the
# gate without its overlap rule must be caught.
add_executable(rd_sheet_fold_draw_test test/rd_sheet_fold_draw_test.c)
target_compile_options(rd_sheet_fold_draw_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_sheet_fold_draw_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_sheet_fold_draw_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_sheet_fold_draw_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_sheet_fold_draw COMMAND rd_sheet_fold_draw_test)
    add_test(NAME rd_sheet_fold_draw_sabotage COMMAND rd_sheet_fold_draw_test sabotage)
endif()
