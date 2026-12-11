# rd_crack_work.cmake: the crack fill's snapshot by the swap and its early
# leave (rd_crack_fill.c FILLSWAP and CRACKTAP; docs/port/RENDER_POST.md, "The
# crack fill's snapshot by the swap"), included from rd_aura_paste.cmake
# (port/render/CMakeLists.txt is at the 256 KiB cap, tools/check_no_rom.sh).
# rd_crack_test checks both in every rd_crack_* mode where the filler draws
# (checkWork: the swap's self-test, the swap and the early leave forced on
# against off, byte for byte); _dc_env is rd_date_cut.cmake's validation
# layer env.

# rd_crack_work_ab (test/rd_crack_work_ab.cmake): the fixtures of
# test/fixtures/lists/crack_work.txt (committed frames with no art,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails) with
# ICO_RD_CRACK_SWAP and ICO_RD_CRACK_TAP2 both 0 and both 1, --pass-dump
# --stats, at the PowerVR phone's profile (ICO_VK_FAKE_LIMITS=moltenvk) and
# lavapipe's own at 1344x1008 and 3x: every target and PRESENT byte for
# byte, the same draws and passes, the copies and colour loads fewer by the
# swapped snapshots' MB, the list's swaps and early-leave draws; the path ran:
# each fixture's declared crack_pixels on every on run, a swap or an early leave
# on every fixture at the phone's setting (rd_crack_work_ab: phone over the list;
# rd_crack_work_ab_desk: 1344x1008 and 3x on the first fixture, one script,
# -DSETTINGS); rd_crack_work_gl: the phone's setting
# on OpenGL (llvmpipe), the fill in a pass of its own there.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    set(_cw_fx -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
               "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
               "-DLIST=${ICO_FIXTURE_DIR}/lists/crack_work.txt")
    # two shards over one script (the merge check's two minutes a test): the phone's setting
    # over the list, and desk21 and desk3x on its first fixture
    foreach(_cw_shard "ab;phone" "ab_desk;desk21 desk3x")
        list(GET _cw_shard 0 _cw_name)
        list(GET _cw_shard 1 _cw_settings)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/crack_work_${_cw_name}")
        add_test(NAME rd_crack_work_${_cw_name}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool> ${_cw_fx}
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/crack_work_${_cw_name}" -DBACKEND=vulkan
                         "-DSETTINGS=${_cw_settings}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_crack_work_ab.cmake")
        set_tests_properties(rd_crack_work_${_cw_name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                                  TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_crack_work_${_cw_name} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gl/crack_work_ab")
        add_test(NAME rd_crack_work_gl
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool> ${_cw_fx}
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gl/crack_work_ab" -DBACKEND=opengl
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_crack_work_ab.cmake")
        set_tests_properties(rd_crack_work_gl PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200 LABELS gl
                             ENVIRONMENT "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()

# the crack fill and list 11 in one pass on SCENE (rd_fill11.c in ico_render) and
# its tests
include(rd_fill11.cmake)

# the fill's inside by straight-line entries of its own, one a reach (rd_crack_straight.c in
# ico_render) and its tests
include(rd_crack_straight.cmake)
# the fog's one case by its own entry (rd_fog_straight.c in ico_render) and its tests
include(rd_fog_straight.cmake)
# the fog's Z test by the depth test (rd_fog_ztest.c in ico_render) and its tests
include(rd_fog_ztest.cmake)
# the glow's paste, its mask and the constant fold by straight-line entries (rd_glow_straight.c in
# ico_render) and their tests
include(rd_glow_straight.cmake)
# the glow's paste and the motion blur by lean entries over their straight-line entries' inside
# (rd_post_lean.c in ico_render) and their tests
include(rd_post_lean.cmake)
# the motion blur's inside with its sample points from a table (rd_mblur_axis.c in ico_render)
# and its tests
include(rd_mblur_axis.cmake)
