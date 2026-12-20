/* rd_replay_files.c: rd_replay_tool's files: the textures of a dump
 * written out, a F12 zip unpacked to a temporary dump, a target's and the
 * present's picture to a PNG, and the overlay drawn by --overlay-test.
 * Moved out of rd_replay_tool.c as they were (rd_replay_tool.c is at the
 * repo's file size gate, tools/check_no_rom.sh).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h> /* _getpid: the zip's temporary dump */
#else
#include <unistd.h> /* getpid: the zip's temporary dump */
#endif
#include "../../include/ico_endian.h"
#include "dump_zip.h" /* port/platform: the F12 zip */
#include "rd_fsr1.h"
#include "rd_fsr3.h"
#include "rd_upscale_temporal.h"
#include "vk/rhi_vk.h" /* the validation layer's count (--fsr3's stats) */
#include "rd_internal.h"
#include "rd_price_env.h"
#include "rd_upload_late.h"
#include "rd_jitter.h"
#include "rd_layer.h"
#include "rd_aura_paste.h" /* --stats: the aura's paste split */
#include "rd_late_pass.h"  /* --stats: the late passes on SCENE */
#include "rd_lamps.h"      /* --stats: the lamps' glow for less */
#include "rd_glow_blur.h"  /* --stats: the glow blur in two passes */
#include "rd_paste_spec.h" /* --stats: the glow's paste by its own entry */
#include "rd_volume_fs.h"  /* --stats: the shadow volumes' stencil-only entry */
#include "rd_comp_spec.h"  /* --stats: the shadow composites' own entry */
#include "rd_reduce_hw.h"
#include "rd_mblur_spec.h"       /* --stats: the motion blur by its own entry */
#include "rd_mblur_forms.h"      /* --stats: the motion blur's forms */
#include "rd_mblur_gather.h"     /* --stats: its three gathers */
#include "rd_soft_hw.h"          /* --stats: the softening's composite by the lean entry */
#include "rd_flat_hw.h"          /* --stats: an untextured screen draw by its own entry */
#include "rd_mask_spec.h"        /* --stats: the glow's mask by its own entry */
#include "rd_a1x_hw.h"           /* --stats: a screen draw above 1x by its own entry */
#include "rd_fx_plain.h"         /* --stats: a blur sprite without a blend by its own entry */
#include "rd_fx_blend.h"         /* --stats: a blended blur sprite by its own entry */
#include "rd_fx_box.h"           /* --stats: the glow's reduction at fixed taps */
#include "rd_fx_straight.h"      /* --stats: the straight-line entries */
#include "rd_crack_straight.h"   /* --stats: the crack fill's straight-line entries */
#include "rd_fog_straight.h"     /* --stats: the fog by its own entry */
#include "rd_fog_ztest.h"        /* --stats: its Z test by the depth test */
#include "rd_sprite_straight.h"  /* --stats: the sprites' straight-line entries */
#include "rd_glow_straight.h"    /* --stats: the paste, mask, constant fold straight */
#include "rd_aa0_rows.h"         /* --stats: the softening's AA0 in two steps */
#include "rd_aura_rows.h"        /* --stats: the aura's rows at fixed taps */
#include "rd_replay_holdtick.h"  /* ICO_RD_HOLD_FAKE_TICK */
#include "rd_aura_alpha.h"       /* --stats, its self-test: the aura's alpha at fixed taps */
#include "rd_aura_lerp.h"        /* --stats, its self-test: the moved paste's own entry */
#include "rd_perf_hooks.h"       /* rd__perf_rebase: --stats counts the replays alone */
#include "rd_menu_lean.h"        /* --stats: the pause menu's textured draws' entries */
#include "rd_count_straight.h"   /* --stats: the shadow count by a fixed window */
#include "rd_post_lean.h"        /* --stats: the paste's and the motion blur's lean entries */
#include "rd_l0_price.h"         /* --stats: the list 0 price rows */
#include "rd_vtx_price.h"        /* --stats: SCENE's two passes' draws */
#include "rd_mblur_axis.h"       /* --stats: the motion blur's inside by its table */
#include "rd_glow_box.h"         /* --stats: the glow's reduction in two passes */
#include "rd_depth_alone.h"      /* --stats: the depth copied without its stencil */
#include "rd_snap_tile.h"        /* --stats: the composites over the live tiles */
#include "rd_shadow_rects.h"     /* --stats: the count and composites over rectangles */
#include "rd_glow_cleanup.h"     /* --stats: cleanUpFB not drawn in a lamps picture */
#include "rd_date_area.h"        /* --stats: the DATE snapshot's pass over its area */
#include "rd_sheet_half.h"       /* --stats: lists 4-6's sheets at reduced size */
#include "rd_tail_depth.h"       /* --stats: the last step without SCENE's dead depth */
#include "rd_glow_band.h"        /* --stats: the glow's rows over the lamps' rows alone */
#include "rd_glow_rows.h"        /* --stats: the glow's paste over its rows */
#include "rd_fog_early.h"        /* --stats: the fog inside SCENE's pass */
#include "rd_fog_ro.h"           /* --stats: the fog's depth read in place */
#include "rd_ro_stencil.h"       /* --stats: the read-only pass's stencil */
#include "rd_turn_all.h"         /* the present turned whole: its self-test, its line */
#include "rd_cpu_phase.h"        /* --time: the CPU phases of the N replays */
#include "rd_mblur_pass.h"       /* --stats: the motion blur in SCENE's open pass */
#include "rd_aura_move.h"        /* --stats: the aura at the shadow break */
#include "rd_aa0_pairs.h"        /* the softening's AA0 by bilinear pairs: its self-test */
#include "rd_aa0_quads.h"        /* and by bilinear quads: its self-test */
#include "rd_f2b.h"              /* list 0 front to back: --stats */
#include "rd_zfirst.h"           /* an alpha-test split by depth first: its self-test, --stats */
#include "rd_vu_lean.h"          /* list 0's lean pixel entries: the --stats line */
#include "rd_vu_pm.h"            /* the premultiplied passes' lean entries: --stats */
#include "rd_vu_early.h"         /* their early twins: --stats */
#include "rd_zero_cut.h"         /* lists 4-6's zero work: --stats */
#include "rd_sheet_add.h"        /* and their additive sheets within 2 levels */
#include "rd_fold_dead.h"        /* list 11's dead sprites: --stats */
#include "rd_mblur_local.h"      /* --stats: the motion blur on the local read */
#include "rd_soft_fold.h"        /* --stats: the softening applied in the reduction */
#include "rd_reduce_spec.h"      /* --stats: the reduction by its own entry */
#include "rd_const_spec.h"       /* --stats: the constant fold's alpha alone by its own entry */
#include "rd_turn_fold.h"        /* the turn in the present's blit's self-test */
#include "rd_fill11.h"           /* --stats: the crack fill in list 11's pass */
#include "rd_fog_one.h"          /* --stats: the crack fill in the fog's pass */
#include "rd_present_scene.h"    /* --stats: the present from SCENE */
#include "rd_stencil_selftest.h" /* --stats: the stencil outside the shadow window */
#include "rd_vu_compact.h"       /* --stats: the index compaction's counts */
#include "rd_vu_share.h"         /* --stats: the shared vertices */
#include "rd_drawjoin.h"         /* --stats: the draw joins */
#include "rd_vu_zero.h"          /* --stats: the zero-area cull */
#include "rd_cmd_skip.h"         /* --stats: the VU plans kept by their inputs */
#include "rd_walk_keep.h"        /* --stats: the VU DrawCBs kept by their inputs */
#include "rd_walk_cost.h"        /* --stats: the VU blocks' copies */
#include "rd_drv_share.h"        /* --stats: the driver's recording time */
#include "rhi_fold.h"            /* --stats: the tests' command fold */
#include "rd_plain_ab.h"         /* --stats: the plain path's evaluator against the record */
#include "rd_native.h"           /* --stats: the native draw (ICO_RD_NATIVE_DRAW) */
#include "rd_plain_draw.h"       /* --stats: the plain path's draw (ICO_RD_PLAIN_DRAW) */
#include "rd_ab_run.h"           /* --stats: the in-play judge's arms */
#include "rd_fastps.h"           /* --stats: the fast pixel build */
#include "rd_onepass.h"          /* --stats: the one-pass blend */
#include "rd_onepass_comp.h"     /* --stats: the shadow composites in one pass */
#include "rd_alpha_drop.h"       /* --stats: their alpha passes not drawn */
#include "rd_onepass_screen.h"   /* --stats: the screen draws' and the fog's pairs */
#include "rd_nodual_count.h"     /* --stats: the two-pass blend's draws by module */
#include "rd_nodiscard.h"        /* --stats: the discard-free twins */
#include "rd_ratecard.h"         /* --game-selftests: the rate card */
#include "rd_shadow_box.h"       /* --stats: the shadows over the volumes' box */
#include "rd_shadow_tile.h"      /* --stats: the shadow composites over the tile mask */
#include "rd_replay_fine.h"      /* --fine-check */
#include "rd_shadowres.h"        /* --stats: the shadow's levels above 1x */
#include "rd_shadow_count.h"     /* --stats, --fine-check: the full-size count's form */
#include "rd_no_volume.h"        /* --stats: a shadow window with no volume */
#include "rd_upscale.h"
#include "rd_upscale_capture.h" /* --fsr3-dump */
#include "rd_velocity.h"
#include "rd_bench_run.h"  /* --bench: the rc bench over the frame */
#include "rd_bench_live.h" /* --live-check: the live picture check over the frame */
#if ICO_DIAG179
#include "rd_diag179_tool.h" /* --diag179 SPEC: issue 179's test build on the host */
#endif
#include "rd_mesh.h"
#include "rd_vis.h"
#include "rd_vu_rec_early.h" /* ICO_RD_EARLY_PREPARE=1 */
#include "rd_vu_record.h"
#include "rd_vu_skin_check.h"
#include "../core/region.h"              /* the dump's disc (version 12) */
#include "../vu1_ref/vu1_ref.h"          /* --vu-ref: the CPU mirror of the VU programs */
#include "../../shaders/shader_consts.h" /* ICO_VU_MARK_*: the marks --mesh shows */
#include "font.h"                        /* port/ui: the overlay test's text */
#include "rd_replay_region.h"            /* --region-stats */
#include "rd_replay_crack.h"             /* --crack-model */
#include "rd_replay_sheettri.h"          /* --sheet-tris */
#include "rd_replay_l0fill.h"            /* --l0-fill */
#include "rd_replay_traffic.h"           /* --traffic */
#include "rd_replay_layers.h"            /* --layers */
#include "rd_replay_files.h"

