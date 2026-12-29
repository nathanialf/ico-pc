# rd_upload.cmake: the game's texture uploads (rd_upload.c, port/rhi/gl/
# gl_upload.c), included from port/render/CMakeLists.txt after the OpenGL twins.
#   rd_upload_count      rd_upload_count_test.c: the uploads a picture and a
#                        settings change make, and none for a texture no draw
#                        samples; _gl on OpenGL, where each is a call of the
#                        driver; rd_upload_hidden_gles the last on OpenGL ES, _noprepass
#                        and _nomerge without the vertex pre-pass and without
#                        the draw merge
#   rd_upload_grow       test/rd_upload_grow.cmake: a texture whose levels grow
#                        from frame to frame; _gl on OpenGL
#   rd_upload_ring       rd_ring_test.c: the upload ring's estimate against
#                        what synthetic pictures write, no ring made anew in
#                        settled ones; _gl on OpenGL, _gles on OpenGL ES without
#                        buffer storage, where no byte is sent as a ring is made
#   rd_upload_ring_small, _gl, _gles  a ring too small in the middle of a
#                        picture: a larger one takes over, no draw lost
#   rd_upload_ring_ab, _native, _gl, _gles  the same over fixtures: every target byte
#                        for byte with a ring that grows before the pre-pass
#                        and is replaced between draws; _native with the
#                        native draw, which reads the bones as it draws
#   rd_upload_ring_fit   test/rd_upload_ring_fit.cmake: over fixtures no
#                        picture writes more than its estimate
#   ring_reads_check     tools/check_ring_reads.py: no renderer source reads
#                        the ring's mapping but the diagnostics it lists
#   rd_upload_trial_ab   rd_upload_form_ab's comparison with desktop OpenGL's
#                        trial in play from the first upload in B
#   rd_upload_queue_gl   desktop OpenGL's watch in play moves to client memory
#                        where an upload waits for the queued work; _none_gl
#                        stays where none does; _gles, _storage_gles and
#                        _none_gles the same on OpenGL ES, _checks_gles inside
#                        a start-up check, whose uploads decide nothing, and
#                        after it; _send_gles where only sending the bytes to
#                        the buffer takes long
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

# rd_tex_phases: test/rd_tex_phases_test.c, a texture whose content comes back
# uploaded once a state (rd_tex_phases.h), and its log lines
add_executable(rd_tex_phases_test test/rd_tex_phases_test.c)
target_compile_options(rd_tex_phases_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_tex_phases_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_tex_phases_test PRIVATE ico_render)
ico_copy_sdl3_dll(rd_tex_phases_test)

