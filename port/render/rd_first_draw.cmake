# rd_first_draw.cmake: a device lost in the start-up checks, and the renderer
# on a virtual graphics device whose driver compiles at a program's first draw
# (issue 243; port/rhi/gl/gl_warm.c, docs/port/RHI_GL_COMPILES.md), included
# at the end of port/render/CMakeLists.txt after the OpenGL twins.

# rd_start_lost_{lost,inside,sound} (test/rd_start_lost_test.c): no check
# result, rate card or start-up pipeline from a lost device
add_executable(rd_start_lost_test test/rd_start_lost_test.c)
target_compile_options(rd_start_lost_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_start_lost_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi")
target_link_libraries(rd_start_lost_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_start_lost_test)
endif()
if(ICO_RUN_TESTS)
    foreach(_m lost inside sound)
        add_test(NAME rd_start_lost_${_m} COMMAND rd_start_lost_test ${_m})
        set(_sl_env ${_env}
            "ICO_CHECKS_FILE=${CMAKE_CURRENT_BINARY_DIR}/rd_start_lost_${_m}_checks.txt"
            "ICO_RATECARD_FILE=${CMAKE_CURRENT_BINARY_DIR}/rd_start_lost_${_m}_card.txt"
            "ICO_RATECARD_VERSION=v0.0.0")
        if(_m STREQUAL "inside")
            list(APPEND _sl_env "ICO_RD_RATECARD_SABOTAGE=lost")
        endif()
        set_tests_properties(rd_start_lost_${_m} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
                             ENVIRONMENT "${_sl_env}")
    endforeach()
endif()

# rd_first_draw_<t>: a render test's own checks on llvmpipe as such a device
# (ICO_GL_FAKE_LATE_COMPILE_MS=1), held to OpenGL 4.3 without buffer storage
# as Mesa's virgl is (rd_gl43.cmake): every pipeline drawn with once when it
# is made, none left out, no GL error, the same pictures
if(ICO_RUN_TESTS AND TARGET ico_rhi_opengl AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID
   AND DEFINED ICO_GL43_ENV)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/first_draw")
    set(_fd_env "ICO_RHI_BACKEND=opengl" "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen"
        "ICO_GL_FAKE_LATE_COMPILE_MS=1" ${ICO_GL43_ENV})
    if(ICO_SANITIZE MATCHES "address")
        # Mesa keeps allocations past the context's end (port/rhi/CMakeLists.txt, rhi_gl)
        list(APPEND _fd_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    foreach(_t "layout|rd_layout_test" "tex|rd_tex_test" "fog|rd_fog_test"
            "selftest|rd_vuprepass_selftest_test on plain"
            "copy_route|rd_vuprepass_selftest_test on plain")
        string(REGEX REPLACE "\\|.*" "" _n "${_t}")
        string(REGEX REPLACE "^[^|]*\\|" "" _c "${_t}")
        string(REPLACE " " ";" _c "${_c}")
        list(GET _c 0 _exe)
        if(NOT TARGET ${_exe})
            message(FATAL_ERROR "rd_first_draw: no target ${_exe}")
        endif()
        list(REMOVE_AT _c 0)
        string(REPLACE ";" "$<SEMICOLON>" _args "${_c}")
        set(_cmd "$<TARGET_FILE:${_exe}>")
        if(_args)
            string(APPEND _cmd "$<SEMICOLON>${_args}")
        endif()
        # copy_route: the driver's own copy of the VU record gives the draws
        # nothing (ICO_RD_VU_PREPASS_SABOTAGE=copy): the self-test goes on to
        # the copies through the CPU's memory and the pre-pass stays on
        set(_more)
        set(_menv)
        if(_n STREQUAL "copy_route")
            set(_more "$<SEMICOLON>again with the record copied through the CPU's memory$<SEMICOLON>rd: VU pre-pass: on .self-test")
            set(_menv "ICO_RD_VU_PREPASS_SABOTAGE=copy")
        endif()
        add_test(NAME rd_first_draw_${_n}
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_first_draw_${_n} "-DCMD=${_cmd}"
                         "-DWD=${CMAKE_CURRENT_BINARY_DIR}/first_draw"
                         "-DREGEX=rhi_gl: first draws: [1-9][0-9]* pipelines drawn with when made, [^\n]* 0 could not be${_more}"
                         "-DFORBID=raised a GL error"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_first_draw_${_n} PROPERTIES LABELS "gl;gl43" TIMEOUT 600
            ENVIRONMENT "${_fd_env};${_menv}")
    endforeach()
endif()