void rd_replay_dump_textures(const char *dir)
{
    char path[1024];
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        const RdTexRec *t = &g_rd.textures[i];
        if (!t->live || t->kind != RD_TEXKIND_IMAGE || !t->pixels) {
            continue;
        }
        const uint32_t id = (t->gen << 16) | (i + 1);
        snprintf(path, sizeof(path), "%s/tex-%u-%ux%u.png", dir, id, t->w, t->h);
        if (rd__texel_is_coverage(t->format)) {
            /* coverage as grey (a sheet's too) */
            uint8_t *grey = malloc((size_t)t->w * t->h * 4);
            for (size_t k = 0; grey && k < (size_t)t->w * t->h; k++) {
                grey[k * 4] = grey[k * 4 + 1] = grey[k * 4 + 2] = t->pixels[k];
                grey[k * 4 + 3] = 0xFF;
            }
            if (grey && rd_write_png(path, grey, t->w, t->h, t->w * 4, 0)) {
                printf("%s\n", path);
            }
            free(grey);
        } else if (rd_write_png(path, t->pixels, t->w, t->h, t->w * 4, 1)) {
            printf("%s\n", path);
        }
        /* the GS levels (gsChain: levels 1.. as RGBA8, each half the one before) */
        const uint8_t *lv = t->gsLevels > 1 ? t->gsChain : NULL;
        uint32_t w = t->w, h = t->h;
        for (uint32_t l = 1; lv && l < t->gsLevels; l++) {
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
            snprintf(path, sizeof(path), "%s/tex-%u-%ux%u-gslevel%u.png", dir, id, t->w, t->h, l);
            if (rd_write_png(path, lv, w, h, w * 4, 1)) {
                printf("%s\n", path);
            }
            lv += (size_t)w * h * 4;
        }
    }
}

