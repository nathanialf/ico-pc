# rd_crack_nofog.cmake: the crack fill in a picture without fog
# (rd_crack_nofog.c; docs/port/RENDER_POST.md, "Without fog"), included from
# CMakeLists.txt after the OpenGL twins' function.
#
# rd_crack_nofog and its twins _gl and _gles (test/rd_crack_nofog_test.c): two
# room pieces that meet on a line and share no corner, over a bright background
# without fog; _tiler the same on a tile-based GPU's limits, _poison with what
# the store plan leaves out of memory cleared to another value (the fill reads
# SCENE's depth after the last draw that uses it).
# rd_crack_nofog_checks (the same program, "checks"): the start's self-tests and the rate card at
# Enhanced 2x draw no fill, and the game's first picture after them does.
if(ICO_RUN_TESTS)
    add_executable(rd_crack_nofog_test test/rd_crack_nofog_test.c)
    target_compile_options(rd_crack_nofog_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_crack_nofog_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
    target_link_libraries(rd_crack_nofog_test PRIVATE ico_render)
    add_test(NAME rd_crack_nofog COMMAND rd_crack_nofog_test)
    add_test(NAME rd_crack_nofog_tiler COMMAND rd_crack_nofog_test)
    add_test(NAME rd_crack_nofog_poison COMMAND rd_crack_nofog_test)
    set_tests_properties(rd_crack_nofog PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                                                   ENVIRONMENT "${_dc_env}")
    set_tests_properties(rd_crack_nofog_tiler PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                         ENVIRONMENT "${_dc_env};ICO_VK_FAKE_LIMITS=moltenvk;ICO_RD_STORE_POISON=1")
    set_tests_properties(rd_crack_nofog_poison PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                         ENVIRONMENT "${_dc_env};ICO_RD_STORE_POISON=1")
    add_test(NAME rd_crack_nofog_checks
             COMMAND rd_crack_nofog_test checks "${CMAKE_CURRENT_BINARY_DIR}/rd_crack_nofog_checks.log")
    set_tests_properties(rd_crack_nofog_checks PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900
                         ENVIRONMENT "${_dc_env};ICO_RD_RATECARD=1")
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl
       AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
        ico_rd_gl_twin(rd_crack_nofog)
        if(ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL_ES)
            ico_rd_gles_twin(rd_crack_nofog _gles)
        endif()
    endif()
endif()
