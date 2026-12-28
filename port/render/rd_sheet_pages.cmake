# rd_sheet_pages.cmake: the menu text's pages of strip scale 3, baked on the tile-based classes
# where the free memory allows (rd_sheet_pages.c, rd_sheet_pages.h; docs/port/SHADERS.md, "The 3x
# bake").  Its tests are rd_sheet_bake (the texels, the room's rule), rd_pixel (the pages
# through both shaders, with room, without and unknown), whose programs stand above, and
# rd_sheet_page.  Included from CMakeLists.txt after the OpenGL twins' functions.
target_sources(ico_render PRIVATE rd_sheet_pages.c)

# rd_sheet_page (test/rd_sheet_page_test.c): a page whose baked texture or upload ring is refused
# drawn by the sheet shader, the same bytes and no further upload; another ink uploaded with the
# picture that draws the page; the room counted with the rings' growth.  _gl and _gles on OpenGL.
if(ICO_RUN_TESTS)
    add_executable(rd_sheet_page_test test/rd_sheet_page_test.c)
    target_compile_options(rd_sheet_page_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_sheet_page_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi"
                                                          "${CMAKE_SOURCE_DIR}/port/shaders")
    target_link_libraries(rd_sheet_page_test PRIVATE ico_render)
    if(COMMAND ico_copy_sdl3_dll)
        ico_copy_sdl3_dll(rd_sheet_page_test)
    endif()
    add_test(NAME rd_sheet_page COMMAND rd_sheet_page_test)
    set_tests_properties(rd_sheet_page PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                         ENVIRONMENT "ICO_RD_CHECKS_ONLY=none")
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl
       AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
        ico_rd_gl_twin(rd_sheet_page)
        if(ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL_ES)
            ico_rd_gles_twin(rd_sheet_page _gles)
        endif()
    endif()
endif()