static char s_zipTemps[2][1100];

static void removeZipTemp(void)
{
    for (int k = 0; k < 2; k++) {
        if (s_zipTemps[k][0] != '\0') {
            remove(s_zipTemps[k]);
        }
    }
}

/* a .zip given as a dump: its .rddump goes to a temporary file (the loader
   takes a path) and *dump names that file; false with a message when it
   cannot.  nth 0: the zip's first .rddump (the frame); 1: --interp's PREV,
   the zip's second (F12's and the loss dump's tick before), its first when
   it holds one only */
bool rd_replay_unzip_dump(const char **dump, int nth)
{
    char *tmp = s_zipTemps[nth];
    const char *path = *dump;
    const size_t n = strlen(path);

    if (n < 4 || (strcmp(path + n - 4, ".zip") != 0 && strcmp(path + n - 4, ".ZIP") != 0)) {
        return true;
    }
    size_t size = 0;
    void *data = nth ? ico_dump_zip_extract_nth(path, 1, &size, NULL, 0) : NULL;
    if (data == NULL) {
        data = ico_dump_zip_extract(path, &size, NULL, 0);
    }

    if (data == NULL) {
        fprintf(stderr, "%s: no .rddump in this zip\n", path);
        return false;
    }
    const char *dir = getenv("TMPDIR");

    if (dir == NULL) {
        dir = getenv("TEMP");
    }
    if (dir == NULL) {
        dir = getenv("TMP");
    }
    if (dir == NULL) {
        dir = "/tmp";
    }
    /* named by the process: no two live tools share a name.  The name was the
       low 24 bits of the extracted copy's address, which ASLR leaves 12 random
       bits of (a page-aligned mmap chunk), so two replays run side by side
       (ctest -j: rd_fades_fold_ab and rd_crack_late_ab both replay the phone's
       v4657.zip) could pick one name: the first to exit removed the other's
       dump before it was read ("rd: load: cannot open", exit 1), or one
       overwrote the other's with a different frame */
#ifdef _WIN32
    const unsigned pid = (unsigned)_getpid();
#else
    const unsigned pid = (unsigned)getpid();
#endif
    snprintf(tmp, sizeof(s_zipTemps[0]), "%s/rd_replay_%u_%d.rddump", dir, pid, nth);
    FILE *fp = fopen(tmp, "wb");
    const bool ok = fp != NULL && fwrite(data, 1, size, fp) == size;

    if (fp != NULL && fclose(fp) != 0) {
        tmp[0] = '\0';
        free(data);
        return false;
    }
    free(data);
    if (!ok) {
        fprintf(stderr, "%s: cannot write the temporary dump\n", tmp);
        removeZipTemp();
        tmp[0] = '\0';
        return false;
    }
    static bool registered;
    if (!registered) {
        registered = true;
        atexit(removeZipTemp);
    }
    *dump = tmp;
    return true;
}

