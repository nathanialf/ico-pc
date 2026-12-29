# rd_hold.cmake: the paused scene's hold (rd_hold.h, rd_hold_key.c, rd_hold.c;
# docs/port/RENDER.md "The paused scene's hold"; issue 123), included from
# port/render/CMakeLists.txt after ico_render and rd_replay_tool.
target_sources(ico_render PRIVATE rd_hold_key.c rd_hold_moved.c rd_hold.c rd_hold_diff.c)

# rd_hold_test: the CPU half on frames recorded without a device: the change
# counters (a texture and a mesh made, written with the same bytes, with others,
# destroyed), the lists key (another menu, the menu recorded first: the same;
# one scene colour word, one state command, one command more: another), the
# state key (a setting), the frame's rules (a plain frame, the aura's FEED128
# carried, the motion blur's DISPLAY, list 11 with a Z test, reading WORK0,
# drawn into WORK0, a keep frame), the decision for every input, what moved the
# key (a command, a list's length), a picture shown again not ending the pause,
# the paused phone's pictures through the interpolation (the aura's head copy, a
# morph part's two packets, the shadow count's new temporary at every tick, the
# room's still camera at two alphas), a frame's temporaries recorded again and
# the moved line's field
add_executable(rd_hold_test test/rd_hold_test.c)
target_compile_options(rd_hold_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_hold_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                "${CMAKE_SOURCE_DIR}/port/rhi"
                                                "${CMAKE_SOURCE_DIR}/port/shaders"
                                                "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_hold_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_hold_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_hold COMMAND rd_hold_test)
endif()

# rd_hold_ab and rd_hold_ab_late (test/rd_hold_ab.cmake; the tablet's setting, and the late
# pass's and the desktop's): the fixtures of test/fixtures/lists/hold.txt
# replayed by rd_replay_tool --repeat 6, each tick taken as paused
# (ICO_RD_SCENE_HOLD=paused) against ICO_RD_SCENE_HOLD=0, at the issue 123
# tablet's path (3x, with and without the late pass) and Enhanced 2x 4:3 on
# lavapipe's own profile: every target after the last tick, the last presented
# picture, and that picture with every work target cleared before each replay
# (ICO_RD_WORK_CLEAR), byte for byte; a "held" fixture's held run holds N - 5
# pictures or more with its self-test equal, a "refused" one none with its
# reason counted.  With desk, the "tick" arm: a "held" fixture handed to the render thread
# with ICO_RD_HOLD_FAKE_TICK=1 (another thread writes every texture lists 0-10 read between
# the self-test's two pictures, as the game thread's next tick): the write is kept past
# the reads (rd_beside.h) and the self-test is equal.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    # two shards over one script (the merge check's two minutes a test): the tablet's
    # setting, and the late pass's and the desktop's
    foreach(_hold_shard "ab;tablet" "ab_late;late desk")
        list(GET _hold_shard 0 _hold_name)
        list(GET _hold_shard 1 _hold_settings)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/hold_${_hold_name}")
        add_test(NAME rd_hold_${_hold_name}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                         "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/hold.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/hold_${_hold_name}"
                         "-DSETTINGS=${_hold_settings}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_hold_ab.cmake")
        set_tests_properties(rd_hold_${_hold_name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                              TIMEOUT 3600)
    endforeach()
endif()
# rd_gles_hold_ab and rd_gl_hold_ab: the same script on OpenGL ES (the Pixel 4 XL's Qualcomm path,
# list 11 joined to the aura's paste pass) and desktop OpenGL, llvmpipe
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND ICO_RHI_OPENGL AND ICO_RHI_OPENGL_ES
   AND ICO_SHADERS_GLSL_ES AND TARGET ico_rhi_opengl AND CMAKE_SYSTEM_NAME STREQUAL "Linux"
   AND NOT ANDROID)
    foreach(_hold_shard "gles;gles" "gl;gl")
        list(GET _hold_shard 0 _hold_name)
        list(GET _hold_shard 1 _hold_settings)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/hold_${_hold_name}")
        add_test(NAME rd_${_hold_name}_hold_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                         "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/hold.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/hold_${_hold_name}"
                         "-DSETTINGS=${_hold_settings}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_hold_ab.cmake")
        set_tests_properties(rd_${_hold_name}_hold_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600 LABELS "gl;gles"
                             ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endforeach()
endif()
