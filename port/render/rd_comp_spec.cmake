# rd_comp_spec.cmake: the shadow composites and levels drawn by their own entry,
# sprite_comp_ps (rd_comp_spec.c, rd_comp_spec.h; docs/port/RENDER_POST.md, "The shadow
# composites by their own entry"), included from rd_perf_clock.cmake after
# rd_volume_fs.cmake, after ico_render, rd_fog_selftest_test and rd_replay_tool
# (port/render/CMakeLists.txt is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_comp_spec.c)

# rd_comp_spec_test: the pure parts (CPU, no device): the key's forms (each field the
# forms hold refused alone), the DrawCB's words (every flag sprite_ps reads, alone and
# with the fixed ones, and the TEXA word), the twin (the fragment entry alone differs),
# a draw noted and turned without a device (counted as seen and kept, none taken, the
# pipeline left as it was), the start-up set without a twin there, the switch's words,
# the bench's force and its DATE set-up switch, the attempt ledger's row
add_executable(rd_comp_spec_test test/rd_comp_spec_test.c)
target_compile_options(rd_comp_spec_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_comp_spec_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_comp_spec_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_comp_spec_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_comp_spec COMMAND rd_comp_spec_test)
endif()

# rd_comp_spec_selftest, rd_comp_spec_selftest_sabotage (test/rd_shadow_selftest.cmake
# through rd_fog_selftest_test, whose fog self-test's first run runs this one after the
# volumes'): the self-test passed on the device (SCENE the same bytes both ways, the
# forms' draws taken) and the entry on by the build's default; sabotaged
# (ICO_RD_COMP_SPEC=sabotage: the second arm's band 2 with its vertex alpha one lower),
# SCENE differs and the entry stays off.  The shadow count's own lines matched loosely,
# as rd_volume_fs_selftest matches them.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_fog_selftest_test)
    set(_cs_st_env "")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _cs_st_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    add_test(NAME rd_comp_spec_selftest
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                     "-DPATH=(one|seven) draws?"
                     "-DRESULTS=[^)]*"
                     "-DEXTRA=composites: the shadow composites and levels by their own entry \\(self-test: SCENE the same at [0-9]+ texels, [0-9]+x[0-9]+ at [0-9]+x[0-9]+ texels, [5-9] composite and level draws each way[^)]*\\): the same bytes"
                     "-DEXTRA2=sprite_ps's path for them alone\\): on \\(the build's default; self-test passed: "
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
    add_test(NAME rd_comp_spec_selftest_sabotage
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                     "-DPATH=(one|seven) draws?"
                     "-DRESULTS=[^)]*"
                     "-DEXTRA=composites: self-test failed: SCENE differs at [1-9][0-9]* of [0-9]+ texels"
                     "-DEXTRA2=sprite_ps's path for them alone\\): off until its self-test passes \\(ICO_RD_COMP_SPEC=sabotage; self-test failed at texel "
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
    set_tests_properties(rd_comp_spec_selftest rd_comp_spec_selftest_sabotage
                         PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
    if(_cs_st_env)
        set_tests_properties(rd_comp_spec_selftest PROPERTIES ENVIRONMENT "${_cs_st_env}")
    endif()
    set(_cs_st_sab ${_cs_st_env})
    list(APPEND _cs_st_sab "ICO_RD_COMP_SPEC=sabotage")
    set_tests_properties(rd_comp_spec_selftest_sabotage PROPERTIES ENVIRONMENT "${_cs_st_sab}")
    # rd_comp_spec_selftest_mali, rd_comp_spec_selftest_mali_sabotage: the same on the Mali
    # reporter's class (docs/port/TESTING.md's mali fakes: Arm's vendor, Vulkan 1.1 without
    # dynamic state, no destination read, no dual-source blending), the self-test's two arms
    # through the two-pass blend (each composite band a colour pass and an alpha pass by
    # sprite_ps_nodual, then by sprite_comp_ps_nodual): passed with the two-pass words and
    # at least three alpha passes, the entry on by the build's default (no switch: the
    # device table's COMP_TWO_PASS, row mali, through ICO_VK_FAKE_VENDOR=0x13B5); sabotaged,
    # SCENE differs and the entry stays off; _mali_lossrow: a start after a lost one
    # (ICO_LOSS_ROW=1, the loss ladder): off for this start, nothing made or tested
    set(_cs_mali ${_cs_st_env} "ICO_VK_FAKE_LIMITS=mali" "ICO_VK_FAKE_VENDOR=0x13B5"
                 "ICO_VK_FAKE_API=1.1" "ICO_VK_FAKE_NO_DUAL=1" "ICO_VK_FAKE_NO_VERTEX_STORES=1"
                 "ICO_VK_FAKE_NO_DST=1" "ICO_VK_FAKE_NO_DYNAMIC=1")
    add_test(NAME rd_comp_spec_selftest_mali
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                     "-DPATH=(one|seven) draws?"
                     "-DRESULTS=[^)]*"
                     "-DEXTRA=composites: the shadow composites and levels by their own entry \\(self-test: SCENE the same at [0-9]+ texels, [0-9]+x[0-9]+ at [0-9]+x[0-9]+ texels, 9 composite and level draws each way through the two-pass blend, 4 of them its alpha passes, [1-9][0-9]* under DATE by the snapshot\\): the same bytes"
                     "-DEXTRA2=sprite_ps's path for them alone\\): on \\(the build's default, the two-pass blend's sprite_comp_ps_nodual; self-test passed: "
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
    add_test(NAME rd_comp_spec_selftest_mali_sabotage
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                     "-DPATH=(one|seven) draws?"
                     "-DRESULTS=[^)]*"
                     "-DEXTRA=composites: self-test failed: SCENE differs at [1-9][0-9]* of [0-9]+ texels"
                     "-DEXTRA2=sprite_ps's path for them alone\\): off until its self-test passes \\(ICO_RD_COMP_SPEC=sabotage; self-test failed at texel "
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
    add_test(NAME rd_comp_spec_selftest_mali_lossrow
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                     "-DPATH=(one|seven) draws?"
                     "-DRESULTS=[^)]*"
                     "-DEXTRA=sprite_ps's path for them alone\\): off \\(for this start: the loss ladder, 1 start in a row before this one lost the graphics device or hung its driver, ICO_LOSS_ROW 1; nothing written to the settings\\)"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
    set_tests_properties(rd_comp_spec_selftest_mali rd_comp_spec_selftest_mali_sabotage
                         rd_comp_spec_selftest_mali_lossrow
                         PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:")
    set_tests_properties(rd_comp_spec_selftest_mali PROPERTIES ENVIRONMENT "${_cs_mali}")
    # rd_comp_spec_selftest_date_sabotage: the Pixel 4 XL's class without the local read
    # (ICO_VK_FAKE_NO_DST=1: DATE by the R8 snapshot, read by both entries in the shader),
    # the self-test's second arm drawing its DATE band with DATM 1
    # (ICO_RD_COMP_SPEC=sabotage-date): SCENE differs and the entry stays off, so a
    # sprite_comp_ps that tested DATE otherwise than sprite_ps is refused
    add_test(NAME rd_comp_spec_selftest_date_sabotage
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_fog_selftest_test>
                     "-DPATH=(one|seven) draws?"
                     "-DRESULTS=[^)]*"
                     "-DEXTRA=composites: self-test failed: SCENE differs at [1-9][0-9]* of [0-9]+ texels, the first \\([0-9]+,[0-9]+\\): [0-9A-F]+ for [0-9A-F]+ \\(ICO_RD_COMP_SPEC=sabotage-date\\)"
                     "-DEXTRA2=sprite_ps's path for them alone\\): off until its self-test passes \\(ICO_RD_COMP_SPEC=sabotage-date; self-test failed at texel "
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_shadow_selftest.cmake")
    set_tests_properties(rd_comp_spec_selftest_date_sabotage PROPERTIES
                         SKIP_REGULAR_EXPRESSION "SKIP:" ENVIRONMENT
                         "${_cs_st_env};ICO_VK_FAKE_LIMITS=moltenvk;ICO_VK_FAKE_NO_DST=1;ICO_RD_COMP_SPEC=sabotage-date")
    set_tests_properties(rd_comp_spec_selftest_mali_lossrow PROPERTIES ENVIRONMENT
                         "${_cs_mali};ICO_LOSS_ROW=1")
    set_tests_properties(rd_comp_spec_selftest_mali_sabotage PROPERTIES ENVIRONMENT
                         "${_cs_mali};ICO_RD_COMP_SPEC=sabotage")
endif()

# rd_comp_spec_ab (test/rd_comp_spec_ab.cmake): the fixtures of
# test/fixtures/lists/comp_spec.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails) with the
# composites and levels by sprite_comp_ps (ICO_RD_COMP_SPEC=1) against sprite_ps
# (ICO_RD_COMP_SPEC=0) at the PowerVR phone's setting, a desktop Enhanced 2x at 16:9,
# the Mali reporter's class (the two-pass blend's passes by sprite_comp_ps_nodual),
# MSAA 4x at 2x and the Pixel 4 XL's Enhanced without the local read (DATE by the
# snapshot, with and without dual-source blending), then test/fixtures/lists/
# comp_spec_join.txt's (draws joining another command's run): every
# PNG byte for byte, the same draws, passes and traffic, the self-test passed, at least
# one draw by it, the fixtures' declared properties shown (the path ran);
# rd_comp_spec_sabotage the phone's setting with the self-test sabotaged
# (ICO_RD_COMP_SPEC=sabotage): refused, the same bytes.  No device: SKIP.
# rd_comp_spec_gles: the same A/B at the phone's setting on OpenGL ES 3.2 (llvmpipe), where
# the entry is the OpenGL library's default (rd_gl_lean.h), over comp_spec.txt's first
# fixture.  (The tool runs the entry's self-test only where ICO_RD_COMP_SPEC is set.)
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    set(_cs_env "")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _cs_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    foreach(_cs ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/comp_spec_${_cs}")
        set(_cs_sab "")
        if(_cs STREQUAL "sabotage")
            set(_cs_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_comp_spec_${_cs}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/comp_spec.txt"
                         "-DLIST2=${ICO_FIXTURE_DIR}/lists/comp_spec_join.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/comp_spec_${_cs}"
                         ${_cs_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_comp_spec_ab.cmake")
        set_tests_properties(rd_comp_spec_${_cs} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_cs_env)
            set_tests_properties(rd_comp_spec_${_cs} PROPERTIES ENVIRONMENT "${_cs_env}")
        endif()
    endforeach()
    if(ICO_RHI_OPENGL AND ICO_RHI_OPENGL_ES AND ICO_SHADERS_GLSL_ES AND TARGET ico_rhi_opengl
       AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(_cs_gles_env "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen" ${_cs_env})
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gles/comp_spec_gles")
        add_test(NAME rd_comp_spec_gles
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/comp_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gles/comp_spec_gles" -DBACKEND=opengles
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_comp_spec_ab.cmake")
        set_tests_properties(rd_comp_spec_gles PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 300 LABELS "gl;gles"
                             ENVIRONMENT "${_cs_gles_env}")
    endif()
endif()
