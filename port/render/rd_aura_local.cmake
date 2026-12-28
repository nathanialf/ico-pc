# rd_aura_local.cmake: the aura's paste on the local read by its straight-line
# entry, fx_local_straight_aura_ps (rd_aura_local.c, rd_aura_local.h;
# docs/port/RENDER_POST.md, "The aura's paste on the local read").  Included from
# CMakeLists.txt after rd_aura_band.cmake, whose synthetic frame it shares.
target_sources(ico_render PRIVATE rd_aura_local.c)

# rd_aura_local (test/rd_aura_local_test.c): the paste whole and as its band, by
# fx_local_ps against by the entry, every texel of SCENE, the texels each shades;
# the check and its refusal.
#   rd_aura_local        lavapipe with its local read (the tile class's fakes)
#   _gles_tiler          llvmpipe's OpenGL ES as a tile-based vendor, by its
#                        framebuffer fetch: the phone's route
if(ICO_RUN_TESTS)
    add_executable(rd_aura_local_test test/rd_aura_local_test.c)
    target_compile_options(rd_aura_local_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_aura_local_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
    target_link_libraries(rd_aura_local_test PRIVATE ico_render)
    if(COMMAND ico_copy_sdl3_dll)
        ico_copy_sdl3_dll(rd_aura_local_test)
    endif()
    add_test(NAME rd_aura_local COMMAND rd_aura_local_test)
    set_tests_properties(rd_aura_local PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    set_property(TEST rd_aura_local PROPERTY ENVIRONMENT "${_dc_env}")
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl
       AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID
       AND ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL_ES)
        ico_rd_gles_twin(rd_aura_local _gles_tiler "ICO_GL_FAKE_VENDOR_ID=5143")
    endif()
    # after the twin, which copies the environment: lavapipe's fakes are Vulkan's own
    set_property(TEST rd_aura_local APPEND PROPERTY ENVIRONMENT "ICO_VK_FAKE_LIMITS=moltenvk")
endif()
