# rd_switch_mem.cmake: what the process holds over Graphics API switches
# (issue 243; port/platform/mem_give_back.c), included by CMakeLists.txt.
#
# rd_switch_mem_test: the renderer made and ended on Vulkan (lavapipe) and
# OpenGL (llvmpipe) in turn, twice, with the start-up pipeline set: nothing
# of it left in use, its freed memory given back.  About 15 s.  Not under a
# sanitizer (its allocator keeps freed memory by design); SKIP without a
# software device.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID AND ICO_RHI_OPENGL AND ICO_SHADERS_GLSL
   AND NOT ICO_SANITIZE)
    add_executable(rd_switch_mem_test test/rd_switch_mem_test.c
                   "${CMAKE_SOURCE_DIR}/port/platform/mem_give_back.c")
    target_compile_options(rd_switch_mem_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_switch_mem_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
    target_link_libraries(rd_switch_mem_test PRIVATE ico_render)
    if(ICO_RUN_TESTS)
        add_test(NAME rd_switch_mem COMMAND rd_switch_mem_test 2 vulkan opengl)
        set_tests_properties(rd_switch_mem PROPERTIES SKIP_RETURN_CODE 77 LABELS gl
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()