/* a named target's picture to path (--target, --pass-dump) */
bool rd_replay_write_target(int k, const char *path)
{
    const size_t cap = (size_t)4096 * 4096 * 4;
    static uint8_t *px;
    uint32_t w = 0, h = 0;

    if (!px) {
        px = malloc(cap);
    }
    return px && rd__read_target(rd_target((RdTargetId)k), px, cap, &w, &h) &&
           rd_write_png(path, px, w, h, w * 4, 1);
}

/* The presented picture (an ow x oh output) to path as a pw x ph picture.
 * When the output is the whole picture (ow x oh = pw x ph) that is the
 * readback; when --aspect asked for less than the dump holds (a crop) the
 * output is the recorded aspect's box at the requested box's height, and the
 * picture is the centre columns of it that the requested box (want, in the
 * pw x ph picture) covers, on black. */
bool rd_replay_write_present(const char *path, uint32_t ow, uint32_t oh, RhiRect want, uint32_t pw,
                             uint32_t ph)
{
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc((size_t)ow * oh * 4);
    bool ok = px && rd_read_presented(px, &w, &h) && w == ow && h == oh;

    if (ok && (ow != pw || oh != ph)) {
        uint8_t *canvas = calloc((size_t)pw * ph, 4);
        const uint32_t cx = (ow - (uint32_t)want.w) / 2;

        ok = canvas != NULL && (uint32_t)want.w <= ow && (uint32_t)want.h <= oh;
        for (uint32_t y = 0; ok && y < (uint32_t)want.h; y++) {
            memcpy(canvas + (((size_t)want.y + y) * pw + (size_t)want.x) * 4,
                   px + ((size_t)y * ow + cx) * 4, (size_t)want.w * 4);
        }
        for (size_t k = 3; ok && k < (size_t)pw * ph * 4; k += 4) {
            canvas[k] = 0xFF;
        }
        ok = ok && rd_write_png(path, canvas, pw, ph, pw * 4, 1);
        free(canvas);
    } else if (ok) {
        ok = rd_write_png(path, px, w, h, w * 4, 1);
    }
    free(px);
    return ok;
}

