# rd_vfetch_rows.cmake: the rc bench's vertex fetch rows (rd_vfetch_rows.c, rd_vfetch_rows.h,
# port/shaders/vfetch_probe.hlsl; docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The vertex fetch rows"),
# included from rd_bench.cmake.
#
# rd_vfetch_rows_test (rd_vfetch_rows, CPU): the rows' names, the scene's words (finite floats of
# sign 0, every triangle drawn, the target covered once), the picture hash, the ranking line.
target_sources(ico_render PRIVATE rd_vfetch_rows.c)

add_executable(rd_vfetch_rows_test test/rd_vfetch_rows_test.c)
target_compile_options(rd_vfetch_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vfetch_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_vfetch_rows_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_vfetch_rows_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vfetch_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vfetch_rows COMMAND rd_vfetch_rows_test)
endif()

# rd_vfetch_ab (test/rd_vfetch_ab.cmake -DAPI=vulkan): rd_replay_tool --bench 1 on lavapipe over
# the title's frame with the vertex fetch rows alone (ICO_RD_BENCH_ROWS=vfetch, one alternation a
# row): rows a, b, d, e and f offered and drawn (c is OpenGL ES's alone), each row's picture
# check (the frame's picture the baseline's) and its scratch picture the same as row a's, the
# ranking line.  rd_gles_vfetch_ab (-DAPI=gles): the same on llvmpipe's OpenGL ES 3.2 with
# ICO_RHI_GL_RECORD_TEX=1, row c too.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vfetch_ab")
    add_test(NAME rd_vfetch_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-title-dark-0300 -DAPI=vulkan
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vfetch_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vfetch_ab.cmake")
    set_tests_properties(rd_vfetch_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_env)
        set_tests_properties(rd_vfetch_ab PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND ICO_RHI_OPENGL AND ICO_RHI_OPENGL_ES
   AND ICO_SHADERS_GLSL_ES AND TARGET ico_rhi_opengl AND CMAKE_SYSTEM_NAME STREQUAL "Linux"
   AND NOT ANDROID)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/vfetch_ab")
    add_test(NAME rd_gles_vfetch_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     -DFIXTURE=fx-title-dark-0300 -DAPI=gles
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/vfetch_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vfetch_ab.cmake")
    set_tests_properties(rd_gles_vfetch_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600
                         LABELS "gl;gles"
                         ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
endif()
