/* rd_pipeline_reach.c: the pipeline keys the screen passes can reach.
 *
 * rd__enumerate_reachable_screen (the present, the post passes and the
 * screen-space draws), rd__enumerate_reachable_overlay and rd__blur_key,
 * moved out of rd_pipeline.c as they were (rd_pipeline.c is at the
 * repo's file size gate, tools/check_no_rom.sh).  rd_pipeline.c's head
 * says what a pipeline key holds; rd__enumerate_reachable there calls
 * these with the lists of the other passes.
 */
#include <stdlib.h>
#include <string.h>
#include "attempt_ledger.h" /* the camera rule on the plain set's row */
#include "rd_lamps.h"
#include "rd_start_checks.h"
#include "rd_glow_blur.h"
#include "rd_cache_name.h"
#include "rd_fill11.h"
#include "rd_made_outside.h"
#include "rd_hash.h"
#include "rd_cpu_phase.h"
#include "rd_cmd_skip.h"    /* rd__alpha_merge_on, a VU plan's input word */
#include "rhi_fold.h"       /* the tests' command fold */
#include "attempt_ledger.h" /* ICO_ATT_SET_SIZE */
#include "rd_device_rows.h" /* rd_device_rows_reason */
#include "rd_list_draws.h"
#include "rd_native.h" /* rd__native_made_in_play */
#include "rd_drawjoin.h"
#include "rd_later.h" /* rd__later_count: OpenGL's merge builds after the start */
#include "rd_internal.h"
#include "rd_ro_stencil.h"
#include "rd_bench_pipes.h"  /* the rc bench's pipelines made again: the bind's turn */
#include "rd_check_diag.h"   /* RdPipeOrigin: how each entry was made */
#include "rd_vu_zero.h"      /* rd__pipeline_drop_vs */
#include "rd_fastps.h"       /* the fast pixel build's modules and pipelines */
#include "rd_nodiscard.h"    /* the discard-free twins' modules and pipelines */
#include "rd_onepass.h"      /* the one-pass blend's blend state and pipelines */
#include "rd_nodual_count.h" /* the two-pass blend's draws by module */
#include "rd_passring.h"
#include "rd_paste_spec.h"
#include "rd_comp_spec.h"
#include "rd_reduce_hw.h"
#include "rd_mblur_spec.h"
#include "rd_mblur_pass.h" /* the constant-factor blend of the motion blur */
#include "rd_soft_hw.h"
#include "rd_flat_hw.h"
#include "rd_mask_spec.h"
#include "rd_a1x_hw.h"
#include "rd_a1x_form.h" /* the softening's AA0, one entry a form */
#include "rd_fx_plain.h"
#include "rd_fx_blend.h"
#include "rd_vu_lean.h" /* list 0's lean pixel entries: names, the twins' queue */
#include "rd_fx_box.h"
#include "rd_fx_straight.h"
#include "rd_crack_straight.h"
#include "rd_fog_straight.h"
#include "rd_fog_ztest.h"
#include "rd_sprite_straight.h"
#include "rd_glow_straight.h"
#include "rd_aa0_rows.h"
#include "rd_adreno_rows.h"
#include "rd_reduce_float.h"
#include "rd_reduce_rows.h"
#include "rd_aura_rows.h"
#include "rd_vu_pm.h"
#include "rd_vu_early.h" /* their early twins: names, faults */
#include "rd_menu_lean.h"
#include "rd_perf_rare.h" /* rd__perf_bind_note */
#include "rd_count_straight.h"
#include "rd_post_lean.h"
#include "rd_l0_price.h"
#include "rd_mblur_axis.h"
#include "rd_snap_tile.h"  /* the snapshot path's tiles: their composite's name */
#include "rd_aura_alpha.h" /* the aura's AURA_WORK into WORK0 at fixed taps: its entry's name */
#include "rd_aura_lerp.h"  /* the aura's moved paste by its own entry: its names */
#include "rd_mblur_forms.h"
#include "rd_mblur_gather.h"
#include "rd_soft_fold.h"
#include "rd_mblur_local.h"
#include "rd_reduce_spec.h"
#include "rd_const_spec.h"
#include "rd_fog_early.h" /* the fog with SCENE's depth bound: its keys */
#include "rd_fog_one.h"   /* fog_crack_ps's name and keys */
#include "rd_pipe_finish.h"
#include "rd_plain_camera.h"
#include "rd_present_scene.h"
#include "rd_reduce_window.h"
#include "rd_shadow_tile.h"
#include "rd_volume_bounds.h" /* the volumes' bounded twins */
#include "rd_volume_fs.h"
#include "rd_vu_record.h"
#include "rd_vu_rec_sink.h"
#include "rd_vu_rec_early.h" /* rd_set_size_need */
#include "rd_vu_skin_check.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_sheet_half.h" /* the sheets target's blend and keys */

