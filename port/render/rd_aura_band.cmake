# rd_aura_band.cmake: the aura's paste by its band alone where there is no local
# read, on every class: its start-up check (rd_aura_band.c) and the synthetic
# chain it replays (rd_aura_frame.c); docs/port/RENDER_POST.md, "The aura's paste
# as its constant part".  Included from CMakeLists.txt after the OpenGL twins'
# functions.
target_sources(ico_render PRIVATE rd_aura_band.c rd_aura_frame.c)

# rd_aura_band (test/rd_aura_band_test.c): the chain over a scene of cells, the
# paste whole against the device's own form, every texel of SCENE and FEED128,
# and the rows of SCENE the paste shades; the check and its refusal.
#   rd_aura_band         lavapipe's desktop class: no local read, UINT views
#   _nouint              the same without the UINT views
#   _mali                issue 179's Mali-G52: no local read, no dual source
#   _local               the tile class with the local read: split there already
#   _gl, _gl43_buffer_copies, _gles   llvmpipe: desktop OpenGL's immediate-mode
#                        class as it is, on a 4.3 driver without buffer storage
#                        (a virtual GPU's) and OpenGL ES 3.2
#   _gles_tiler          OpenGL ES as a tile-based vendor, by its local read
if(ICO_RUN_TESTS)
    add_executable(rd_aura_band_test test/rd_aura_band_test.c)
    target_compile_options(rd_aura_band_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_aura_band_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
    target_link_libraries(rd_aura_band_test PRIVATE ico_render)
    if(COMMAND ico_copy_sdl3_dll)
        ico_copy_sdl3_dll(rd_aura_band_test)
    endif()
    foreach(_v "" _nouint _mali _local)
        add_test(NAME rd_aura_band${_v} COMMAND rd_aura_band_test)
        set_tests_properties(rd_aura_band${_v} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
    endforeach()
    set_property(TEST rd_aura_band PROPERTY ENVIRONMENT "${_dc_env}")
    set_property(TEST rd_aura_band_nouint PROPERTY ENVIRONMENT "${_dc_env};ICO_RD_UINT_VIEW=0")
    set_property(TEST rd_aura_band_mali PROPERTY ENVIRONMENT
                 "${_dc_env};ICO_VK_FAKE_LIMITS=mali;ICO_VK_FAKE_NO_DUAL=1;ICO_VK_FAKE_NO_DST=1;ICO_VK_FAKE_NO_DYNAMIC=1;ICO_RD_UINT_VIEW=0")
    set_property(TEST rd_aura_band_local PROPERTY ENVIRONMENT
                 "${_dc_env};ICO_VK_FAKE_LIMITS=moltenvk")
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl
       AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
        ico_rd_gl_twin(rd_aura_band)
        ico_rd_gl43_twin(rd_aura_band)
        if(ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL_ES)
            ico_rd_gles_twin(rd_aura_band _gles)
            ico_rd_gles_twin(rd_aura_band _gles_tiler "ICO_GL_FAKE_VENDOR_ID=5143")
        endif()
    endif()
endif()
