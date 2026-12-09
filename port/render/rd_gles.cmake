# rd_gles.cmake: the renderer on OpenGL ES (port/rhi/gl's ES profile; rd_gles.c,
# rd_shader_plan.c rd__shader_in_column, rd_vu_flat0.c; docs/port/BACKENDS.md
# and docs/port/PIPELINES.md, "OpenGL ES"), included from port/render/
# CMakeLists.txt after rd_gl42.cmake (a file of its own: that file is near
# the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_gles.c)

# rd_gles_plan_test (ctest rd_gles_plan): OpenGL ES's start-up shader set
# walked with no device (rd__shader_plan_walk): every module the start
# cannot do without has ES text, the set is desktop OpenGL's name for name,
# a module with a second blend output only with dual-source blending; CPU
# only.  Exit 77 for a table without the ES column.
if(ICO_SHADERS_GLSL_ES AND TARGET ico_rhi_opengl)
    add_executable(rd_gles_plan_test test/rd_gles_plan_test.c)
    target_compile_options(rd_gles_plan_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(rd_gles_plan_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                          "${CMAKE_SOURCE_DIR}/port/rhi"
                                                          "${CMAKE_SOURCE_DIR}/port/rhi/gl"
                                                          "${CMAKE_SOURCE_DIR}/port/shaders")
    target_link_libraries(rd_gles_plan_test PRIVATE ico_render)
    if(ICO_RUN_TESTS)
        add_test(NAME rd_gles_plan COMMAND rd_gles_plan_test)
        set_tests_properties(rd_gles_plan PROPERTIES SKIP_RETURN_CODE 77 LABELS "gles")
    endif()
endif()

# <name><suffix> from <name>: its command and environment on OpenGL ES 3.2
# (ICO_RHI_BACKEND=opengles, ICO_GL_EXPECT_CONTEXT=es3.2: the backend ends
# the process with exit code 3 unless the context is OpenGL ES 3.2) on
# llvmpipe, with the words in ARGN added (the tests' fakes), its own folder
# <build>/gles for the files it writes, three times its timeout, the labels
# gl and gles.  No skip code is taken from <name>: a 77 here (no device, or
# a start set without its modules) fails.  A test that takes a Vulkan fake
# has no twin, as on desktop OpenGL (ico_rd_gl_twin).  CHECK <regex...>
# after the words: the twin runs through port/rhi/test/
# rhi_gles_fall_run.cmake, which also wants a line matching each (the
# replacements' twins: the replacement ran).
function(ico_rd_gles_twin name suffix)
    cmake_parse_arguments(PARSE_ARGV 2 _tw "" "" "CHECK")
    get_property(_cmd GLOBAL PROPERTY "ICO_TEST_COMMAND_${name}")
    if(NOT _cmd)
        message(WARNING "ico: ${name} is not a test, no OpenGL ES twin")
        return()
    endif()
    get_test_property(${name} ENVIRONMENT _tenv)
    set(_genv "ICO_RHI_BACKEND=opengles" "ICO_GL_EXPECT_CONTEXT=es3.2" "LIBGL_ALWAYS_SOFTWARE=1"
              "SDL_VIDEO_DRIVER=offscreen" ${_tw_UNPARSED_ARGUMENTS})
    if(_tenv AND NOT _tenv STREQUAL "NOTFOUND")
        foreach(_e IN LISTS _tenv)
            if(_e MATCHES "^ICO_VK_(FAKE_|ATTACHMENT_READ)")
                message(WARNING "ico: ${name} takes a Vulkan fake, no OpenGL ES twin")
                return()
            endif()
            if(_e MATCHES "^(VK_ADD_LAYER_PATH|VK_KHRONOS_VALIDATION_|ICO_VK_VALIDATION)")
                continue()
            endif()
            list(APPEND _genv "${_e}")
        endforeach()
    endif()
    set(_bin "${CMAKE_CURRENT_BINARY_DIR}")
    get_property(_wd GLOBAL PROPERTY "ICO_TEST_WORKING_DIRECTORY_${name}")
    if(NOT _wd)
        set(_wd "${_bin}")
    endif()
    string(REPLACE "${_bin}" "${_bin}/gles" _wd "${_wd}")
    file(MAKE_DIRECTORY "${_wd}")
    set(_gcmd)
    foreach(_a IN LISTS _cmd)
        if(IS_DIRECTORY "${_a}")
            string(REPLACE "${_bin}" "${_bin}/gles" _a "${_a}")
            file(MAKE_DIRECTORY "${_a}")
        else()
            string(REPLACE "${_bin}" "${_bin}/gles" _a "${_a}")
        endif()
        list(APPEND _gcmd "${_a}")
    endforeach()
    set(_t ${name}${suffix})
    if(_tw_CHECK)
        # exit 0 and the lines CHECK names (port/rhi/test/rhi_gles_fall_run.cmake)
        # a test named by its target (add_test resolves that only as COMMAND's
        # first word): the program's file, for the script's own run
        set(_fcmd)
        foreach(_a IN LISTS _gcmd)
            if(TARGET "${_a}")
                set(_a "$<TARGET_FILE:${_a}>")
            endif()
            list(APPEND _fcmd "${_a}")
        endforeach()
        string(REPLACE ";" "$<SEMICOLON>" _c "${_fcmd}")
        string(REPLACE ";" "$<SEMICOLON>" _r "${_tw_CHECK}")
        add_test(NAME ${_t}
                 COMMAND "${CMAKE_COMMAND}" -DNAME=${_t} "-DCMD=${_c}" "-DREGEX=${_r}"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake"
                 WORKING_DIRECTORY "${_wd}")
    else()
        add_test(NAME ${_t} COMMAND ${_gcmd} WORKING_DIRECTORY "${_wd}")
    endif()
    set_tests_properties(${_t} PROPERTIES ENVIRONMENT "${_genv}")
    get_test_property(${name} TIMEOUT _to)
    if(NOT _to OR _to STREQUAL "NOTFOUND")
        set(_to 1500)
    endif()
    math(EXPR _to "${_to} * 3")
    get_test_property(${name} LABELS _labels)
    if(NOT _labels OR _labels STREQUAL "NOTFOUND")
        set(_labels "")
    endif()
    set_tests_properties(${_t} PROPERTIES TIMEOUT ${_to} LABELS "${_labels};gl;gles")
    get_test_property(${name} RUN_SERIAL _serial)
    if(_serial)
        set_tests_properties(${_t} PROPERTIES RUN_SERIAL TRUE)
    endif()
endfunction()

if(ICO_RUN_TESTS AND ICO_RHI_OPENGL AND ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL
   AND ICO_SHADERS_GLSL_ES AND TARGET ico_rhi_opengl AND CMAKE_SYSTEM_NAME STREQUAL "Linux"
   AND NOT ANDROID)
    # a small set (about 40 s on the build host's llvmpipe, a cold shader
    # cache): the attribute layout, the fog, the textures, the
    # interpolation, the raw path, MSAA and the water (rd_state makes no
    # device; rd_shadow's minutes are rd_gles_ab's shadow fixture's)
    foreach(_n rd_layout rd_fog rd_tex rd_interp rd_raw rd_msaa rd_water)
        if(TEST ${_n})
            ico_rd_gles_twin(${_n} _gles)
        endif()
    endforeach()
    # the two-pass blend: an ES driver without GL_EXT_blend_func_extended
    # (the _nodual twins, no module with a second output asked for)
    if(TEST rd_raw)
        ico_rd_gles_twin(rd_raw _gles_nodual "ICO_GL_FAKE_NO_EXT=GL_EXT_blend_func_extended")
    endif()
    # rd_vuprepass_gles_loads_poisoned: the VU pre-pass self-test on OpenGL
    # ES with every DONT_CARE load cleared to values no picture holds
    # (ICO_GL_FAKE_INVALIDATE=clear-loads: as a tile-based GPU leaves the
    # pixels no draw writes) passes with the record at play's size: no slot
    # a main draw reads is left unwritten by the record's passes
    if(TARGET rd_vuprepass_selftest_test)
        add_test(NAME rd_vuprepass_gles_loads_poisoned
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_vuprepass_gles_loads_poisoned
                         "-DCMD=$<TARGET_FILE:rd_vuprepass_selftest_test>$<SEMICOLON>on"
                         "-DREGEX=DONT_CARE loads cleared to values no picture holds.*VU pre-pass: on \\(self-test: prelit, lit, skin, the tick cameras, the record at [0-9]+ rows \\(play's size\\) and particles byte for byte"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_vuprepass_gles_loads_poisoned PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_INVALIDATE=clear-loads"
                             LABELS "gl;gles" TIMEOUT 300)
    endif()
    # rd_blend_selftest_gles_dual_lost: the blend self-test on OpenGL ES with
    # every sprite_ps draw's second source equal to its first output
    # (ICO_GL_FAKE_DUAL_LOST=sprite_ps, gl_resource.c): the run-wide fault
    # is caught and the two-pass blend kept (the Adreno 640's flat self-test
    # arm showed the same blend on one draw, its game draws did not)
    if(TARGET rd_blend_selftest_test)
        add_test(NAME rd_blend_selftest_gles_dual_lost
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_blend_selftest_gles_dual_lost
                         "-DCMD=$<TARGET_FILE:rd_blend_selftest_test>$<SEMICOLON>fixed"
                         "-DREGEX=self-test: fixed-function fail [0-9]+ -> two-pass ok 1"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_blend_selftest_gles_dual_lost PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_DUAL_LOST=sprite_ps"
                             LABELS "gl;gles" TIMEOUT 300)
    endif()
    # no texture views: the UINT views and the stencil read off (the
    # profile's own words)
    if(TEST rd_water)
        ico_rd_gles_twin(rd_water _gles_noview
                         "ICO_GL_FAKE_NO_EXT=GL_EXT_texture_view,GL_OES_texture_view")
    endif()
    # a tile-based vendor (ICO_GL_FAKE_VENDOR_ID=5143: Qualcomm's tile-vendors
    # and other-tiler rows, the tile-based profile class and its columns)
    # with every DONT_CARE store cleared to values no picture holds
    # (ICO_GL_FAKE_INVALIDATE=clear): the same pictures, the two lines said
    set(_tile "a tile-based GPU: the tiler rows and the tile-based profile class apply")
    set(_gone "render pass stores: DONT_CARE attachments cleared")
    foreach(_n rd_fog rd_water)
        if(TEST ${_n})
            ico_rd_gles_twin(${_n} _gles_tiler "ICO_GL_FAKE_VENDOR_ID=5143"
                             "ICO_GL_FAKE_INVALIDATE=clear" CHECK "${_tile}" "${_gone}")
        endif()
    endforeach()
    # the replacements' twins (port/rhi/gl/gl_es_fall.c; BACKENDS.md "OpenGL
    # ES"): each fake alone on rd_layout, rd_interp and rd_fog, then every
    # one at once (with no dual-source blend, texture view or timer query
    # either) on those and rd_water; each must say its replacement ran
    set(_ran "OpenGL ES replacement ran: the first")
    set(_np "${_ran} shader rewritten for noperspective varyings")
    set(_vb "${_ran} shader rewritten for vertex storage blocks")
    set(_bc "${_ran} written range sent from a buffer's copy")
    foreach(_n rd_layout rd_interp rd_fog rd_water)
        if(NOT TEST ${_n})
            continue()
        endif()
        if(NOT _n STREQUAL "rd_water")
            ico_rd_gles_twin(${_n} _gles_noperspective
                             "ICO_GL_FAKE_NO_EXT=GL_NV_shader_noperspective_interpolation"
                             CHECK "${_np}")
            ico_rd_gles_twin(${_n} _gles_vertex_blocks "ICO_GL_FAKE_VERTEX_SSBO=0" CHECK "${_vb}")
            ico_rd_gles_twin(${_n} _gles_buffer_copies "ICO_GL_FAKE_NO_EXT=GL_EXT_buffer_storage"
                             CHECK "${_bc}")
        endif()
        ico_rd_gles_twin(${_n} _gles_fall_all "ICO_GL_FAKE_VERTEX_SSBO=0"
                         "ICO_GL_FAKE_NO_EXT=GL_NV_shader_noperspective_interpolation,GL_EXT_buffer_storage,GL_EXT_blend_func_extended,GL_EXT_texture_view,GL_OES_texture_view,GL_EXT_disjoint_timer_query"
                         CHECK "${_np}" "${_vb}" "${_bc}")
    endforeach()
    # rd_gles_ab (test/rd_gles_ab.cmake): the fixtures of lists/gles.txt on
    # desktop OpenGL (on OpenGL ES's last-vertex rule, ICO_GL_FAKE_PROVOKING_LAST)
    # and on OpenGL ES 3.2, Enhanced at 2x, every target byte for byte
    if(TARGET rd_replay_tool)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab")
        add_test(NAME rd_gles_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_fall: the same with every replacement of gl_es_fall.c
        # on the OpenGL ES side (no noperspective extension, no buffer
        # storage, no vertex storage block): the same bytes as desktop
        # OpenGL, and each replacement's line in every OpenGL ES run
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_fall")
        set(_ran "OpenGL ES replacement ran: the first")
        add_test(NAME rd_gles_ab_fall
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_fall" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         "-DES_ENV=ICO_GL_FAKE_NO_EXT=GL_NV_shader_noperspective_interpolation,GL_EXT_buffer_storage$<SEMICOLON>ICO_GL_FAKE_VERTEX_SSBO=0"
                         "-DES_REGEX=${_ran} shader rewritten for noperspective varyings$<SEMICOLON>${_ran} shader rewritten for vertex storage blocks$<SEMICOLON>${_ran} vertex texture filled$<SEMICOLON>${_ran} written range sent from a buffer's copy"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab_fall PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_upload: the same with the texture uploads' measured
        # form from the first picture (ICO_GL_FAKE_UPLOAD_TRIAL=0: eight
        # uploads alternate between the upload buffer and its bytes as
        # client memory, gl_cmd.c gl_es_upload_client): the same bytes as
        # desktop OpenGL, and the trial's line in every OpenGL ES run
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_upload")
        add_test(NAME rd_gles_ab_upload
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_upload" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         "-DES_ENV=ICO_GL_FAKE_UPLOAD_TRIAL=0"
                         "-DES_REGEX=texture uploads on OpenGL ES: from the upload buffer [0-9.]+ ms, from client memory [0-9.]+ ms a call \\(4 of each, from present 0\\)"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab_upload PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()
