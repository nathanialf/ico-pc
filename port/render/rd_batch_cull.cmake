# rd_batch_cull.cmake: the batches of a kept mesh command that draw nothing left out of its draws
# (rd_batch_cull.h; docs/port/CULLING.md "The batches of a kept command"), included from
# rd_vis_cost.cmake near the end of port/render/CMakeLists.txt.
target_sources(ico_render PRIVATE rd_batch_cull.c)

# rd_batch_cull (test/rd_batch_cull_test.c, --rule, no device): the rule against the VU's own
# arithmetic, over random cameras, boxes and triangles: no batch left out holds a triangle the
# program would draw on the target; the wrong tests (rd__bc_sabotage) are seen.
# rd_batch_cull_room (--room): a made-up room of many batches round the camera, drawn with the test
# and without it: SCENE and its depth byte for byte the same, the triangles drawn as stated, never
# a draw more, the settled picture answered from the one before; the wrong tests change the picture.
# _ref: the native draw off (the pre-pass's path).  _gl, _gles, _gles_ref: the same on OpenGL and
# OpenGL ES.
add_executable(rd_batch_cull_test test/rd_batch_cull_test.c)
target_compile_options(rd_batch_cull_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_batch_cull_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_batch_cull_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_batch_cull_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_batch_cull COMMAND rd_batch_cull_test --rule)
    foreach(_bcn 1 0)
        set(_bcs "")
        if(_bcn EQUAL 0)
            set(_bcs "_ref")
        endif()
        add_test(NAME rd_batch_cull_room${_bcs} COMMAND rd_batch_cull_test --room)
        set_tests_properties(rd_batch_cull_room${_bcs} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
                             ENVIRONMENT
                             "ICO_RD_CHECKS_ONLY=none;ICO_RD_NATIVE_DRAW=${_bcn};LP_NUM_THREADS=2")
        if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
            foreach(_bcg gl gles)
                if(_bcn EQUAL 0 AND _bcg STREQUAL "gl")
                    continue()
                endif()
                string(REPLACE "gl" "opengl" _bcb "${_bcg}")
                add_test(NAME rd_batch_cull_room_${_bcg}${_bcs} COMMAND rd_batch_cull_test --room)
                set_tests_properties(rd_batch_cull_room_${_bcg}${_bcs} PROPERTIES
                                     SKIP_RETURN_CODE 77 TIMEOUT 300 LABELS "gl" ENVIRONMENT
                                     "ICO_RHI_BACKEND=${_bcb};LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_RD_CHECKS_ONLY=none;ICO_RD_NATIVE_DRAW=${_bcn};LP_NUM_THREADS=2")
            endforeach()
        endif()
    endforeach()
endif()
