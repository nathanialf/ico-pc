# rd_float_shadow.cmake: the shadow composites' per-pixel arithmetic in exact float
# (rd_float_shadow.c, rd_float_shadow.h; port/shaders/sprite_float.hlsl; docs/port/RENDER_PERF_3.md
# "The shadow composites and the fog in float"), included from rd_post_lean.cmake.
#
# rd_float_shadow_test (rd_float_shadow): the float body mirrored in C against the shaders' own
# integer functions over the inputs that matter (the alpha with FBA's bit, MODULATE, the composite's
# two discards in the twin's order against today's one test), the switch's words.
# rd_float_shadow_sabotage: MODULATE's floor made a rounding, which it must catch.
target_sources(ico_render PRIVATE rd_float_shadow.c)

add_executable(rd_float_shadow_test test/rd_float_shadow_test.c)
target_compile_options(rd_float_shadow_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_float_shadow_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_float_shadow_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_float_shadow_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_float_shadow_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_float_shadow COMMAND rd_float_shadow_test)
    add_test(NAME rd_float_shadow_sabotage COMMAND rd_float_shadow_test --sabotage)
endif()