uint32_t rd__enumerate_reachable_screen(RdPipeKeyInt *out, uint32_t max)
{
    static const uint64_t kUiTests[] = {RD_TEST_Z_ALWAYS, RD_TEST_Z_ALWAYS_ATST_GT,
                                        RD_TEST_AT_LT129, RD_TEST_OFF};
    static const uint64_t kWorldTests[] = {
        RD_TEST_Z_ALWAYS, RD_TEST_Z_ALWAYS_ATST_GT, RD_TEST_AT_LT129,       RD_TEST_OFF,
        RD_TEST_Z_GEQUAL, RD_TEST_AT_GT0_Z_GEQUAL,  RD_TEST_AT_GT64_FBONLY, RD_TEST_DATE1_Z_GEQUAL};
    static const int kBlends[] = {-1, 0, 1, 2, 4, 5, 6, 7};
    static const uint8_t kPrims[] = {RD_PRIM_TRIANGLES, RD_PRIM_LINES};
    static const RhiFormat kDepth[] = {RHI_FMT_D32F_S8, RHI_FMT_UNKNOWN};
    uint32_t n = 0;
    for (int space = 0; space < 2; space++) {
        const uint64_t *tests = space ? kWorldTests : kUiTests;
        const int nt = space ? (int)(sizeof(kWorldTests) / sizeof(kWorldTests[0]))
                             : (int)(sizeof(kUiTests) / sizeof(kUiTests[0]));
        for (int t = 0; t < nt; t++) {
            for (int zw = 0; zw < 2; zw++) {
                for (size_t b = 0; b < sizeof(kBlends) / sizeof(kBlends[0]); b++) {
                    for (size_t p = 0; p < sizeof(kPrims); p++) {
                        for (size_t dz = 0; dz < 2; dz++) {
                            /* UI space also under the dark volume's colour mask
                             * 7 (PSMCT24 composite: FBMSK holds until the next
                             * FRAME write, so the list-11 2D draws of a frame
                             * without the anti-alias pass take it) */
                            for (int m = 0; m < (space ? 1 : 2); m++) {
                                RdStateBlock s;
                                rd__reset_state_block(&s);
                                s.ds.test = rd_test_from_gs(tests[t]);
                                s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
                                s.ds.abe = kBlends[b] >= 0;
                                s.ds.blend = (uint8_t)(kBlends[b] >= 0 ? kBlends[b] : 0);
                                s.ds.colorMask = m ? 0x7 : 0xF;
                                RdDrawPass dp[2];
                                int np = rd__plan_screen_draw(&s, kPrims[p],
                                                              space ? RD_SPACE_WORLD : RD_SPACE_UI,
                                                              RHI_FMT_RGBA8_UNORM, kDepth[dz], dp);
                                /* a triangle command draws with its
                                 * planes when every pass takes them
                                 * (rd_replay.c doScreen, rd_screen_planes.c);
                                 * a sprite command's passes (the same
                                 * triangle topology) without */
                                int planes = kPrims[p] == RD_PRIM_TRIANGLES;
                                for (int i = 0; i < np && planes; i++) {
                                    RdDrawPass t = dp[i];
                                    planes = rd__plane_pass(&t);
                                }
                                for (int i = 0; i < np; i++) {
                                    n = rd__add_pipe_key(out, max, n, &dp[i].key);
                                    /* TEXA per texel: the same state on a
                                     * 24- or 16-bit texture under AEM */
                                    RdDrawPass kt = dp[i];
                                    kt.key.fs = RD_FS_SPRITE_TEXA;
                                    n = rd__add_pipe_key(out, max, n, &kt.key);
                                    RdDrawPass pl = dp[i];
                                    if (planes && rd__plane_pass(&pl) && rd__plane_pass(&kt)) {
                                        n = rd__add_pipe_key(out, max, n, &pl.key);
                                        n = rd__add_pipe_key(out, max, n, &kt.key);
                                    }
                                }
                                /* STQ: a textured STQ triangle
                                 * command with Q != 1 (the lightning's strips,
                                 * raw GIF writes: WORLD space) */
                                if (space && kPrims[p] == RD_PRIM_TRIANGLES) {
                                    for (int i = 0; i < np; i++) {
                                        if (rd__stq_pass(&dp[i])) {
                                            if (planes) {
                                                rd__plane_pass(&dp[i]);
                                            }
                                            n = rd__add_pipe_key(out, max, n, &dp[i].key);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    /* UI-space sprites under TEST Z GEQUAL with the depth target, Z write
       on and off, colour mask F, every blend: every list's head writes
       that TEST (GsBase.c gsb_setNormalReg, lists 0 and 7-12), so a 2D draw
       of list 11 before the list's first TEST write takes it (the phone's
       first-use line: program 9 blend 4, sprite_ui_vs + sprite_ps, fmt
       1/8) */
    for (int zw = 0; zw < 2; zw++) {
        for (size_t b = 0; b < sizeof(kBlends) / sizeof(kBlends[0]); b++) {
            RdStateBlock s;
            rd__reset_state_block(&s);
            s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
            s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            s.ds.abe = kBlends[b] >= 0;
            s.ds.blend = (uint8_t)(kBlends[b] >= 0 ? kBlends[b] : 0);
            RdDrawPass dp[2];
            const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI,
                                                RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
            for (int i = 0; i < np; i++) {
                n = rd__add_pipe_key(out, max, n, &dp[i].key);
                dp[i].key.fs = RD_FS_SPRITE_TEXA; /* TEXA per texel */
                n = rd__add_pipe_key(out, max, n, &dp[i].key);
            }
        }
    }
    /* the PRIM.AA1 lines and triangles, WORLD space (the storm's
     * line strips, stormTest.c: list 11, TEST 0x50000, ZMSK, ALPHA mode 5
     * with ABE 0; the puddle's ripple strips, puddle.c: TEST 0x3F000, mode 0
     * or 4 with ABE 1), with every game blend literal, Z on and off, with and
     * without a depth target; the edge geometry's zwrite-off keys are among
     * them.  A DATE key with the depth also has the twins its primitives
     * draw with on the snapshot path (rd_replay_aa1.inc aa1DatePlan: TEST0
     * and TEST0_SET, with DF_DATE in the flags; DATM 0's pair on the
     * stencil path too) and the clear of the bit before them; the stencil
     * path's DATM 1 pair is DATE's (rd__enumerate_reachable_date) */
    static const uint64_t kAa1Tests[] = {RD_TEST_Z_ALWAYS, RD_TEST_Z_GEQUAL, RD_TEST_RGBONLY_DATE1};
    static const int kAa1Blends[] = {0, 1, 2, 4, 5, 6, 7};
    for (size_t t = 0; t < sizeof(kAa1Tests) / sizeof(kAa1Tests[0]); t++) {
        for (int zw = 0; zw < 2; zw++) {
            for (size_t b = 0; b < sizeof(kAa1Blends) / sizeof(kAa1Blends[0]); b++) {
                for (size_t p = 0; p < sizeof(kPrims); p++) {
                    for (size_t dz = 0; dz < 2; dz++) {
                        RdStateBlock s;
                        rd__reset_state_block(&s);
                        s.ds.test = rd_test_from_gs(kAa1Tests[t]);
                        s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
                        s.ds.abe = 1;
                        s.ds.blend = (uint8_t)kAa1Blends[b];
                        s.aa1 = 1;
                        RdDrawPass dp[2];
                        const int np = rd__plan_screen_draw_ex(&s, kPrims[p], 1, RD_SPACE_WORLD,
                                                               RHI_FMT_RGBA8_UNORM, kDepth[dz], dp);
                        for (int i = 0; i < np; i++) {
                            n = rd__add_pipe_key(out, max, n, &dp[i].key);
                            if ((dp[i].flags & ICO_DF_DATE) &&
                                dp[i].key.depthFmt != RHI_FMT_UNKNOWN) {
                                RdPipeKeyInt t = dp[i].key;
                                t.gs.stencil = RD_STENCIL_DATE_TEST0;
                                n = rd__add_pipe_key(out, max, n, &t);
                                t.gs.stencil = RD_STENCIL_DATE_TEST0_SET;
                                n = rd__add_pipe_key(out, max, n, &t);
                            }
                        }
                    }
                }
            }
        }
    }
    /* the snapshot path's clear of the bit before such a draw
     * (rd_replay_tiler.c rd__replay_date_clear: DATE's CLEAR setup key, RGBA8,
     * the scene class) */
    if (g_rd.fs[RD_FS_DATE_CLEAR].id) {
        const RdPipeKeyInt clear = rd__date_setup_key(RD_STENCIL_DATE_CLEAR, RHI_FMT_RGBA8_UNORM);
        n = rd__add_pipe_key(out, max, n, &clear);
    }
    n = rd__enumerate_reachable_overlay(out, max, n);
    static const uint8_t kOverlayBlends[] = {RD_BLEND_LERP_AS, RD_BLEND_CS_AS_ADD_CD};
    /* the port's text in the frame (port/ui/font.c setState:
     * TEST 0x30000, no Z write, ALPHA 0x44 or 0x48; UI_KEEP_STATE keeps the
     * layout packet's, which differs only in the alpha test, a uniform)
     * through font_ps, with and without the depth target */
    /* font_sheet_ps only where a scale the bake does not take is drawn
     * (rd__sheet_shader_in_scene, issue 188: 70k words, the phone's driver
     * stopped compiling it) */
    const bool sheetScene = rd__sheet_shader_in_scene();
    for (size_t b = 0; b < 2; b++) {
        for (size_t dz = 0; dz < 2; dz++) {
            RdStateBlock s;
            rd__reset_state_block(&s);
            s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
            s.ds.zwrite = RD_ZWRITE_OFF;
            s.ds.abe = 1;
            s.ds.blend = kOverlayBlends[b];
            RdDrawPass dp[2];
            const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI,
                                                RHI_FMT_RGBA8_UNORM, kDepth[dz], dp);
            for (int i = 0; i < np; i++) {
                /* the menus' sheet text (font_sheet_ps, and
                 * font_sheet_baked_ps at 1x) in the same states */
                for (int sh = 0; sh < 3; sh++) {
                    if (sh == 1 && !sheetScene) {
                        continue;
                    }
                    dp[i].key.fs = sh == 2   ? RD_FS_FONT_SHEET_BAKED
                                   : sh == 1 ? RD_FS_FONT_SHEET
                                             : RD_FS_FONT;
                    dp[i].key.gs.colorMask = 0xF;
                    n = rd__add_pipe_key(out, max, n, &dp[i].key);
                    dp[i].key.gs.colorMask = 0x7; /* under the dark volume's FBMSK, as above */
                    n = rd__add_pipe_key(out, max, n, &dp[i].key);
                }
            }
        }
    }
    const RdPipeKeyInt blitA = rd__post_key(RD_VS_BLIT, RD_FS_BLIT, RHI_FMT_RGBA8_UNORM);
    const RdPipeKeyInt blitB = rd__post_key(RD_VS_BLIT, RD_FS_BLIT, RHI_FMT_BGRA8_UNORM);
    const RdPipeKeyInt exact = rd__post_key(RD_VS_BLEND_INT, RD_FS_BLEND_INT, RHI_FMT_RGBA8_UINT);
    const RdPipeKeyInt dateSnap = rd__post_key(RD_VS_BLIT, RD_FS_DATE_SNAP, RHI_FMT_R8_UNORM);
    n = rd__add_pipe_key(out, max, n, &dateSnap);
    n = rd__add_pipe_key(out, max, n, &blitA);
    n = rd__add_pipe_key(out, max, n, &blitB);
    /* the box blit with the colour adjustment (a Picture tone row not 50,
     * rd__tone_active), on both outputs: made at start-up whatever the
     * settings, so moving a row makes no pipeline at run time */
    const RdPipeKeyInt blitToneA = rd__post_key(RD_VS_BLIT, RD_FS_BLIT_TONE, RHI_FMT_RGBA8_UNORM);
    const RdPipeKeyInt blitToneB = rd__post_key(RD_VS_BLIT, RD_FS_BLIT_TONE, RHI_FMT_BGRA8_UNORM);
    n = rd__add_pipe_key(out, max, n, &blitToneA);
    n = rd__add_pipe_key(out, max, n, &blitToneB);
    /* the present from SCENE (rd_present_scene.c): its box blit on both
     * outputs and its draw of DISPLAY on demand (RGBA8), only while the
     * switch is on (off by default in v0.11.5) and the module is in the
     * table; so a start with it off makes no pipeline more */
    n = rd__rwin_keys(out, max, n); /* rd_reduce_window.c */
    if ((rd__present_scene_on() || rd__rwin_on()) && g_rd.fs[RD_FS_BLIT_SCENE].id) {
        const RdPipeKeyInt sceneA = rd__post_key(RD_VS_BLIT, RD_FS_BLIT_SCENE, RHI_FMT_RGBA8_UNORM);
        const RdPipeKeyInt sceneB = rd__post_key(RD_VS_BLIT, RD_FS_BLIT_SCENE, RHI_FMT_BGRA8_UNORM);
        n = rd__add_pipe_key(out, max, n, &sceneA);
        n = rd__add_pipe_key(out, max, n, &sceneB);
    }
    /* the present's box average of DISPLAY into an RGBA8 texture of the box's
     * (or the game's own) size (rd_present.c reduceInto: supersampling, a
     * scaled scene with more texels than the box has pixels, Downsampling) */
    const RdPipeKeyInt reduce = rd__post_key(RD_VS_BLIT, RD_FS_AA_REDUCE, RHI_FMT_RGBA8_UNORM);
    n = rd__add_pipe_key(out, max, n, &reduce);
    /* a release candidate's flicker watch (rd_live_flick.c), where its module
     * is made: at the start in the rc program (rd__gpu_init), so its
     * pipeline compiles with the set and not in play */
    if (g_rd.fs[RD_FS_FLICK_TILES].id) {
        const RdPipeKeyInt flick = rd__post_key(RD_VS_BLIT, RD_FS_FLICK_TILES, RHI_FMT_RGBA8_UNORM);
        n = rd__add_pipe_key(out, max, n, &flick);
    }
    /* FSR 1.0 (Options > Picture > Upscaling, rd_fsr1.c): EASU and RCAS into
     * RGBA8 textures of the box's size, only while Upscaling is FSR 1.0 (a
     * change of the row reruns this set, rd_core.c displayPipelines, before
     * the next replay), so no other start compiles them (FXC on D3D11, two
     * more pipelines on a phone); not where a module is missing (OpenGL
     * without its GLSL) */
    if (g_rd.settings.upscale == RD_UPSCALE_FSR1 && g_rd.fs[RD_FS_FSR1_EASU].id &&
        g_rd.fs[RD_FS_FSR1_RCAS].id) {
        const RdPipeKeyInt easu = rd__post_key(RD_VS_BLIT, RD_FS_FSR1_EASU, RHI_FMT_RGBA8_UNORM);
        const RdPipeKeyInt rcas = rd__post_key(RD_VS_BLIT, RD_FS_FSR1_RCAS, RHI_FMT_RGBA8_UNORM);
        n = rd__add_pipe_key(out, max, n, &easu);
        n = rd__add_pipe_key(out, max, n, &rcas);
    }
    /* the box blit with the effects depth, on both outputs (not where the
     * device cannot draw to a D32F depth buffer: a render pass with that
     * attachment is invalid there) */
    if (!g_rd.hasDevice || rhi_limits()->depth32Attachment) {
        for (int tone = 0; tone < 2; tone++) {
            const RdPipeKeyInt depthA = rd__present_depth_key(RHI_FMT_RGBA8_UNORM, tone != 0);
            const RdPipeKeyInt depthB = rd__present_depth_key(RHI_FMT_BGRA8_UNORM, tone != 0);
            n = rd__add_pipe_key(out, max, n, &depthA);
            n = rd__add_pipe_key(out, max, n, &depthB);
        }
    }
    n = rd__add_pipe_key(out, max, n, &exact);
    return n;
}

/* the presentation overlay on the headless output and the swapchain
 * (sprites and triangles; the popups' blend and the glow's) */
uint32_t rd__enumerate_reachable_overlay(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    static const uint8_t kOverlayBlends[] = {RD_BLEND_LERP_AS, RD_BLEND_CS_AS_ADD_CD};
    static const RhiFormat kOutFormats[] = {RHI_FMT_RGBA8_UNORM, RHI_FMT_BGRA8_UNORM};
    const bool sheet = rd__sheet_shader_in_overlay(); /* issue 188 */
    for (size_t f = 0; f < 2; f++) {
        for (size_t b = 0; b < 2; b++) {
            RdStateBlock s;
            rd__overlay_state(&s, kOverlayBlends[b]);
            RdDrawPass dp[2];
            const int np = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_UI, kOutFormats[f],
                                                RHI_FMT_UNKNOWN, dp);
            for (int i = 0; i < np; i++) {
                n = rd__add_pipe_key(out, max, n, &dp[i].key);
                /* the font atlas on the overlay (font_ps) */
                dp[i].key.fs = RD_FS_FONT;
                n = rd__add_pipe_key(out, max, n, &dp[i].key);
                /* the popups' and the photo panel's sheet text
                 * (font_sheet_ps above the bake's scales; font_sheet_baked_ps
                 * at 1x, and 2x on the tile-based classes) */
                if (sheet) {
                    dp[i].key.fs = RD_FS_FONT_SHEET;
                    n = rd__add_pipe_key(out, max, n, &dp[i].key);
                }
                dp[i].key.fs = RD_FS_FONT_SHEET_BAKED;
                n = rd__add_pipe_key(out, max, n, &dp[i].key);
            }
        }
    }
    return n;
}

/* ------------------------------------------------------------ staticBlur

 * fx_sprite_ps does the alpha test, DATE, the blend, PABE, FBA and COLCLAMP
 * itself on integers, so the key keeps only what the hardware does: the
 * colour mask (FRAME.FBMSK) and, with a depth target, the Z test and Z
 * write.  A Z test of ALWAYS without Z write needs no depth target and
 * binds none.  uintSrc: fx_sprite_u_ps, the twin that reads its textures
 * through their RGBA8_UINT views (rd_replay.c doBlurSpriteDraw). */
RdPipeKeyInt rd__blur_key(const RdStateBlock *s, RhiFormat colorFmt, RhiFormat depthFmt,
                          int *useDepth, int uintSrc)
{
    RdPipeKeyInt k =
        rd__post_key(RD_VS_FX_RECT, uintSrc ? RD_FS_FX_SPRITE_UINT : RD_FS_FX_SPRITE, colorFmt);
    k.gs.colorMask = s->ds.colorMask;
    const uint8_t ztst = s->ds.test.zte ? s->ds.test.ztst : RD_ZTST_ALWAYS;
    const int depth =
        depthFmt != RHI_FMT_UNKNOWN && (ztst != RD_ZTST_ALWAYS || s->ds.zwrite == RD_ZWRITE_ON);
    if (depth) {
        k.gs.ztst = ztst;
        k.gs.zwrite = s->ds.zwrite;
        k.depthFmt = (uint8_t)depthFmt;
    }
    if (useDepth) {
        *useDepth = depth;
    }
    return k;
}
