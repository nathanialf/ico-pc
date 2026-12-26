# rd_shot_thread.cmake: the state picture read by OpenGL's compile thread
# while the renderer draws (rd_shot_late.h; test/rd_shot_thread_test.c),
# included from port/render/CMakeLists.txt after ico_render.
add_executable(rd_shot_thread_test test/rd_shot_thread_test.c)
target_compile_options(rd_shot_thread_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_shot_thread_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi")
target_link_libraries(rd_shot_thread_test PRIVATE ico_render SDL3::SDL3)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_shot_thread_test)
endif()
if(ICO_RUN_TESTS AND UNIX AND NOT APPLE)
    # rd_shot_thread_gl: in an X server of its own (GLX) where xvfb-run is
    # found, else on SDL's offscreen driver; rd_shot_thread_gles: offscreen (EGL)
    find_program(ICO_XVFB_RUN xvfb-run)
    set(_shot_off "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen")
    set(_shot_x11 "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=x11")
    set(_shot_run)
    set(_shot_env ${_shot_off})
    if(ICO_XVFB_RUN)
        set(_shot_run "${ICO_XVFB_RUN}" -a -s "-screen 0 640x480x24")
        set(_shot_env ${_shot_x11})
    endif()
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _shot_env "ASAN_OPTIONS=detect_leaks=0")
        list(APPEND _shot_off "ASAN_OPTIONS=detect_leaks=0")
    endif()
    add_test(NAME rd_shot_thread_gl
             COMMAND ${_shot_run} $<TARGET_FILE:rd_shot_thread_test> opengl
                     "${CMAKE_CURRENT_BINARY_DIR}/rd_shot_thread_gl.log")
    set_tests_properties(rd_shot_thread_gl PROPERTIES ENVIRONMENT "${_shot_env}"
                         LABELS "render;gl" TIMEOUT 120 SKIP_RETURN_CODE 77)
    add_test(NAME rd_shot_thread_gles
             COMMAND rd_shot_thread_test opengles
                     "${CMAKE_CURRENT_BINARY_DIR}/rd_shot_thread_gles.log")
    set_tests_properties(rd_shot_thread_gles PROPERTIES ENVIRONMENT "${_shot_off}"
                         LABELS "render;gles" TIMEOUT 120 SKIP_RETURN_CODE 77)
endif()
