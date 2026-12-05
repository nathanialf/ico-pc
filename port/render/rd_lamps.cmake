# rd_lamps.cmake: the lamps' glow for less (rd_lamps.c, rd_lamps.h;
# docs/port/RENDER_POST.md, "The lamps' glow for less"), included from
# rd_late_pass.cmake after ico_render and rd_replay_tool
# (port/render/CMakeLists.txt is at the 256 KiB cap, tools/check_no_rom.sh).
# _dc_env is rd_date_cut.cmake's validation layer env.
target_sources(ico_render PRIVATE rd_lamps.c)

# rd_lamps_test: the pure parts (CPU): ICO_RD_LAMPS's words, the class's
# default, the rects' union and tiles, a GS box's texels on the corpus's and
# the phone's frames (every texel centre inside), a lamp's box from its
# stream's bound through a matrix, the area's pick
add_executable(rd_lamps_test test/rd_lamps_test.c)
target_compile_options(rd_lamps_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_lamps_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_lamps_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_lamps COMMAND rd_lamps_test)
endif()

# rd_lamps_ab (test/rd_lamps_ab.cmake): the fixtures of
# test/fixtures/lists/lamps_ab.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails; the
# lamps generated on WORK2 by the placement rules, the cull at its default),
# each replayed twice with ICO_RD_LAMPS=0 and with the parts on (--pass-dump
# --stats), at the PowerVR phone's profile on lavapipe
# (ICO_VK_FAKE_LIMITS=moltenvk), the same under the poisons
# (ICO_RD_LAMPS_POISON=1, ICO_RD_STORE_POISON=1), lavapipe's desktop profile,
# the Mali fakes, and two sequences on the title's frames (a WHOLE frame
# before the lamps, a DARK one between two): every target and PRESENT byte
# for byte, passes fewer by the bands left lazy, the attachment bytes fewer by
# the area's saved bytes and the bands', an area where it is on and none
# where it is off, what each fixture declares shown (the path ran);
# rd_lamps_ab holds the phone's setting and the sequences, rd_lamps_ab_desk
# the poisons', the desktop's and the Mali's (one script, -DSETTINGS); rd_lamps_gl: the
# desktop setting on OpenGL (llvmpipe), the area off there, the band lazy.
# No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    # two shards over one script (the merge check's two minutes a test): the phone's
    # setting with the sequences, and the poisons', the desktop's and the Mali's
    foreach(_lamps_shard "ab;phone" "ab_desk;phonep desk mali")
        list(GET _lamps_shard 0 _lamps_name)
        list(GET _lamps_shard 1 _lamps_settings)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lamps_${_lamps_name}")
        add_test(NAME rd_lamps_${_lamps_name}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/lamps_ab.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/lamps_${_lamps_name}" -DBACKEND=vulkan
                         "-DSETTINGS=${_lamps_settings}"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_lamps_ab.cmake")
        set_tests_properties(rd_lamps_${_lamps_name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                                                                TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_lamps_${_lamps_name} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
    if(ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gl/lamps_ab")
        add_test(NAME rd_lamps_gl
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}"
                         "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/lamps_ab.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gl/lamps_ab" -DBACKEND=opengl
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_lamps_ab.cmake")
        set_tests_properties(rd_lamps_gl PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200 LABELS gl
                             ENVIRONMENT "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()

# rd_lamps_lowres_ab (test/rd_lamps_lowres_ab.cmake): the lamps' glow at the
# GS frame's size above 1x (RD_LAMPS_LOWRES, DIVERGENCES.md VD-32) against
# today's chain on the fixtures of test/fixtures/lists/lamps_lowres.txt
# (committed frames, rd_fixture.cmake, docs/port/TESTING_FIXTURES.md; a
# listed fixture that is absent fails) at the phone's setting, Enhanced 2x,
# 3x and 4x at 4:3: DISPLAY and PRESENT measured and printed per fixture,
# FAILS above VD-32's bound; at 1x and under the poison every PNG the same
# bytes; the draws on WORK2's own depth each fixture declares (the path
# ran).  Thirty settings a fixture: not in a merge check.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lamps_lowres_ab")
    add_test(NAME rd_lamps_lowres_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/lamps_lowres.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/lamps_lowres_ab"
                     "-DPY=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_lamps_lowres_ab.cmake")
    set_tests_properties(rd_lamps_lowres_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 14400)
    if(_dc_env)
        set_tests_properties(rd_lamps_lowres_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()

# rd_lamps_fillpaste_ab (test/rd_lamps_fillpaste_ab.cmake): the crack fill in
# the paste's pass (RD_LAMPS_FILLPASTE) against it off on the fixtures of
# test/fixtures/lists/lamps.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails; the
# lamps' frames with the cull off, the list's nocull word) at the phone's
# setting (the tile class's fakes, the late pass and the swap on, the lamps on
# WORK2's own depth), with and without the poison: every PNG the same bytes,
# a SCENE pass fewer for each fill so drawn, the fills each fixture declares
# drawn in the paste's pass (the path ran).  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lamps_fillpaste_ab")
    add_test(NAME rd_lamps_fillpaste_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/lamps.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/lamps_fillpaste_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_lamps_fillpaste_ab.cmake")
    set_tests_properties(rd_lamps_fillpaste_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 7200)
    if(_dc_env)
        set_tests_properties(rd_lamps_fillpaste_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()

# the glow's blur pairs in two passes (rd_glow_blur.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_glow_blur.cmake")

# the glow's paste by its own entry (rd_paste_spec.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_paste_spec.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/rd_reduce_spec.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/rd_reduce_hw.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/rd_mblur_spec.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/rd_soft_hw.cmake")
# an untextured screen draw (the pause menu's dim) by its own entry (rd_flat_hw.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_flat_hw.cmake")
# a screen draw above 1x by its own entry (rd_a1x_hw.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_a1x_hw.cmake")
# the fog inside SCENE's pass (rd_fog_early.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_fog_early.cmake")
# the present turned in one pass (rd_turn_all.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_turn_all.cmake")
# the motion blur in SCENE's open pass by a constant-factor blend (rd_mblur_pass.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_mblur_pass.cmake")
# the aura's small passes at the shadow break, its paste in SCENE's open pass (rd_aura_move.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_aura_move.cmake")
# the motion blur on the local read by its own entry (rd_mblur_local.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_mblur_local.cmake")
# the softening's SCENE into AA0 by bilinear pairs (rd_aa0_pairs.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_aa0_pairs.cmake")
# the softening applied in the reduction (rd_soft_fold.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_soft_fold.cmake")
# the constant fold's alpha alone by its own entry (rd_const_spec.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_const_spec.cmake")
# the glow's mask by its own entry (rd_mask_spec.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_mask_spec.cmake")
# a blur sprite without a blend by its own entry (rd_fx_plain.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_fx_plain.cmake")
# a blended blur sprite with its destination read by its own entry (rd_fx_blend.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_fx_blend.cmake")
# the glow's reduction at fixed taps by fx_box9x13_ps (rd_fx_box.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_fx_box.cmake")
# the motion blur's forms by fx_mblur_forms_ps (rd_mblur_forms.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_mblur_forms.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/rd_mblur_gather.cmake")
# the aura's paste and the motion blur by straight-line entries over their inside (rd_fx_straight.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_fx_straight.cmake")
# the screen sprites, the fold and the present by straight-line entries (rd_sprite_straight.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_sprite_straight.cmake")
# the softening's AA0 by bilinear quads (rd_aa0_quads.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_aa0_quads.cmake")
# and at fixed taps (rd_aa0_fixed.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_aa0_fixed.cmake")
# and one entry a form (rd_a1x_form.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_a1x_form.cmake")
# the softening's SCENE into AA0 in two steps, rows then column (rd_aa0_rows.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_aa0_rows.cmake")
# the aura's SCENE into ROWBOX by a fixed window of loads (rd_aura_rows.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_aura_rows.cmake")
# the pause menu's textured screen draws by their own entries (rd_menu_lean.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_menu_lean.cmake")
# the shadow count by a fixed window of stencil gathers (rd_count_straight.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_count_straight.cmake")
# the glow's WORK2 into WORK0 in two passes (rd_glow_box.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_glow_box.cmake")
# an alpha-test split drawn by depth first (rd_zfirst.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_zfirst.cmake")
# list 0's no-planes passes by lean pixel entries (rd_vu_lean.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_lean.cmake")
# the premultiplied VU passes by lean pixel entries (rd_vu_pm.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_pm.cmake")
# their s, a and b forms with early fragment tests (rd_vu_early.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_early.cmake")
# lists 4-6's zero work not drawn where SCENE's alpha is dead (rd_zero_cut.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_zero_cut.cmake")
# lists 4-6's additive sheets within 2 levels left out (rd_sheet_add.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_sheet_add.cmake")
# the premultiplied FIX passes' zero-term discard (rd_zero_kill.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_zero_kill.cmake")
# lists 4-6's stacked additive sheets folded into one draw: the arithmetic's model and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_sheet_fold.cmake")
# SCENE's depth copied without its stencil (rd_depth_alone.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_depth_alone.cmake")
# the last step without SCENE's dead depth (rd_tail_depth.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_tail_depth.cmake")
# the glow's rows pass over the lamps' rows alone (rd_glow_band.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_glow_band.cmake")
# the glow's paste over the rows its glow can reach (rd_glow_rows.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_glow_rows.cmake")
# the aura's AURA_WORK into WORK0 by a fixed window of loads (rd_aura_alpha.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_aura_alpha.cmake")
# the aura's moved paste by its own entry (rd_aura_lerp.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_aura_lerp.cmake")
# the start-up checks' order, times, sizes and turns (rd_start_checks.c)
include("${CMAKE_CURRENT_LIST_DIR}/rd_start_checks.cmake")
# list 0's opaque draws front to back where the order cannot change a byte (rd_f2b.c) and its tests
include("${CMAKE_CURRENT_LIST_DIR}/rd_f2b.cmake")
