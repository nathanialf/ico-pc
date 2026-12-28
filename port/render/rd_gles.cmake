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
# replacements' twins: the replacement ran).  The VU pre-pass forced on
# (ICO_RD_VU_PREPASS=on; OpenGL ES's default is off, gl_device.c
# gl_es_prepass_limit), as every OpenGL ES test here but
# rd_gles_ab_prepass_default, so the twins keep the record's path.
function(ico_rd_gles_twin name suffix)
    cmake_parse_arguments(PARSE_ARGV 2 _tw "" "" "CHECK")
    get_property(_cmd GLOBAL PROPERTY "ICO_TEST_COMMAND_${name}")
    if(NOT _cmd)
        message(WARNING "ico: ${name} is not a test, no OpenGL ES twin")
        return()
    endif()
    get_test_property(${name} ENVIRONMENT _tenv)
    set(_genv "ICO_RHI_BACKEND=opengles" "ICO_RD_VU_PREPASS=on" "ICO_GL_EXPECT_CONTEXT=es3.2"
              "LIBGL_ALWAYS_SOFTWARE=1"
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
    set(_dirs "${_wd}")
    set(_gcmd)
    foreach(_a IN LISTS _cmd)
        if(IS_DIRECTORY "${_a}")
            string(REPLACE "${_bin}" "${_bin}/gles" _a "${_a}")
            file(MAKE_DIRECTORY "${_a}")
            list(APPEND _dirs "${_a}")
        else()
            string(REPLACE "${_bin}" "${_bin}/gles" _a "${_a}")
        endif()
        list(APPEND _gcmd "${_a}")
    endforeach()
    set(_t ${name}${suffix})
    # every twin through port/rhi/test/rhi_gles_fall_run.cmake, which makes
    # its folders (WD, MKDIRS) when it runs: the <build>/gles folders are
    # made at configure time, and once one went from the int build between
    # two merge checks (rd_fog_gles and rd_water_gles "Not Run": ctest
    # wants a test's WORKING_DIRECTORY to exist), so the test itself runs
    # from the render build folder and the script makes them again.  Exit 0
    # and the lines CHECK names (none: the exit alone)
    block()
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
        string(REPLACE ";" "$<SEMICOLON>" _m "${_dirs}")
        add_test(NAME ${_t}
                 COMMAND "${CMAKE_COMMAND}" -DNAME=${_t} "-DCMD=${_c}" "-DREGEX=${_r}"
                         "-DWD=${_wd}" "-DMKDIRS=${_m}"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake"
                 WORKING_DIRECTORY "${_bin}")
    endblock()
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
    foreach(_n rd_layout rd_fog rd_tex rd_tex_zoom rd_interp rd_raw rd_msaa rd_water)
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
    # ES with the record in render targets (ICO_RD_VU_RECORD=targets: a
    # device without the vertex storage blocks) and every DONT_CARE load
    # cleared to values no picture holds (ICO_GL_FAKE_INVALIDATE=clear-loads:
    # as a tile-based GPU leaves the pixels no draw writes) passes with the
    # record at play's size: no slot a main draw reads is left unwritten by
    # the record's passes
    if(TARGET rd_vuprepass_selftest_test)
        add_test(NAME rd_vuprepass_gles_loads_poisoned
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_vuprepass_gles_loads_poisoned
                         "-DCMD=$<TARGET_FILE:rd_vuprepass_selftest_test>$<SEMICOLON>on"
                         "-DREGEX=DONT_CARE loads cleared to values no picture holds.*VU pre-pass: on \\(self-test: prelit, lit, skin, the tick cameras, the record at [0-9]+ rows \\(play's size\\) and particles byte for byte"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_vuprepass_gles_loads_poisoned PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_INVALIDATE=clear-loads;ICO_RD_VU_RECORD=targets"
                             LABELS "gl;gles" TIMEOUT 300)
        # rd_vuprepass_gles_stores: the self-test on OpenGL ES as a device
        # with the vertex storage blocks runs it (the record stored by the
        # vertex shaders, port/rhi/gl/gl_device.c gl_es_vertex_stores);
        # rd_vuprepass_gles_no_stores: ICO_GL_FAKE_NO_VERTEX_STORES=1, the
        # render targets and the backend's reason in the record's line
        add_test(NAME rd_vuprepass_gles_stores
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_vuprepass_gles_stores
                         "-DCMD=$<TARGET_FILE:rd_vuprepass_selftest_test>$<SEMICOLON>on"
                         "-DREGEX=vertex stores on OpenGL ES: on: the VU record written by the vertex shaders.*VU pre-pass: on \\(self-test: prelit, lit, skin, the tick cameras and particles byte for byte[^\n]*, record stores"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        add_test(NAME rd_vuprepass_gles_no_stores
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_vuprepass_gles_no_stores
                         "-DCMD=$<TARGET_FILE:rd_vuprepass_selftest_test>$<SEMICOLON>on"
                         "-DREGEX=vertex stores on OpenGL ES: OpenGL ES: ICO_GL_FAKE_NO_VERTEX_STORES.*VU pre-pass: on \\(self-test: prelit, lit, skin, the tick cameras, the record at [0-9]+ rows \\(play's size\\) and particles byte for byte"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_vuprepass_gles_stores PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen"
                             LABELS "gl;gles" TIMEOUT 300)
        set_tests_properties(rd_vuprepass_gles_no_stores PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_NO_VERTEX_STORES=1"
                             LABELS "gl;gles" TIMEOUT 300)
        # rd_vuprepass_gles_stores_dropped: ICO_GL_FAKE_STORE_DRAW_DROP=1
        # (gl_cmd.c), every store draw left out with GL_INVALID_OPERATION
        # raised, as the Adreno 640's stores read (one GL error 0x0502 in
        # the stores' self-test): the store draw check names the error and
        # the valid program pipeline, the stores fail, the render targets
        # pass, and their records are compared entry by entry (every word
        # of the stores 0, the far words counted by field)
        add_test(NAME rd_vuprepass_gles_stores_dropped
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_vuprepass_gles_stores_dropped
                         "-DCMD=$<TARGET_FILE:rd_vuprepass_selftest_test>$<SEMICOLON>on"
                         "-DREGEX=store draw check 1 \\(vertex shader vu_[a-z_]+_store_pre_vs, points, first 0, count [1-9][0-9]*, 1 instance\\): GL error before none, after 0x0502; the program pipeline valid; storage points: 0 buffer [1-9][0-9]* at .*the record stored by the vertex shaders failed the self-test \\(the pictures differ.*the stores' record against the render targets' \\(the first replay's\\), entry 1 of [1-9][0-9]* \\(vu_prelit_vs, [1-9][0-9]* vertex slots, [1-9][0-9]* triangles\\): [1-9][0-9]* of [0-9]+ words differ, [1-9][0-9]* of the stores' words 0.*the stores' record against the render targets': vertex words: [0-9]+ the same, [0-9]+ 1-4 apart, [0-9]+ 5-255, [0-9]+ near zero \\([0-9]+ of another sign\\), [1-9][0-9]* far.*the first far: entry 1 \\(vu_prelit_vs\\), vertex slot 0 word 0: stores 0x00000000, targets 0x.*VU pre-pass: on \\(self-test: prelit, lit, skin, the tick cameras, the record at [0-9]+ rows \\(play's size\\) and particles byte for byte[^\n]*, record targets, the stores failed the self-test"
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        # rd_vuprepass_gles_stores_strict: ICO_GL_FAKE_VERSION_STRICT=1
        # (gl_cmd.c), every draw of a pipeline whose stages' #version lines
        # differ refused with GL_INVALID_OPERATION as the Adreno 640's
        # driver does ("shader version mismatch"; Mesa draws it): the store
        # pipelines (no fragment shader: the empty fragment text) must carry
        # the vertex text's version (gl_es_iface.h), so the stores pass and
        # no pipeline is refused or invalid
        add_test(NAME rd_vuprepass_gles_stores_strict
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rd_vuprepass_gles_stores_strict
                         "-DCMD=$<TARGET_FILE:rd_vuprepass_selftest_test>$<SEMICOLON>on"
                         "-DREGEX=pipeline check: 1 pipelines validated at their first draw, 0 not valid.*VU pre-pass: on \\(self-test: prelit, lit, skin, the tick cameras and particles byte for byte[^\n]*, record stores"
                         "-DFORBID=refused: its stages' #version lines differ$<SEMICOLON>refused \\(ICO_GL_FAKE_VERSION_STRICT$<SEMICOLON>: not valid: "
                         -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rd_vuprepass_gles_stores_strict PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_VERSION_STRICT=1"
                             LABELS "gl;gles" TIMEOUT 300)
        set_tests_properties(rd_vuprepass_gles_stores_dropped PROPERTIES
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_STORE_DRAW_DROP=1"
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
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_DUAL_LOST=sprite_ps"
                             LABELS "gl;gles" TIMEOUT 300)
    endif()
    # no texture views: the UINT views and the stencil read off (the
    # profile's own words)
    if(TEST rd_water)
        ico_rd_gles_twin(rd_water _gles_noview
                         "ICO_GL_FAKE_NO_EXT=GL_EXT_texture_view,GL_OES_texture_view")
    endif()
    # no texture views, the stencil read by the texture's own mode
    # (port/rhi/gl gl_stencil_mode_limit: the Adreno 640's OpenGL ES, which
    # lists no texture view extension): the shadow count's one draw equal to
    # the seven draws byte for byte at both of the tool's scene sizes
    if(TARGET rd_fog_selftest_test)
        add_test(NAME rd_shadow_selftest_gles_mode
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                         "-DPATH=one draw"
                         "-DRESULTS=equal to the seven draws over [0-9]+x[0-9]+, 142 band centres ok"
                         "-DEXTRA=stencil view: on by the texture's own mode"
                         "-DEXTRA2=profile: .*shadow count one draw"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
        set_tests_properties(rd_shadow_selftest_gles_mode PROPERTIES
                             SKIP_REGULAR_EXPRESSION "SKIP:"
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;ICO_RD_VU_PREPASS=on;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_NO_EXT=GL_EXT_texture_view,GL_OES_texture_view"
                             LABELS "gl;gles" TIMEOUT 300)
    endif()
    # a tile-based vendor (ICO_GL_FAKE_VENDOR_ID=5143: Qualcomm's tile-vendors
    # and other-tiler rows, the tile-based profile class and its columns)
    # with every DONT_CARE store cleared to values no picture holds
    # (ICO_GL_FAKE_INVALIDATE=clear): the same pictures, the two lines said
    # without the local read (ICO_RHI_GL_LOCAL_READ=0: the in-place fog,
    # whose pass ends with a DONT_CARE depth store), and _tiler_local with it
    # (port/rhi/gl/gl_es_local.c: the fog's depth by the framebuffer fetch;
    # the depth is kept for its copy, so rd_fog stores no DONT_CARE there)
    set(_tile "a tile-based GPU: the tiler rows and the tile-based profile class apply")
    set(_gone "render pass stores: DONT_CARE attachments cleared")
    set(_lron "rhi_gl: local read: on")
    foreach(_n rd_fog rd_water)
        if(TEST ${_n})
            ico_rd_gles_twin(${_n} _gles_tiler "ICO_GL_FAKE_VENDOR_ID=5143"
                             "ICO_GL_FAKE_INVALIDATE=clear" "ICO_RHI_GL_LOCAL_READ=0"
                             CHECK "${_tile}" "${_gone}")
            ico_rd_gles_twin(${_n} _gles_tiler_local "ICO_GL_FAKE_VENDOR_ID=5143"
                             "ICO_GL_FAKE_INVALIDATE=clear" CHECK "${_tile}" "${_lron}"
                             "fog: depth path local")
        endif()
    endforeach()
    # the fog's edge probe on the phone's OpenGL ES (a tile-based vendor,
    # no GL_NV_read_depth: the Adreno's depth read was a draw and a
    # glReadPixels that waited for the GPU): its copy of the outer columns'
    # depth into a read-back buffer by the compute dispatch
    # (port/rhi/gl/gl_es_readcopy.c, the depth copies), and rd_fog's own
    # check of the probe's line (its case (o)) still passing on those bytes
    if(TEST rd_fog)
        ico_rd_gles_twin(rd_fog _gles_edge_dispatch "ICO_GL_FAKE_VENDOR_ID=5143"
                         "ICO_GL_FAKE_INVALIDATE=clear" "ICO_GL_FAKE_NO_EXT=GL_NV_read_depth"
                         CHECK "${_tile}"
                         "OpenGL ES depth read: by a draw \\(no GL_NV_read_depth\\)"
                         "read copy: the first depth copy into a read-back buffer by a compute dispatch: [0-9]+x[0-9]+ from texture SCENE"
                         "fog: probe: outer columns: depth 0 per column")
    endif()
    # ICO_RHI_GL_LOCAL_READ=noncoherent (gl_es_local.c, the QCOM form) on a
    # driver without GL_QCOM_shader_framebuffer_fetch_noncoherent (llvmpipe):
    # the local read off naming it, the fog in place
    if(TEST rd_fog)
        ico_rd_gles_twin(rd_fog _gles_tiler_noncoherent "ICO_GL_FAKE_VENDOR_ID=5143"
                         "ICO_GL_FAKE_INVALIDATE=clear" "ICO_RHI_GL_LOCAL_READ=noncoherent"
                         CHECK "rhi_gl: local read: off \\(ICO_RHI_GL_LOCAL_READ=noncoherent without GL_QCOM_shader_framebuffer_fetch_noncoherent\\)"
                         "fog: depth path inplace")
    endif()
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
    # and on OpenGL ES 3.2, Enhanced at 2x, every target byte for byte; the
    # VU record stored by the vertex shaders on OpenGL ES, drawn into render
    # targets on desktop OpenGL (the two forms' pictures the same bytes)
    set(_stores "stats: VU record stores: stored by the vertex shaders")
    if(TARGET rd_replay_tool)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab")
        add_test(NAME rd_gles_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         "-DES_REGEX=${_stores}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_fall: the same with every replacement of gl_es_fall.c
        # on the OpenGL ES side (no noperspective extension, no buffer
        # storage, no vertex storage block, no texture buffers: the 2D
        # vertex textures' copies, ICO_GL_FAKE_NO_TEXTURE_BUFFER=1): the same bytes as desktop
        # OpenGL, and each replacement's line in every OpenGL ES run
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_fall")
        set(_ran "OpenGL ES replacement ran: the first")
        add_test(NAME rd_gles_ab_fall
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_fall" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         -DCHECKS=none
                         "-DES_ENV=ICO_GL_FAKE_NO_EXT=GL_NV_shader_noperspective_interpolation,GL_EXT_buffer_storage$<SEMICOLON>ICO_GL_FAKE_VERTEX_SSBO=0$<SEMICOLON>ICO_GL_FAKE_NO_TEXTURE_BUFFER=1"
                         "-DES_REGEX=${_ran} shader rewritten for noperspective varyings$<SEMICOLON>${_ran} shader rewritten for vertex storage blocks$<SEMICOLON>${_ran} vertex texture filled$<SEMICOLON>${_ran} written range sent from a buffer's copy"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab_fall PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_upload: the same with the texture uploads' measured
        # form from the first picture (ICO_GL_FAKE_UPLOAD_TRIAL=0: the
        # uploads alternate between the upload buffer and its bytes as
        # client memory, port/rhi/gl/gl_upload.c): the same bytes as
        # desktop OpenGL, the watch's line in every OpenGL ES run and a
        # whole trial's in one of them
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_upload")
        add_test(NAME rd_gles_ab_upload
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_upload" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         -DCHECKS=none
                         "-DES_ENV=ICO_GL_FAKE_UPLOAD_TRIAL=0"
                         "-DES_REGEX=texture uploads on OpenGL ES: the upload buffer kept at the start; watched in play"
                         "-DES_ONCE=texture uploads on OpenGL ES: in play, from the upload buffer [0-9.]+ ms, from client memory [0-9.]+ ms a call [^\n]*presents 0 to"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab_upload PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_targets: the same with OpenGL ES's record in render
        # targets (ICO_RD_VU_RECORD=targets, a device without the vertex
        # storage blocks): the same bytes as desktop OpenGL
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_targets")
        add_test(NAME rd_gles_ab_targets
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_targets" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         -DCHECKS=none
                         "-DES_ENV=ICO_RD_VU_RECORD=targets"
                         "-DES_REGEX=stats: VU record targets: drawn into 3 RGBA32_UINT render targets"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
        set_tests_properties(rd_gles_ab_targets PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_record_tex: the same with the VU record read through a
        # buffer texture in the main draws (ICO_RHI_GL_RECORD_TEX=1, gl_es_fall.c)
        # and rd_gles_ab_buffer_tex with every replaced vertex storage block
        # read that way (ICO_GL_FAKE_VERTEX_SSBO=0, the replacement's own form
        # where the context has texture buffers: no vertex texture filled):
        # the same bytes as desktop OpenGL
        # rd_gles_ab_prepass_default: OpenGL ES's own default, the VU
        # pre-pass off (gl_device.c gl_es_prepass_limit; ICO_RD_VU_PREPASS
        # empty in place of the other tests' on), desktop OpenGL without it
        # too (the same draws)
        foreach(_v record_tex buffer_tex prepass_default)
            file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_${_v}")
            set(_glenv "")
            if(_v STREQUAL "record_tex")
                set(_gles_run_env "ICO_RHI_GL_RECORD_TEX=1")
                set(_re "ICO_RHI_GL_RECORD_TEX=1: the VU record's block in the main draws")
                set(_forbid "")
            elseif(_v STREQUAL "prepass_default")
                set(_gles_run_env "ICO_RD_VU_PREPASS=")
                set(_glenv "ICO_RD_VU_PREPASS=0")
                set(_re "VU pre-pass: off by the device table \\(OpenGL ES: off by default")
                set(_forbid "stats: VU record stores")
            else()
                set(_gles_run_env "ICO_GL_FAKE_VERTEX_SSBO=0")
                set(_re "reads its data through buffer textures over the buffers themselves")
                set(_forbid "first vertex texture filled")
            endif()
            set(_bt "$<SEMICOLON>OpenGL ES replacement ran: the first buffer texture bound")
            if(_v STREQUAL "prepass_default")
                set(_bt "")
            endif()
            add_test(NAME rd_gles_ab_${_v}
                     COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                             -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                             "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                             "-DLIST=${ICO_FIXTURE_DIR}/lists/gles.txt"
                             "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_${_v}" "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         -DCHECKS=none
                             "-DES_ENV=${_gles_run_env}"
                             "-DES_REGEX=${_re}${_bt}"
                             "-DES_FORBID=${_forbid}" "-DGL_ENV=${_glenv}"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
            set_tests_properties(rd_gles_ab_${_v} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 900
                                 LABELS "gl;gles"
                                 ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        endforeach()
        # rd_gles_local_ab (test/rd_gles_local_ab.cmake): OpenGL ES's local
        # read (port/rhi/gl/gl_es_local.c, the framebuffer fetch) against
        # ICO_RHI_GL_LOCAL_READ=0 as a tile-based vendor on the fixtures of
        # lists/gles_local.txt, every target byte for byte; the fog's depth,
        # DATE's stencil set-up, the fx plan's reads and the crack fill held
        # into a paste pass (ICO_RD_LATE_PASS=fill; list 11's join, a
        # looks-the-same divergence, DIVERGENCES.md VD-31, left out) all ran
        set(_lr "fog local draws [1-9]$<SEMICOLON>DATE stencil draws [1-9]$<SEMICOLON>fx plan [0-9]+ constant, [0-9]+ additive, [1-9][0-9]* local$<SEMICOLON>late pass fill: [1-9][0-9]* crack fills held into a paste pass")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/local_ab")
        add_test(NAME rd_gles_local_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles_local.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/local_ab"
                         "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x"
                         "-DA_ENV=ICO_RD_LATE_PASS=0" "-DB_ENV=ICO_RD_LATE_PASS=fill"
                         "-DB_REGEX=${_lr}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_local_ab.cmake")
        set_tests_properties(rd_gles_local_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 900
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_text_fix_ab (the same script): the ES texts as written
        # (and the script's run without the local read) against
        # ICO_RHI_GL_TEXT_FIX=both (port/rhi/gl/gl_es_fix.c) on
        # lists/gles_text_fix.txt at 3x, every target byte for byte, the
        # rewrite logged and the crack straight self-test passing with it
        set(_tf "ICO_RHI_GL_TEXT_FIX: the ES texts' texelFetchOffset calls written as texelFetch\\(P \\+ offset\\) on, their integer mix by a bool vector as a selecting function on$<SEMICOLON>crack straight: self-test of crack_straight_22_ps and crack_straight_32_ps against crack_fill_ps whole: passed")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/text_fix_ab")
        add_test(NAME rd_gles_text_fix_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles_text_fix.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/text_fix_ab"
                         "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>3x"
                         "-DA_ENV=ICO_RD_LATE_PASS=0"
                         "-DB_ENV=ICO_RD_LATE_PASS=0$<SEMICOLON>ICO_RHI_GL_TEXT_FIX=both"
                         "-DB_REGEX=${_tf}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_local_ab.cmake")
        set_tests_properties(rd_gles_text_fix_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_refetch_ab (the same script, the same list): the second run
        # with ICO_GL_FAKE_FETCH_OFFSET on the crack straight entries and the
        # box entries of the softening and the aura (their constant-offset
        # fetches read the texel at P, as a driver that gets them wrong): each
        # self-test fails with the texts as written, makes its modules again
        # with the fetch rewrite (rd__refetch_module, RHI_TEXT_FIX_FETCH) and
        # passes; the box entries asked in both runs; every target byte for byte
        set(_rf "crack straight: the self-test failed with the texts as written at texel [0-9]+, [0-9]+, [0-9]+, block [0-9]+: [0-9A-F]+ for [0-9A-F]+; both modules made again with their constant-offset fetches as texelFetch at P \\+ offset$<SEMICOLON>shader crack_straight_22_ps: its ES text's [1-9][0-9]* texelFetchOffset calls written as texelFetch\\(P \\+ offset\\), the renderer's ask$<SEMICOLON>crack straight: self-test of crack_straight_22_ps and crack_straight_32_ps against crack_fill_ps whole: passed: [0-9]+ texels the same, [0-9]+ of them by the entries, reaches 2x2 and 3x2, three modes each, the texts' constant-offset fetches as texelFetch at P \\+ offset")
        set(_rfo "texelFetch at P \\+ offset")
        string(APPEND _rf "$<SEMICOLON>a1x forms: the self-test of sprite_a1x_fixed_240x206_ps[a-z_]* with the text as written failed at texel [0-9]+ .*. made again with its constant-offset fetches as ${_rfo}"
               "$<SEMICOLON>aa0 fixed: on \\(self-test passed"
               "$<SEMICOLON>aa0 rows: the self-test with the texts as written failed at texel [0-9]+ .*. the four modules made again with their constant-offset fetches as ${_rfo}"
               "$<SEMICOLON>aa0 rows: on \\(self-test passed: [0-9]+ texels [^)]*, the texts' constant-offset fetches as ${_rfo}\\)"
               "$<SEMICOLON>aura rows: the self-test with the texts as written failed at texel [0-9]+, .*. both modules made again with their constant-offset fetches as ${_rfo}"
               "$<SEMICOLON>aura rows: on \\(self-test passed: [0-9]+ texels [^)]*, the texts' constant-offset fetches as ${_rfo}\\)"
               "$<SEMICOLON>aura alpha: the self-test with the text as written failed at texel [0-9]+, .*. the module made again with its constant-offset fetches as ${_rfo}"
               "$<SEMICOLON>aura alpha: on \\(self-test passed: [0-9]+ texels [^)]*, the text's constant-offset fetches as ${_rfo}\\)")
        set(_rfb "ICO_RD_AA0_FIXED=1$<SEMICOLON>ICO_RD_AA0_ROWS=1$<SEMICOLON>ICO_RD_AURA_ROWS=1$<SEMICOLON>ICO_RD_AURA_ALPHA=1")
        set(_rff "crack_straight_22_ps,crack_straight_32_ps")
        foreach(_m sprite_a1x_fixed_240x206_ps sprite_a1x_fixed_239x180_ps sprite_a1x_fixed_380x161_ps aa0_col8_ps aa0_col13_ps)
            string(APPEND _rff ",${_m},${_m}_nodual")
        endforeach()
        string(APPEND _rff ",aa0_rows9_ps,aa0_rows13_ps,fx_aura_rows16_ps,fx_aura_rows24_ps,fx_aura_alpha_ps")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/refetch_ab")
        add_test(NAME rd_gles_refetch_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles_text_fix.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/refetch_ab"
                         "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>3x"
                         "-DA_ENV=ICO_RD_LATE_PASS=0$<SEMICOLON>${_rfb}"
                         "-DB_ENV=ICO_RD_LATE_PASS=0$<SEMICOLON>${_rfb}$<SEMICOLON>ICO_GL_FAKE_FETCH_OFFSET=${_rff}"
                         "-DB_REGEX=${_rf}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_local_ab.cmake")
        set_tests_properties(rd_gles_refetch_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600
                             LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_stencil_cut_ab (the same script, the same list): the stencil
        # inside the shadow window only on OpenGL ES's local path by its
        # self-test, any class (rd_stencil_selftest.c; the fake Qualcomm
        # vendor here, which kept it with the depth before), against the
        # first run without the local read and with the stencil kept
        # (ICO_RD_STENCIL_PACKED=1); the game's self-tests in both, the store
        # plan's poison in both (a stencil the cut left undefined cleared to
        # 0x5A); every target byte for byte, and the cut ran: stencil loads
        # and stores not asked
        set(_sc "stencil: loaded and stored inside the shadow window only \\(self-test ok\\)$<SEMICOLON>stats: stencil inside the shadow window only: [1-9][0-9]* stores and [0-9]+ loads not asked")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/stencil_cut_ab")
        add_test(NAME rd_gles_stencil_cut_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gles_text_fix.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/stencil_cut_ab"
                         "-DARGS=--enhanced$<SEMICOLON>--resolution$<SEMICOLON>3x$<SEMICOLON>--game-selftests"
                         "-DA_ENV=ICO_RD_STENCIL_PACKED=1$<SEMICOLON>ICO_RD_STORE_POISON=1"
                         "-DB_ENV=ICO_RD_STORE_POISON=1"
                         "-DB_REGEX=${_sc}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_local_ab.cmake")
        set_tests_properties(rd_gles_stencil_cut_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 600 LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_gles_ab_record_check: the in-play record check
        # (rd_plain_ab.h) on OpenGL ES every replay (ICO_RD_RECORD_CHECK=1)
        # on the plain scene (lists/gles_record.txt): the pictures the same
        # bytes as desktop OpenGL, every check's words the CPU's and
        # unchanged at the picture's end; its _first twin
        # (ICO_RD_FAKE_RECORD_CHECK=first: the first read a slot on) must
        # report the vertex words apart, far words among them (the classes'
        # counts, rd_plain_ab.h RdWordClasses) and triangles whose area's
        # sign from the record's corners differs, over 60 replays so the
        # sampling goes on past the first 24 pictures (a later picture's
        # line), its _again twin (=again: the second
        # read a slot on) the words changed
        set(_chk "VU record check [0-9]+ of 24 \\(replay [0-9]+, record path stores\\): [1-9][0-9]* prelit vertices and [1-9][0-9]* triangles of [1-9][0-9]* windows read back after the record passes")
        set(_chkok "${_chk}: 0 of [0-9]+ vertex words and 0 of [0-9]+ triangle words differ from the CPU's evaluation; read again at the picture's end: 0 of [1-9][0-9]* words changed; vertex words: [1-9][0-9]* the same, 0 1-4 apart, 0 5-255, 0 near zero \\(0 of another sign\\), 0 far; triangle words: [1-9][0-9]* the same, 0 1-4, 0 5-255, 0 near zero \\(0 of another sign\\), 0 far; far by field: [^\n]*; the area's sign from the record's corners \\(GS units\\): 0 of [1-9][0-9]* triangles apart from the CPU's")
        set(_chkbad "passes: [1-9][0-9]* of [0-9]+ vertex words$<SEMICOLON>and [1-9][0-9]* of [0-9]+ triangle words$<SEMICOLON>at the picture's end: [1-9]$<SEMICOLON>the record changed after its passes")
        foreach(_v "" _first _again)
            file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/ab_record_check${_v}")
            set(_gles_run_env "ICO_RD_RECORD_CHECK=1")
            set(_args "--enhanced$<SEMICOLON>--resolution$<SEMICOLON>2x")
            set(_re "${_chkok}")
            set(_forbid "${_chkbad}")
            if(_v STREQUAL "_first")
                set(_gles_run_env "${_gles_run_env}$<SEMICOLON>ICO_RD_FAKE_RECORD_CHECK=first")
                set(_re "${_chk}: [1-9][0-9]* of [0-9]+ vertex words$<SEMICOLON>vertex words: [0-9]+ the same, [0-9]+ 1-4 apart, [0-9]+ 5-255, [0-9]+ near zero \\([0-9]+ of another sign\\), [1-9][0-9]* far$<SEMICOLON>; the first far: mesh $<SEMICOLON>the area's sign from the record's corners \\(GS units\\): [1-9][0-9]* of [1-9][0-9]* triangles apart from the CPU's$<SEMICOLON>VU record check 25 \\(later, one every 30 replays\\) \\(replay [0-9]+, record path stores\\): [1-9]")
                set(_args "${_args}$<SEMICOLON>--repeat$<SEMICOLON>60")
                set(_forbid "")
            elseif(_v STREQUAL "_again")
                set(_gles_run_env "${_gles_run_env}$<SEMICOLON>ICO_RD_FAKE_RECORD_CHECK=again")
                set(_re "${_chk}: 0 of [0-9]+ vertex words and 0 of [0-9]+ triangle words differ from the CPU's evaluation; read again at the picture's end: [1-9][0-9]* of [0-9]+ words changed$<SEMICOLON>the record changed after its passes; the first change: ")
                set(_forbid "")
            endif()
            add_test(NAME rd_gles_ab_record_check${_v}
                     COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                             -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                             "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                             "-DLIST=${ICO_FIXTURE_DIR}/lists/gles_record.txt"
                             "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/ab_record_check${_v}" "-DARGS=${_args}"
                             "-DES_ENV=${_gles_run_env}" "-DES_REGEX=${_re}" "-DES_FORBID=${_forbid}"
                             -DCHECKS=none
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gles_ab.cmake")
            set_tests_properties(rd_gles_ab_record_check${_v} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                 TIMEOUT 600 LABELS "gl;gles"
                                 ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        endforeach()
    endif()
    # rd_flat_hw_gles_probe (test/rd_flat_hw_probe.cmake): the flat entry's
    # failed self-test's probe with every sprite_ps draw's second source
    # equal to its first output: the three probe lines and the audit's
    # module and depth words
    if(TARGET rd_replay_tool)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/flat_probe")
        add_test(NAME rd_flat_hw_gles_probe
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/flat_probe"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_flat_hw_probe.cmake")
        set_tests_properties(rd_flat_hw_gles_probe PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 900 LABELS "gl;gles"
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_DUAL_LOST=sprite_ps")
        # rd_fades_fold_idle_ab_gles (test/rd_fades_fold_idle_ab.cmake, GLES):
        # the fold's steps of factor 0 left out against run, where the
        # reduction moves from fx_sprite_ps to fx_plain_ps with them
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/fades_fold_idle_ab")
        add_test(NAME rd_fades_fold_idle_ab_gles
                 COMMAND "${CMAKE_COMMAND}" -DGLES=1 -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/fades_fold_idle.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/fades_fold_idle_ab"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fades_fold_idle_ab.cmake")
        set_tests_properties(rd_fades_fold_idle_ab_gles PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 600 LABELS "gl;gles"
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        # rd_display_checks_guard_gles (test/rd_display_checks_test.c, "guard"):
        # that fault again: the guard's level raised inside a start-up check
        # leaves the verdicts of the checks before it to a display change
        # back, and a check that must run again is expected
        add_test(NAME rd_display_checks_guard_gles
                 COMMAND rd_display_checks_test
                         "${CMAKE_CURRENT_BINARY_DIR}/gles/rd_display_checks_guard.txt" guard)
        set_tests_properties(rd_display_checks_guard_gles PROPERTIES SKIP_RETURN_CODE 77
                             TIMEOUT 900 LABELS "gl;gles"
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen;ICO_GL_FAKE_FIRST_PASS_DUAL=1f")
        # rd_first_pass_gles (test/rd_first_pass.cmake): a list's first pass
        # blending by the first output where it has no depth
        # (ICO_GL_FAKE_FIRST_PASS_DUAL): the flat self-test's probe names it
        # and asks for the back end's second-source guard, under which the
        # checks pass drawn once (=2: the guard not curing, drawn twice);
        # without it the unchanged path and the same final picture
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/first_pass")
        add_test(NAME rd_first_pass_gles
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/first_pass"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_first_pass.cmake")
        set_tests_properties(rd_first_pass_gles PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 900 LABELS "gl;gles"
                             ENVIRONMENT "ICO_RHI_BACKEND=opengles;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()
