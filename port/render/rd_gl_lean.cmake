# rd_gl_lean.cmake: which lean entries made under Vulkan the OpenGL library's backends
# make too (rd_gl_lean.c, rd_gl_lean.h; docs/port/RENDER_PERF_4.md, "The lean entries on
# OpenGL and OpenGL ES"), included from port/render/CMakeLists.txt (a file of its own:
# that file is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_gl_lean.c)

# rd_gl_lean_test (ctest rd_gl_lean, CPU): ICO_RD_GL_LEAN's words, the units each backend
# kind makes (Vulkan every one, OpenGL and OpenGL ES the paste alone outside a release
# candidate's build and the word's units added inside one, "none" none, Direct3D none)
add_executable(rd_gl_lean_test test/rd_gl_lean_test.c)
target_compile_options(rd_gl_lean_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_gl_lean_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders"
                                                   "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_gl_lean_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_gl_lean_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_gl_lean COMMAND rd_gl_lean_test)
endif()
