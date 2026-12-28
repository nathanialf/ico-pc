# rd_glow_light.cmake: the glow drawn only where it can add light
# (rd_glow_light.c; docs/port/RENDER_POST.md, "The glow where it adds
# light"), included from rd_msaa_shadow.cmake after ico_render (a file of
# its own: port/render/CMakeLists.txt is at the 256 KiB cap,
# tools/check_no_rom.sh).  The rd_blur case glow_light (the CPU GS model) is
# in rd_blur_test.c's shards.
target_sources(ico_render PRIVATE rd_glow_light.c)

# rd_glow_light_ab (test/rd_glow_light_ab.cmake): the fixtures of
# test/fixtures/lists/glow_light.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails) with
# the plan and with the chain drawn whole (ICO_RD_GLOW_LIGHT=0) at the
# phone's setting, Original and Enhanced 2x 4:3, Enhanced 1x and the Mali
# class at 1x: RGB 0 levels on every target and the present, the alpha only
# on WORK1, WORK2, WORK3, WORK3_HELD and SCENE in frames whose WORK2 kept the
# fill, every byte at 1x, the glow's passes by plan, the plan each fixture
# declares (the path ran: a dark, a lamps and a whole run at each setting);
# under the validation layer where the toolchain has it
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND Python3_FOUND)
    set(_gl_env "")
    if(NOT WIN32 AND EXISTS "${ICO_DEPS_DIR}/vulkan-validation/VkLayer_khronos_validation.json")
        set(_gl_env "VK_ADD_LAYER_PATH=${ICO_DEPS_DIR}/vulkan-validation"
                    "VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true"
                    "VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true"
                    "ICO_VK_VALIDATION=1")
    endif()
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _gl_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_light_ab")
    add_test(NAME rd_glow_light_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_light.txt"
                     "-DPY=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_light_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_light_ab.cmake")
    set_tests_properties(rd_glow_light_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 14400)
    if(_gl_env)
        set_tests_properties(rd_glow_light_ab PROPERTIES ENVIRONMENT "${_gl_env}")
    endif()
endif()

# rd_glow_soft_ab, _gl, _gles (test/rd_glow_soft_ab.cmake): the same plan in a
# room without the aura, where the softening's copies of SCENE are the first
# reader of its alpha: the frame of lists/glow_soft.txt against the chain
# drawn whole, alpha included, the draws and passes counted
if(ICO_RUN_TESTS AND Python3_FOUND AND TARGET rd_replay_tool)
    foreach(_gs ab gl gles)
        if(NOT _gs STREQUAL "ab" AND NOT (ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl))
            continue()
        endif()
        set(_gs_api "")
        set(_gs_env "${_gl_env}")
        set(_gs_labels "")
        if(_gs STREQUAL "gl")
            set(_gs_api -DAPI=gl)
            set(_gs_labels gl)
            set(_gs_env "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        elseif(_gs STREQUAL "gles")
            set(_gs_api -DAPI=gles)
            set(_gs_labels "gl;gles")
            set(_gs_env "ICO_RHI_BACKEND=opengles;ICO_GL_EXPECT_CONTEXT=es3.2;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/glow_soft_${_gs}")
        add_test(NAME rd_glow_soft_${_gs}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/glow_soft.txt"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/glow_soft_${_gs}" ${_gs_api}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_glow_soft_ab.cmake")
        set_tests_properties(rd_glow_soft_${_gs} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 1200)
        if(_gs_labels)
            set_tests_properties(rd_glow_soft_${_gs} PROPERTIES LABELS "${_gs_labels}")
        endif()
        if(_gs_env)
            set_tests_properties(rd_glow_soft_${_gs} PROPERTIES ENVIRONMENT "${_gs_env}")
        endif()
    endforeach()
endif()
