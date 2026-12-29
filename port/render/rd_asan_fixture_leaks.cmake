# rd_asan_fixture_leaks.cmake: under AddressSanitizer, the leak check off for
# every test that replays the committed fixtures with rd_replay_tool (a
# -DFIXTURES= argument and $<TARGET_FILE:rd_replay_tool> in its command, as
# tools/ci_shard.py reads_fixtures counts them), included last from
# port/render/CMakeLists.txt so that it follows every set_tests_properties
# that sets a test's ENVIRONMENT (the OpenGL twins set theirs whole).
#
# Why: v0.11.7 made these tests run in CI (docs/port/TESTING_FIXTURES.md), and
# CI run 43805687280's asan shards failed 30 of them on the driver's exit leak
# alone, the one described at rd_blend_selftest (port/render/CMakeLists.txt):
# every leaked object's allocating frame is in an unloaded module (llvmpipe
# or lavapipe, dlclosed at exit) or libLLVM, called from glDrawArrays
# (rhi_gl_cmd_draw, gl_cmd.c), SDL_EGL_InitializeOffscreen, the Vulkan
# loader's vkEnumeratePhysicalDevices (vkr_pick_device) or a driver thread
# (asan_thread_start with no frame of the port's); 56, 128 and 2680 byte
# objects; no report names a frame of the port's as the allocator. An LSan
# suppression cannot name the unloaded frames, and the leak races the exit
# (the replay tool's tests: clean in run 43548413539, leaking in 43554209427
# on the same sources), so any of the family can hit it: the check is off for
# the family, as for rd_blend_selftest's and the replay tool's twelve.
# The tests' own checks (the pictures, the counters, the A/B relations) and
# AddressSanitizer's other reports and UBSan stay on.
# The OpenGL ES tests of this folder (the label gles) are of the family too.
#
# Before that, in every build: _env, the environment CMakeLists.txt gives this folder's
# device tests (the validation layers and, under asan, the leak check off), is read by
# most of the files included after it.  One that sets a variable of the same name takes
# both from every test registered after it, and nothing fails but the leak check in CI.
if(ICO_RUN_TESTS AND NOT "${_env}" STREQUAL "${_rd_env_made}")
    message(FATAL_ERROR "port/render: an included file changed _env, the device tests' environment, "
                        "from \"${_rd_env_made}\" to \"${_env}\": give its variable another name")
endif()
if(ICO_SANITIZE MATCHES "address")
    get_property(_afl_tests DIRECTORY PROPERTY TESTS)
    foreach(_afl_t IN LISTS _afl_tests)
        # the command as add_test was given it (cmake/IcoTests.cmake keeps it)
        get_property(_afl_cmd GLOBAL PROPERTY "ICO_TEST_COMMAND_${_afl_t}")
        string(FIND "${_afl_cmd}" "-DFIXTURES=" _afl_fx)
        string(FIND "${_afl_cmd}" "$<TARGET_FILE:rd_replay_tool>" _afl_tool)
        # and every OpenGL ES test of this folder (the label gles, rd_gles.cmake):
        # the same exit leak, on SDL_EGL_InitializeOffscreen's 2680 bytes and
        # llvmpipe's 56 byte objects under a draw (CI run 48487851291, asan
        # shard 2: seven of the self-test twins, 2792 bytes in 3 objects each,
        # no frame of the port's as the allocator but the start's own draw)
        get_test_property(${_afl_t} LABELS _afl_labels)
        # and the texture upload tests (rd_upload.cmake), on Vulkan and OpenGL:
        # the same objects of 56 and 2680 bytes (CI run 51356439213, asan shard
        # 2: six of them), the levels and the chains they store all freed
        string(REGEX MATCH "rd_upload_count_test|rd_tex_phases_test" _afl_name "${_afl_cmd}")
        string(LENGTH "${_afl_name}" _afl_up)
        # and these four on OpenGL: the same objects of 56, 128 and 2680 bytes.
        # On Vulkan they keep the check, the driver kept mapped
        # (test/asan_keep_driver.h)
        get_test_property(${_afl_t} ENVIRONMENT _afl_env)
        if("${_afl_env}" MATCHES "ICO_RHI_BACKEND=opengl" AND
           "${_afl_cmd}" MATCHES "rd_(ring|sheet_page|batch_cull|zc_count)_test")
            set(_afl_up 1)
        endif()
        set(_afl_gles -1)
        if(_afl_labels)
            list(FIND _afl_labels "gles" _afl_gles)
        endif()
        if((_afl_fx GREATER -1 AND _afl_tool GREATER -1) OR _afl_gles GREATER -1
           OR _afl_up GREATER 0)
            get_test_property(${_afl_t} ENVIRONMENT _afl_env)
            if(NOT "${_afl_env}" MATCHES "ASAN_OPTIONS=detect_leaks=0")
                set_property(TEST ${_afl_t} APPEND PROPERTY ENVIRONMENT
                                                    "ASAN_OPTIONS=detect_leaks=0")
            endif()
        endif()
    endforeach()
endif()