/* --overlay-test: rd_overlay_prims sprites in 12.4 output pixels */
static void overlaySprite(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint8_t c[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = x0 * 16;
    v[0].y = y0 * 16;
    v[1].x = x1 * 16;
    v[1].y = y1 * 16;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, c, 4);
    memcpy(v[1].rgba, c, 4);
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){0}, RD_BLEND_LERP_AS);
}

void rd_replay_overlay_test(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    static const uint8_t white[4] = {0xFF, 0xFF, 0xFF, 0x80}, red[4] = {0xFF, 0, 0, 0x80},
                         half[4] = {0xFF, 0xFF, 0xFF, 0x40};
    const int32_t x0 = ctx->box.x, y0 = ctx->box.y;
    const int32_t x1 = x0 + (int32_t)ctx->box.w, y1 = y0 + (int32_t)ctx->box.h;
    overlaySprite(x0, y0, x1, y0 + 1, white);
    overlaySprite(x0, y1 - 1, x1, y1, white);
    overlaySprite(x0, y0, x0 + 1, y1, white);
    overlaySprite(x1 - 1, y0, x1, y1, white);
    overlaySprite(x0 + 16, y0 + 16, x0 + 48, y0 + 48, red);
    overlaySprite(x0 + 64, y0 + 16, x0 + 96, y0 + 48, half);
    /* a popup as port/ui draws one (a dark panel, two rows of
     * text through font.c's overlay mode), to see the UI under the filter */
    static const uint8_t panel[4] = {0x10, 0x10, 0x18, 0x60}, row[4] = {0xFF, 0xFF, 0xFF, 0x80},
                         dim[4] = {0xA0, 0xA0, 0xA0, 0x80};
    ui_begin_overlay(ctx);
    ui_draw_rect(200.0f, 170.0f, 440.0f, 282.0f, panel);
    ui_draw_text(320.0f, 214.0f, 27.0f, row, "Continue", UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_draw_text(320.0f, 254.0f, 27.0f, dim, "Quit Game", UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_end_overlay();
}
