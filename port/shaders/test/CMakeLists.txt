# port/shaders/test: the shader toolchain's tests.
#   shaders_table  every embedded entry compiled for SPIR-V and signed DXIL
#   shaders_opaque_store  no embedded SPIR-V module stores an image or a
#                  sampler (port/rhi/vk/vk_spirv_scan.c vkr_spirv_opaque),
#                  CPU only
#   gs_math        gs_math.hlsli as C against port/test/gs_blend_test.c's formulas,
#                  its integer forms against the operators they replace
#   shaders_pixel  sprite, blit and blend_int drawn through the Vulkan RHI
#                  (skips, exit 77, without a Vulkan device), after
#                  common.hlsli's above-1x kernels as C against
#                  port/render/test/above1x_ref.c (CPU)
#   vu1            the VU1 program shaders against port/render/vu1_ref: hand
#                  traces (CPU), probe and rendered strips (Vulkan; exit 77
#                  without a device once the CPU part passes)
#   shaders_glsl   every entry with GLSL compiled and linked by the OpenGL
#                  backend with the debug output on (exit 77 without an
#                  OpenGL context or a table without GLSL)
#   shaders_glsl_gl42     the same on llvmpipe held to OpenGL 4.2 (each
#                  entry's #version line rewritten for the 4.2 context)
#   shaders_glsl_rewrite  that rewrite over the whole table, CPU only
#   shaders_glsl_es_table  the OpenGL ES column over the whole table, CPU
#                  only: which entries have an ES text, highp, the blend
#                  extension line, the storage points of gl_es_bind.h, the
#                  desktop column's precise count and blocks, the ES 3.1
#                  version line (exit 77 for a table without the column)
add_executable(shaders_table_test shaders_table_test.c)
target_compile_options(shaders_table_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(shaders_table_test PRIVATE ico_shaders)

add_executable(shaders_opaque_store_test shaders_opaque_store_test.c
               "${CMAKE_SOURCE_DIR}/port/rhi/vk/vk_spirv_scan.c")
target_include_directories(shaders_opaque_store_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(shaders_opaque_store_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(shaders_opaque_store_test PRIVATE ico_shaders)

add_executable(gs_math_test gs_math_test.c)
target_include_directories(gs_math_test PRIVATE "${ICO_SHADER_DIR}")
target_compile_options(gs_math_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(gs_math_test PRIVATE m) # nextafterf: gs_div_trunc's moved quotients
endif()

if(TARGET ico_rhi_vk)
    add_executable(shaders_pixel_test shaders_pixel_test.c
                   "${CMAKE_SOURCE_DIR}/port/render/test/above1x_ref.c")
    target_include_directories(shaders_pixel_test PRIVATE "${ICO_SHADER_DIR}"
                               "${CMAKE_SOURCE_DIR}/port/render/test")
    target_compile_options(shaders_pixel_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(shaders_pixel_test PRIVATE ico_shaders ico_rhi_vk m) # above1x_ref.c: floor
    ico_copy_sdl3_dll(shaders_pixel_test)
endif()

if(TARGET ico_rhi_vk)
    add_executable(vu1_test vu1_test.c)
    target_include_directories(vu1_test PRIVATE "${ICO_SHADER_DIR}" "${CMAKE_SOURCE_DIR}/port/render")
    target_compile_options(vu1_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(vu1_test PRIVATE ico_shaders ico_rhi_vk ico_vu1_ref)
    ico_copy_sdl3_dll(vu1_test)
endif()

# no context and no backend: gl_glsl.c (the inflate, the 3.1 version line)
# compiled in, as rhi_gl_glsl_es_test does
add_executable(shaders_glsl_es_table_test shaders_glsl_es_table_test.c
               "${CMAKE_SOURCE_DIR}/port/rhi/gl/gl_glsl.c")
target_include_directories(shaders_glsl_es_table_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_options(shaders_glsl_es_table_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(shaders_glsl_es_table_test PRIVATE ico_shaders ico_miniz)

if(TARGET ico_rhi_opengl)
    add_executable(shaders_glsl_test shaders_glsl_test.c)
    target_compile_options(shaders_glsl_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(shaders_glsl_test PRIVATE ico_shaders ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(shaders_glsl_test)
endif()

if(ICO_RUN_TESTS)
    add_test(NAME shaders_table COMMAND shaders_table_test)
    add_test(NAME shaders_opaque_store COMMAND shaders_opaque_store_test)
    add_test(NAME gs_math COMMAND gs_math_test)
    add_test(NAME shaders_glsl_es_table COMMAND shaders_glsl_es_table_test)
    set_tests_properties(shaders_glsl_es_table PROPERTIES SKIP_RETURN_CODE 77)
    if(TARGET shaders_pixel_test)
        add_test(NAME shaders_pixel COMMAND shaders_pixel_test)
        set_tests_properties(shaders_pixel PROPERTIES SKIP_RETURN_CODE 77)
        set(_ico_vvl "${ICO_DEPS_DIR}/vulkan-validation")
        set(_env "")
        if(NOT WIN32 AND EXISTS "${_ico_vvl}/VkLayer_khronos_validation.json")
            set(_env "VK_ADD_LAYER_PATH=${_ico_vvl};VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true")
        endif()
        if(ICO_SANITIZE MATCHES "address")
            list(APPEND _env "ASAN_OPTIONS=detect_leaks=0")
        endif()
        if(_env)
            set_tests_properties(shaders_pixel PROPERTIES ENVIRONMENT "${_env}")
        endif()
        # the two-pass blend on a device made without dualSrcBlend
        add_test(NAME shaders_pixel_nodual COMMAND shaders_pixel_test --nodual)
        set(_env_nodual ${_env} "ICO_VK_FAKE_NO_DUAL=1")
        set_tests_properties(shaders_pixel_nodual PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_env_nodual}")
        # on a Mali-G68's limits (ICO_VK_FAKE_LIMITS=mali), as a phone has them
        add_test(NAME shaders_pixel_mali COMMAND shaders_pixel_test)
        set(_env_mali ${_env} "ICO_VK_FAKE_LIMITS=mali")
        set_tests_properties(shaders_pixel_mali PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_env_mali}")
    endif()
    if(TARGET shaders_glsl_test)
        # Mesa's llvmpipe on SDL's offscreen driver in the container
        set(_env_glsl "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen")
        if(ICO_SANITIZE MATCHES "address")
            list(APPEND _env_glsl "ASAN_OPTIONS=detect_leaks=0")
        endif()
        add_test(NAME shaders_glsl COMMAND shaders_glsl_test)
        set_tests_properties(shaders_glsl PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_env_glsl}")
        # on the driver's own version (4.3 or later) no shader is rewritten
        set_tests_properties(shaders_glsl PROPERTIES FAIL_REGULAR_EXPRESSION
                             "GLSL on the OpenGL 4\\.2 context;asking for an OpenGL 4\\.2 core context")
        # shaders_glsl_gl42: every entry compiled on llvmpipe held to OpenGL
        # 4.2 and GLSL 4.20 (Mesa's overrides), where #version 430 is refused:
        # each compiles only through its rewritten version line and the
        # extensions it names; ICO_GL_EXPECT_CONTEXT=4.2 ends the run with
        # exit code 3 on any other context, and no skip code is taken
        add_test(NAME shaders_glsl_gl42 COMMAND shaders_glsl_test)
        set_tests_properties(shaders_glsl_gl42 PROPERTIES ENVIRONMENT
                             "${_env_glsl};MESA_GL_VERSION_OVERRIDE=4.2;MESA_GLSL_VERSION_OVERRIDE=420;ICO_GL_EXPECT_CONTEXT=4.2"
                             LABELS "rhi;gl42")
        # shaders_glsl_rewrite: the version line's rewrite over the whole
        # table, CPU only (--rewrite; 77 only for a table without GLSL)
        add_test(NAME shaders_glsl_rewrite COMMAND shaders_glsl_test --rewrite)
        set_tests_properties(shaders_glsl_rewrite PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    if(TARGET vu1_test)
        add_test(NAME vu1 COMMAND vu1_test)
        set_tests_properties(vu1 PROPERTIES SKIP_RETURN_CODE 77)
        if(_env)
            set_tests_properties(vu1 PROPERTIES ENVIRONMENT "${_env}")
        endif()
        add_test(NAME vu1_mali COMMAND vu1_test)
        set(_env_vu1_mali ${_env} "ICO_VK_FAKE_LIMITS=mali")
        set_tests_properties(vu1_mali PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_env_vu1_mali}")
    endif()
endif()
