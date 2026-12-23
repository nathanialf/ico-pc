# rd_upload.cmake: the game's texture uploads (rd_upload.c, port/rhi/gl/
# gl_upload.c), included from port/render/CMakeLists.txt after the OpenGL twins.
#   rd_upload_count      rd_upload_count_test.c: the uploads a picture and a
#                        settings change make; _gl on OpenGL, where each is a
#                        call of the driver
#   rd_upload_grow       test/rd_upload_grow.cmake: a texture whose levels grow
#                        from frame to frame; _gl on OpenGL
#   rd_upload_trial_ab   rd_upload_form_ab's comparison with desktop OpenGL's
#                        trial in play from the first upload in B
#   rd_upload_levels_ab, rd_upload_form_ab, rd_upload_form_storage_ab
#                        test/rd_upload_ab.cmake: the same picture byte for
#                        byte with the levels the draws reach and with every
#                        chain whole, from the unpack buffer and from client
#                        memory
add_executable(rd_upload_count_test test/rd_upload_count_test.c)
target_compile_options(rd_upload_count_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_upload_count_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_upload_count_test PRIVATE ico_render)
ico_copy_sdl3_dll(rd_upload_count_test)

# an A/B of test/rd_upload_ab.cmake; ENV its environment, the rest its words
function(ico_rd_upload_ab name env)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/upload/${name}")
    add_test(NAME ${name}
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/upload.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/upload/${name}" ${ARGN}
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_upload_ab.cmake")
    set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(env)
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "${env}" LABELS "gl")
    endif()
endfunction()

if(ICO_RUN_TESTS)
    add_test(NAME rd_upload_count COMMAND rd_upload_count_test)
    set_tests_properties(rd_upload_count PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME rd_upload_grow
             COMMAND "${CMAKE_COMMAND}" -DTEST=$<TARGET_FILE:rd_upload_count_test>
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/upload/grow"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_upload_grow.cmake")
    set_tests_properties(rd_upload_grow PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 300)
    ico_rd_upload_ab(rd_upload_levels_ab "" "-DENV_A=ICO_RD_FAKE_ALL_LEVELS=1"
                     "-DREPEATS=1$<SEMICOLON>2" -DFEWER=1)
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        ico_rd_gl_twin(rd_upload_count)
        set(_up_env "ICO_RHI_BACKEND=opengl" "LIBGL_ALWAYS_SOFTWARE=1"
                    "SDL_VIDEO_DRIVER=offscreen")
        add_test(NAME rd_upload_grow_gl
                 COMMAND "${CMAKE_COMMAND}" -DTEST=$<TARGET_FILE:rd_upload_count_test>
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/upload/grow_gl"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_upload_grow.cmake")
        set_tests_properties(rd_upload_grow_gl PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 300 ENVIRONMENT "${_up_env}" LABELS "gl")
        ico_rd_upload_ab(rd_upload_trial_ab "${_up_env};${ICO_GL43_ENV}"
                         "-DENV_A=ICO_GL_FAKE_UPLOAD_MS=0.1,0.1"
                         "-DENV_B=ICO_GL_FAKE_UPLOAD_MS=0.1,0.1$<SEMICOLON>ICO_GL_FAKE_UPLOAD_TRIAL=0"
                         "-DREPEATS=1"
                         "-DREGEX_B=texture uploads on OpenGL: in play, from the upload buffer [0-9.]+ ms, from client memory [0-9.]+ ms a call [^\n]*present 0")
        set(_up_words "-DENV_A=ICO_GL_FAKE_UPLOAD_MS=0.1,0.1" "-DENV_B=ICO_GL_FAKE_UPLOAD_MS=10,0.1"
                      "-DREGEX_A=ICO_GL_FAKE_UPLOAD_MS\\): the upload buffer kept"
                      "-DREGEX_B=ICO_GL_FAKE_UPLOAD_MS\\): client memory kept")
        ico_rd_upload_ab(rd_upload_form_ab "${_up_env};${ICO_GL43_ENV}" ${_up_words})
        ico_rd_upload_ab(rd_upload_form_storage_ab "${_up_env}" ${_up_words})
    endif()
endif()