# rd_upload_ring: test/rd_ring_test.c, the upload ring's size (rd_ring.h)
add_executable(rd_ring_test test/rd_ring_test.c)
target_compile_options(rd_ring_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_ring_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi"
                                                "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_ring_test PRIVATE ico_render)
if(TARGET ico_rhi_opengl)
    target_compile_definitions(rd_ring_test PRIVATE RD_RING_TEST_GL=1)
endif()
ico_copy_sdl3_dll(rd_ring_test)

# an A/B of test/rd_upload_ab.cmake; ENV its environment, the rest its words
function(ico_rd_upload_ab name env)
    set(_uab_list upload)
    if(name MATCHES "^rd_upload_ring_ab")
        set(_uab_list upload_ring)
    endif()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/upload/${name}")
    add_test(NAME ${name}
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/${_uab_list}.txt"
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
    # the changes while no draw samples the texture, without the vertex
    # pre-pass and without the draw merge
    foreach(_h prepass merge)
        string(TOUPPER "ICO_RD_VU_${_h}=0" _up_hid_env)
        add_test(NAME rd_upload_hidden_no${_h} COMMAND rd_upload_count_test --hidden)
        set_tests_properties(rd_upload_hidden_no${_h} PROPERTIES SKIP_RETURN_CODE 77
                             ENVIRONMENT "${_up_hid_env}")
    endforeach()
    add_test(NAME rd_tex_phases COMMAND rd_tex_phases_test)
    # one lavapipe thread: small pictures, each waited for, cost 20 threads
    # more in hand-overs than they save (16.7 s against 9.6)
    set_tests_properties(rd_tex_phases PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300
                         ENVIRONMENT "LP_NUM_THREADS=1")
    add_test(NAME rd_upload_grow
             COMMAND "${CMAKE_COMMAND}" -DTEST=$<TARGET_FILE:rd_upload_count_test>
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/upload/grow"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_upload_grow.cmake")
    set_tests_properties(rd_upload_grow PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 300)
    add_test(NAME rd_upload_ring COMMAND rd_ring_test)
    add_test(NAME rd_upload_ring_small COMMAND rd_ring_test --small)
    set(_ring_small "ICO_RD_FAKE_RING=64")
    set_tests_properties(rd_upload_ring PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                         ENVIRONMENT "ICO_RD_CHECKS_ONLY=none")
    set_tests_properties(rd_upload_ring_small PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                         ENVIRONMENT "ICO_RD_CHECKS_ONLY=none;${_ring_small}")
    set(_ring_ab "-DENV_B=ICO_RD_FAKE_RING=1$<SEMICOLON>ICO_RD_FAKE_RING_EVERY=11"
                 "-DREPEATS=1" -DONCE=1 "-DFORBID_A=in the middle of a picture in"
                 "-DREGEX_B=grows to [0-9]+ MB in the middle of a picture")
    ico_rd_upload_ab(rd_upload_ring_ab "" ${_ring_ab})
    ico_rd_upload_ab(rd_upload_ring_ab_native "" ${_ring_ab} "-DENV_A=ICO_RD_NATIVE_DRAW=1"
        "-DENV_B=ICO_RD_NATIVE_DRAW=1$<SEMICOLON>ICO_RD_FAKE_RING=1$<SEMICOLON>ICO_RD_FAKE_RING_EVERY=11")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/upload/ring_fit")
    add_test(NAME rd_upload_ring_fit
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/upload_ring_fit.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/upload/ring_fit"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_upload_ring_fit.cmake")
    set_tests_properties(rd_upload_ring_fit PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 300)
    add_test(NAME ring_reads_check
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_ring_reads.py")
    ico_rd_upload_ab(rd_upload_levels_ab "" "-DENV_A=ICO_RD_FAKE_ALL_LEVELS=1"
                     "-DREPEATS=1$<SEMICOLON>2" -DFEWER=1)
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        ico_rd_gl_twin(rd_upload_count)
        ico_rd_gl_twin(rd_tex_phases)
        set(_up_env "ICO_RHI_BACKEND=opengl" "LIBGL_ALWAYS_SOFTWARE=1"
                    "SDL_VIDEO_DRIVER=offscreen")
        foreach(_v "" _small)
            string(REPLACE "_small" "--small" _word "${_v}")
            string(REPLACE "--small" "ICO_RD_FAKE_RING=64" _ringenv "${_word}")
            add_test(NAME rd_upload_ring${_v}_gl COMMAND rd_ring_test ${_word})
            set_tests_properties(rd_upload_ring${_v}_gl PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
                                 LABELS "gl"
                                 ENVIRONMENT "${_up_env};ICO_RD_CHECKS_ONLY=none;${_ringenv}")
        endforeach()
        ico_rd_upload_ab(rd_upload_ring_ab_gl "${_up_env}" ${_ring_ab})
        add_test(NAME rd_upload_grow_gl
                 COMMAND "${CMAKE_COMMAND}" -DTEST=$<TARGET_FILE:rd_upload_count_test>
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/upload/grow_gl"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_upload_grow.cmake")
        set_tests_properties(rd_upload_grow_gl PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 300 ENVIRONMENT "${_up_env}" LABELS "gl")
        ico_rd_upload_ab(rd_upload_trial_ab "${_up_env};${ICO_GL43_ENV}"
                         "-DENV_A=ICO_GL_FAKE_UPLOAD_MS=0.1,0.1"
                         "-DENV_B=ICO_GL_FAKE_UPLOAD_MS=0.1,0.1$<SEMICOLON>ICO_GL_FAKE_UPLOAD_TRIAL=0"
                         "-DREPEATS=1" -DONCE=1
                         "-DREGEX_B=texture uploads on OpenGL: in play, from the upload buffer [0-9.]+ ms, from client memory [0-9.]+ ms a call [^\n]*presents 0 to")
        # a driver whose unpack buffer waits for the work queued before an
        # upload (Mesa's virgl), faked: the start sees no wait, the pictures do.
        # Every time is made up: a busy machine's own waits decide nothing
        set(_up_queue "ICO_RD_CHECKS_ONLY=none;ICO_GL_FAKE_UPLOAD_MS=0.005,0.004;ICO_GL_FAKE_UPLOAD_QUEUE_MS")
        add_test(NAME rd_upload_queue_gl
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_upload_queue_gl
                         "-DCMD=$<TARGET_FILE:rd_upload_count_test>$<SEMICOLON>--queue"
                         "-DREGEX=at the start, from the upload buffer [^\n]*the upload buffer kept$<SEMICOLON>in play, from the upload buffer [^\n]*: client memory kept"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_upload_queue_gl PROPERTIES TIMEOUT 120 LABELS "gl;gl43" ENVIRONMENT
                             "${_up_env};${ICO_GL43_ENV};${_up_queue}=8")
        # the same pictures on a driver that does not wait: nothing is tried
        add_test(NAME rd_upload_queue_none_gl
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_upload_queue_none_gl
                         "-DCMD=$<TARGET_FILE:rd_upload_count_test>$<SEMICOLON>--queue"
                         "-DREGEX=the upload buffer kept$<SEMICOLON>watched in play"
                         "-DFORBID=client memory kept"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_upload_queue_none_gl PROPERTIES TIMEOUT 120 LABELS "gl;gl43"
                             ENVIRONMENT "${_up_env};${ICO_GL43_ENV};${_up_queue}=0")
        # OpenGL ES's watch: without buffer storage (the buffers' copies in
        # memory) and with it (their mapping); no change where nothing waits,
        # no trial while a start-up check draws the same pictures
        set(_up_es "ICO_RHI_BACKEND=opengles" "ICO_GL_EXPECT_CONTEXT=es3.2"
                   "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen"
                   "ICO_RD_CHECKS_ONLY=none")
        set(_up_copies "ICO_GL_FAKE_NO_EXT=GL_EXT_buffer_storage")
        function(ico_rd_upload_queue_es name word env)
            set(_ues_test rd_upload_count_test)
            if(name MATCHES "^rd_upload_ring")
                set(_ues_test rd_ring_test)
            endif()
            add_test(NAME ${name}
                     COMMAND "${CMAKE_COMMAND}" -DNAME=${name}
                             "-DCMD=$<TARGET_FILE:${_ues_test}>$<SEMICOLON>${word}" ${ARGN}
                             -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
            set_tests_properties(${name} PROPERTIES TIMEOUT 120 LABELS "gl;gles"
                                 ENVIRONMENT "${env}")
        endfunction()
        set(_up_moves "in play, from the upload buffer [^\n]*: client memory kept")
        ico_rd_upload_queue_es(rd_upload_queue_gles --queue
            "${_up_es};${_up_copies};ICO_GL_FAKE_UPLOAD_QUEUE_MS=8"
            "-DREGEX=OpenGL ES: the upload buffer kept at the start; watched in play .the buffers' copies$<SEMICOLON>${_up_moves}")
        ico_rd_upload_queue_es(rd_upload_queue_storage_gles --queue
            "${_up_es};ICO_GL_FAKE_UPLOAD_QUEUE_MS=8"
            "-DREGEX=OpenGL ES: the upload buffer kept at the start; watched in play .the buffers' mapping$<SEMICOLON>${_up_moves}")
        ico_rd_upload_queue_es(rd_upload_queue_none_gles --queue
            "${_up_es};${_up_copies};ICO_GL_FAKE_UPLOAD_QUEUE_MS=0"
            "-DREGEX=OpenGL ES: the upload buffer kept at the start; watched in play"
            "-DFORBID=client memory kept")
        ico_rd_upload_queue_es(rd_upload_queue_checks_gles --queue-checks
            "${_up_es};${_up_copies};ICO_GL_FAKE_UPLOAD_QUEUE_MS=8"
            "-DREGEX=queue: the check is over.*${_up_moves}"
            "-DFORBID=in play, from the upload buffer.*queue: the check is over")
        # the upload ring with the buffers' copies: nothing sent as one is made
        set(_ring_none "-DREGEX=the buffers' copies: 0 bytes sent as they were made")
        ico_rd_upload_queue_es(rd_upload_ring_gles "" "${_up_es};${_up_copies}" "${_ring_none}")
        ico_rd_upload_queue_es(rd_upload_ring_small_gles --small
            "${_up_es};${_up_copies};ICO_RD_FAKE_RING=64" "${_ring_none}")
        ico_rd_upload_ab(rd_upload_ring_ab_gles "${_up_es};${_up_copies}" ${_ring_ab})
        # nothing waits, but the buffer's bytes take 8 ms to send: counted
        ico_rd_upload_queue_es(rd_upload_queue_send_gles --queue
            "${_up_es};${_up_copies};ICO_GL_FAKE_UPLOAD_QUEUE_MS=0;ICO_GL_FAKE_UPLOAD_SEND_MS=8"
            "-DREGEX=${_up_moves}")
        # a texture that changes while no draw samples it, on OpenGL ES, and the
        # log's lines (rd_tex_need.h)
        ico_rd_upload_queue_es(rd_upload_hidden_gles --hidden "${_up_es};${_up_copies}"
            "-DREGEX=texture .worn. .128x128.: its content changes, but no draw of the picture samples it$<SEMICOLON>texture .worn. .128x128.: drawn again: its content of now taken, after 11 changes left"
            "-DFORBID=drawn while its change waited")
        # the texture states on OpenGL ES without buffer storage (a Chromebook's
        # kind), and the log's lines: kept, and given up for the memory and
        # for want of a round
        add_test(NAME rd_tex_phases_gles
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_tex_phases_gles
                         "-DCMD=$<TARGET_FILE:rd_tex_phases_test>"
                         "-DREGEX=texture .round. .128x128.: its content came back: 28 states kept .1792 KB.$<SEMICOLON>cut to 8 .512 KB.: the free memory fell below$<SEMICOLON>its 40 states .40 KB. are not kept any more .the most states"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_tex_phases_gles PROPERTIES TIMEOUT 300 LABELS "gl;gles"
                             ENVIRONMENT "${_up_es};${_up_copies};LP_NUM_THREADS=1")
        set(_up_words "-DENV_A=ICO_GL_FAKE_UPLOAD_MS=0.1,0.1" "-DENV_B=ICO_GL_FAKE_UPLOAD_MS=10,0.1"
                      "-DREGEX_A=ICO_GL_FAKE_UPLOAD_MS\\): the upload buffer kept"
                      "-DREGEX_B=ICO_GL_FAKE_UPLOAD_MS\\): client memory kept")
        ico_rd_upload_ab(rd_upload_form_ab "${_up_env};${ICO_GL43_ENV}" ${_up_words})
        ico_rd_upload_ab(rd_upload_form_storage_ab "${_up_env}" ${_up_words})
    endif()
endif()
