/* rd_pipeline.c: from the replay state block to a GPU pipeline.
 *
 * What is pipeline state and what is not
 * --------------------------------------
 * The shaders (port/shaders) take the alpha test
 * (ATST, AREF, the AFAIL split pass), the texture function, TCC, TEXA, FBA,
 * PABE and the blend factor source as DrawCB uniforms.  So the pipeline key
 * (RdPipelineKey, rd_state.h) is normalised: atst is always ALWAYS, pabe and
 * fba are 0, afailSplit is 0, the effect of an AFAIL split pass on the
 * pipeline is carried by zwrite and colorMask, and blend holds one
 * representative mode per blend path (4 for the LERPs, 5 for the premultiplied
 * adds, 6 for the premultiplied subtracts).  DATE is a uniform too
 * (DF_DATE/DF_DATM: sprite_ps tests the R8 snapshot rd_replay.c binds at t2),
 * so date stays 0 in the key.
 *
 * Blend paths: on UNORM targets fixed-point blend factors clamp to 1.0, so
 *   Cs*F + Cd and Cd - Cs*F (modes 0, 1, 5, 6) use DF_PREMUL: the shader
 *     writes min((Cs*F) >> 7, 255), the GS term, exact for F up to 255, and
 *     the blender adds or reverse-subtracts with factor ONE;
 *   the LERPs (2, 4, 7) use the dual-source factor F/128; F above 0x80 is
 *     clamped: FIX by rd (uniform), As by the hardware (the result is Cs
 *     where the GS would overshoot past it);
 *   Cd*FIX + Cs (mode 3) uses SRC1 as the destination factor, FIX clamped to
 *     0x80;
 *   the Ad modes (8-10, disc data only) use DST_ALPHA, which reads Ad/255,
 *     not Ad/128: half strength, untested;
 *   Cd*As + Cd (mode 11, disc data only) needs a factor above 1.0 on Cd and
 *     is not representable: the draw leaves Cd unchanged (reported once).
 * PABE: a pixel whose As has its MSB clear is written Cs, unblended
 *   (gs_dual_out): c1 = 1.0 makes a lerp give Cs, c1 = 0 makes Cd*FIX + Cs
 *   give Cs (DF_C1_DST, mode 3).  The premultiplied forms (ONE, ONE) and the
 *   Ad modes cannot give Cs: those pixels blend (reported once; the game's
 *   PABE draws are all lerps, gif_SetAlpha(0, 2 or 4, ...) and
 *   queen_barrier_disp.c's ALPHA 0x44).
 * The feedback passes do not use the hardware blender at all: RDC_EXACT_BLEND
 * runs blend_int on RGBA8_UINT copies (rd_replay.c).
 *
 * On a device without dual-source blending (g_rd.noDual), only
 * the LERPs and Cd*FIX + Cs read the second output, so only they change
 * (rd__expand_no_dual).  The draw becomes two: a colour pass whose c0.a is
 * the factor c1 would carry (the same float: F/128, or 1.0 / 0 for a PABE
 * pixel left unblended), blended SRC_ALPHA / ONE_MINUS_SRC_ALPHA (the LERPs)
 * or ONE / SRC_ALPHA (Cd*FIX + Cs) under the RGB part of the mask, then,
 * when the mask has A, an alpha pass writing the stored alpha (As, FBA's
 * MSB) with blending off, no Z write, under a Z test that admits the Z the
 * colour pass left.  The shaders are the *_nodual entries (ICO_NO_DUAL: c0
 * alone); every other path draws in one pass, with those entries.
 * Why the alpha is the one-pass alpha: blending never reads Ad on these
 * paths, so RGB does not depend on the alpha pass.  Without Z write the
 * depth buffer is the same for both passes, so the alpha pass keeps the Z
 * test and admits exactly the colour pass's fragments.  With Z write under
 * GS GEQUAL (GEQUAL here too) each passing fragment stores its depth, so
 * the depth left is the greatest of the passing fragments', and the fragments the
 * alpha pass admits are those at that depth; all of them passed, and the
 * last of them is the last fragment that passed, whose alpha the one-pass
 * draw keeps.  ALWAYS admits every fragment in both passes.  GS GREATER
 * with Z write takes GEQUAL in the alpha pass: a fragment whose Z
 * equals the stored Z failed the colour pass and passes the alpha pass,
 * the one deviation (logged once; no enumerated state draws it).  A pass
 * whose mask has no RGB blends nothing: one pass, blending off, its own Z.
 *
 * Z: the shaders map GS Z to a depth that grows with it (gs_z_to_depth, z
 * times the target's scale), so GS GEQUAL is RHI_CMP_GEQUAL and GREATER is
 * GREATER.
 *
 * Dynamic state (docs/port/RENDER.md "Pipelines"): where the device has it
 * (RhiLimits.dynamicDepth / dynamicBlend, g_rd.dynDepth / dynBlend) the
 * Z test, Z write, blend and colour mask leave the key
 * (rd__key_dynamic_normalise: ztst ALWAYS, zwrite OFF, blend RD_BLEND_COUNT,
 * mask 0xF in the cache) and every bind sets them from the draw's own key
 * (rd__set_pipeline) through depthCompare and blendState, the functions the
 * static state is made with: each draw gets the same fixed-function tuple
 * either way.  The shadow count's stencil keys keep their depth static, the
 * point keys every state; nodual stays in the key (it picks the module).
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
#include "rd_volume_zfail.h"
#include "rd_vu_record.h"
#include "rd_vu_rec_sink.h"
#include "rd_vu_rec_early.h" /* rd_set_size_need */
#include "rd_vu_skin_check.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_sheet_half.h" /* the sheets target's blend and keys */

/* A cache entry: a key and its pipeline, or a key whose creation failed
 * (pipe.id 0: it holds no slot of the RHI's pool).  A failed key is found
 * by the same hash look-up as a made one, so it costs one creation attempt
 * per session (per cache clear), never one per draw, and its draws find it
 * in O(1).  A driver's failure is not retried after a scene change either:
 * no scene change reaches this file (the cut is the replayed frame's,
 * RdFrame.cut), so a retry needs a hook from the replay (RENDER.md, "The
 * set against the pool"). */
typedef struct RdPipeEntry {
    RdPipeKeyInt key;
    RhiPipeline pipe;
} RdPipeEntry;

static RdPipeEntry s_cache[RD_PIPELINE_CACHE_MAX];

/* how each entry's pipeline was made (rd_check_diag.h RdPipeOrigin), by the
 * entry's place; keepPipeline writes s_keepHow's words into the entry it
 * fills and clears them (a caller that says nothing: "how not known") */
static RdPipeOrigin s_origin[RD_PIPELINE_CACHE_MAX];
static RdPipeOrigin s_keepHow;

/* s_used: the entries, made and failed (s_cache[0 .. s_used)); s_count: the
 * made ones (rd__pipeline_count, the lines' "created" counts) */
static uint32_t s_used, s_count;

/* the failed entries; past RD_PIPELINE_FAIL_MAX of them s_createStopped:
 * no pipeline is made until the cache is cleared */
static uint32_t s_failedCount;

/* failed creations this session (per cache clear), the line's limiter */
static uint32_t s_failLines;

static bool s_createStopped;

static bool s_fullLogged;

/* the cache's own comparison: its keys are drawKey's, normalised */
static bool keyEqual(const RdPipeKeyInt *a, const RdPipeKeyInt *b)
{
    return memcmp(a, b, sizeof(*a)) == 0;
}

/* whether a and b select the same pipeline: equal, or equal once the
 * dynamic state's fields are normalised away (rd__key_dynamic_normalise),
 * so a key as a planner made it matches the set's normalised one */
bool rd__pipe_key_equal(const RdPipeKeyInt *a, const RdPipeKeyInt *b)
{
    if (keyEqual(a, b)) {
        return true;
    }
    if (!g_rd.dynDepth && !g_rd.dynBlend) {
        return false;
    }
    RdPipeKeyInt na = *a, nb = *b;
    rd__key_dynamic_normalise(&na);
    rd__key_dynamic_normalise(&nb);
    return keyEqual(&na, &nb);
}

RdBlendPath rd__blend_path(uint8_t b)
{
    switch (b) {
    case RD_BLEND_LERP_FIX:
    case RD_BLEND_LERP_AS:
    case RD_BLEND_LERP_AS_ALT:
        return RD_BP_LERP;
    case RD_BLEND_CS_FIX_ADD_CD:
    case RD_BLEND_CS_AS_ADD_CD:
        return RD_BP_PREMUL_ADD;
    case RD_BLEND_CD_SUB_CS_FIX:
    case RD_BLEND_CD_SUB_CS_AS:
        return RD_BP_PREMUL_REVSUB;
    case RD_BLEND_CD_FIX_ADD_CS:
        return RD_BP_DST_FIX;
    case RD_BLEND_CS_AD_ADD_CD:
        return RD_BP_AD_ADD;
    case RD_BLEND_CD_SUB_CS_AD:
        return RD_BP_AD_REVSUB;
    case RD_BLEND_LERP_AD:
        return RD_BP_AD_LERP;
    case RD_BLEND_CD_AS_ADD_CD:
        return RD_BP_CD_KEEP;
    default:
        return RD_BP_NONE;
    }
}

/* The raw ALPHA register of each mode (GifPacket.c alphaTable, rd_state.h). */
uint32_t rd__alpha_register(uint8_t blend)
{
    /* mode 3 is 0x29 (alphaTable {1, 2, 2, 0}: A Cd, B 0, C FIX, D Cs) */
    static const uint8_t kReg[RD_BLEND_COUNT] = {0x68, 0x62, 0x64, 0x29, 0x44, 0x48,
                                                 0x42, 0x44, 0x58, 0x52, 0x54, 0x49};
    return blend < RD_BLEND_COUNT ? kReg[blend] : 0x44;
}

/* Modes that reach the hardware the same way share a pipeline: the key holds
 * one representative mode per blend path (the uniforms carry the rest). */
static uint8_t canonicalBlend(uint8_t blend)
{
    switch (rd__blend_path(blend)) {
    case RD_BP_LERP:
        return RD_BLEND_LERP_AS;
    case RD_BP_PREMUL_ADD:
        return RD_BLEND_CS_AS_ADD_CD;
    case RD_BP_PREMUL_REVSUB:
        return RD_BLEND_CD_SUB_CS_AS;
    default:
        return blend;
    }
}

static int usesFix(uint8_t blend)
{
    return blend <= RD_BLEND_CD_FIX_ADD_CS; /* modes 0..3: C = FIX */
}

static uint8_t tfmtOf(RhiFormat f)
{
    switch (f) {
    case RHI_FMT_RGBA8_UINT:
        return RD_TFMT_RGBA8_INT;
    case RHI_FMT_R8_UNORM:
        return RD_TFMT_R8;
    default:
        return RD_TFMT_RGBA8;
    }
}

static bool s_alphaMergeLogged; /* rd__plan_screen_draw_ex's merge line, once a run */

/* rd__set_alpha_merge (rd_internal.h) */
static bool s_alphaMerge = true;

void rd__set_alpha_merge(bool on)
{
    s_alphaMerge = on;
}

/* a VU plan's input word (rd_cmd_skip.h) */
bool rd__alpha_merge_on(void)
{
    return s_alphaMerge;
}

int rd__plan_screen_draw(const RdStateBlock *s, uint8_t prim, uint8_t space, RhiFormat colorFmt,
                         RhiFormat depthFmt, RdDrawPass out[2])
{
    return rd__plan_screen_draw_ex(s, prim, 0, space, colorFmt, depthFmt, out);
}

/* PRIM.AA1: aa1 is PRIM.AA1 on a line or triangle command (rd_replay.c
 * doScreen decides; points and sprites pass 0).  The key takes the AA1 bit
 * and the AA1 shaders, the topology becomes triangles (rd_replay.c draws an
 * antialiased line as quads), blending is on whatever PRIM.ABE says (the
 * ALPHA register's equation; with ABE 0 the coverage alpha replaces every
 * fragment's alpha, ICO_DF_AA1_FULL, else only an alpha of 0x80), and an
 * antialiased line writes no Z: all its pixels are edge pixels.  The edge
 * geometry of a triangle draws with the pass's key and zwrite off
 * (rd_replay.c). */
int rd__plan_screen_draw_ex(const RdStateBlock *s, uint8_t prim, int aa1, uint8_t space,
                            RhiFormat colorFmt, RhiFormat depthFmt, RdDrawPass out[2])
{
    const RdDrawState *d = &s->ds;
    const int hasDepth = depthFmt != RHI_FMT_UNKNOWN;
    uint8_t blend = (d->abe || aa1) ? d->blend : RD_BLEND_COUNT;
    if (blend > RD_BLEND_COUNT) {
        blend = RD_BLEND_COUNT;
    }
    if (blend == RD_BLEND_LERP_AS_ALT) {
        blend = RD_BLEND_LERP_AS;
    }
    if (colorFmt == RHI_FMT_RGBA8_UINT) {
        blend = RD_BLEND_COUNT; /* integer targets never blend in hardware */
    }
    const RdBlendPath bp = rd__blend_path(blend);
    if (bp == RD_BP_CD_KEEP) {
        rd__log_once(RD_ONCE_CD_KEEP, "blend mode 11 (Cd*As + Cd) is not representable; Cd kept");
    } else if (bp >= RD_BP_AD_ADD) {
        rd__log_once(RD_ONCE_AD, "Ad blend modes 8-10 use DST_ALPHA (Ad/255, not Ad/128)");
    }
    if (!d->colclamp && bp != RD_BP_NONE) {
        rd__log_once(RD_ONCE_COLCLAMP, "COLCLAMP 0 on a hardware-blended draw clamps instead");
    }

    RdDrawPass base;
    memset(&base, 0, sizeof(base));
    RdPipeKeyInt *k = &base.key;
    k->gs.program = RD_PROG_SCREEN;
    k->gs.blend = canonicalBlend(blend);
    k->gs.atst = RD_ATST_ALWAYS;
    k->gs.date = RD_DATE_OFF;
    k->gs.ztst = (!hasDepth || !d->test.zte) ? RD_ZTST_ALWAYS : d->test.ztst;
    k->gs.zwrite = hasDepth ? d->zwrite : RD_ZWRITE_OFF;
    k->gs.colorMask = d->colorMask;
    k->gs.targetFmt = tfmtOf(colorFmt);
    k->gs.prim = prim;
    k->vs = space == RD_SPACE_WORLD ? RD_VS_SPRITE_WORLD : RD_VS_SPRITE_UI;
    k->fs = RD_FS_SPRITE;
    k->colorFmt = (uint8_t)colorFmt;
    k->depthFmt = (uint8_t)depthFmt;
    /* an R8 coverage texture (rd_create_texture_r8) is drawn by font_ps and a
     * sheet texture (rd_create_texture_sheet) by font_sheet_ps, a 1x one by
     * font_sheet_baked_ps from its baked texels (rd__sheet_baked): the layout
     * of the RHI texture that exists (sheetBaked, so an upload that failed
     * to remake it after a layout change still draws it with its own
     * shader), the wanted one before the first upload; the fragment shader
     * is part of the key */
    if (d->texEnabled) {
        const RdTexRec *tr = rd__tex_rec(s->tex);
        if (tr && tr->kind == RD_TEXKIND_IMAGE && tr->format == RD_TEXEL_R8) {
            k->fs = RD_FS_FONT;
        } else if (tr && tr->kind == RD_TEXKIND_IMAGE && tr->format == RD_TEXEL_SHEET) {
            const int baked = tr->rhi.id ? tr->sheetBaked : rd__sheet_baked(tr);
            k->fs = baked ? RD_FS_FONT_SHEET_BAKED : RD_FS_FONT_SHEET;
        }
    }
    /* PRIM.AA1 (not for an R8 texture: no AA1 draw samples one) */
    if (aa1 && k->fs == RD_FS_SPRITE) {
        k->gs.aa1 = 1;
        k->gs.prim = RD_PRIM_TRIANGLES;
        if (prim == RD_PRIM_LINES) {
            k->gs.zwrite = RD_ZWRITE_OFF;
        }
        k->vs = space == RD_SPACE_WORLD ? RD_VS_SPRITE_AA1_WORLD : RD_VS_SPRITE_AA1_UI;
        k->fs = RD_FS_SPRITE_AA1;
        if (!d->abe) {
            base.flags |= ICO_DF_AA1_FULL;
        }
    }

    /* TEXA applied per texel, before the bilinear filter */
    if (k->fs == RD_FS_SPRITE && rd__texa_per_texel(s)) {
        k->fs = RD_FS_SPRITE_TEXA;
    }

    if (d->fba) {
        base.flags |= ICO_DF_FBA;
    }
    if (d->pabe) {
        base.flags |= ICO_DF_PABE;
        if (bp == RD_BP_PREMUL_ADD || bp == RD_BP_PREMUL_REVSUB || bp >= RD_BP_AD_ADD) {
            rd__log_once(RD_ONCE_PABE, "PABE on an additive, subtractive or destination-alpha "
                                       "blend: pixels with As below 0x80 blend instead of "
                                       "writing Cs");
        }
    }
    if (bp == RD_BP_DST_FIX) {
        base.flags |= ICO_DF_C1_DST;
    }
    /* DATE: a shader test against the R8 snapshot rd_replay.c binds
     * at t2; a uniform, so the key keeps date normalised to off */
    if (d->test.date == RD_DATE_DEST_ALPHA_0) {
        base.flags |= ICO_DF_DATE;
    } else if (d->test.date == RD_DATE_DEST_ALPHA_1) {
        base.flags |= ICO_DF_DATE | ICO_DF_DATM;
    }
    base.fix = d->blendFix;
    /* the exact blend (rd_dst_read.c): FIX as the GS has it, and whether
     * the hardware path below is not the GS's arithmetic: the LERPs and
     * Cd*FIX + Cs round, the Ad forms read Ad/255, Cd*As + Cd is not
     * representable, PABE cannot drop Cd from a premultiplied form, COLCLAMP
     * 0 wraps where the blender clamps */
    base.fixGs = d->blendFix;
    base.dstWant = (uint8_t)(blend < RD_BLEND_COUNT &&
                             (bp == RD_BP_LERP || bp == RD_BP_DST_FIX || bp >= RD_BP_AD_ADD ||
                              (d->pabe && (bp == RD_BP_PREMUL_ADD || bp == RD_BP_PREMUL_REVSUB)) ||
                              !d->colclamp));
    if (blend < RD_BLEND_COUNT) {
        if (usesFix(blend)) {
            base.flags |= ICO_DF_FIX_FACTOR;
        }
        if (bp == RD_BP_PREMUL_ADD || bp == RD_BP_PREMUL_REVSUB) {
            base.flags |= ICO_DF_PREMUL;
        } else if (base.fix > 0x80) {
            base.fix = 0x80; /* LERP_FIX, Cd*FIX + Cs: the factor cannot pass 1.0 */
        }
    }
    base.aref = d->test.aref;

    const int ate = d->test.ate && d->test.atst != RD_ATST_ALWAYS;
    if (!ate) {
        out[0] = base;
        return 1;
    }
    if (d->test.afail == RD_AFAIL_KEEP) {
        out[0] = base;
        out[0].modeZ = d->test.atst | (1u << 8);
        return 1;
    }
    /* the fragments that fail: FB_ONLY keeps colour, drops Z; ZB_ONLY keeps
     * Z, drops colour; RGB_ONLY keeps RGB only */
    RdDrawPass fail = base;
    if (d->test.afail == RD_AFAIL_FB_ONLY) {
        fail.key.gs.zwrite = RD_ZWRITE_OFF;
    } else if (d->test.afail == RD_AFAIL_ZB_ONLY) {
        fail.key.gs.colorMask = 0;
    } else {
        fail.key.gs.zwrite = RD_ZWRITE_OFF;
        fail.key.gs.colorMask &= 0x7;
    }
    const int failWrites = fail.key.gs.colorMask != 0 || fail.key.gs.zwrite == RD_ZWRITE_ON;
    /* Z write off and a failing fragment writing what a passing one writes
     * (FB_ONLY, or RGB_ONLY without the alpha channel in the mask): the test
     * decides nothing, so one draw without it, every fragment in the GS's
     * primitive order.  GS User's Manual, TEST.AFAIL: FB_ONLY updates the
     * frame buffer and not the Z buffer, RGB_ONLY the frame buffer's RGB
     * only; with ZBUF.ZMSK 1 a passing fragment updates the frame buffer
     * only too.  PCSX2's software renderer skips the test there
     * (GSDrawScanline.cpp TestAlpha: FB_ONLY without zwrite, RGB_ONLY
     * without zwrite on a 24-bit frame) and its hardware renderer sets ATST
     * ALWAYS (GSRendererHW.cpp, "Failing alpha test is a NOP").  The split
     * wrote every failing fragment after every passing one, so where the two
     * overlapped on a pixel the order was not the GS's (issues 95 and
     * 103).  DATE, FBA, PABE and the blend ride on the one draw as on the
     * two. */
    if (s_alphaMerge && failWrites && base.key.gs.zwrite == RD_ZWRITE_OFF &&
        fail.key.gs.zwrite == RD_ZWRITE_OFF && fail.key.gs.colorMask == base.key.gs.colorMask) {
        out[0] = base;
        if (!s_alphaMergeLogged) {
            s_alphaMergeLogged = true;
            rd__log("alpha test: a draw with Z write off whose failing pixels write what its "
                    "passing pixels write (AFAIL FB_ONLY, RGB_ONLY without alpha) is one draw "
                    "without the test, in the GS's order (reported once)");
        }
        return 1;
    }
    if (d->test.atst == RD_ATST_NEVER) {
        if (!failWrites) {
            return 0;
        }
        out[0] = fail; /* every fragment fails: one pass, no test in the shader */
        return 1;
    }
    out[0] = base;
    out[0].modeZ = d->test.atst | (1u << 8) | (1u << 16);
    if (!failWrites) {
        return 1;
    }
    out[1] = fail;
    out[1].modeZ = d->test.atst | (1u << 8) | (2u << 16);
    return 2;
}

/* A linear-filtered texture with GS levels drawn at the GS's level
 * (DF_GS_LOD) in the Original preset: filtered as the GS filters, not by
 * the sampler's own LOD and level blend.  PCSX2's per-draw dumps of the
 * opening's mist (fog1, list 5) had the sampler's version about 5 %
 * brighter (forest: +19.5 against +18.6 levels): its fraction between
 * levels (4 to 8 bits on a device) and its texel weights off the GS's
 * 12.4 grid.  Two forms: a texture whose TEXA changes texels before the
 * filter (rd__texa_per_texel) takes the TEXA entries' four-tap integer
 * filter (gs_texa_texture_lod); every other one the sampler at the GS's
 * grid point of each level, nearest between levels, the two levels
 * blended in 256ths as the GS does (common.hlsli gs_sample_gs_bilinear,
 * rd_replay.c fillDrawCB's ICO_DF_GS_BILINEAR_GRID and gsLodSampler),
 * within 2 levels of the GS's truncating steps (docs/port/RENDER.md,
 * "Textures"). */
int rd__gs_filter_int(const RdStateBlock *s)
{
    const RdDrawState *d = &s->ds;
    if (g_rd.settings.preset != RD_PRESET_ORIGINAL || !d->texEnabled ||
        !rd_tex1_mipmapped(s->tex1Lod) ||
        (d->magFilter != RD_FILTER_LINEAR && d->minFilter != RD_FILTER_LINEAR)) {
        return 0;
    }
    const RdTexRec *tr = rd__tex_rec(s->tex);
    return tr && tr->kind == RD_TEXKIND_IMAGE && !tr->replacement &&
           ((tr->gsLevels > 1 && tr->gsChain) || tr->mipLevels > 1);
}

/* TEXA before the filter: a 24- or 16-bit source (or CLUT) under a TEXA
 * whose alpha depends on the texel (AEM, or TA0 != TA1: the two modes
 * other than 80/80) with a linear filter.  An RGBA32 texture and TEXA
 * 80/80 give the same texels before and after the filter, and take the
 * sampler (with GS levels on the GS's grid: rd__gs_filter_int). */
int rd__texa_per_texel(const RdStateBlock *s)
{
    const RdDrawState *d = &s->ds;
    if (!d->texEnabled || d->texa == RD_TEXA_80_80) {
        return 0; /* TEXA 80/80 gives every texel alpha 0x80: no order to keep */
    }
    if (d->magFilter != RD_FILTER_LINEAR && d->minFilter != RD_FILTER_LINEAR) {
        return 0; /* nearest: one texel, expanded after the fetch */
    }
    const RdTexRec *tr = rd__tex_rec(s->tex);
    return tr && tr->src != RD_TEXSRC_RGBA32 &&
           !(tr->kind == RD_TEXKIND_IMAGE && rd__texel_is_coverage(tr->format));
}

/* Converts a planned screen pass for a command whose prims carry Q != 1 to
 * the STQ vertex shader of its space and sprite_stq_ps.  Only the plain
 * sprite pass converts (an R8 font texture and PRIM.AA1 keep their
 * shaders); returns whether it did.  A sprite_texa_ps pass converts too,
 * and sprite_stq_ps expands TEXA after the sampler. */
int rd__stq_pass(RdDrawPass *dp)
{
    RdPipeKeyInt *k = &dp->key;
    if ((k->fs != RD_FS_SPRITE && k->fs != RD_FS_SPRITE_TEXA) ||
        (k->vs != RD_VS_SPRITE_UI && k->vs != RD_VS_SPRITE_WORLD)) {
        return 0;
    }
    k->vs = k->vs == RD_VS_SPRITE_WORLD ? RD_VS_SPRITE_STQ_WORLD : RD_VS_SPRITE_STQ_UI;
    k->fs = RD_FS_SPRITE_STQ;
    return 1;
}

/* The presentation overlay's state (rd.h rd_overlay_prims):
 * blend with ABE on, no Z test or write (and no depth target), no alpha
 * test, no DATE, FBA and PABE off, COLCLAMP on, all channels written. */
void rd__overlay_state(RdStateBlock *s, uint8_t blend)
{
    rd__reset_state_block(s);
    s->ds.test = rd_test_from_gs(RD_TEST_OFF);
    s->ds.zwrite = RD_ZWRITE_OFF;
    s->ds.abe = 1;
    s->ds.blend = blend;
}

RdPipeKeyInt rd__post_key(RdVsId vs, RdFsId fs, RhiFormat colorFmt)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.gs.program = RD_PROG_POST;
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.gs.colorMask = 0xF;
    k.gs.targetFmt = tfmtOf(colorFmt);
    k.gs.prim = RD_PRIM_TRIANGLES;
    k.vs = (uint8_t)vs;
    k.fs = (uint8_t)fs;
    k.colorFmt = (uint8_t)colorFmt;
    k.depthFmt = RHI_FMT_UNKNOWN;
    return k;
}

RdPipeKeyInt rd__present_depth_key(RhiFormat colorFmt, bool tone)
{
    RdPipeKeyInt k =
        rd__post_key(RD_VS_BLIT, tone ? RD_FS_BLIT_DEPTH_TONE : RD_FS_BLIT_DEPTH, colorFmt);
    k.depthFmt = RHI_FMT_D32F;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_ON;
    return k;
}

/* The entries that call gs_dual_out (their *_nodual twins
 * output c0 alone). */
bool rd__fs_has_no_dual(uint8_t fs)
{
    switch (fs) {
    case RD_FS_SPRITE:
    case RD_FS_SPRITE_TEXA:
    case RD_FS_SPRITE_AA1:
    case RD_FS_SPRITE_STQ:
    case RD_FS_FONT:
    case RD_FS_FONT_SHEET:
    case RD_FS_FONT_SHEET_BAKED:
    case RD_FS_FOG:
    case RD_FS_FOG_BUFFER:
    case RD_FS_FOG_MS:
    case RD_FS_FOG_LOCAL:
    case RD_FS_FOG_CRACK:
    case RD_FS_VU:
    case RD_FS_VU_TEXA:
    case RD_FS_SPRITE_PLANES:
    case RD_FS_SPRITE_TEXA_PLANES:
    case RD_FS_SPRITE_STQ_PLANES:
    case RD_FS_VU_NP:
    case RD_FS_VU_TEXA_NP:
        return true;
    default:
        return false;
    }
}

bool rd__fs_local_read(uint8_t fs)
{
    return fs == RD_FS_FOG_LOCAL || fs == RD_FS_DATE_STENCIL || fs == RD_FS_FX_LOCAL ||
           fs == RD_FS_FX_LOCAL_MBLUR; /* fx_local_mblur_ps (rd_mblur_local.c) */
}

static RdBlendPath keyBlendPath(const RdPipeKeyInt *k)
{
    return k->colorFmt == RHI_FMT_RGBA8_UINT ? RD_BP_NONE : rd__blend_path(k->gs.blend);
}

int rd__expand_no_dual(const RdDrawPass *in, int n, RdDrawPass out[4])
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        RdDrawPass p = in[i];
        /* a destination-read pass (rd_dst_read.c) has no second output to
         * split: the shader blends */
        if (!g_rd.noDual || !rd__fs_has_no_dual(p.key.fs) || p.key.dst != RHI_DST_READ_NONE) {
            out[m++] = p;
            continue;
        }
        p.key.gs.nodual = 1;
        const RdBlendPath bp = keyBlendPath(&p.key);
        if (bp != RD_BP_LERP && bp != RD_BP_DST_FIX) {
            out[m++] = p; /* no second output read: one pass, the *_nodual entry */
            continue;
        }
        const uint8_t mask = p.key.gs.colorMask;
        if ((mask & 7) == 0) {
            /* nothing blended: the stored alpha (if A is written) and Z */
            p.key.gs.blend = RD_BLEND_COUNT;
            p.flags |= ICO_DF_NODUAL_ALPHA_PASS;
            out[m++] = p;
            continue;
        }
        RdDrawPass c = p;
        c.key.gs.colorMask = mask & 7;
        c.flags |= ICO_DF_NODUAL_FACTOR;
        out[m++] = c;
        if (mask & 8) {
            RdDrawPass a = p;
            a.key.gs.blend = RD_BLEND_COUNT;
            a.key.gs.colorMask = 8;
            a.flags |= ICO_DF_NODUAL_ALPHA_PASS;
            if (a.key.gs.zwrite == RD_ZWRITE_ON) {
                a.key.gs.zwrite = RD_ZWRITE_OFF;
                if (a.key.gs.ztst == RD_ZTST_GREATER) {
                    a.key.gs.ztst = RD_ZTST_GEQUAL;
                    rd__log_once(RD_ONCE_NODUAL_GREATER,
                                 "blend: two-pass fallback under Z GREATER with Z write: a "
                                 "fragment at the stored Z writes its alpha");
                }
            }
            out[m++] = a;
        }
    }
    return m;
}

bool rd__no_dual_second(const RdDrawPass *ex, int i)
{
    return i > 0 && (ex[i].flags & ICO_DF_NODUAL_ALPHA_PASS) != 0 &&
           (ex[i - 1].flags & ICO_DF_NODUAL_FACTOR) != 0;
}

static RhiBlendState blendState(RdBlendPath bp, uint8_t mask, uint8_t nodual)
{
    RhiBlendState b;
    memset(&b, 0, sizeof(b));
    b.writeMask = mask;
    b.srcAlpha = RHI_BF_ONE; /* the GS writes As (FBA aside) whatever the equation */
    b.dstAlpha = RHI_BF_ZERO;
    b.alphaOp = RHI_BO_ADD;
    b.colorOp = RHI_BO_ADD;
    b.enable = bp != RD_BP_NONE;
    if (bp == RD_BP_LERP && (nodual & RD_NODUAL_CONSTLERP)) {
        /* the LERP's source term premultiplied by fx_frame_ps ((Cs k) >> 7
         * as the GS floors it), so the blender adds Cd's term alone (an
         * 8-bit blender rounds each product: Cs's own at the constant's 8
         * bits put it 2 levels off, rd_mblur_pass.h).  With
         * RD_NODUAL_ONEPASS and A (the aura's paste, rd_aura_move.h): Cd
         * (1 - c0.a), c0.a = min(As, 128) / 128, the alpha by the constant
         * as rd_onepass's colour pass; else (the motion blur): Cd (1 - FIX
         * / 128), the constant set by rd__mblur_pass_bind */
        b.srcColor = RHI_BF_ONE;
        if ((nodual & RD_NODUAL_ONEPASS) && (mask & 8u)) {
            b.dstColor = RHI_BF_ONE_MINUS_SRC_ALPHA;
            b.srcAlpha = RHI_BF_CONSTANT;
        } else {
            b.dstColor = RHI_BF_ONE_MINUS_CONSTANT;
        }
        return b;
    }
    if (bp == RD_BP_LERP && (nodual & RD_NODUAL_ONEPASS) && (mask & 8u)) {
        /* the one-pass blend's colour pass (rd_onepass.h): c0.a is the
         * factor As/128, stored as (As/128) * the constant's alpha 128/255
         * (rd__op_bind sets the constant at bind) */
        b.srcAlpha = RHI_BF_CONSTANT;
    }
    switch (bp) {
    case RD_BP_LERP:
        /* no dual-source blending: the colour pass's c0.a is the factor */
        b.srcColor = nodual ? RHI_BF_SRC_ALPHA : RHI_BF_SRC1_COLOR;
        b.dstColor = nodual ? RHI_BF_ONE_MINUS_SRC_ALPHA : RHI_BF_ONE_MINUS_SRC1_COLOR;
        break;
    case RD_BP_PREMUL_ADD:
        b.srcColor = RHI_BF_ONE;
        b.dstColor = RHI_BF_ONE;
        break;
    case RD_BP_PREMUL_REVSUB:
        b.srcColor = RHI_BF_ONE;
        b.dstColor = RHI_BF_ONE;
        b.colorOp = RHI_BO_REVERSE_SUBTRACT;
        break;
    case RD_BP_DST_FIX:
        b.srcColor = RHI_BF_ONE;
        b.dstColor = nodual ? RHI_BF_SRC_ALPHA : RHI_BF_SRC1_COLOR;
        break;
    case RD_BP_AD_ADD:
        b.srcColor = RHI_BF_DST_ALPHA;
        b.dstColor = RHI_BF_ONE;
        break;
    case RD_BP_AD_REVSUB:
        b.srcColor = RHI_BF_DST_ALPHA;
        b.dstColor = RHI_BF_ONE;
        b.colorOp = RHI_BO_REVERSE_SUBTRACT;
        break;
    case RD_BP_AD_LERP:
        b.srcColor = RHI_BF_DST_ALPHA;
        b.dstColor = RHI_BF_ONE_MINUS_DST_ALPHA;
        break;
    case RD_BP_CD_KEEP:
        b.srcColor = RHI_BF_ZERO;
        b.dstColor = RHI_BF_ONE;
        break;
    default:
        b.srcColor = RHI_BF_ONE;
        b.dstColor = RHI_BF_ZERO;
        break;
    }
    return b;
}

/* the blend state a key's pipeline is made with (and a dynamic-blend
 * device binds): its blend path, mask and nodual bits */
RhiBlendState rd__key_blend_state(const RdPipeKeyInt *k)
{
    RhiBlendState b = blendState(keyBlendPath(k), k->gs.colorMask, k->gs.nodual);
    rd__sheet_half_blend(k, &b); /* the sheets target's alpha (rd_sheet_half.h) */
    return b;
}

static RhiCompare depthCompare(uint8_t ztst)
{
    switch (ztst) {
    case RD_ZTST_NEVER:
        return RHI_CMP_NEVER;
    case RD_ZTST_GEQUAL:
        return RHI_CMP_GEQUAL;
    case RD_ZTST_GREATER:
        return RHI_CMP_GREATER;
    default:
        return RHI_CMP_ALWAYS;
    }
}

/* The stencil of the shadow count.
 * Volumes: both faces INCR_WRAP or DECR_WRAP where the depth test passes,
 * written through RD_SHADOW_STENCIL_MASK, so the stencil holds n mod 64 as
 * 4 n mod 256 wraps.  Resolve bit k: EQUAL to the reference 1 << k under
 * read mask 1 << k; resolve A: NOTEQUAL 0 under the count's mask (the step
 * 8's: under its five bits, RD_STENCIL_TEST_NONZERO5).  The
 * resolve passes write no stencil.
 * DATE's stencil bit (RD_DATE_STENCIL_BIT, the reference
 * RD_DATE_STENCIL_BIT for every one of them, rd_replay.c): CLEAR replaces
 * the bit with the reference 0 the setup sets (ALWAYS), SET with the
 * reference's 1 where the fragment survives date_stencil_ps (ALWAYS), both
 * through the write mask of the bit alone; TEST1 passes where the bit is 1
 * (EQUAL to the reference under the bit's read mask), TEST0 where it is 0
 * (NOTEQUAL), writing nothing; TEST0_SET is TEST0 replacing the bit with
 * the reference's 1 where the fragment passes, TEST1_CLR is TEST1 zeroing
 * it there (PRIM.AA1 under DATE, rd_replay_aa1.inc aa1DateDraw), through
 * the bit's write mask.  None of them reads or writes bits 0-5, the
 * count's. */
static void shadowStencil(uint8_t mode, RhiDepthStencilState *ds)
{
    RhiStencilFace f = {RHI_CMP_ALWAYS, RHI_SO_KEEP, RHI_SO_KEEP, RHI_SO_KEEP};
    switch (mode) {
    case RD_STENCIL_OFF:
        return;
    case RD_STENCIL_INCR:
    case RD_STENCIL_DECR:
    case RD_STENCIL_INCR_DB: /* the bounds' range is dynamic (rd_volume_bounds.c) */
    case RD_STENCIL_DECR_DB:
        ds->depthBounds = mode == RD_STENCIL_INCR_DB || mode == RD_STENCIL_DECR_DB;
        f.pass = mode == RD_STENCIL_INCR || mode == RD_STENCIL_INCR_DB ? RHI_SO_INCR_WRAP
                                                                       : RHI_SO_DECR_WRAP;
        ds->stencilReadMask = 0xFF;
        ds->stencilWriteMask = RD_SHADOW_STENCIL_MASK;
        break;
    case RD_STENCIL_TEST_NONZERO:
    case RD_STENCIL_TEST_NONZERO5:
        f.compare = RHI_CMP_NOTEQUAL;
        ds->stencilReadMask =
            mode == RD_STENCIL_TEST_NONZERO5 ? RD_SHADOW_STEP8_MASK : RD_SHADOW_STENCIL_MASK;
        ds->stencilWriteMask = 0;
        break;
    case RD_STENCIL_DATE_CLEAR:
    case RD_STENCIL_DATE_SET:
        f.pass = RHI_SO_REPLACE;
        ds->stencilReadMask = 0;
        ds->stencilWriteMask = RD_DATE_STENCIL_BIT;
        break;
    case RD_STENCIL_DATE_TEST0:
    case RD_STENCIL_DATE_TEST1:
    case RD_STENCIL_DATE_TEST0_SET:
    case RD_STENCIL_DATE_TEST1_CLR:
        f.compare = mode == RD_STENCIL_DATE_TEST1 || mode == RD_STENCIL_DATE_TEST1_CLR
                        ? RHI_CMP_EQUAL
                        : RHI_CMP_NOTEQUAL;
        f.pass = mode == RD_STENCIL_DATE_TEST0_SET
                     ? RHI_SO_REPLACE
                     : (mode == RD_STENCIL_DATE_TEST1_CLR ? RHI_SO_ZERO : RHI_SO_KEEP);
        ds->stencilReadMask = RD_DATE_STENCIL_BIT;
        ds->stencilWriteMask = f.pass == RHI_SO_KEEP ? 0 : RD_DATE_STENCIL_BIT;
        break;
    /* the shadow tiles (rd_shadow_tile.c; rd.h RD_STENCIL_DATE_CLEAR2 on):
     * bit 7 marks a dead tile of a composite's area */
    case RD_STENCIL_DATE_CLEAR2:
        f.pass = RHI_SO_REPLACE; /* the reference 0 */
        ds->stencilReadMask = 0;
        ds->stencilWriteMask = RD_DATE_STENCIL_BIT | RD_TILE_STENCIL_BIT;
        break;
    case RD_STENCIL_TILE_MARK:
        f.pass = RHI_SO_REPLACE; /* the reference RD_TILE_STENCIL_BIT */
        ds->stencilReadMask = 0;
        ds->stencilWriteMask = RD_TILE_STENCIL_BIT;
        break;
    case RD_STENCIL_DATE_SET_T:
        f.compare = RHI_CMP_EQUAL; /* (0x40 & 0x80) == (s & 0x80): bit 7 is 0 */
        f.pass = RHI_SO_REPLACE;
        ds->stencilReadMask = RD_TILE_STENCIL_BIT;
        ds->stencilWriteMask = RD_DATE_STENCIL_BIT;
        break;
    case RD_STENCIL_DATE_TEST0_T:
    case RD_STENCIL_DATE_TEST1_T:
        /* under 0xC0 against the reference 0x40: GREATER (0x40 > s) holds
         * for s = 0 alone (bit 6 and bit 7 both 0), EQUAL for s = 0x40
         * alone (bit 6 1, bit 7 0) */
        f.compare = mode == RD_STENCIL_DATE_TEST1_T ? RHI_CMP_EQUAL : RHI_CMP_GREATER;
        ds->stencilReadMask = RD_DATE_STENCIL_BIT | RD_TILE_STENCIL_BIT;
        ds->stencilWriteMask = 0;
        break;
    /* the shadow tiles on the snapshot path (rd_snap_tile.c; rd.h
     * RD_STENCIL_TILE_CLEAR7 on): bit 7 marks a live tile */
    case RD_STENCIL_TILE_CLEAR7:
    case RD_STENCIL_TILE_LIVE7:
        f.pass = RHI_SO_REPLACE; /* the reference 0, or RD_TILE_STENCIL_BIT */
        ds->stencilReadMask = 0;
        ds->stencilWriteMask = RD_TILE_STENCIL_BIT;
        break;
    case RD_STENCIL_TILE_TEST7:
        f.compare = RHI_CMP_EQUAL; /* (0x80 & 0x80) == (s & 0x80): bit 7 is 1 */
        ds->stencilReadMask = RD_TILE_STENCIL_BIT;
        ds->stencilWriteMask = 0;
        break;
    default:
        if (rd__volume_zfail_stencil(mode, ds, &f)) {
            break;
        }
        f.compare = RHI_CMP_EQUAL;
        ds->stencilReadMask = (uint8_t)(1u << ((mode - RD_STENCIL_RESOLVE_BIT0) & 7));
        ds->stencilWriteMask = 0;
        break;
    }
    ds->stencilTest = true;
    ds->front = f;
    ds->back = f;
}

/* k's description into *d; layouts (4 entries) holds the bind group
 * layouts d points at.  false: the key's destination read has no shader or
 * layout here (it is not created) */

/* a record stage's key drawn through its batch build: the pre-pass's
   batches on and the stage's batch build made (the zero-area cull's rule
   stage has its batch build in the record's own set alone, rd_vu_zero.h,
   so the batches decide) */
static bool keyBatched(const RdPipeKeyInt *k)
{
    return g_rd.vuPreBatch && k->vs < RD_VS_COUNT &&
           (g_rd.vsBatch[k->vs].id || rd__vs_is_vu_zero(k->vs));
}

static bool pipelineDesc(const RdPipeKeyInt *k, RhiPipelineDesc *d, RhiBindGroupLayout *layouts)
{
    static const RhiVertexBinding vb = {0, sizeof(IcoSpriteVertex), false};
    static const RhiVertexAttr va[4] = {
        {0, 0, RHI_VTX_U16x2_UINT, offsetof(IcoSpriteVertex, x)},
        {1, 0, RHI_VTX_U32x1, offsetof(IcoSpriteVertex, z)},
        {2, 0, RHI_VTX_U8x4_UINT, offsetof(IcoSpriteVertex, rgba)},
        {3, 0, RHI_VTX_F32x2, offsetof(IcoSpriteVertex, u)},
    };
    /* PRIM.AA1: the same, the coverage and the edge's clip (flat) */
    static const RhiVertexBinding vbAa1 = {0, sizeof(IcoSpriteAa1Vertex), false};
    static const RhiVertexAttr vaAa1[9] = {
        {0, 0, RHI_VTX_U16x2_UINT, offsetof(IcoSpriteVertex, x)},
        {1, 0, RHI_VTX_U32x1, offsetof(IcoSpriteVertex, z)},
        {2, 0, RHI_VTX_U8x4_UINT, offsetof(IcoSpriteVertex, rgba)},
        {3, 0, RHI_VTX_F32x2, offsetof(IcoSpriteVertex, u)},
        {4, 0, RHI_VTX_F32x1, offsetof(IcoSpriteAa1Vertex, cov)},
        {5, 0, RHI_VTX_U16x2_UINT, offsetof(IcoSpriteAa1Vertex, v0x)},
        {6, 0, RHI_VTX_U32x1, offsetof(IcoSpriteAa1Vertex, d1)},
        {7, 0, RHI_VTX_U32x1, offsetof(IcoSpriteAa1Vertex, d2)},
        {8, 0, RHI_VTX_U32x1, offsetof(IcoSpriteAa1Vertex, flags)},
    };
    /* STQ: the same and Q */
    static const RhiVertexBinding vbStq = {0, sizeof(IcoSpriteStqVertex), false};
    static const RhiVertexAttr vaStq[5] = {
        {0, 0, RHI_VTX_U16x2_UINT, offsetof(IcoSpriteVertex, x)},
        {1, 0, RHI_VTX_U32x1, offsetof(IcoSpriteVertex, z)},
        {2, 0, RHI_VTX_U8x4_UINT, offsetof(IcoSpriteVertex, rgba)},
        {3, 0, RHI_VTX_F32x2, offsetof(IcoSpriteVertex, u)},
        {4, 0, RHI_VTX_F32x1, offsetof(IcoSpriteStqVertex, q)},
    };
    /* the triangles' planes (rd_screen_planes.c): the STQ vertex and the planes */
    static const RhiVertexBinding vbPlane = {0, sizeof(IcoSpritePlaneVertex), false};
    static const RhiVertexAttr vaPlane[11] = {
        {0, 0, RHI_VTX_U16x2_UINT, offsetof(IcoSpriteVertex, x)},
        {1, 0, RHI_VTX_U32x1, offsetof(IcoSpriteVertex, z)},
        {2, 0, RHI_VTX_U8x4_UINT, offsetof(IcoSpriteVertex, rgba)},
        {3, 0, RHI_VTX_F32x2, offsetof(IcoSpriteVertex, u)},
        {4, 0, RHI_VTX_F32x1, offsetof(IcoSpriteStqVertex, q)},
        {5, 0, RHI_VTX_F32x4, offsetof(IcoSpritePlaneVertex, c0)},
        {6, 0, RHI_VTX_F32x4, offsetof(IcoSpritePlaneVertex, cx)},
        {7, 0, RHI_VTX_F32x4, offsetof(IcoSpritePlaneVertex, cy)},
        {8, 0, RHI_VTX_F32x4, offsetof(IcoSpritePlaneVertex, s0)},
        {9, 0, RHI_VTX_F32x4, offsetof(IcoSpritePlaneVertex, sx)},
        {10, 0, RHI_VTX_F32x4, offsetof(IcoSpritePlaneVertex, sy)},
    };
    /* the snapshot path's tile quads (rd_snap_tile.c, snap_tile.hlsl): one
     * instance a mask texel, the texel (RGBA8) its input */
    static const RhiVertexBinding vbSnapTile = {0, 4u, true};
    static const RhiVertexAttr vaSnapTile[1] = {{0, 0, RHI_VTX_U8x4_UNORM, 0}};
    if (rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs)) {
        /* the vertex pre-pass and the record stages (rd_replay_vu.c
         * rd__vu_prepass): the entry reads group 1 as the VU programs do;
         * points into the record's three RGBA32_UINT targets through
         * vu_pre_ps, no depth, no blend, the key's colour mask on each
         * target (0xF but for the tick stage's R or G, rd__vu_stage_key) */
        layouts[0] = g_rd.layoutFrame;
        layouts[1] = g_rd.layoutVu;
        layouts[2] = g_rd.layoutTex;
        memset(d, 0, sizeof(*d));
        if (k->colorFmt == RHI_FMT_UNKNOWN && k->fs == RD_FS_VU_PRE_CS) {
            /* the record written by compute dispatches (rd_vu_record.h; the
             * key's fs RD_FS_VU_PRE_CS, rd__vu_pre_key): the compute build,
             * group 0 (FrameCB) and group 1's store layout alone (the
             * compute builds read sets 0 and 1); the tick stage's two keys
             * the same pipeline twice, as under the stores */
            layouts[1] = g_rdRec.layoutVuPre;
            d->compute = rd__vu_record_cs(k->vs, keyBatched(k));
            if (!d->compute.id || !layouts[1].id) {
                return false;
            }
            d->layouts = layouts;
            d->layoutCount = 2;
            d->debugName = "rd vu pre-pass (compute)";
            return true;
        }
        if (k->colorFmt == RHI_FMT_UNKNOWN) {
            /* the record stored by the vertex shaders (rd_vu_record.h; the
             * key's colorFmt UNKNOWN, rd__vu_pre_key): the store build, group
             * 1's store layout, no fragment shader, no rasterization; the
             * tick stage's lane is vu_tri.w (the key's two masks stay two
             * keys, the same pipeline twice).  Where the passes begin on the
             * throwaway target (rd_vu_rec_sink.h rd__vu_rec_sink_wanted: the
             * Intel driver row, the subpass read) it is the pipeline's one
             * target, named with its format and a write mask of 0 so the
             * pipeline matches the pass on both render pass paths; elsewhere
             * no target, as v0.11.2; the key is unchanged */
            layouts[1] = g_rdRec.layoutVuPre;
            d->vertex = rd__vu_record_vs(k->vs, keyBatched(k));
            if (!d->vertex.id || !layouts[1].id) {
                return false;
            }
            d->layouts = layouts;
            d->layoutCount = 3;
            d->topology = RHI_TOPO_POINT_LIST;
            d->cullNone = true;
            if (rd__vu_rec_sink_wanted()) {
                d->colorFormats[0] = RD_VU_REC_SINK_FMT;
                d->blend[0].writeMask = 0;
                d->colorCount = 1;
            } else {
                d->colorCount = 0;
            }
            d->depthFormat = RHI_FMT_UNKNOWN;
            d->noRaster = true;
            d->debugName = "rd vu pre-pass (stores)";
            return true;
        }
        /* the batch build under the pre-pass's batches (g_rd.vuPreBatch,
         * set once a run before any pipeline; rd_replay_vu.c vuPrepassRun) */
        d->vertex = keyBatched(k) ? g_rd.vsBatch[k->vs] : g_rd.vs[k->vs];
        d->fragment = g_rd.fs[RD_FS_VU_PRE];
        if (!d->vertex.id || !d->fragment.id) {
            return false;
        }
        d->layouts = layouts;
        d->layoutCount = 3;
        d->topology = RHI_TOPO_POINT_LIST;
        d->cullNone = true;
        for (uint32_t i = 0; i < ICO_VU_REC_PLANES; i++) {
            d->blend[i].writeMask = (uint8_t)(k->gs.colorMask & 0xFu);
            d->colorFormats[i] = RHI_FMT_RGBA32_UINT;
        }
        d->colorCount = ICO_VU_REC_PLANES;
        d->depthFormat = RHI_FMT_UNKNOWN;
        d->debugName = "rd vu pre-pass";
        return true;
    }
    const int vu = (k->vs >= RD_VS_VU_FIRST && k->vs <= RD_VS_VU_LAST) || rd__vs_is_vu_main(k->vs);
    /* the VU program shaders read the stream, VuCB and
     * VuBoneCB from group 1 next to DrawCB, and have no vertex input */
    /* the exact blend's destination read (rd_dst_read.c): group 3 holds the
     * target, the fragment entry is the _dstrov or _dstatt twin */
    const bool dstStorage = k->dst == RHI_DST_READ_STORAGE;
    const bool dstAttach = k->dst == RHI_DST_READ_ATTACHMENT;
    layouts[0] = g_rd.layoutFrame;
    layouts[1] = vu ? g_rd.layoutVu : g_rd.layoutDraw;
    layouts[2] = k->fs == RD_FS_BLEND_INT ? g_rd.layoutInt
                 : k->fs == RD_FS_SOFT_FOLD || rd__sstr_fs_tex3(k->fs) ||
                         k->fs == RD_FS_MBLUR_AXIS /* rd_mblur_axis.c: t3 its table */
                     ? g_rd.layoutTex3 /* rd_soft_fold.c, its straight-line twins: t1..t3 */
                     : rd__fs_local_read(k->fs) ? g_rd.layoutLocal : g_rd.layoutTex;
    layouts[3] = dstStorage ? g_rd.layoutDstStorage : g_rd.layoutDstAttach;
    memset(d, 0, sizeof(*d));
    /* a program entry's key: the fallback's module (rd__vu_policy_init,
     * the plain variant on a device of the table) */
    d->vertex = k->vs >= RD_VS_VU_PRELIT && k->vs <= RD_VS_VU_PARTICLE && g_rd.vsFallback[k->vs].id
                    ? g_rd.vsFallback[k->vs]
                    : g_rd.vs[k->vs];
    /* the draw merge's build of a mesh or grid program's entry or of
     * vu_main_vs (g_rd.vuMerge, set once a run before any pipeline; its
     * draws bind the run's table, rd_replay_vu.c vuDraw) */
    if (g_rd.vuMerge && g_rd.vsMerge[k->vs].id) {
        d->vertex = g_rd.vsMerge[k->vs];
    }
    if (!d->vertex.id) {
        return false;
    }
    /* no dual-source blending: the *_nodual twin (c0 alone); its
     * discard-free twin with RD_NODUAL_NODISCARD (rd_nodiscard.h: made only
     * once the twins are tried, else no description) */
    d->fragment = k->gs.nodual && g_rd.fsNoDual[k->fs].id ? g_rd.fsNoDual[k->fs] : g_rd.fs[k->fs];
    if (k->gs.nodual & RD_NODUAL_NODISCARD) {
        d->fragment = rd__nd_module(k->fs);
    }
    /* the fast pixel build (rd_fastps.h: RD_NODUAL_FAST, its discard-free
       form with RD_NODUAL_NODISCARD too; made only once it is tried) */
    if (k->gs.nodual & RD_NODUAL_FAST) {
        d->fragment = rd__fps_module((k->gs.nodual & RD_NODUAL_NODISCARD) != 0u);
    }
    if (!d->fragment.id) {
        return false; /* a module this build does not have (rd__gpu_init's fence) */
    }
    if (dstStorage || dstAttach) {
        d->fragment = dstStorage ? g_rd.fsDstRov[k->fs] : g_rd.fsDstAtt[k->fs];
        if (!d->fragment.id || !layouts[3].id) {
            return false;
        }
        d->dstRead = dstStorage ? RHI_DST_READ_STORAGE : RHI_DST_READ_ATTACHMENT;
    }
    d->layouts = layouts;
    d->layoutCount = dstStorage || dstAttach ? 4u : 3u;
    if (k->vs == RD_VS_SPRITE_UI || k->vs == RD_VS_SPRITE_WORLD) {
        d->vertexBindings = &vb;
        d->vertexBindingCount = 1;
        d->vertexAttrs = va;
        d->vertexAttrCount = 4;
    } else if (k->vs == RD_VS_SPRITE_AA1_UI || k->vs == RD_VS_SPRITE_AA1_WORLD) {
        d->vertexBindings = &vbAa1;
        d->vertexBindingCount = 1;
        d->vertexAttrs = vaAa1;
        d->vertexAttrCount = 9;
    } else if (k->vs == RD_VS_SPRITE_STQ_UI || k->vs == RD_VS_SPRITE_STQ_WORLD) {
        d->vertexBindings = &vbStq;
        d->vertexBindingCount = 1;
        d->vertexAttrs = vaStq;
        d->vertexAttrCount = 5;
    } else if (k->vs >= RD_VS_SPRITE_PLANE_UI && k->vs <= RD_VS_SPRITE_STQ_PLANE_WORLD) {
        d->vertexBindings = &vbPlane;
        d->vertexBindingCount = 1;
        d->vertexAttrs = vaPlane;
        d->vertexAttrCount = 11;
    } else if (k->vs == RD_VS_SNAP_TILE_QUAD) {
        d->vertexBindings = &vbSnapTile;
        d->vertexBindingCount = 1;
        d->vertexAttrs = vaSnapTile;
        d->vertexAttrCount = 1;
    }
    d->topology = k->gs.prim == RD_PRIM_LINES ? RHI_TOPO_LINE_LIST : RHI_TOPO_TRIANGLE_LIST;
    d->cullNone = true;
    d->blend[0] = rd__key_blend_state(k);
    if (k->depthFmt != RHI_FMT_UNKNOWN) {
        d->depthStencil.depthTest = true;
        d->depthStencil.depthWrite = k->gs.zwrite == RD_ZWRITE_ON;
        d->depthStencil.depthCompare = depthCompare(k->gs.ztst);
        shadowStencil(k->gs.stencil, &d->depthStencil); /* the shadow count */
    }
    d->colorFormats[0] = (RhiFormat)k->colorFmt;
    /* no colour format: a depth-only pass (the MSAA depth resolve); the
     * storage destination read writes the target itself, in a pass without
     * a colour attachment */
    d->colorCount = k->colorFmt != RHI_FMT_UNKNOWN && !dstStorage ? 1u : 0u;
    d->depthFormat = (RhiFormat)k->depthFmt;
    d->debugName = "rd";
    d->samples = k->gs.msaa; /* 0: single-sampled */
    /* the groups the key leaves to the draw (its static values above are
     * the normalised ones; rd__set_pipeline sets the draw's) */
    d->dynamic = rd__key_dynamic_bits(k);
    return true;
}

static RhiPipeline createPipeline(const RdPipeKeyInt *k)
{
    RhiPipelineDesc d;
    RhiBindGroupLayout layouts[4];
    if (!pipelineDesc(k, &d, layouts)) {
        return (RhiPipeline){0};
    }
    return rhi_create_pipeline(&d);
}

/* An open-addressed index over s_cache (slot + 1, 0 = empty),
 * so a draw's lookup is a hash and a compare, not a walk of every pipeline */
#define RD_PIPE_HASH (4 * RD_PIPELINE_CACHE_MAX)

static uint16_t s_hash[RD_PIPE_HASH];
_Static_assert(RD_PIPELINE_CACHE_MAX < 65535, "s_hash holds a cache slot + 1 in 16 bits");

/* the key's bytes (every field a uint8_t: no padding), 8 at a time
 * (rd_hash.c); the slot only: a hit is keyEqual's */
static uint32_t keyHash(const RdPipeKeyInt *k)
{
    return rd__hash_words(k, sizeof(*k), 0u);
}

static RdActivityFn s_activityFn;
/* the batch's note while its pipelines are compiled ("" outside): a
 * creation of the progress screen's own in the middle of it puts it back
 * after its own note, so a crash on a worker thread names the batch */
static char s_batchNote
    [768]; /* a 96-byte range, 320 of modules and the compiler's 96 fit (gcc 14's -Wformat-truncation at -O2 counts them); ico_diag_set_activity keeps its own bound */

/* the activity note is an in-flight key's (noteKey), not another's: a note
 * of another kind (activityCreating, activityDone) clears it, so the next
 * wait writes the key's again */
static bool s_inflightNoted;

void rd_set_activity_fn(RdActivityFn fn)
{
    s_activityFn = fn;
}

/* rd_set_batch_fn: a VU batch's compile times as it completes (issue 107) */
static RdActivityFn s_batchFn;

void rd_set_batch_fn(RdActivityFn fn)
{
    s_batchFn = fn;
}

/* rd_set_memory_fn: the process's memory for the batches' lines (issues
 * 93 and 107) */
static RdMemoryFn s_memoryFn;

void rd_set_memory_fn(RdMemoryFn fn)
{
    s_memoryFn = fn;
}

/* rd_set_memory_clause_fn: the system's memory on a start-up batch's line
   (issue 215) */
static RdMemoryClauseFn s_memClauseFn;

void rd_set_memory_clause_fn(RdMemoryClauseFn fn)
{
    s_memClauseFn = fn;
}

/* rd_set_low_memory_fn: the system's low-memory signal stops the start-up
 * set between two batches (issue 128) */
static RdLowMemoryFn s_lowMemoryFn;

void rd_set_low_memory_fn(RdLowMemoryFn fn)
{
    s_lowMemoryFn = fn;
}

/* rd_set_set_size_fn (issue 215): the start-up set sized by the device's own
   memory fall, asked in createKeys while rd_precreate_pipelines makes the
   start-up set (s_sizeOn; not a display change's keys, nor a replay's) */
static RdSetSizeFn s_setSizeFn;
static bool s_sizeOn;
/* a family was left to first use by it this run: the ledger's second count
   (the pipelines made on first use since) */
static bool s_sizeStopped;

void rd_set_set_size_fn(RdSetSizeFn fn)
{
    s_setSizeFn = fn;
}

/* the pipelines made on first use after the set (rd__get_pipeline), for the
   window's 10 s line: the block's count and longest (taken), the run's */
static uint32_t s_fuBlock, s_fuRun, s_fuLongUs;

void rd_pipelines_first_use_take(uint32_t *block, float *longestMs, uint32_t *run)
{
    *block = __atomic_exchange_n(&s_fuBlock, 0u, __ATOMIC_RELAXED);
    *longestMs = (float)__atomic_exchange_n(&s_fuLongUs, 0u, __ATOMIC_RELAXED) / 1000.0f;
    *run = __atomic_load_n(&s_fuRun, __ATOMIC_RELAXED);
}

/* How the start-up set is made (rd.h RdPipelineSetPolicy; createKeys):
 * zero fields are the defaults (RD_PIPE_BATCH keys a batch, the backend's
 * threads, no memory bound, the cache written as cacheKeptPerBatch says).
 * The careful values (rd_pipeline_policy_careful) are what the window
 * passes on a device of the table's careful column
 * (RhiLimits.carefulPipelines; docs/port/PIPELINES.md "The start-up set"):
 * batches of 8 on one worker thread, the cache written after each, the
 * set stopped once the process grew 128 MB past its size at the set's
 * start or a batch took over RD_SET_SLOW_BATCH_MS. */
static RdPipelineSetPolicy s_setPolicy;

void rd_set_pipeline_policy(const RdPipelineSetPolicy *p)
{
    if (p) {
        s_setPolicy = *p;
    } else {
        memset(&s_setPolicy, 0, sizeof(s_setPolicy));
    }
}

const RdPipelineSetPolicy *rd_pipeline_policy(void)
{
    return &s_setPolicy;
}

const RdPipelineSetPolicy *rd_pipeline_policy_careful(void)
{
    static const RdPipelineSetPolicy careful = {8u, 1u, 128u, true};
    return &careful;
}

/* rd_set_pipeline_resume (issue 123): the next start-up set from at, its
 * batches capped (s_setBatchCap while rd_precreate_pipelines runs; 0 none);
 * rd_pipeline_set_stop: where the last set stopped */
static struct {
    bool armed, skipBefore;
    uint32_t at, batch;
} s_resume;

static uint32_t s_setBatchCap;
/* the batch the last createKeys of the start-up set made its keys in */
static uint32_t s_setBatchUsed;
static RdPipelineSetStop s_setStop;
static bool s_setStopped;

void rd_set_pipeline_resume(uint32_t at, uint32_t batch, bool skipBefore)
{
    s_resume.armed = true;
    s_resume.at = at;
    s_resume.batch = batch;
    s_resume.skipBefore = skipBefore;
}

bool rd_pipeline_set_stop(RdPipelineSetStop *out)
{
    if (!s_setStopped) {
        memset(out, 0, sizeof(*out));
        return false;
    }
    *out = s_setStop;
    return true;
}

/* Whether the pipeline cache is measured for the batches' lines and written
 * between the start-up set's batches (issues 93 and 107): on a phone or a
 * tablet (Android, iOS) always, so a set the system ends keeps what it
 * compiled and its lines show the cache's growth; on a desktop only on the
 * lazy path, on a device of the table (RhiLimits.carefulPipelines) and
 * under a policy with cacheEachBatch, never in a desktop's usual start-up
 * set.  Each measure is vkGetPipelineCacheData over the
 * whole cache (21 MB on an RTX 3090) and each write compares or writes it
 * all: with them after every batch a warm start on that card took 16.7 s
 * and 31.2 s against 1.9 s without, every pipeline a cache hit. */
static bool cacheKeptPerBatch(void)
{
#if defined(__ANDROID__) || defined(ICO_IOS)
    return true;
#else
    const RhiLimits *lim = rhi_limits();
    return rd__pipelines_lazy_on() || s_setPolicy.cacheEachBatch ||
           (lim != NULL && lim->carefulPipelines != NULL);
#endif
}

/* "memory 185 MB (most 194 MB), pipeline cache 3104 KB": the process's
 * resident memory and its peak (rd_set_memory_fn) and the pipeline cache's
 * data (rhi_pipeline_cache_size; "pipeline cache not measured" where
 * cacheKeptPerBatch says no), for a batch's line: a set that the system
 * ends shows whether the memory grew with it, batch by batch */
static void memoryText(char *out, size_t size)
{
    long rss = -1, peak = -1;
    char mem[64] = "memory unknown";
    if (s_memoryFn != NULL && s_memoryFn(&rss, &peak) == 0 && rss >= 0) {
        snprintf(mem, sizeof(mem), "memory %ld MB (most %ld MB)", rss / 1024,
                 (peak >= 0 ? peak : rss) / 1024);
    }
    if (!cacheKeptPerBatch()) {
        snprintf(out, size, "%s, pipeline cache not measured", mem);
        return;
    }
    snprintf(out, size, "%s, pipeline cache %llu KB", mem,
             (unsigned long long)((rhi_pipeline_cache_size() + 1023u) / 1024u));
}

/* the device's compiler as its driver names it ("E031.41.03.47"; "" none),
 * for the VU batches' notes and lines (rd__vu_policy_init) */
static char s_compiler[64];

/* a key's words, for the notes and the log */
static void keyWords(const RdPipeKeyInt *k, char *out, size_t size);

void rd__pipe_key_text(const RdPipeKeyInt *k, char *out, size_t size)
{
    keyWords(k, out, size);
}

/* a key with a VU vertex shader: a program entry, the old triangle stage,
 * the record path's two drawing shaders, the pre-pass's and the stages'
 * point entries */
static bool keyIsVu(const RdPipeKeyInt *k)
{
    return (k->vs >= RD_VS_VU_FIRST && k->vs <= RD_VS_VU_LAST) || rd__vs_is_vu_main(k->vs) ||
           rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs);
}

/* the key's fields; a point key (the pre-pass's, a record stage's) " pre"
 * (startup_retry.h startup_retry_note_has_vu_pre reads it) */
static void keyWords(const RdPipeKeyInt *k, char *out, size_t size)
{
    snprintf(out, size, "program %u blend %u vs %u fs %u fmt %u/%u msaa %u dst %u%s", k->gs.program,
             k->gs.blend, k->vs, k->fs, k->colorFmt, k->depthFmt, k->gs.msaa, (unsigned)k->dst,
             rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs)
                 ? " pre"
                 : "");
}

/* whether a program entry's key draws through the plain variant (the
 * fallback on a device of the table, rd__vu_policy_init) */
static bool keyPlain(const RdPipeKeyInt *k)
{
    return g_rd.vuFallbackPlain && k->vs >= RD_VS_VU_PRELIT && k->vs <= RD_VS_VU_GRID_SPEC &&
           g_rd.vsPlain[k->vs].id;
}

/* the modules a key's pipeline is made of, as pipelineDesc picks them: the
 * vertex shader (a program entry's plain variant where the fallback takes
 * it) and the fragment shader (its _dstrov, _dstatt or _nodual twin) */
static void keyVsName(const RdPipeKeyInt *k, char *out, size_t size)
{
    const char *v = rd__vs_name(k->vs);
    const size_t n = strlen(v);
    const bool batched = keyBatched(k);
    if ((rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs)) &&
        k->fs == RD_FS_VU_PRE_CS && n > 7) {
        /* the record's compute build (pipelineDesc): vu_X_compute_pre_cs
         * or vu_X_batch_compute_pre_cs (rd_vu_record.c), so a crash's note
         * names it (startup_retry.h startup_retry_note_has_vu_store: the
         * restart takes the render targets' record) */
        snprintf(out, size, "%.*s%s_compute_pre_cs", (int)(n - 7), v, batched ? "_batch" : "");
    } else if ((rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs)) &&
               k->colorFmt == RHI_FMT_UNKNOWN && n > 7 && rd__vu_record_vs(k->vs, batched).id) {
        /* the record stored by the vertex shaders (pipelineDesc): the store
         * build it draws through, vu_X_store_pre_vs or
         * vu_X_batch_store_pre_vs (rd_vu_record.c), so a crash's note names
         * it (startup_retry.h startup_retry_note_has_vu_store: the restart
         * takes the render targets' record before giving up the pre-pass) */
        snprintf(out, size, "%.*s%s_store_pre_vs", (int)(n - 7), v, batched ? "_batch" : "");
    } else if (g_rd.vuMerge && g_rd.vsMerge[k->vs].id) {
        rd__vu_merge_name(k->vs, keyPlain(k), out, size); /* the draw merge's build */
    } else if (keyPlain(k) && g_rd.vuBonesRing && k->vs >= RD_VS_VU_SKIN &&
               k->vs <= RD_VS_VU_SKIN_DEBUG) {
        rd__vu_bones_ring_name(k->vs, out, size); /* the ring build (vu_bones = ring) */
    } else if (keyPlain(k) && n > 3) {
        snprintf(out, size, "%.*s_plain_vs", (int)(n - 3), v);
    } else {
        snprintf(out, size, "%s", v);
    }
}

static void keyFsName(const RdPipeKeyInt *k, char *out, size_t size)
{
    /* the entries past the name table's count name themselves (rd_paste_spec.c) */
    const char *f = k->fs == RD_FS_FX_PASTE        ? RD_PASTE_SPEC_NAME
                    : k->fs == RD_FS_SPRITE_COMP   ? RD_COMP_SPEC_NAME
                    : k->fs == RD_FS_FX_REDUCE     ? RD_REDUCE_SPEC_NAME
                    : k->fs == RD_FS_SPRITE_REDUCE ? RD_REDUCE_HW_NAME
                    : k->fs == RD_FS_FX_MBLUR      ? RD_MBLUR_SPEC_NAME
                    : k->fs == RD_FS_FX_CONST      ? RD_CONST_SPEC_NAME
                    : k->fs == RD_FS_FOG_CRACK     ? RD_FOG_FILL_NAME
                    : k->fs == RD_FS_SOFT_FOLD     ? RD_SOFT_FOLD_NAME
                                                   : rd__fs_name(k->fs);
    if (k->fs == RD_FS_FX_LOCAL_MBLUR) {
        f = RD_MBLUR_LOCAL_NAME; /* rd_mblur_local.c */
    }
    if (k->fs == RD_FS_SPRITE_FLAT) {
        f = RD_FLAT_HW_NAME; /* rd_flat_hw.c */
    }
    if (k->fs == RD_FS_FX_MASK) {
        f = RD_MASK_SPEC_NAME; /* rd_mask_spec.c */
    }
    if (k->fs == RD_FS_SPRITE_A1X) {
        f = RD_A1X_HW_NAME; /* rd_a1x_hw.c */
    }
    if (k->fs == RD_FS_FX_PLAIN) {
        f = RD_FX_PLAIN_NAME; /* rd_fx_plain.c */
    }
    if (k->fs == RD_FS_FX_BLEND) {
        f = RD_FX_BLEND_NAME; /* rd_fx_blend.c */
    }
    if (k->fs == RD_FS_SPRITE_COMP_DATE) {
        f = RD_COMP_SPEC_NAME_DATE; /* rd_comp_spec.c: the DATE form */
    }
    if (k->fs == RD_FS_SNAP_TILE_COMP) {
        f = RD_SNAP_TILE_COMP_NAME; /* rd_snap_tile.c: the composite's early twin */
    }
    if (rd__aura_alpha_fs_name(k->fs)) {
        f = rd__aura_alpha_fs_name(k->fs); /* rd_aura_alpha.c */
    }
    if (rd__aura_lerp_fs_name(k->fs)) {
        f = rd__aura_lerp_fs_name(k->fs); /* rd_aura_lerp.c (the bench's probe too) */
    }
    if (k->fs == RD_FS_FX_BOX) {
        f = RD_FX_BOX_NAME; /* rd_fx_box.c */
    }
    if (k->fs == RD_FS_FX_MBLUR_FORMS) {
        f = RD_MBLUR_FORMS_NAME; /* rd_mblur_forms.c */
    }
    if (k->fs == RD_FS_FX_MBLUR_GATHER) {
        f = RD_MBLUR_GATHER_NAME; /* rd_mblur_gather.c */
    }
    if (rd__vl_key_is_lean(k->fs)) {
        f = rd_vl_entry_name(k->fs - RD_FS_VU_LEAN_ND); /* rd_vu_lean.c */
    }
    if (rd__a1x_form_name(k->fs)) {
        f = rd__a1x_form_name(k->fs); /* rd_a1x_form.c: one entry a form */
    }
    if (rd__mblur_forms_fs_name(k->fs)) {
        f = rd__mblur_forms_fs_name(k->fs); /* rd_mblur_forms.c: one entry a form */
    }
    if (rd__fx_straight_fs_name(k->fs)) {
        f = rd__fx_straight_fs_name(k->fs); /* rd_fx_straight.c */
    }
    if (rd__crack_straight_fs_name(k->fs)) {
        f = rd__crack_straight_fs_name(k->fs); /* rd_crack_straight.c */
    }
    if (k->fs == RD_FS_FOG_STRAIGHT) {
        f = RD_FOG_STRAIGHT_NAME; /* rd_fog_straight.c */
    }
    if (k->fs == RD_FS_FOG_ZTEST) {
        f = RD_FOG_ZTEST_NAME; /* rd_fog_ztest.c */
    }
    if (rd__sstr_fs_name(k->fs)) {
        f = rd__sstr_fs_name(k->fs); /* rd_sprite_straight.c */
    }
    if (rd__glow_straight_fs_name(k->fs)) {
        f = rd__glow_straight_fs_name(k->fs); /* rd_glow_straight.c */
    }
    if (rd__aa0_rows_fs_name(k->fs)) {
        f = rd__aa0_rows_fs_name(k->fs); /* rd_aa0_rows.c */
    }
    if (rd__adreno_fs_name(k->fs)) {
        f = rd__adreno_fs_name(k->fs); /* rd_adreno_rows.c: the bench's probe draws */
    }
    if (rd__reduce_rows_fs_name(k->fs)) {
        f = rd__reduce_rows_fs_name(k->fs); /* rd_reduce_rows.c: the bench's rows */
    }
    if (rd__aura_rows_fs_name(k->fs)) {
        f = rd__aura_rows_fs_name(k->fs); /* rd_aura_rows.c */
    }
    if (rd__vpm_fs_name(k->fs)) {
        f = rd__vpm_fs_name(k->fs); /* rd_vu_pm.c */
    }
    if (rd__vez_fs_name(k->fs)) {
        f = rd__vez_fs_name(k->fs); /* rd_vu_early.c */
    }
    if (rd__mlean_fs_name(k->fs)) {
        f = rd__mlean_fs_name(k->fs); /* rd_menu_lean.c */
    }
    if (rd__count_straight_fs_name(k->fs)) {
        f = rd__count_straight_fs_name(k->fs); /* rd_count_straight.c */
    }
    if (rd__post_lean_fs_name(k->fs)) {
        f = rd__post_lean_fs_name(k->fs); /* rd_post_lean.c */
    }
    if (rd__l0p_fs_name(k->fs)) {
        f = rd__l0p_fs_name(k->fs); /* rd_l0_price.c */
    }
    if (rd__mblur_axis_fs_name(k->fs)) {
        f = rd__mblur_axis_fs_name(k->fs); /* rd_mblur_axis.c */
    }
    if (k->dst == RHI_DST_READ_STORAGE) {
        snprintf(out, size, "%s_dstrov", f);
    } else if (k->dst == RHI_DST_READ_ATTACHMENT) {
        snprintf(out, size, "%s_dstatt", f);
    } else if (k->gs.nodual & RD_NODUAL_FAST) {
        snprintf(out, size, "%s",
                 (k->gs.nodual & RD_NODUAL_NODISCARD) ? RD_FPS_MODULE_NAME_ND
                                                      : RD_FPS_MODULE_NAME); /* rd_fastps.h */
    } else if ((k->gs.nodual & RD_NODUAL_NODISCARD) && rd_nd_module_name(k->fs)) {
        snprintf(out, size, "%s", rd_nd_module_name(k->fs)); /* rd_nodiscard.h */
    } else if (k->gs.nodual && k->fs < RD_FS_SLOTS && g_rd.fsNoDual[k->fs].id) {
        /* sprite_comp_ps_nodual among them (rd_comp_spec.c: fsNoDual holds the
           slots past the name table's count) */
        snprintf(out, size, "%s_nodual", f);
    } else {
        snprintf(out, size, "%s", f);
    }
}

void rd__key_fs_name(const RdPipeKeyInt *k, char *out, size_t size)
{
    keyFsName(k, out, size);
}

/* "vu_lit_plain_vs 23305 words + vu_ps 9876 words": the key's modules and
 * their sizes (rd__shader_words) */
static void keyModules(const RdPipeKeyInt *k, char *out, size_t size)
{
    char v[64], f[64];
    keyVsName(k, v, sizeof(v));
    keyFsName(k, f, sizeof(f));
    snprintf(out, size, "%s %u words + %s %u words", v, rd__shader_words(v), f,
             rd__shader_words(f));
}

/* the batch's vertex shaders, each once in the batch's order with its size,
 * and its largest fragment shader: "vertex vu_prelit_plain_vs 22392 words,
 * vu_lit_plain_vs 23305 words; largest fragment vu_ps 9876 words" (at most
 * four vertex shaders named, then "and N more") */
static void batchModules(const RdPipeKeyInt *keys, uint32_t n, char *out, size_t size)
{
    char names[4][64];
    uint32_t named = 0, more = 0, fsWords = 0;
    char fsBig[64] = "";
    size_t at = 0;
    out[0] = '\0';
    for (uint32_t i = 0; i < n; i++) {
        char v[64], f[64];
        keyVsName(&keys[i], v, sizeof(v));
        keyFsName(&keys[i], f, sizeof(f));
        const uint32_t fw = rd__shader_words(f);
        if (fw > fsWords) {
            fsWords = fw;
            memcpy(fsBig, f, sizeof(fsBig));
        }
        bool seen = false;
        for (uint32_t j = 0; j < named && !seen; j++) {
            seen = strcmp(names[j], v) == 0;
        }
        if (seen) {
            continue;
        }
        if (named < 4) {
            memcpy(names[named++], v, sizeof(v));
        } else {
            /* counted once each: the keys come grouped by vertex shader */
            if (i == 0 || keys[i].vs != keys[i - 1].vs) {
                more++;
            }
        }
    }
    for (uint32_t j = 0; j < named && at < size; j++) {
        const int w =
            snprintf(out + at, size - at, "%s%s %u words (%u instructions)", j ? ", " : "vertex ",
                     names[j], rd__shader_words(names[j]), rd__shader_instructions(names[j]));
        at = w > 0 ? at + (size_t)w : at;
    }
    if (more && at < size) {
        const int w = snprintf(out + at, size - at, " and %u more", more);
        at = w > 0 ? at + (size_t)w : at;
    }
    if (at < size) {
        snprintf(out + at, size - at, "; largest fragment %s %u words", fsBig[0] ? fsBig : "none",
                 fsWords);
    }
}

/* the note before a creation: the key's words */
static void activityCreating(const RdPipeKeyInt *k)
{
    char note[320];
    char words[96], mods[160];
    if (s_activityFn == NULL) {
        return;
    }
    keyWords(k, words, sizeof(words));
    keyModules(k, mods, sizeof(mods));
    snprintf(note, sizeof(note), "creating pipeline %s (%s)", words, mods);
    s_activityFn(note);
    s_inflightNoted = false;
}

/* the note after a creation: back to the batch's, or none */
static void activityDone(void)
{
    if (s_activityFn == NULL) {
        return;
    }
    s_activityFn(s_batchNote[0] != '\0' ? s_batchNote : NULL);
    s_inflightNoted = false;
}

void rd__pipeline_note_begin(const char *what)
{
    char note[160];
    if (s_activityFn == NULL) {
        return;
    }
    snprintf(note, sizeof(note), "creating pipeline %s", what != NULL ? what : "");
    s_activityFn(note);
}

void rd__pipeline_note_end(void)
{
    activityDone();
}

void rd__activity_note(const char *note)
{
    if (s_activityFn != NULL) {
        s_activityFn(note);
    }
}

/* The key a draw is created with: the MSAA epoch (a pipeline fetched for a
 * multisampled pass draws with its sample count; single-sampled passes keep
 * msaa 0: the same keys as without anti-aliasing) and, without dual-source
 * blending, a gs_dual_out entry as its *_nodual twin (the planned passes
 * come through rd__expand_no_dual, the single keys, the shadow count's
 * volumes, are turned here).  k itself, or tmp holding the turned key. */
static const RdPipeKeyInt *drawKeyTurned(const RdPipeKeyInt *k, RdPipeKeyInt *tmp)
{
    if (g_rd.passSamples > 1 && k->gs.msaa != g_rd.passSamples) {
        *tmp = *k;
        tmp->gs.msaa = g_rd.passSamples;
        k = tmp;
    }
    if (g_rd.noDual && !k->gs.nodual && rd__fs_has_no_dual(k->fs) && k->dst == RHI_DST_READ_NONE) {
        const RdBlendPath bp = keyBlendPath(k);
        if (bp == RD_BP_LERP || bp == RD_BP_DST_FIX) {
            rd__log_once(RD_ONCE_NODUAL_KEY,
                         "blend: a blended key (program %u blend %u fs %u) was not split into "
                         "the two-pass fallback; its alpha is the factor",
                         k->gs.program, k->gs.blend, k->fs);
        }
        if (k != tmp) {
            *tmp = *k;
        }
        tmp->gs.nodual = 1;
        k = tmp;
    }
    return k;
}

uint32_t rd__key_dynamic_bits(const RdPipeKeyInt *k)
{
    if (rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs)) {
        return 0; /* three targets, no depth: every state static */
    }
    uint32_t bits = 0;
    if (g_rd.dynDepth && k->depthFmt != RHI_FMT_UNKNOWN &&
        (k->gs.stencil == RD_STENCIL_OFF || rd__date_draw_stencil(k->gs.stencil))) {
        /* the shadow count's stencil keys and DATE's two setup keys stay
         * static; a DATE draw's own key (the stencil test of the bit, the
         * draw's depth state) takes the dynamic depth like any other draw */
        bits |= RHI_DYN_DEPTH;
    }
    if (g_rd.dynBlend && k->colorFmt != RHI_FMT_UNKNOWN && k->dst == RHI_DST_READ_NONE) {
        /* one colour target and no destination read (a storage pass has no
         * colour target; the attachment read blends in its shader, blending
         * off in its key already, and keeps its rasterization-order
         * pipeline static) */
        bits |= RHI_DYN_BLEND;
    }
    return bits;
}

void rd__key_dynamic_normalise(RdPipeKeyInt *k)
{
    const uint32_t bits = rd__key_dynamic_bits(k);
    if (bits & RHI_DYN_DEPTH) {
        k->gs.ztst = RD_ZTST_ALWAYS;
        k->gs.zwrite = RD_ZWRITE_OFF;
    }
    if (bits & RHI_DYN_BLEND) {
        k->gs.blend = RD_BLEND_COUNT;
        k->gs.colorMask = 0xF;
        /* the one-pass blend's colour pass (rd_onepass.h) draws with the
         * colour pass's module; its blend state is the bind's: one pipeline */
        k->gs.nodual = (uint8_t)(k->gs.nodual & ~(RD_NODUAL_ONEPASS | RD_NODUAL_CONSTLERP));
    }
}

/* drawKeyTurned's key with the dynamic state's fields normalised away
 * (rd__key_dynamic_normalise) and, under GS state as shader data, the
 * attachment read's mask (rd__uber_normalise): the key the cache holds.  k
 * itself, or tmp. */
static const RdPipeKeyInt *drawKey(const RdPipeKeyInt *k, RdPipeKeyInt *tmp)
{
    k = drawKeyTurned(k, tmp);
    if (rd__key_dynamic_bits(k) != 0u || rd__uber_normal(k)) {
        if (k != tmp) {
            *tmp = *k;
        }
        rd__key_dynamic_normalise(tmp);
        rd__uber_normalise(tmp);
        k = tmp;
    }
    return k;
}

/* rd_vu_skin_check.h: the description rd__get_pipeline would make for k
 * (drawKey's key: the pass's sample count, the dynamic state and the
 * attachment read's mask normalised), for a pipeline made beside the
 * cache (the skin check's box draw, compiled in the background) */
bool rd__pipeline_desc(const RdPipeKeyInt *k, RhiPipelineDesc *d, RhiBindGroupLayout layouts[4])
{
    RdPipeKeyInt tmp;
    return pipelineDesc(drawKey(k, &tmp), d, layouts);
}

void rd__pipeline_key_norm(const RdPipeKeyInt *k, RdPipeKeyInt *out)
{
    RdPipeKeyInt tmp;
    *out = *drawKey(k, &tmp);
}

/* k's slot in s_hash: its entry's (*found) or the empty slot the probe
 * ended on */
static uint32_t probeKey(const RdPipeKeyInt *k, bool *found)
{
    uint32_t at = keyHash(k) % RD_PIPE_HASH;
    for (; s_hash[at] != 0; at = (at + 1) % RD_PIPE_HASH) {
        if (keyEqual(&s_cache[s_hash[at] - 1].key, k)) {
            *found = true;
            return at;
        }
    }
    *found = false;
    return at;
}

/* k is a failed entry (O(1): the hash look-up) */
static bool keyFailed(const RdPipeKeyInt *k)
{
    bool found;
    const uint32_t at = probeKey(k, &found);
    return found && s_cache[s_hash[at] - 1].pipe.id == 0;
}

/* no assert: NDEBUG is never defined (CMakeLists.txt), so an assert here
 * would abort a release build; the tests hold the reachable set under
 * RD_PIPELINE_REACHABLE_MAX instead */
static bool cacheFull(const RdPipeKeyInt *k)
{
    if (s_used < RD_PIPELINE_CACHE_MAX) {
        return false;
    }
    if (!s_fullLogged) {
        s_fullLogged = true;
        rd__log("pipeline cache full (%d keys): new keys are not drawn (program %u blend %u "
                "vs %u fs %u)",
                RD_PIPELINE_CACHE_MAX, k->gs.program, k->gs.blend, k->vs, k->fs);
    }
    return true;
}

/* The RHI's pipeline counts around a creation (RhiStats
 * pipelinePoolFull, pipelineFailures, pipelineLastError); zero without a
 * device */
static void rhiPipeCounts(RhiStats *st)
{
    memset(st, 0, sizeof(*st));
    if (g_rd.hasDevice) {
        rhi_get_stats(st);
    }
}

/* the name of a VkResult a pipeline's creation can return, " (NAME)", or
 * "" (the renderer has no Vulkan header: the values from vulkan_core.h) */
static const char *vkResultName(int64_t r)
{
    switch (r) {
    case -1:
        return " (VK_ERROR_OUT_OF_HOST_MEMORY)";
    case -2:
        return " (VK_ERROR_OUT_OF_DEVICE_MEMORY)";
    case -3:
        return " (VK_ERROR_INITIALIZATION_FAILED)";
    case -4:
        return " (VK_ERROR_DEVICE_LOST)";
    case -13:
        return " (VK_ERROR_UNKNOWN)";
    case -1000012000:
        return " (VK_ERROR_INVALID_SHADER_NV)";
    case 1000297000:
        return " (VK_PIPELINE_COMPILE_REQUIRED)";
    default:
        return "";
    }
}

/* why the creations between a and b failed: the pool full, the driver's
 * error, a description the RHI refused, or none of the RHI's (the
 * renderer's description was not made: a module not loaded) */
static void failReason(const RhiStats *a, const RhiStats *b, char *out, size_t size)
{
    const uint64_t full = b->pipelinePoolFull - a->pipelinePoolFull;
    const uint64_t other = b->pipelineFailures - a->pipelineFailures;
    char drv[96];
    const RhiBackendKind kind = rhi_backend();
    if (b->pipelineLastError != 0 && (kind == RHI_BACKEND_D3D12 || kind == RHI_BACKEND_D3D11)) {
        snprintf(drv, sizeof(drv), "the driver's error HRESULT 0x%08X",
                 (unsigned)(uint32_t)b->pipelineLastError);
    } else if (b->pipelineLastError != 0 && rhi_backend_is_gl(kind)) {
        /* gl_pipeline.c: the glGetError after the program pipeline and VAO */
        snprintf(drv, sizeof(drv), "the driver's error GL error 0x%04X",
                 (unsigned)(uint32_t)b->pipelineLastError);
    } else if (b->pipelineLastError != 0) {
        snprintf(drv, sizeof(drv), "the driver's error VkResult %lld%s",
                 (long long)b->pipelineLastError, vkResultName(b->pipelineLastError));
    } else {
        snprintf(drv, sizeof(drv), "the RHI refused its description (its line above)");
    }
    if (full != 0 && other == 0) {
        snprintf(out, size, "the RHI's pipeline pool is full (%llu of %llu alive)",
                 (unsigned long long)b->pipelinesLive, (unsigned long long)b->pipelinePoolSize);
    } else if (full == 0 && other != 0) {
        snprintf(out, size, "%s", drv);
    } else if (full != 0) {
        snprintf(out, size, "the batch met a full pipeline pool (%llu times) and %s",
                 (unsigned long long)full, drv);
    } else {
        snprintf(out, size, "its description was not made (a shader module not loaded)");
    }
}

/* where a creation ran: the replay's list, the vertex pre-pass, the
 * present or a check */
static void useWhere(char *out, size_t size)
{
    const int list = rd__replay_list();
    if (list >= 0) {
        snprintf(out, size, "list %d", list);
    } else if (rd__vu_prepass_running()) {
        snprintf(out, size, "the vertex pre-pass (before list 0)");
    } else {
        snprintf(out, size, "no draw list (the present, a check)");
    }
}

/* a creation's result into the cache (at: the empty slot probeKey gave),
 * or into the failed keys: the line names the key, when it was asked for
 * (when: "in the start-up set", "on first use in list 3") and why it
 * failed (failReason), the first 8 then every 100th */
/* ICO_RD_FAKE_MERGE_FAIL=1: the first pipeline made with a draw merge's
 * build is destroyed and kept as failed, as a build the driver refused
 * (the fallback's test: rd_vumerge_fallback, tools/ci_d3d11_warp.sh) */
static bool fakeMergeFail(void)
{
    static int s_fake = -1;
    if (s_fake < 0) {
        const char *e = getenv("ICO_RD_FAKE_MERGE_FAIL");
        s_fake = e && strcmp(e, "1") == 0;
    }
    return s_fake == 1;
}

/* the result to use: p, or none where the fake failure took it */
static RhiPipeline keepPipeline(const RdPipeKeyInt *k, RhiPipeline p, uint32_t at, const char *when,
                                const char *why)
{
    rd__checks_note_pipeline(k->vs, k->fs, true); /* the start-up checks' turns */
    const RdPipeOrigin how = s_keepHow;           /* the caller's words, this entry's alone */
    memset(&s_keepHow, 0, sizeof(s_keepHow));
    const bool viaMerge = g_rd.vuMerge && g_rd.vsMerge[k->vs].id;
    if (p.id && viaMerge && fakeMergeFail()) {
        static bool s_faked; /* once a run */
        if (!s_faked) {
            s_faked = true;
            rhi_destroy_pipeline(p);
            p = (RhiPipeline){0};
            why = "faked (ICO_RD_FAKE_MERGE_FAIL=1)";
        }
    }
    if (!p.id) {
        s_failLines++;
        /* PC port: a key through the draw merge's build names it (on
           Direct3D 11 the build compiles here, at its first pipeline, so a
           module FXC refuses surfaces as this line) */
        char vsName[64] = "";
        if (viaMerge) {
            keyVsName(k, vsName, sizeof(vsName));
        }
        if (s_failLines <= 8u || s_failLines % 100u == 0u) {
            char merge[160] = "";
            if (viaMerge) {
                snprintf(merge, sizeof(merge),
                         "; vertex shader %s, the draw merge's build ([dev] vu_merge = false "
                         "avoids it)",
                         vsName);
            }
            rd__log("pipeline creation failed %s (program %u blend %u vs %u fs %u fmt %u/%u): %s; "
                    "draws with this key are skipped (%u failed so far%s)%s",
                    when, k->gs.program, k->gs.blend, k->vs, k->fs, k->colorFmt, k->depthFmt, why,
                    s_failLines, s_failLines == 8u ? "; from here every 100th is written" : "",
                    merge);
        }
        /* PC port: a merge build the driver refused (Direct3D 11 compiles
           it here, OpenGL one compiled after the start, rd_later.h; any
           backend under the fake) turns the merge off from the next replay,
           so the plain builds draw what this key would have (rd_replay_vu.c
           rd__vu_merge_fallback); a full pool is not the build's fault */
        if (viaMerge && strstr(why, "pipeline pool") == NULL &&
            (rhi_backend() == RHI_BACKEND_D3D11 ||
             (rhi_backend_is_gl(rhi_backend()) && rd__later_count() > 0) || fakeMergeFail())) {
            rd__vu_merge_build_failed(vsName);
        }
        /* a failed entry where there is room (its own probe: a caller's
           slot may be stale, or the key made meanwhile) */
        bool found;
        const uint32_t fat = probeKey(k, &found);
        if (s_failedCount < RD_PIPELINE_FAIL_MAX && s_used < RD_PIPELINE_CACHE_MAX && !found) {
            s_cache[s_used].key = *k;
            s_cache[s_used].pipe = (RhiPipeline){0};
            s_used++;
            s_hash[fat] = (uint16_t)s_used;
            s_failedCount++;
        } else if (!found && !s_createStopped) {
            /* no room to remember it: no creation at all from here, so
               this key is not retried on its every draw either */
            s_createStopped = true;
            rd__log("pipelines: %u keys failed, more than the %d remembered: no pipeline is "
                    "created until the cache is cleared (new keys are not drawn)",
                    s_failLines, RD_PIPELINE_FAIL_MAX);
        }
        return p;
    }
    s_cache[s_used].key = *k;
    s_cache[s_used].pipe = p;
    s_origin[s_used] = how;
    s_used++;
    s_count++;
    s_hash[at] = (uint16_t)s_used;
    rd__stats_here()->pipelineCreates++;
    rd__passring_pipeline(p.id, k->vs, k->fs, k->dst);
    rd__list_draws_note(k->fs, k->gs.stencil); /* the list's draws by entry (rd_list_draws.h) */
    return p;
}

/* rd__pipeline_gather: the keys a replay asked for and found no pipeline
 * for, as drawKey made them, each once */
static bool s_gatherOn;
static RdPipeKeyInt s_gather[RD_PIPELINE_CACHE_MAX];
static uint32_t s_gatherN;

/* in rd__get_pipeline while gathering: k (drawKey's) noted, no pipeline */
static void gatherKey(const RdPipeKeyInt *k)
{
    if (s_createStopped || keyFailed(k) || cacheFull(k)) {
        return;
    }
    for (uint32_t i = 0; i < s_gatherN; i++) {
        if (keyEqual(&s_gather[i], k)) {
            return;
        }
    }
    if (s_gatherN < RD_PIPELINE_CACHE_MAX) {
        s_gather[s_gatherN++] = *k;
    }
}

/* rd_pipelines_lazy (issues 93 and 107): no start-up set; the pipelines
 * a frame first needs are made at once, one at a time, and counted into a
 * batch that rd_pipelines_lazy_tick closes once the creations pause
 * (RD_LAZY_QUIET_MS without one) or after RD_LAZY_BATCH_MS: the pipeline
 * cache is written then (so a start the system ends, or a device that
 * freezes, keeps what was compiled before it) and the batch's line goes to
 * the log and the activity file as a start-up batch's does */
#define RD_LAZY_QUIET_MS 500.0
#define RD_LAZY_BATCH_MS 2000.0

static struct {
    bool on;
    uint32_t n;       /* the open batch's pipelines (0: none open) */
    uint32_t made;    /* made on first use this run, the open batch's too */
    uint32_t batches; /* closed */
    float lo, hi;
    double sum;
    float slowMs;
    RdPipeKeyInt slow;
    double t0, tLast; /* the open batch's first and last creation */
    /* the open batch's keys by family (rd__pipe_key_family) and how many
       of them the start-up set holds (issue 123: lazyBatchKeys) */
    uint32_t fam[RD_KF_COUNT];
    uint32_t inSet;
} s_lazy;

/* the start-up set's keys as rd__enumerate_reachable gives them, taken at
 * the run's first creation on first use (lazyCount, on the thread that
 * draws; a display change later is not followed) */
static RdPipeKeyInt s_lazySet[RD_PIPELINE_CACHE_MAX];
static uint32_t s_lazySetN;
static bool s_lazySetMade;

bool rd__pipelines_lazy_on(void)
{
    return s_lazy.on;
}

bool rd_pipelines_lazy_on(void)
{
    return s_lazy.on;
}

static void lazyCount(const RdPipeKeyInt *k, float ms)
{
    const double now = rd__now_ms();
    if (s_lazy.n == 0) {
        s_lazy.t0 = now - ms;
        s_lazy.lo = s_lazy.hi = ms;
        s_lazy.sum = 0.0;
        s_lazy.slowMs = -1.0f;
    }
    s_lazy.lo = ms < s_lazy.lo ? ms : s_lazy.lo;
    s_lazy.hi = ms > s_lazy.hi ? ms : s_lazy.hi;
    s_lazy.sum += ms;
    if (ms > s_lazy.slowMs) {
        s_lazy.slowMs = ms;
        s_lazy.slow = *k;
    }
    if (s_lazy.n == 0) {
        memset(s_lazy.fam, 0, sizeof(s_lazy.fam));
        s_lazy.inSet = 0;
    }
    if (!s_lazySetMade) {
        const uint32_t n = rd__enumerate_reachable(s_lazySet, RD_PIPELINE_CACHE_MAX);
        s_lazySetN = n < RD_PIPELINE_CACHE_MAX ? n : RD_PIPELINE_CACHE_MAX;
        s_lazySetMade = true;
    }
    s_lazy.fam[rd__pipe_key_family(k)]++;
    /* k is drawKey's: each set key made the same way, under the pass in
       force (its sample count) */
    for (uint32_t j = 0; j < s_lazySetN; j++) {
        RdPipeKeyInt tmp;
        if (keyEqual(drawKey(&s_lazySet[j], &tmp), k)) {
            s_lazy.inSet++;
            break;
        }
    }
    s_lazy.n++;
    s_lazy.made++;
    s_lazy.tLast = now;
}

/* the start-up set ran (rd_precreate_pipelines): a pipeline made at first
 * use afterwards is a key it did not hold */
static bool s_startupSet;
/* pipelines made at first use (rd__get_pipeline): their time in all, ms
 * (the replay's walk breakdown, rd__pipeline_create_ms), and their count
 * after the start-up set (the line's limiter) */
static double s_createMs;
static uint32_t s_firstUse;

double rd__pipeline_create_ms(void)
{
    return s_createMs;
}

/* A pipeline the start-up set did not hold, made when a draw first needed
 * it: the key, its modules, the list the replay was in and the time, the
 * first 8 then every 100th (the host's rate limiter's rule; the renderer
 * does not link it).  On a driver that takes seconds a pipeline (up to
 * 3.4 s for a VU one on a PowerVR DXT-48-1536) this is the replay's
 * stall. */
static void firstUseLine(const RdPipeKeyInt *k, float ms)
{
    char key[256], vs[48], fs[48], where[40];

    s_firstUse++;
    if (s_firstUse > 8u && s_firstUse % 100u != 0u) {
        return;
    }
    /* the key's words and every other field of it, so the line names the
       state the start-up set lacks (rd__enumerate_reachable) */
    keyWords(k, key, sizeof(key) - 96u);
    const size_t at = strlen(key);
    snprintf(key + at, sizeof(key) - at,
             ", ztst %u zwrite %u mask %u target %u prim %u stencil %u aa1 %u nodual %u",
             k->gs.ztst, k->gs.zwrite, k->gs.colorMask, k->gs.targetFmt, k->gs.prim, k->gs.stencil,
             k->gs.aa1, k->gs.nodual);
    keyVsName(k, vs, sizeof(vs));
    keyFsName(k, fs, sizeof(fs));
    useWhere(where, sizeof(where));
    rd__log("pipelines: made on first use in %s: %s (%s + %s) in %.1f ms (not in the start-up "
            "set; %u so far%s)",
            where, key, vs, fs, (double)ms, s_firstUse,
            s_firstUse == 8u ? "; from here every 100th is written" : "");
}

/* the rc bench's turn of a bind and the cached pipeline of a key
   (rd_bench_pipes.h) */
RdBenchPipeTurnFn g_rdBenchPipeTurn;

RhiPipeline rd__pipeline_cached(const RdPipeKeyInt *k, RdPipeKeyInt *norm)
{
    RdPipeKeyInt tmp;
    bool found;
    k = drawKey(k, &tmp);
    *norm = *k;
    const uint32_t at = probeKey(k, &found);
    return found ? s_cache[s_hash[at] - 1u].pipe : (RhiPipeline){0};
}

/* The bind and its dynamic state (rd_internal.h): the depth test, write
 * and compare and the blend of k as drawKeyTurned makes it (the two-pass
 * blend's factors), through the functions pipelineDesc makes the static
 * state with, so each draw gets the fixed-function state a pipeline of
 * its own un-normalised key would have had: the same tuple, set
 * dynamically (the RHI skips the values already in force) */
void rd__set_pipeline(RhiCommandList cl, RhiPipeline p, const RdPipeKeyInt *k)
{
    rd__ro_stencil_bind(k); /* rd_ro_stencil.c's guard */
    /* a shadow composite's or level's run noted for its own entry: the twin's
     * pipeline, every fixed-function state the same (rd_comp_spec.c) */
    int turn = 0; /* the two-pass blend's counts: the lean entry the bind took */
    {
        const RhiPipeline p0 = p; /* the key's own module */
        const RhiPipeline q = rd__comp_spec_turn(p, k);
        /* else the reduction's hardware sprite above 1x noted for its own
           entry (rd_reduce_hw.c) */
        const RhiPipeline h = q.id != p.id ? q : rd__reduce_hw_turn(p, k);
        /* else the softening's composite noted for the same lean module
           (rd_soft_hw.c) */
        const RhiPipeline sh = h.id != p.id ? h : rd__soft_hw_turn(p, k);
        /* else an untextured screen draw noted for its own entry
           (rd_flat_hw.c) */
        const RhiPipeline fh = sh.id != p.id ? sh : rd__flat_hw_turn(p, k);
        /* else a screen draw above 1x noted for its own entry (rd_a1x_hw.c) */
        const RhiPipeline ah = fh.id != p.id ? fh : rd__a1x_hw_turn(p, k);
        /* the two-pass blend's counts: which entry the bind turned to
           (rd_nodual_count.h rd__ndc_bind) */
        turn = q.id != p.id ? 1 : sh.id != p.id ? 2 : fh.id != p.id ? 3 : ah.id != p.id ? 4 : 0;
        /* else a textured draw of sprite_ps or font_sheet_ps noted for its
           own entry (rd_menu_lean.c); counted as the general module's */
        p = ah.id != p.id ? ah : rd__mlean_turn(p, k);
        /* and a lean entry's bind turned again to the straight-line entry of
           its draw's case (rd_sprite_straight.c) */
        const RhiPipeline lean = p;
        p = rd__sstr_turn(p, k, turn);
        p = rd__reduce_float_turn(p, k); /* the reduction in float (rd_reduce_float.c) */
        /* the rc bench's reduction rows: the noted reduction's bind by the
           row's body, whichever entry took it above (rd_reduce_rows.c) */
        p = rd__reduce_rows_turn(p, k, (const RhiPipeline[7]){p0, q, h, sh, fh, ah, lean});
    }
    rd__ndc_bind(k, turn); /* the draws' module and role (rd_nodual_count.h) */
    if (g_rdBenchPipeTurn != NULL && k != NULL && p.id) {
        /* the rc bench's pipelines made again (rd_bench_pipes.h): NULL
           outside its variants, so play binds what it always binds */
        p = g_rdBenchPipeTurn(p, k);
    }
    rd__dj_pipe_note(p, k); /* the depth-state-only changes (rd_drawjoin.h) */
    rhi_cmd_set_pipeline(cl, p);
    rd__reduce_rows_bound(cl); /* the rc bench's one-pixel scissor row (rd_reduce_rows.h) */
    /* the object bound, for a hang's new pipelines (rd_perf_rare.h) */
    rd__perf_bind_note(p.id, k ? k->vs : 255u, k ? k->fs : 255u);
    if (g_rhiFoldOn && k != NULL) {
        /* the tests' command fold names the pipeline by its key (rhi_fold.h) */
        uint32_t w[(sizeof(*k) + 3u) / 4u] = {0};
        memcpy(w, k, sizeof(*k));
        rhi_fold_words(w, (uint32_t)(sizeof(w) / sizeof(w[0])));
    }
    rd__op_bind(cl, k); /* the blend constant of a one-pass key (rd_onepass.h) */
    if (k == NULL || !p.id || (!g_rd.dynDepth && !g_rd.dynBlend)) {
        return;
    }
    RdPipeKeyInt tmp;
    const RdPipeKeyInt *dk = drawKeyTurned(k, &tmp);
    const uint32_t bits = rd__key_dynamic_bits(dk);
    if (bits & RHI_DYN_DEPTH) {
        rhi_cmd_set_depth_state(cl, true, dk->gs.zwrite == RD_ZWRITE_ON, depthCompare(dk->gs.ztst));
    }
    if (bits & RHI_DYN_BLEND) {
        const RhiBlendState b = rd__key_blend_state(dk);
        rhi_cmd_set_blend_state(cl, &b);
    }
}

void rd__pipeline_hit_note(const RdPipeKeyInt *k, RhiPipeline p)
{
    RdPipeKeyInt tmp;
    k = drawKey(k, &tmp);
    if (p.id) {
        rd__passring_pipeline(p.id, k->vs, k->fs, k->dst);
        rd__list_draws_note(k->fs, k->gs.stencil); /* rd_list_draws.h */
    }
}

/* the calling thread's last hit: its cache entry + 1 (0 none).  Entries
 * never move and keys are unique (a key goes in only where the probe found
 * none), so an entry below s_used holding the key is the one the probe
 * would find: no hash for a draw that asks for the key the one before it
 * asked for (rd_walk_cost.h) */
static _Thread_local uint32_t t_lastHit;

RhiPipeline rd__get_pipeline(const RdPipeKeyInt *k)
{
    RdPipeKeyInt tmp;
    bool found;
    k = drawKey(k, &tmp);
    uint32_t entry;
    uint32_t at = 0;
    if (t_lastHit != 0u && t_lastHit <= s_used && keyEqual(&s_cache[t_lastHit - 1u].key, k)) {
        found = true;
        entry = t_lastHit - 1u;
        g_rdCpu.pipeLast++;
    } else {
        at = probeKey(k, &found);
        entry = found ? s_hash[at] - 1u : 0u;
        t_lastHit = found ? entry + 1u : 0u;
    }
    g_rdCpu.pipeLookups++; /* the CPU phases' count (rd_cpu_phase.c) */
    if (found) {
        g_rdCpu.pipeHits++;
        /* a failed entry: drawn as nothing, not created again */
        const RhiPipeline p = s_cache[entry].pipe;
        if (p.id) {
            rd__passring_pipeline(p.id, k->vs, k->fs, k->dst);
            rd__list_draws_note(k->fs, k->gs.stencil);     /* rd_list_draws.h */
            rd__checks_note_pipeline(k->vs, k->fs, false); /* rd_start_checks.h */
        }
        return p;
    }
    if (s_gatherOn) {
        gatherKey(k); /* created afterwards in batches (rd__pipeline_gather) */
        return (RhiPipeline){0};
    }
    if (!g_rd.hasDevice || s_createStopped || cacheFull(k)) {
        return (RhiPipeline){0};
    }
    if (g_rd.spritePlanesOff && rd__key_is_sprite_planes(k)) {
        /* issue 161: never created on this device (rd__plane_pass hands
           out none; a key that still comes is drawn as nothing, said once) */
        static bool said;
        if (!said) {
            char w[96];
            said = true;
            keyWords(k, w, sizeof(w));
            rd__log("pipelines: %s asked for with the sprite planes builds off (%s): not created, "
                    "its draw skipped",
                    w, g_rd.spritePlanesWhy);
        }
        return (RhiPipeline){0};
    }
    activityCreating(k);
    RhiStats st0, st1;
    rhiPipeCounts(&st0);
    const double t0 = rd__now_ms();
    rd__made_outside_key_begin(); /* its own line below, not rd_made_outside.c's */
    RhiPipeline p = createPipeline(k);
    rd__made_outside_key_end();
    const float ms = (float)(rd__now_ms() - t0);
    s_createMs += ms;
    if (p.id && (s_lazy.on || s_startupSet)) {
        /* the window's 10 s line (rd_pipelines_first_use_take): one more,
           and the longest in microseconds (held below 4000 s) */
        const uint32_t us = ms <= 0.0f ? 0u : ms < 4.0e6f ? (uint32_t)(ms * 1000.0f) : 4000000000u;
        uint32_t cur = __atomic_load_n(&s_fuLongUs, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_fuBlock, 1u, __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_fuRun, 1u, __ATOMIC_RELAXED);
        while (us > cur && !__atomic_compare_exchange_n(&s_fuLongUs, &cur, us, false,
                                                        __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
        if (s_sizeStopped) {
            ico_attempt_fire2(ICO_ATT_SET_SIZE, 1u); /* made on first use after the rule's stop */
        }
    }
    if (p.id && s_lazy.on) {
        lazyCount(k, ms);
    } else if (p.id && s_startupSet) {
        firstUseLine(k, ms);
    }
    if (p.id && (s_lazy.on || s_startupSet)) {
        rd__native_made_in_play(k->vs, k->fs, k->gs.msaa, k->gs.blend,
                                k->gs.zwrite); /* the native path's line (second review H1) */
    }
    activityDone();
    char when[64] = "", why[224] = "";
    if (!p.id) {
        char where[40];
        useWhere(where, sizeof(where));
        snprintf(when, sizeof(when), "on first use in %s", where);
        rhiPipeCounts(&st1);
        failReason(&st0, &st1, why, sizeof(why));
    }
    s_keepHow = (RdPipeOrigin){RD_PIPE_MADE_ALONE, 1u, 1u, 0u, ms};
    p = keepPipeline(k, p, at, when, why);
    return p;
}

static void finClear(void);

static void twinClear(void);

void rd__pipeline_cache_clear(void)
{
    finClear();  /* the background set's batch in flight, and the set itself */
    twinClear(); /* the discard-free twins' (rd_nodiscard.h) */
    if (g_rd.hasDevice) {
        for (uint32_t i = 0; i < s_used; i++) {
            if (s_cache[i].pipe.id) {
                rhi_destroy_pipeline(s_cache[i].pipe);
            }
        }
    }
    s_count = 0;
    s_used = 0;
    s_failedCount = 0;
    s_failLines = 0;
    s_createStopped = false;
    s_fullLogged = false;
    memset(s_hash, 0, sizeof(s_hash));
}

uint32_t rd__pipeline_drop_vs(uint8_t vs)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < s_used && g_rd.hasDevice; i++) {
        if (s_cache[i].key.vs == vs && s_cache[i].pipe.id) {
            rhi_destroy_pipeline(s_cache[i].pipe);
            s_cache[i].pipe = (RhiPipeline){0};
            s_count--;
            n++;
        }
    }
    return n;
}

uint32_t rd__pipeline_count_vs(uint8_t vs)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < s_used; i++) {
        n += s_cache[i].key.vs == vs && s_cache[i].pipe.id ? 1u : 0u;
    }
    return n;
}

static RdPipelineProgressFn s_progressFn;
static void *s_progressCtx;

void rd_set_pipeline_progress(RdPipelineProgressFn fn, void *ctx)
{
    s_progressFn = fn;
    s_progressCtx = fn != NULL ? ctx : NULL;
}

/* the longest compile of the start-up set so far (rd_precreate_longest_ms) */
static float s_preLongestMs;

float rd_precreate_longest_ms(void)
{
    return s_preLongestMs;
}

/* The start-up set goes to rhi_create_pipelines RD_PIPE_BATCH keys at a
 * time: the progress function runs while a batch compiles (the RHI's wait
 * function) and between two, and a crash note names the batch's first and
 * last key.  A batch holds keys with a destination read or keys without,
 * never both, so the note's dst field is the whole batch's
 * (startup_retry.h startup_retry_note_has_dst: the fixed-blend step) */
#define RD_PIPE_BATCH 32u

/* The pool's headroom (rhi_pipeline_pool.h) holds what is alive outside
 * the cache at once: one batch's descriptions (its ids held until it
 * ends, its duplicates destroyed then), the COLCLAMP 0 pipelines, Motion
 * blur: Smooth's two (rd_blur_smooth.c), the movie's three (rd_video.c:
 * two outputs, the field pipeline) and the skin check's (rd_vu_skin_check.h
 * RD_VU_SKIN_PIPES: the probe's, c2's, column 3's, the box checks' and
 * twin C's) */
_Static_assert(RD_PIPE_BATCH + RD_WRAP_PIPES + RD_BLUR_SMOOTH_PIPES + 3u + RD_VU_SKIN_PIPES <=
                   (unsigned)RHI_PIPELINE_POOL_HEADROOM,
               "the RHI's pipeline pool headroom holds a batch, the wrap, Smooth's, the movie's "
               "and the skin check's pipelines");
_Static_assert(RD_PIPELINE_CACHE_MAX + RHI_PIPELINE_POOL_HEADROOM == RHI_PIPELINE_POOL_MAX,
               "the RHI's pipeline pool holds the cache and the headroom");

typedef struct PreBatch {
    uint32_t base;  /* the set's keys done before this batch */
    uint32_t total; /* the set's size */
    uint32_t last;  /* the last count the progress function was given */
    int stop;       /* the progress function asked to stop */
    /* the in-flight key (issue 161): the keys of the rhi_create_pipelines
     * call in progress and their places in the set, the batch's range
     * (1-based), which of them are inside the driver now (bit i: keys[i];
     * the RHI's begin and end hooks, any thread) and the one the note names
     * (-1 none) */
    const RdPipeKeyInt *keys;
    const uint32_t *place;
    uint32_t first, lastKey;
    uint32_t inflight;
    int noted;
} PreBatch;

/* "creating pipeline 217 of 587 (in batch 212-219): <key> (<vs> N words +
 * <fs> M words)": the key inside the driver now, as a lazy run's creation
 * is named, so the next start reads it the same way (diag_host.c,
 * port/platform/pipeline_skip.h); written before the driver's call on the
 * careful set's path, within RHI_PIPELINE_WAIT_MS on the others */
static void noteKey(PreBatch *b, uint32_t i)
{
    char note[sizeof(s_batchNote)];
    char w[96], mods[160];
    if (s_activityFn == NULL || b->keys == NULL) {
        return;
    }
    keyWords(&b->keys[i], w, sizeof(w));
    keyModules(&b->keys[i], mods, sizeof(mods));
    int n = snprintf(note, sizeof(note), "creating pipeline %u of %u (in batch %u-%u): %s (%s)",
                     b->place[i] + 1, b->total, b->first, b->lastKey, w, mods);
    (void)n;
    s_activityFn(note);
    b->noted = (int)i;
    s_inflightNoted = true;
}

/* the RHI's hooks around one driver call (rhi.h RhiPipelineBatch.begin,
 * end): only the bit, on the compiling thread */
static void preBegin(void *ctx, uint32_t index)
{
    PreBatch *b = ctx;
    if (index < 32u) {
        __atomic_fetch_or(&b->inflight, 1u << index, __ATOMIC_RELEASE);
    }
}

static void preEnd(void *ctx, uint32_t index)
{
    PreBatch *b = ctx;
    if (index < 32u) {
        __atomic_fetch_and(&b->inflight, ~(1u << index), __ATOMIC_RELEASE);
    }
}

/* on the calling thread: one key inside the driver, not named yet, named;
 * several (a batch on threads), or none, keep the batch's note */
static void noteInflight(PreBatch *b)
{
    const uint32_t mask = __atomic_load_n(&b->inflight, __ATOMIC_ACQUIRE);
    if (b->keys == NULL || mask == 0u || (mask & (mask - 1u)) != 0u) {
        return;
    }
    const uint32_t i = (uint32_t)__builtin_ctz(mask);
    if ((int)i == b->noted && s_inflightNoted) {
        return;
    }
    noteKey(b, i);
}

static int preProgress(PreBatch *b, uint32_t done)
{
    if (s_progressFn == NULL) {
        return 0;
    }
    /* never back, and the set's end only at the end */
    if (done < b->last) {
        done = b->last;
    }
    if (done >= b->total && b->total > 0) {
        done = b->total - 1;
    }
    b->last = done;
    /* the frame it may present asks for its own few pipelines: created at
     * once (each with its own note, the batch's put back after it) and
     * found again when the batch's results are kept */
    return s_progressFn(s_progressCtx, done, b->total);
}

/* the note between two batches: "creating the start-up pipelines (i + 1
 * of m)" (diag_host.c leaves it out of the start-up activity file) */
static void noteBetween(uint32_t i, uint32_t m)
{
    char note[64];
    if (s_activityFn != NULL) {
        snprintf(note, sizeof(note), "creating the start-up pipelines (%u of %u)", i + 1, m);
        s_activityFn(note);
    }
}

/* rhi_create_pipelines' wait function, inside the backend's call: a
 * display change's progress screen may post its picture to the render
 * thread (rd_core.c onGameHost), so the backend is this thread's again
 * before the batch goes on (rhi_call_guard_settle: OpenGL's context back
 * here) */
static void preWait(void *ctx, uint32_t finished)
{
    PreBatch *b = ctx;
    if (!b->stop) {
        b->stop = preProgress(b, b->base + finished);
        rhi_call_guard_settle();
    }
    noteInflight(b); /* issue 161: after the frame's own notes */
}

/* The start-up set's slowest compiles and its compile time by vertex
 * shader, from the workers' own times (RhiPipelineBatch.ms), for the log
 * line that says where a phone's first start goes */
#define PRE_SLOWEST 10

typedef struct PreTimes {
    float ms[PRE_SLOWEST];
    RdPipeKeyInt key[PRE_SLOWEST];
    uint32_t n;
    double byVs[RD_VS_COUNT]; /* by vertex shader */
} PreTimes;

static void preTime(PreTimes *t, const RdPipeKeyInt *k, float ms)
{
    if (k->vs < RD_VS_COUNT) {
        t->byVs[k->vs] += ms;
    }
    uint32_t at = t->n < PRE_SLOWEST ? t->n : PRE_SLOWEST - 1;
    if (t->n == PRE_SLOWEST && ms <= t->ms[at]) {
        return;
    }
    /* in order, the slowest first */
    while (at > 0 && t->ms[at - 1] < ms) {
        t->ms[at] = t->ms[at - 1];
        t->key[at] = t->key[at - 1];
        at--;
    }
    t->ms[at] = ms;
    t->key[at] = *k;
    t->n += t->n < PRE_SLOWEST;
}

static void preTimesLog(const PreTimes *t)
{
    /* each with its modules and their sizes (issue 107: a phone's driver
     * takes a time about proportional to the vertex shader's size) */
    static char line[2600];
    size_t at = 0;
    line[0] = '\0';
    for (uint32_t i = 0; i < t->n && at < sizeof(line); i++) {
        char w[96], mods[160];
        keyWords(&t->key[i], w, sizeof(w));
        keyModules(&t->key[i], mods, sizeof(mods));
        const int k = snprintf(line + at, sizeof(line) - at, "%s%.2f s %s (%s)", i ? "; " : "",
                               (double)t->ms[i] / 1000.0, w, mods);
        at = k > 0 ? at + (size_t)k : at;
    }
    rd__log("pipelines: the slowest: %s", t->n ? line : "none");
    bool done[RD_VS_COUNT] = {false};
    at = 0;
    line[0] = '\0';
    for (;;) {
        int best = -1;
        for (int v = 0; v < RD_VS_COUNT; v++) {
            if (!done[v] && t->byVs[v] > 0.0 && (best < 0 || t->byVs[v] > t->byVs[best])) {
                best = v;
            }
        }
        if (best < 0 || at >= sizeof(line)) {
            break;
        }
        done[best] = true;
        RdPipeKeyInt k;
        memset(&k, 0, sizeof(k));
        k.vs = (uint8_t)best;
        char name[64];
        keyVsName(&k, name, sizeof(name));
        const int n =
            snprintf(line + at, sizeof(line) - at, "%s%s %.2f s (%u words)", at ? ", " : "", name,
                     t->byVs[best] / 1000.0, rd__shader_words(name));
        at = n > 0 ? at + (size_t)n : at;
    }
    rd__log("pipelines: compile time by vertex shader: %s", at ? line : "none");
}

/* a policy other than the defaults is in force (rd_set_pipeline_policy) */
static bool policySet(void)
{
    return s_setPolicy.batch || s_setPolicy.maxThreads || s_setPolicy.memoryBudgetMB ||
           s_setPolicy.cacheEachBatch;
}

/* the careful policy in force: one thread, the cache written after each
 * batch (rd_pipeline_policy_careful, or a policy like it) */
static bool carefulSet(void)
{
    return s_setPolicy.cacheEachBatch && s_setPolicy.maxThreads == 1u;
}

/* The careful set's order (issue 161): the sprite planes builds after
 * every other key, in their own order, so a driver that stops in one has
 * made and cached the rest of the set first; the count moved */
static uint32_t planesLast(RdPipeKeyInt *keys, uint32_t m)
{
    static RdPipeKeyInt tail[RD_PIPELINE_CACHE_MAX];
    uint32_t w = 0, t = 0;
    for (uint32_t i = 0; i < m; i++) {
        if (rd__key_is_sprite_planes(&keys[i])) {
            tail[t++] = keys[i];
        } else {
            keys[w++] = keys[i];
        }
    }
    memcpy(keys + w, tail, (size_t)t * sizeof(keys[0]));
    return t;
}

/* "batch 8, threads 1, budget 128 MB, cache each batch": the policy's
 * values (0 threads: the backend's; 0 MB: no budget) */
static void policyText(char *out, size_t size)
{
    char th[32], mb[32];
    if (s_setPolicy.maxThreads) {
        snprintf(th, sizeof(th), "threads %u", s_setPolicy.maxThreads);
    } else {
        snprintf(th, sizeof(th), "threads the backend's");
    }
    if (s_setPolicy.memoryBudgetMB) {
        snprintf(mb, sizeof(mb), "budget %u MB", s_setPolicy.memoryBudgetMB);
    } else {
        snprintf(mb, sizeof(mb), "no budget");
    }
    snprintf(out, size, "batch %u, %s, %s, cache %s",
             s_setPolicy.batch && s_setPolicy.batch < RD_PIPE_BATCH ? s_setPolicy.batch
                                                                    : RD_PIPE_BATCH,
             th, mb, s_setPolicy.cacheEachBatch ? "each batch" : "as usual");
}

/* A batch done: its compile times, each pipeline's as the worker measured
 * it (RhiPipelineBatch.ms), as one line for the log (with every time, in
 * the batch's order) and one for the activity file (rd_set_batch_fn: min,
 * max and mean, the process's memory and the pipeline cache's size after
 * it, then a VU batch's times by vertex shader with the shader's words and
 * instructions, a 2D batch's slowest pipeline with its modules), so a
 * device that froze or a start the system ended shows the sizes, times and
 * memory of every batch it finished (issue 107 for the VU batches; issue
 * 93 and 107's v0.7.7 logs for the 2D ones, both ending inside the 2D
 * half of the set) */
static void batchTimes(const RdPipeKeyInt *keys, const float *ms, uint32_t n, uint32_t first,
                       uint32_t last, uint32_t total, double wallMs, uint32_t threads,
                       const char *what)
{
    char line[1000], mem[96];
    size_t at = 0;
    float lo = 0.0f, hi = 0.0f;
    double sum = 0.0;
    bool vu = false;
    uint32_t slow = 0;
    for (uint32_t j = 0; j < n; j++) {
        vu = vu || keyIsVu(&keys[j]);
        lo = j == 0 || ms[j] < lo ? ms[j] : lo;
        hi = j == 0 || ms[j] > hi ? ms[j] : hi;
        slow = ms[j] > ms[slow] ? j : slow;
        sum += ms[j];
    }
    if (n == 0) {
        return;
    }
    memoryText(mem, sizeof(mem));
#define BT_PUT(...)                                                                                \
    do {                                                                                           \
        const int k_ =                                                                             \
            at < sizeof(line) ? snprintf(line + at, sizeof(line) - at, __VA_ARGS__) : 0;           \
        at = k_ > 0 ? (at + (size_t)k_ < sizeof(line) ? at + (size_t)k_ : sizeof(line) - 1) : at;  \
    } while (0)
    if (vu) {
        BT_PUT("%sVU batch %u-%u of %u (compiler %s)", what, first, last, total,
               s_compiler[0] ? s_compiler : "unnamed by the driver");
    } else {
        BT_PUT("%s2D batch %u-%u of %u (compiler %s)", what, first, last, total,
               s_compiler[0] ? s_compiler : "unnamed by the driver");
    }
    BT_PUT(": %u pipelines %.2f-%.2f s, mean %.2f s, %.1f s on %u threads; %s", n, lo / 1000.0,
           hi / 1000.0, sum / n / 1000.0, wallMs / 1000.0, threads, mem);
    if (policySet()) {
        char pol[160];
        policyText(pol, sizeof(pol));
        BT_PUT("; policy %s", pol);
    }
    if (!vu) {
        char w[96], mods[160];
        keyWords(&keys[slow], w, sizeof(w));
        keyModules(&keys[slow], mods, sizeof(mods));
        BT_PUT("; slowest %.2f s %s (%s)", ms[slow] / 1000.0, w, mods);
    }
    /* by vertex shader, in the batch's order (the keys come grouped) */
    for (uint32_t j = 0; vu && j < n;) {
        uint32_t e = j + 1;
        while (e < n && keys[e].vs == keys[j].vs) {
            e++;
        }
        float glo = ms[j], ghi = ms[j];
        double gsum = 0.0;
        for (uint32_t k = j; k < e; k++) {
            glo = ms[k] < glo ? ms[k] : glo;
            ghi = ms[k] > ghi ? ms[k] : ghi;
            gsum += ms[k];
        }
        char v[64];
        keyVsName(&keys[j], v, sizeof(v));
        BT_PUT("; %s %u words %u instructions: %u x %.2f-%.2f s mean %.2f s", v,
               rd__shader_words(v), rd__shader_instructions(v), e - j, glo / 1000.0, ghi / 1000.0,
               gsum / (e - j) / 1000.0);
        j = e;
    }
    if (s_batchFn != NULL) {
        s_batchFn(line);
    }
    /* the log: the same, the system's memory where the rule picks this
       batch (issue 215: the free memory the process's own figure misses),
       and each pipeline's time */
    if (s_memClauseFn != NULL) {
        char sys[400];
        if (s_memClauseFn(first, last, total, sys, sizeof(sys))) {
            BT_PUT("; system: %s", sys);
        }
    }
    BT_PUT("; each (s):");
    for (uint32_t j = 0; j < n; j++) {
        BT_PUT(" %.2f", ms[j] / 1000.0);
    }
#undef BT_PUT
    rd__log("pipelines: compiled %s", line);
}

/* The start-up set's pipeline cache writes between its batches (issues 93
 * and 107), on a phone or a tablet only (cacheKeptPerBatch): after a
 * batch that ends RD_SET_SAVE_MS or more after the last write (or the
 * set's start), so a set the system ends or a device that freezes keeps
 * what it compiled and the next start compiles only the rest; a desktop's
 * set writes only at its end (the window's write) */
#define RD_SET_SAVE_MS 5000.0
static double s_setSavedMs;
/* under a policy with a memory budget, a batch longer than this stops the
 * set too (createKeys) */
#define RD_SET_SLOW_BATCH_MS 10000.0

/* the counts of one createKeys */
typedef struct PreCounts {
    uint32_t failed, compiled, threads;
    uint32_t batches;   /* the rhi_create_pipelines calls made */
    uint32_t stoppedAt; /* the keys gone over when the progress function stopped it */
    int stop;
    /* why the policy's budget stopped the set ("" if it did not): the rest
     * is made on first use (rd_pipelines_lazy) */
    char budget[256];
} PreCounts;

/* the process's resident memory in KB (rd_set_memory_fn), -1 unknown */
static long residentKb(void)
{
    long rss = -1, peak = -1;
    if (s_memoryFn == NULL || s_memoryFn(&rss, &peak) != 0) {
        return -1;
    }
    return rss;
}

/* Creates keys[0..m) not made yet through rhi_create_pipelines, in batches
 * of up to RD_PIPE_BATCH (all with a destination read or all without), the
 * progress function running while a batch compiles and between two.
 * resolved: the keys are as rd__get_pipeline's drawKey made them (a
 * replay's, rd__pipeline_gather), not adjusted again. */
static void finJoin(void);

static void createKeys(const RdPipeKeyInt *keys, uint32_t m, bool resolved, PreTimes *times,
                       PreCounts *c)
{
    /* a background batch in flight (rd_pipelines_background_start) taken
       first: its pipeline ids are out of the pool's headroom this batch
       needs */
    finJoin();
    /* the policy (rd_set_pipeline_policy): the batch's size, its threads,
     * the memory bound of the start-up set (times: not a replay's keys) */
    const uint32_t policyBatch = s_setPolicy.batch > 0u && s_setPolicy.batch < RD_PIPE_BATCH
                                     ? s_setPolicy.batch
                                     : RD_PIPE_BATCH;
    /* a resumed start-up set's smaller batches (rd_set_pipeline_resume) */
    const uint32_t batchMax = times != NULL && s_setBatchCap > 0u && s_setBatchCap < policyBatch
                                  ? s_setBatchCap
                                  : policyBatch;
    if (times != NULL) {
        s_setBatchUsed = batchMax;
    }
    const bool budgeted = times != NULL && s_setPolicy.memoryBudgetMB > 0u;
    const long startKb = budgeted ? residentKb() : -1;
    static RdPipeKeyInt bk[RD_PIPE_BATCH];
    static RhiPipelineDesc bd[RD_PIPE_BATCH];
    static RhiBindGroupLayout bl[RD_PIPE_BATCH][4];
    static RhiPipeline bp[RD_PIPE_BATCH];
    static float bms[RD_PIPE_BATCH];
    static uint32_t bIdx[RD_PIPE_BATCH]; /* each batch key's place in keys */
    /* the careful policy (one thread, the cache written after each batch):
     * the low-memory signal is asked before each pipeline, not only after
     * the batch (issue 161: a batch in flight under "running critical" took
     * 3.3 s while the whole device froze).  Other policies keep the check
     * after the batch: their batches run on threads at once. */
    const bool perPipe = times != NULL && s_lowMemoryFn != NULL && s_setPolicy.cacheEachBatch &&
                         s_setPolicy.maxThreads == 1u;
    /* the careful start-up set makes each sprite planes build a batch of
     * its own (issue 161, rd_precreate_pipelines puts them last): its note
     * names that one pipeline, so an end inside it is the family's for the
     * next start (port/platform/pipeline_skip.h), and the cache is written
     * before it */
    const bool planesAlone = times != NULL && carefulSet();
    /* a failed key's line: when it was asked for */
    const char *when = times != NULL ? "in the start-up set" : "in a replay's gathered keys";
    PreBatch pb = {0, m, 0, 0, NULL, NULL, 0, 0, 0, -1};
    memset(c, 0, sizeof(*c));
    c->threads = 1;
    /* issue 215: the start-up set sized by the device's own memory fall
       (rd_set_set_size_fn): each key's family counted once, 2 for a key
       made already or never made (the sprite planes off); the families the
       window stopped are skipped from then on */
    static uint8_t sizeFam[RD_PIPELINE_CACHE_MAX];
    const bool sized =
        times != NULL && s_sizeOn && s_setSizeFn != NULL && m <= RD_PIPELINE_CACHE_MAX;
    uint32_t sizeMade[2] = {0u, 0u}, sizeSkipped[2] = {0u, 0u}, sizeAtStop = 0u;
    uint32_t sizeFirstSkip = UINT32_MAX;
    unsigned sizeMask = 0u;
    bool sizeBegin = true;
    char sizeWhy[160] = "";
    if (sized) {
        for (uint32_t j = 0; j < m; j++) {
            RdPipeKeyInt tmp;
            bool f;
            const RdPipeKeyInt *k = resolved ? &keys[j] : drawKey(&keys[j], &tmp);
            (void)probeKey(k, &f);
            sizeFam[j] = f || (g_rd.spritePlanesOff && rd__key_is_sprite_planes(k)) ? 2u
                         : keyIsVu(k)                                               ? 1u
                                                                                    : 0u;
        }
    }
    if (s_progressFn != NULL) {
        s_progressFn(s_progressCtx, 0, m);
    }
    uint32_t i = 0;
    while (i < m && !pb.stop) {
        if (sized) {
            /* the window's ask before the batch (issue 215): the counts by
               family from i on, play's known need */
            RdSetSizeAsk ask;
            char why[160];
            memset(&ask, 0, sizeof(ask));
            ask.made[0] = sizeMade[0];
            ask.made[1] = sizeMade[1];
            ask.next = -1;
            for (uint32_t j = i; j < m; j++) {
                if (sizeFam[j] < 2u) {
                    ask.left[sizeFam[j]]++;
                    if (ask.next < 0 && !((sizeMask >> sizeFam[j]) & 1u)) {
                        ask.next = (int)sizeFam[j];
                    }
                }
            }
            ask.begin = sizeBegin;
            {
                RdSetNeed need;
                rd_set_size_need(&need);
                ask.needRecordBytes = need.recordNeed;
                ask.needArenaBytes = need.arenaNeed;
                ask.madeRecordBytes = need.recordMade;
                ask.madeArenaBytes = need.arenaMade;
            }
            ask.place = i;
            ask.total = m;
            why[0] = '\0';
            const unsigned was = sizeMask;
            sizeMask |= s_setSizeFn(&ask, why, sizeof(why));
            sizeBegin = false;
            if (sizeMask != was && why[0] != '\0') {
                snprintf(sizeWhy, sizeof(sizeWhy), "%s", why);
            }
            const unsigned live = (ask.left[0] > 0u ? 1u : 0u) | (ask.left[1] > 0u ? 2u : 0u);
            if (live != 0u && (live & ~sizeMask) == 0u) {
                /* every family with keys left is stopped: the set stops
                   here, the rest made on first use */
                sizeAtStop = ask.left[0] + ask.left[1];
                snprintf(c->budget, sizeof(c->budget),
                         "(memory: the start-up set sized by the device's memory fall: %.150s; %u "
                         "pipelines left to first use)",
                         sizeWhy, sizeAtStop + sizeSkipped[0] + sizeSkipped[1]);
                break;
            }
        }
        /* the batch: the next keys not made yet, up to RD_PIPE_BATCH, all
         * with a destination read or all without */
        const uint32_t first = i;
        uint32_t nb = 0;
        int dstKind = -1;
        noteBetween(i, m);
        for (; i < m && nb < batchMax; i++) {
            RdPipeKeyInt tmp;
            bool found, dup = false;
            const RdPipeKeyInt *k = resolved ? &keys[i] : drawKey(&keys[i], &tmp);
            /* a batch is all with a destination read or all without (the
             * note's first key says which for the whole batch:
             * startup_retry.h) */
            const int kind = k->dst != RHI_DST_READ_NONE;
            if (dstKind >= 0 && kind != dstKind) {
                break;
            }
            const bool planes = rd__key_is_sprite_planes(k);
            if (planes && g_rd.spritePlanesOff) {
                continue; /* issue 161: off for the run, never created */
            }
            const bool alone = planesAlone && planes;
            if (alone && nb > 0) {
                break; /* the next batch is this key alone */
            }
            const uint32_t at = probeKey(k, &found);
            if (found) {
                /* made, or a failed entry (not created again) */
                c->failed += s_cache[s_hash[at] - 1].pipe.id == 0;
                continue;
            }
            if (sizeMask != 0u && ((sizeMask >> (keyIsVu(k) ? 1u : 0u)) & 1u)) {
                /* issue 215: its family stopped by the memory fall: made on
                   first use */
                sizeSkipped[keyIsVu(k) ? 1 : 0]++;
                sizeFirstSkip = sizeFirstSkip == UINT32_MAX ? i : sizeFirstSkip;
                continue;
            }
            if (s_createStopped) {
                c->failed++;
                continue;
            }
            for (uint32_t j = 0; j < nb && !dup; j++) {
                dup = keyEqual(&bk[j], k);
            }
            if (dup) {
                continue;
            }
            if (cacheFull(k) || s_used + nb >= RD_PIPELINE_CACHE_MAX) {
                c->failed++;
                continue;
            }
            if (!pipelineDesc(k, &bd[nb], bl[nb])) {
                keepPipeline(k, (RhiPipeline){0}, 0, when,
                             "its description was not made (a shader module not loaded)");
                c->failed++;
                continue;
            }
            bk[nb] = *k;
            bIdx[nb] = i;
            dstKind = kind;
            nb++;
            if (alone) {
                i++;
                break;
            }
        }
        if (nb > 0) {
            char note[sizeof(s_batchNote)];
            char a[96], z[96], mods[320];
            keyWords(&bk[0], a, sizeof(a));
            keyWords(&bk[nb - 1], z, sizeof(z));
            batchModules(bk, nb, mods, sizeof(mods));
            /* a batch with a VU vertex shader, the modules a phone's driver
             * is slowest on (issue 107), named in the log as it starts: a
             * log that stops here says what the driver was compiling (the
             * heartbeat repeats the note every 2 s, the activity file
             * keeps it for the next start), with the device's compiler */
            bool vuBatch = false;
            for (uint32_t j = 0; j < nb && !vuBatch; j++) {
                vuBatch = keyIsVu(&bk[j]);
            }
            char comp[96] = "";
            if (vuBatch) {
                snprintf(comp, sizeof(comp), "; compiler %s",
                         s_compiler[0] ? s_compiler : "unnamed by the driver");
            }
            {
                /* a note past its 640 bytes is cut (the compiler line last);
                   the result is read so gcc 14's -Wformat-truncation at -O2
                   sees the cut is meant */
                int n = nb == 1
                            ? snprintf(note, sizeof(note), "creating pipelines %u of %u: %s; %s%s",
                                       first + 1, m, a, mods, comp)
                            : snprintf(note, sizeof(note),
                                       "creating pipelines %u-%u of %u: %s to %s; %s%s", first + 1,
                                       i, m, a, z, mods, comp);
                (void)n;
            }
            if (vuBatch) {
                rd__log("pipelines: compiling %u-%u of %u (VU): %s", first + 1, i, m, mods);
            }
            memcpy(s_batchNote, note, sizeof(s_batchNote));
            if (s_activityFn != NULL) {
                s_activityFn(s_batchNote);
            }
            RhiPipelineBatch batch = {preWait,  &pb,   bms, 1, s_setPolicy.maxThreads,
                                      preBegin, preEnd};
            pb.base = first;
            pb.keys = bk;
            pb.place = bIdx;
            pb.first = first + 1;
            pb.lastKey = i;
            pb.inflight = 0;
            pb.noted = -1;
            c->batches++;
            uint32_t made = nb;
            char lowMem[48];
            lowMem[0] = '\0';
            bool lowMidBatch = false;
            const long beforeKb = budgeted ? residentKb() : -1;
            RhiStats st0, st1;
            rhiPipeCounts(&st0);
            const double bt0 = rd__now_ms();
            if (perPipe) {
                made = 0;
                for (uint32_t j = 0; j < nb; j++) {
                    if (s_lowMemoryFn(lowMem, sizeof(lowMem)) != 0) {
                        lowMidBatch = true;
                        break;
                    }
                    RhiPipelineBatch one = {preWait,  &pb,   bms + j, 1, s_setPolicy.maxThreads,
                                            preBegin, preEnd};
                    pb.base = bIdx[j];
                    pb.keys = &bk[j];
                    pb.place = &bIdx[j];
                    pb.inflight = 0;
                    /* issue 161: the key's note before the driver's call */
                    noteKey(&pb, 0);
                    rhi_create_pipelines(&bd[j], 1, &bp[j], &one);
                    made = j + 1;
                    if (one.threads > batch.threads) {
                        batch.threads = one.threads;
                    }
                    if (pb.stop) {
                        break;
                    }
                }
                if (made < nb) {
                    /* the keys not made stay for first use */
                    i = bIdx[made];
                }
            } else {
                rhi_create_pipelines(bd, nb, bp, &batch);
            }
            pb.keys = NULL;
            const double batchMs = rd__now_ms() - bt0;
            rhiPipeCounts(&st1);
            /* the batch's failures share one reason (failReason says when
               the batch had two) */
            char why[224];
            failReason(&st0, &st1, why, sizeof(why));
            if (made > 0) {
                batchTimes(bk, bms, made, first + 1, i, m, batchMs, batch.threads, "");
            }
            if (times != NULL && i < m && made > 0 &&
                (s_setPolicy.cacheEachBatch || rd__now_ms() - s_setSavedMs >= RD_SET_SAVE_MS) &&
                cacheKeptPerBatch()) {
                /* the start-up set (times: not a replay's gathered keys) on
                 * a phone or a tablet, or after every batch under a policy
                 * that asks: a desktop's set writes once, at its end (the
                 * window's write); not when the low-memory signal came
                 * before the batch's first pipeline (nothing new to write,
                 * and the system is short of memory) */
                (void)rhi_pipeline_cache_save();
                s_setSavedMs = rd__now_ms();
            }
            if (lowMidBatch) {
                /* the signal came inside the batch: pipelines `made` of the
                 * batch's `nb` are done, the set stops before the next */
                snprintf(c->budget, sizeof(c->budget),
                         "(memory budget: the system reported low memory (%s) at pipeline %u of "
                         "%u (in the batch, %u of its %u made); the rest is made as the game "
                         "needs it)",
                         lowMem, i + 1, m, made, nb);
                rd__log("pipelines: the start-up set stopped at pipeline %u of %u, inside a batch "
                        "of %u (%u made), at the system's low-memory signal (%s)",
                        i + 1, m, nb, made, lowMem);
            } else if (!perPipe && times != NULL && i < m && s_lowMemoryFn != NULL &&
                       s_lowMemoryFn(lowMem, sizeof(lowMem)) != 0) {
                /* the system reported low memory (issue 128: the Adreno
                 * 740 handheld's system took the process's pages back and
                 * ended it while its set went on): the set stops here,
                 * under any policy, before the budget's own rules (the
                 * growth rule cannot fire while the pages are taken back) */
                snprintf(c->budget, sizeof(c->budget),
                         "(memory budget: the system reported low memory (%s) after %u of %u keys; "
                         "the rest is made as the game needs it)",
                         lowMem, i, m);
            } else if (budgeted && i < m) {
                /* the policy's bound: the process's growth since the set
                 * began (the memory read before and after the batch) or a
                 * batch past RD_SET_SLOW_BATCH_MS stops the set here */
                const long afterKb = residentKb();
                const long grewMb = startKb >= 0 && afterKb >= 0 ? (afterKb - startKb) / 1024 : 0;
                if (grewMb > (long)s_setPolicy.memoryBudgetMB) {
                    snprintf(c->budget, sizeof(c->budget),
                             "(memory budget: the process grew %ld MB, from %ld to %ld MB, past "
                             "the policy's %u MB, after %u of %u keys)",
                             grewMb, startKb / 1024, afterKb / 1024, s_setPolicy.memoryBudgetMB, i,
                             m);
                } else if (batchMs > RD_SET_SLOW_BATCH_MS) {
                    snprintf(c->budget, sizeof(c->budget),
                             "(memory budget: a batch of %u took %.1f s, past %.0f s; memory %ld "
                             "to %ld MB; after %u of %u keys)",
                             nb, batchMs / 1000.0, RD_SET_SLOW_BATCH_MS / 1000.0,
                             beforeKb >= 0 ? beforeKb / 1024 : -1L,
                             afterKb >= 0 ? afterKb / 1024 : -1L, i, m);
                }
            }
            s_batchNote[0] = '\0';
            if (batch.threads > c->threads) {
                c->threads = batch.threads;
            }
            for (uint32_t j = 0; j < made; j++) {
                bool found;
                const uint32_t at = probeKey(&bk[j], &found);
                if (bms[j] > s_preLongestMs) {
                    s_preLongestMs = bms[j];
                }
                if (times) {
                    preTime(times, &bk[j], bms[j]);
                }
                if (!bp[j].id) {
                    keepPipeline(&bk[j], bp[j], at, when, why);
                    c->failed++;
                    continue;
                }
                c->compiled++;
                sizeMade[keyIsVu(&bk[j]) ? 1 : 0]++; /* issue 215's counts */
                /* the progress screen's frame may have made the same key
                   meanwhile, or filled the cache */
                if (found || s_used >= RD_PIPELINE_CACHE_MAX) {
                    rhi_destroy_pipeline(bp[j]);
                    continue;
                }
                s_keepHow = (RdPipeOrigin){RD_PIPE_MADE_BATCH,
                                           (uint8_t)(batch.threads < 255u ? batch.threads : 255u),
                                           (uint8_t)(made < 255u ? made : 255u), 0u, bms[j]};
                keepPipeline(&bk[j], bp[j], at, when, "");
            }
        }
        if (c->budget[0]) {
            break; /* the policy's bound (above): the rest on first use */
        }
        if (!pb.stop && i < m) {
            /* the frame the progress function may present is not the
               batch's */
            noteBetween(i, m);
            pb.stop = preProgress(&pb, i);
        }
    }
    s_batchNote[0] = '\0';
    c->stop = pb.stop;
    c->stoppedAt = i;
    if (sized && sizeSkipped[0] + sizeSkipped[1] > 0u && c->budget[0] == '\0' && !pb.stop) {
        /* issue 215: the set ran on with a family stopped: it stops as if
           at its first skipped key, so the rest is made on first use with
           the lazy path's batches and cache writes */
        snprintf(c->budget, sizeof(c->budget),
                 "(memory: the start-up set sized by the device's memory fall: %.150s; %u "
                 "pipelines left to first use)",
                 sizeWhy, sizeSkipped[0] + sizeSkipped[1]);
        c->stoppedAt = sizeFirstSkip < m ? sizeFirstSkip : i;
    }
    if (sized && sizeMask != 0u) {
        const uint32_t left = sizeAtStop + sizeSkipped[0] + sizeSkipped[1];
        s_sizeStopped = true;
        ico_attempt_fire(ICO_ATT_SET_SIZE, left);
        rd__log("pipelines: the start-up set sized by the device's memory fall: %u made (2D %u, "
                "VU %u), %u left to first use (%u skipped in the set: 2D %u, VU %u; %u after its "
                "stop)",
                sizeMade[0] + sizeMade[1], sizeMade[0], sizeMade[1], left,
                sizeSkipped[0] + sizeSkipped[1], sizeSkipped[0], sizeSkipped[1], sizeAtStop);
    }
    if (!pb.stop && s_progressFn != NULL && !(s_sizeOn && c->budget[0] != '\0')) {
        /* (m, m) only for a set that went to its end: a start-up set
           stopped early (its budget, the memory size rule) is closed by the
           window with the count made (rd_precreate_pipelines' return,
           diag_host.h ico_diag_set_pipelines_over; issue 215's "684 of 684"
           for 51 made) */
        s_progressFn(s_progressCtx, m, m);
    }
    if (s_activityFn != NULL) {
        s_activityFn(NULL);
    }
}

/* ------------------------------------------------- the background finisher
 * (rd.h rd_pipelines_background_start, rd_pipe_finish.h).  The start-up set
 * stopped at its policy's bound (finOffer: the keys and where it stopped);
 * the window starts the finisher when the bound was the free-memory floor
 * on a driver whose floor is the set's own need.  Each batch is begun and
 * taken after a picture (rd__pipe_finish_tick: the end of a presenting
 * replay, on the thread that draws), its compiles on low-priority workers
 * meanwhile (rhi_create_pipelines_begin); the game thread touches the
 * finisher only with the render thread idle (the display change, the
 * shutdown) or through the hold (an atomic) and the cache write
 * (finSaveTake). */
static struct {
    bool offered;       /* the set stopped at its policy's bound */
    bool on;            /* started, not ended */
    uint32_t m, cursor; /* the keys (s_finKeys) and the next one */
    RdBackgroundMemoryFn memory;
    RhiPipelineJobs *jobs;    /* the batch in flight */
    uint32_t nb, first, last; /* its keys and their places in the set (1-based) */
    RdPipeKeyInt bk[RD_FINISH_BATCH];
    RhiPipelineDesc bd[RD_FINISH_BATCH];
    RhiBindGroupLayout bl[RD_FINISH_BATCH][4];
    RhiStats st0; /* the RHI's counts at its begin (failReason) */
    double t0, floorMs, savedMs, startMs;
    uint32_t batches, made, failed, waitsFloor;
    uint32_t holds0;     /* s_finHolds at the start */
    uint32_t pollsQuiet; /* pictures a batch was still compiling, read without the backend */
    double busyMs;       /* the batches' wall time */
} s_fin;

static RdPipeKeyInt s_finKeys[RD_PIPELINE_CACHE_MAX];
/* the hold's end in microseconds of rd__now_ms, and the holds begun (a
 * hold asked while one is in force extends it, not counted) (any thread) */
static uint64_t s_finHoldUs;
static uint32_t s_finHolds;
/* a cache write is due (the game thread's rd_pipelines_lazy_tick) */
static bool s_finSave;

/* rd__finish_pick's key: -1 made (on first use meanwhile, or by an earlier
 * batch), failed or never made; else its destination-read kind */
static int finKeyKind(void *user, uint32_t i)
{
    RdPipeKeyInt tmp;
    bool found;
    (void)user;
    const RdPipeKeyInt *k = drawKey(&s_finKeys[i], &tmp);
    if (g_rd.spritePlanesOff && rd__key_is_sprite_planes(k)) {
        return -1; /* issue 161: off for the run, never created */
    }
    (void)probeKey(k, &found);
    return found ? -1 : k->dst != RHI_DST_READ_NONE;
}

static uint32_t finLeft(void)
{
    uint32_t left = 0;
    for (uint32_t i = s_fin.cursor; i < s_fin.m; i++) {
        left += finKeyKind(NULL, i) >= 0;
    }
    return left;
}

static void finOffer(const RdPipeKeyInt *keys, uint32_t m, uint32_t stoppedAt)
{
    memcpy(s_finKeys, keys, (size_t)m * sizeof(keys[0]));
    s_fin.m = m;
    s_fin.cursor = stoppedAt < m ? stoppedAt : m;
    s_fin.offered = true;
}

/* the batch in flight taken (wait: until its compiles end; else only when
 * they have): its pipelines kept as the start-up set keeps a batch's,
 * its line logged with "background" in it.  False when it goes on. */
static bool finEnd(bool wait)
{
    RhiPipeline bp[RD_FINISH_BATCH];
    float bms[RD_FINISH_BATCH];
    uint32_t threads = 1;
    if (s_fin.jobs == NULL) {
        return true;
    }
    if (!rhi_create_pipelines_end(s_fin.jobs, wait, bp, bms, &threads)) {
        return false;
    }
    s_fin.jobs = NULL;
    const double wallMs = rd__now_ms() - s_fin.t0;
    s_fin.busyMs += wallMs;
    s_fin.batches++;
    RhiStats st1;
    char why[224];
    rhiPipeCounts(&st1);
    failReason(&s_fin.st0, &st1, why, sizeof(why));
    batchTimes(s_fin.bk, bms, s_fin.nb, s_fin.first, s_fin.last, s_fin.m, wallMs, threads,
               "background ");
    for (uint32_t j = 0; j < s_fin.nb; j++) {
        bool found;
        const uint32_t at = probeKey(&s_fin.bk[j], &found);
        if (!bp[j].id) {
            if (!found) {
                keepPipeline(&s_fin.bk[j], bp[j], at, "in the background set", why);
            }
            s_fin.failed++;
            continue;
        }
        /* made on first use meanwhile (a draw that could not wait), or the
           cache filled */
        if (found || s_used >= RD_PIPELINE_CACHE_MAX) {
            rhi_destroy_pipeline(bp[j]);
            continue;
        }
        s_keepHow =
            (RdPipeOrigin){RD_PIPE_MADE_BACKGROUND, (uint8_t)(threads < 255u ? threads : 255u),
                           (uint8_t)(s_fin.nb < 255u ? s_fin.nb : 255u), 0u, bms[j]};
        keepPipeline(&s_fin.bk[j], bp[j], at, "in the background set", "");
        s_fin.made++;
    }
    s_fin.nb = 0;
    s_batchNote[0] = '\0';
    activityDone();
    if (rd__now_ms() - s_fin.savedMs >= RD_FINISH_SAVE_MS) {
        s_fin.savedMs = rd__now_ms();
        __atomic_store_n(&s_finSave, true, __ATOMIC_RELEASE);
    }
    return true;
}

static void finJoin(void)
{
    if (s_fin.jobs != NULL) {
        (void)finEnd(true);
    }
}

/* the finisher ends: its line (made, failed, the batches' time, the
 * waits) and the cache's write */
static void finStop(const char *why)
{
    finJoin();
    s_fin.on = false;
    s_fin.offered = false;
    __atomic_store_n(&s_finSave, true, __ATOMIC_RELEASE);
    rd__log("pipelines: the background set %s: %u pipelines made in %u batches, %u failed, %.1f s "
            "compiling over %.1f s since it resumed (%u waits for a late step or a slow picture, "
            "%u for the free memory; %u pictures found a batch still compiling without waiting "
            "for the submit thread); %u keys left to first use",
            why, s_fin.made, s_fin.batches, s_fin.failed, s_fin.busyMs / 1000.0,
            (rd__now_ms() - s_fin.startMs) / 1000.0,
            __atomic_load_n(&s_finHolds, __ATOMIC_RELAXED) - s_fin.holds0, s_fin.waitsFloor,
            s_fin.pollsQuiet, finLeft());
}

static void finClear(void)
{
    if (s_fin.jobs != NULL && g_rd.hasDevice) {
        /* the pipelines of the batch in flight destroyed with the cache */
        (void)rhi_create_pipelines_end(s_fin.jobs, true, NULL, NULL, NULL);
        s_fin.jobs = NULL;
        s_fin.nb = 0;
        s_batchNote[0] = '\0';
    }
    if (s_fin.on) {
        s_fin.on = false;
        rd__log("pipelines: the background set ends: the pipeline cache was cleared (%u made in "
                "%u batches)",
                s_fin.made, s_fin.batches);
    }
    s_fin.offered = false;
    s_fin.m = s_fin.cursor = 0;
}

/* a display change on a lazy run (rd__display_pipelines; the game thread,
 * the render thread idle): the finisher goes on with the new state's
 * reachable keys from their start (the old state's left are not made: a
 * draw of the new state does not ask for them).  False when it is not
 * running. */
static bool finRestart(void)
{
    if (!s_fin.on) {
        return false;
    }
    finJoin();
    const uint32_t n = rd__enumerate_reachable(s_finKeys, RD_PIPELINE_CACHE_MAX);
    s_fin.m = n < RD_PIPELINE_CACHE_MAX ? n : RD_PIPELINE_CACHE_MAX;
    s_fin.cursor = 0;
    rd__log("display change: the background set goes on with the new state's keys (%u of its %u "
            "not made yet)",
            finLeft(), n);
    return true;
}

static bool finSaveTake(void)
{
    return __atomic_exchange_n(&s_finSave, false, __ATOMIC_ACQ_REL);
}

/* the next batch begun: the set's next keys not made yet (rd__finish_pick),
 * their descriptions made here, their compiles handed to the workers */
static void finBegin(void)
{
    uint32_t idx[RD_FINISH_BATCH];
    const uint32_t n =
        rd__finish_pick(s_fin.m, &s_fin.cursor, RD_FINISH_BATCH, finKeyKind, NULL, idx);
    uint32_t nb = 0;
    for (uint32_t j = 0; j < n; j++) {
        RdPipeKeyInt tmp;
        bool dup = false;
        const RdPipeKeyInt *k = drawKey(&s_finKeys[idx[j]], &tmp);
        for (uint32_t q = 0; q < nb && !dup; q++) {
            dup = keyEqual(&s_fin.bk[q], k);
        }
        if (dup) {
            continue;
        }
        /* room for the batch and for one of the start-up set's own
           (createKeys: the pool's headroom holds one batch outside the
           cache) */
        if (s_createStopped || cacheFull(k) ||
            s_used + nb + RD_PIPE_BATCH >= RD_PIPELINE_CACHE_MAX) {
            s_fin.failed++;
            continue;
        }
        if (!pipelineDesc(k, &s_fin.bd[nb], s_fin.bl[nb])) {
            bool found;
            const uint32_t at = probeKey(k, &found);
            keepPipeline(k, (RhiPipeline){0}, at, "in the background set",
                         "its description was not made (a shader module not loaded)");
            s_fin.failed++;
            continue;
        }
        if (nb == 0) {
            s_fin.first = idx[j] + 1;
        }
        s_fin.last = idx[j] + 1;
        s_fin.bk[nb++] = *k;
    }
    if (nb == 0) {
        return; /* the next picture takes the next keys, or ends it */
    }
    {
        char a[96], z[96], mods[320];
        keyWords(&s_fin.bk[0], a, sizeof(a));
        keyWords(&s_fin.bk[nb - 1], z, sizeof(z));
        batchModules(s_fin.bk, nb, mods, sizeof(mods));
        /* the crash report's note while the batch compiles (a lazy run's
           creation puts it back after its own, activityDone; the
           watchdog's pipeline limit tells it by " in the background: ",
           port/platform/gpu_hang.c ico_pipe_note_creating); the result
           is read so gcc 14's -Wformat-truncation at -O2 sees the cut is
           meant */
        int w = snprintf(s_batchNote, sizeof(s_batchNote),
                         "creating pipelines %u-%u of %u in the background: %s to %s; %s",
                         s_fin.first, s_fin.last, s_fin.m, a, z, mods);
        (void)w;
        if (s_activityFn != NULL) {
            s_activityFn(s_batchNote);
        }
    }
    rhiPipeCounts(&s_fin.st0);
    s_fin.nb = nb;
    s_fin.t0 = rd__now_ms();
    s_fin.jobs = rhi_create_pipelines_begin(s_fin.bd, nb, RD_FINISH_THREADS, true);
    if (s_fin.jobs == NULL) {
        s_fin.nb = 0;
        s_batchNote[0] = '\0';
        activityDone();
        finStop("ends: the graphics backend has no background creation");
    }
}

uint32_t rd_pipelines_background_start(RdBackgroundMemoryFn memory)
{
    if (!g_rd.hasDevice || !s_fin.offered || s_fin.on) {
        return 0;
    }
    if (rhi_backend() != RHI_BACKEND_VULKAN) {
        rd__log("pipelines: the stopped set is not resumed in the background (the graphics API "
                "has no background creation): the rest made on first use");
        s_fin.offered = false;
        return 0;
    }
    const uint32_t left = finLeft();
    if (left == 0) {
        s_fin.offered = false;
        return 0;
    }
    s_fin.on = true;
    s_fin.memory = memory;
    s_fin.startMs = s_fin.savedMs = rd__now_ms();
    s_fin.floorMs = 0.0;
    s_fin.batches = s_fin.made = s_fin.failed = s_fin.waitsFloor = s_fin.pollsQuiet = 0;
    s_fin.holds0 = __atomic_load_n(&s_finHolds, __ATOMIC_RELAXED);
    s_fin.busyMs = 0.0;
    rd__log("pipelines: the stopped set resumes in the background (%u left, keys %u-%u of %u): "
            "batches of up to %u on %u threads at low priority, one at a time between pictures; "
            "the free memory and the system's low-memory signal asked before each, none begun "
            "for %.1f s after a late game step or a picture over %.0f ms; a draw that needs a key "
            "not made yet still makes it at once",
            left, s_fin.cursor + 1, s_fin.m, RD_FINISH_BATCH, RD_FINISH_THREADS,
            RD_FINISH_HOLD_MS / 1000.0, RD_FINISH_SLOW_MS);
    return left;
}

void rd_pipelines_background_hold(void)
{
    const double now = rd__now_ms();
    const uint64_t until = (uint64_t)((now + RD_FINISH_HOLD_MS) * 1000.0);
    const uint64_t was = __atomic_exchange_n(&s_finHoldUs, until, __ATOMIC_ACQ_REL);
    if ((double)was / 1000.0 < now) {
        __atomic_add_fetch(&s_finHolds, 1u, __ATOMIC_RELAXED);
    }
}

bool rd_pipelines_background_on(void)
{
    return s_fin.on;
}

/* rate-limited: the first 8 waits of a kind, then every 100th */
static bool finWaitLine(uint32_t n)
{
    return n <= 8u || n % 100u == 0u;
}

static bool twinBusy(void);
static int twinFakeUnmade(void);

void rd__pipe_finish_tick(double pictureMs)
{
    /* the discard-free twins' queue first (below): one background batch in
       flight at a time, its or the finisher's */
    rd__pipeline_twin_tick(false);
    if (!s_fin.on || !g_rd.hasDevice || s_gatherOn || twinBusy()) {
        return;
    }
    const double now = rd__now_ms();
    if (pictureMs > RD_FINISH_SLOW_MS) {
        rd_pipelines_background_hold(); /* the render thread's own slow picture */
    }
    RdFinishIn in;
    memset(&in, 0, sizeof(in));
    in.on = true;
    in.inflight = s_fin.jobs != NULL;
    in.finished = false;
    in.left = s_fin.cursor < s_fin.m ? s_fin.m - s_fin.cursor : 0;
    in.nowMs = now;
    in.holdMs = (double)__atomic_load_n(&s_finHoldUs, __ATOMIC_ACQUIRE) / 1000.0;
    in.floorMs = s_fin.floorMs;
    in.memory = -1;
    if (in.inflight) {
        /* taken now when its compiles have ended (end without waiting);
           one action a picture.  While some have not returned the
           backend's count says so without a call that waits for the
           submit thread's job (rhi.h RhiGpuProgress.bgPipesLeft: the one
           background set in flight is this one's; rhi_create_pipelines_end
           waits behind the call guard even to answer "not yet") */
        RhiGpuProgress gp;

        if (rhi_gpu_progress(&gp) && gp.bgPipesLeft > 0) {
            s_fin.pollsQuiet++;
            return;
        }
        (void)finEnd(false);
        return;
    }
    RdFinishStep step = rd__finish_step(&in);
    char why[128] = "";
    if (step == RD_FINISH_CHECK) {
        in.memory = s_fin.memory != NULL ? s_fin.memory(why, sizeof(why)) : 0;
        step = rd__finish_step(&in);
    }
    switch (step) {
    case RD_FINISH_STOP_SIGNAL: {
        char words[192];
        snprintf(words, sizeof(words), "ends at %s", why);
        finStop(words);
        break;
    }
    case RD_FINISH_DONE:
        finStop("is done");
        break;
    case RD_FINISH_WAIT_FLOOR:
        if (in.memory == 1) {
            s_fin.floorMs = now + RD_FINISH_FLOOR_MS;
            s_fin.waitsFloor++;
            if (finWaitLine(s_fin.waitsFloor)) {
                rd__log("pipelines: the background set waits (%s): asked again in %.0f s (%u "
                        "such waits)",
                        why, RD_FINISH_FLOOR_MS / 1000.0, s_fin.waitsFloor);
            }
        }
        break;
    case RD_FINISH_BEGIN:
        finBegin();
        break;
    default:
        break;
    }
}

/* --------------------------------------------- the discard-free twins' set
 * (rd_nodiscard.h).  A pass whose twin's pipeline is not made draws through
 * its *_nodual build and asks for the twin here (rd__pipeline_twin: queued
 * once, never made in the draw).  Between pictures (rd__pipe_finish_tick)
 * the queue's next batch is begun on the workers at low priority, as the
 * background finisher's are, and taken once its compiles have ended (the
 * batch after it begun in the same step): never waited for in play, none begun while the finisher's hold is in force (a
 * late game step, a slow picture) or while the finisher runs, and one
 * background set in flight at a time (RhiGpuProgress.bgPipesLeft counts the
 * one set in flight).  A backend without background creation
 * (rhi_create_pipelines_begin NULL: Direct3D, OpenGL) makes the batch there,
 * between pictures.  A twin's pipeline the device could not make turns the
 * twins off for the run (rd__nd_fault). */
#define RD_TWIN_QUEUE 256u
/* the bounds of the twins' background set in play: at most RD_TWIN_BATCH
   pipelines a batch, on at most RD_FINISH_THREADS workers at low priority,
   one batch in flight and none begun under the finisher's hold or while it
   runs; its cost in the 10 s line (rd__pipeline_twins_take) */
#define RD_TWIN_BATCH 8u

static struct {
    RdPipeKeyInt q[RD_TWIN_QUEUE]; /* asked for, not begun */
    uint32_t n;
    RhiPipelineJobs *jobs; /* the batch in flight */
    uint32_t nb;
    RdPipeKeyInt bk[RD_FINISH_BATCH];
    RhiPipelineDesc bd[RD_FINISH_BATCH];
    RhiBindGroupLayout bl[RD_FINISH_BATCH][4];
    RhiStats st0;
    float ms[RD_FINISH_BATCH]; /* the batch taken's driver times (-1 not known) */
    uint32_t threads;          /* its workers */
    uint32_t background;       /* made by the background's workers or here, the run */
    double t0;                 /* the batch in flight's begin (rd__now_ms) */
    /* the block's (the 10 s line's, __atomic): pipelines made, failed,
       batches, and the batches' wall time in microseconds */
    uint32_t blockMade, blockFailed, blockBatches;
    uint64_t blockUs;
} s_twin;

void rd__pipeline_twins_take(uint32_t *made, uint32_t *failed, uint32_t *batches, double *ms)
{
    *made = __atomic_exchange_n(&s_twin.blockMade, 0u, __ATOMIC_RELAXED);
    *failed = __atomic_exchange_n(&s_twin.blockFailed, 0u, __ATOMIC_RELAXED);
    *batches = __atomic_exchange_n(&s_twin.blockBatches, 0u, __ATOMIC_RELAXED);
    *ms = (double)__atomic_exchange_n(&s_twin.blockUs, 0u, __ATOMIC_RELAXED) / 1000.0;
}

static bool twinBusy(void)
{
    return s_twin.jobs != NULL;
}

RhiPipeline rd__pipeline_twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt tmp;
    bool found;
    k = drawKey(k, &tmp);
    const uint32_t at = probeKey(k, &found);
    g_rdCpu.pipeLookups++; /* the CPU phases' count (rd_cpu_phase.c) */
    if (found) {
        g_rdCpu.pipeHits++;
        const RhiPipeline p = s_cache[s_hash[at] - 1].pipe; /* a failed entry: none */
        if (p.id) {
            rd__passring_pipeline(p.id, k->vs, k->fs, k->dst);
            rd__list_draws_note(k->fs, k->gs.stencil); /* rd_list_draws.h */
        }
        return p;
    }
    if (s_gatherOn) {
        if (twinFakeUnmade() == 0) {
            gatherKey(k); /* the self-test's: made with its other keys, on the workers */
        }
        return (RhiPipeline){0};
    }
    if (!g_rd.hasDevice || s_createStopped) {
        return (RhiPipeline){0};
    }
    for (uint32_t i = 0; i < s_twin.n; i++) {
        if (keyEqual(&s_twin.q[i], k)) {
            return (RhiPipeline){0};
        }
    }
    for (uint32_t i = 0; s_twin.jobs != NULL && i < s_twin.nb; i++) {
        if (keyEqual(&s_twin.bk[i], k)) {
            return (RhiPipeline){0};
        }
    }
    if (s_twin.n < RD_TWIN_QUEUE) {
        s_twin.q[s_twin.n++] = *k;
    }
    return (RhiPipeline){0};
}

/* the batch's pipelines kept (a failed one: the twins off for the run) */
static void twinKeep(const RhiPipeline *bp)
{
    RhiStats st1;
    char why[224];
    rhiPipeCounts(&st1);
    failReason(&s_twin.st0, &st1, why, sizeof(why));
    for (uint32_t j = 0; j < s_twin.nb; j++) {
        bool found;
        const uint32_t at = probeKey(&s_twin.bk[j], &found);
        if (!bp[j].id) {
            if (!found) {
                keepPipeline(&s_twin.bk[j], bp[j], at, "in the discard-free twins' set", why);
            }
            char what[320];
            snprintf(what, sizeof(what),
                     "a twin's pipeline (program %u blend %u vs %u fs %u) could not be made in the "
                     "background (%.200s)",
                     s_twin.bk[j].gs.program, s_twin.bk[j].gs.blend, s_twin.bk[j].vs,
                     s_twin.bk[j].fs, why);
            __atomic_add_fetch(&s_twin.blockFailed, 1u, __ATOMIC_RELAXED);
            if (rd__vl_key_is_lean(s_twin.bk[j].fs)) {
                /* list 0's lean entries' (rd_vu_lean.h) */
                rd__vl_fault_of(s_twin.bk[j].gs.nodual != 0u, what);
            } else if (rd__vpm_key_is_pm(s_twin.bk[j].fs)) {
                rd__vpm_fault(what); /* the premultiplied passes' entries (rd_vu_pm.h) */
            } else if (rd__vez_key_is(s_twin.bk[j].fs)) {
                rd__vez_fault(what); /* their early twins (rd_vu_early.h) */
            } else if ((s_twin.bk[j].gs.nodual & RD_NODUAL_ONEPASS) ||
                       !(s_twin.bk[j].gs.nodual & (RD_NODUAL_NODISCARD | RD_NODUAL_FAST))) {
                /* the one-pass blend's (rd_onepass.h): its keys, and the
                   ordinary kick keys it asks for before it unfuses */
                rd__op_fault(what);
            } else if (s_twin.bk[j].gs.nodual & RD_NODUAL_FAST) {
                rd__fps_fault(what); /* the fast pixel build's (rd_fastps.h) */
            } else {
                rd__nd_fault(what);
            }
            continue;
        }
        if (found || s_used >= RD_PIPELINE_CACHE_MAX) {
            rhi_destroy_pipeline(bp[j]); /* made meanwhile (the self-test's), or no room */
            continue;
        }
        s_keepHow =
            (RdPipeOrigin){RD_PIPE_MADE_QUEUE, (uint8_t)s_twin.threads,
                           (uint8_t)(s_twin.nb < 255u ? s_twin.nb : 255u), 0u, s_twin.ms[j]};
        keepPipeline(&s_twin.bk[j], bp[j], at, "in the discard-free twins' set", "");
        s_twin.background++;
        __atomic_add_fetch(&s_twin.blockMade, 1u, __ATOMIC_RELAXED);
    }
    const double wall = rd__now_ms() - s_twin.t0;
    __atomic_add_fetch(&s_twin.blockBatches, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_twin.blockUs, (uint64_t)(wall > 0.0 ? wall * 1000.0 : 0.0),
                       __ATOMIC_RELAXED);
    s_twin.nb = 0;
    s_batchNote[0] = '\0';
    activityDone();
}

/* the batch in flight taken (wait: until its compiles end); false when it
   goes on */
static bool twinEnd(bool wait)
{
    RhiPipeline bp[RD_FINISH_BATCH];
    if (s_twin.jobs == NULL) {
        return true;
    }
    uint32_t threads = 1;
    if (!rhi_create_pipelines_end(s_twin.jobs, wait, bp, s_twin.ms, &threads)) {
        return false;
    }
    s_twin.threads = threads < 255u ? threads : 255u;
    s_twin.jobs = NULL;
    twinKeep(bp);
    return true;
}

/* the queue's next keys begun (or made here without background creation) */
static void twinBegin(void)
{
    uint32_t nb = 0, used = 0;
    for (; used < s_twin.n && nb < RD_TWIN_BATCH; used++) {
        const RdPipeKeyInt *k = &s_twin.q[used];
        bool found;
        (void)probeKey(k, &found);
        if (found || s_createStopped || cacheFull(k) ||
            s_used + nb + RD_PIPE_BATCH >= RD_PIPELINE_CACHE_MAX) {
            continue; /* made meanwhile, or no room: drawn through the *_nodual build */
        }
        if (!pipelineDesc(k, &s_twin.bd[nb], s_twin.bl[nb])) {
            bool f2;
            const uint32_t at = probeKey(k, &f2);
            keepPipeline(k, (RhiPipeline){0}, at, "in the discard-free twins' set",
                         "its description was not made (a twin's module not made)");
            continue;
        }
        s_twin.bk[nb++] = *k;
    }
    memmove(s_twin.q, s_twin.q + used, (size_t)(s_twin.n - used) * sizeof(s_twin.q[0]));
    s_twin.n -= used;
    if (nb == 0) {
        return;
    }
    {
        char mods[320];
        batchModules(s_twin.bk, nb, mods, sizeof(mods));
        /* the crash report's note while the batch compiles (as the
           finisher's: " in the background: " for the watchdog's pipeline
           limit, port/platform/gpu_hang.c ico_pipe_note_creating) */
        int w = snprintf(s_batchNote, sizeof(s_batchNote),
                         "creating %u pipelines of the %s in the background: %s", nb,
                         rd__vl_key_is_lean(s_twin.bk[0].fs) ? "lean pixel entries"
                         : rd__vpm_key_is_pm(s_twin.bk[0].fs) || rd__vez_key_is(s_twin.bk[0].fs)
                             ? "premultiplied lean entries"
                         : (s_twin.bk[0].gs.nodual & RD_NODUAL_ONEPASS) ||
                                 !(s_twin.bk[0].gs.nodual & (RD_NODUAL_NODISCARD | RD_NODUAL_FAST))
                             ? "one-pass blend"
                         : (s_twin.bk[0].gs.nodual & RD_NODUAL_FAST) ? "fast pixel build"
                                                                     : "discard-free twins",
                         mods);
        (void)w;
        if (s_activityFn != NULL) {
            s_activityFn(s_batchNote);
        }
    }
    rhiPipeCounts(&s_twin.st0);
    s_twin.nb = nb;
    s_twin.t0 = rd__now_ms();
    s_twin.jobs = rhi_create_pipelines_begin(s_twin.bd, nb, RD_FINISH_THREADS, true);
    if (s_twin.jobs == NULL) {
        /* no background creation on this backend: made here, between
           pictures */
        RhiPipeline bp[RD_FINISH_BATCH];
        for (uint32_t j = 0; j < nb; j++) {
            const double t0 = rd__now_ms();
            bp[j] = rhi_create_pipeline(&s_twin.bd[j]);
            s_twin.ms[j] = (float)(rd__now_ms() - t0);
        }
        s_twin.threads = 1;
        twinKeep(bp);
    }
}

/* a unit that asks for pipelines through the queue is on: the discard-free
   twins, the fast build, the one-pass blend, the lean entries, the
   premultiplied passes' entries (rd_vu_pm.h: on with the lean entries off,
   their keys were queued and never made) */
static bool twinUsers(void)
{
    return rd__nd_on() || rd__fps_on() || rd__op_on() || rd__vl_on() || rd__vpm_on();
}

void rd__pipeline_twin_tick(bool wait)
{
    if (!g_rd.hasDevice || s_gatherOn) {
        return;
    }
    if (s_twin.jobs != NULL) {
        if (!wait) {
            /* taken once its compiles have returned, without a call that
               waits for the submit thread (the finisher's rule) */
            RhiGpuProgress gp;
            if (rhi_gpu_progress(&gp) && gp.bgPipesLeft > 0) {
                return;
            }
        }
        if (!twinEnd(wait)) {
            return;
        }
        /* the batch taken: the next one begun in the same step (below), so
           the workers are not left idle for a picture between batches
           (rc50: the title's lean and premultiplied passes kept vu_np_ps
           for some 150 pictures while the queue drained one batch every
           other picture); still never waited for in play */
    }
    if (s_twin.n == 0 || s_fin.on || s_fin.jobs != NULL || !twinUsers()) {
        return;
    }
    if (!wait && (double)__atomic_load_n(&s_finHoldUs, __ATOMIC_ACQUIRE) / 1000.0 > rd__now_ms()) {
        return; /* the finisher's hold: a late game step or a slow picture */
    }
    if (twinFakeUnmade() == 1) {
        return; /* the tests' queue that never makes them */
    }
    twinBegin();
    if (wait) {
        (void)twinEnd(true);
        /* the tests' waited path (ICO_RD_VU_NODISCARD=1, rd__nd_replay_begin):
           the whole queue, a batch at a time, so the next replay draws every
           pass the CPU gives a twin through it (play: one batch a picture) */
        while (s_twin.n > 0 && s_twin.jobs == NULL && twinUsers() && !s_createStopped) {
            twinBegin();
            (void)twinEnd(true);
        }
    }
}

/* the tests' fake (rd_nodiscard.h rd__pipeline_twin_make_all; no setting):
 * ICO_RD_TWIN_FAKE_UNMADE=once  the first waited make of a start-up check
 *                               makes nothing (the phone's queue that had
 *                               not made them yet), the next ones do;
 *                               =1  none makes anything (a queue that never
 *                               makes them);
 * either way a gathering replay does not name a twin's key (the phone's
 * check frames, whose own pipelines are not made while they gather: the
 * entry's hook is reached only once they are, in a later replay); under =1
 * the queue's own step begins no batch either */
static int twinFakeUnmade(void)
{
    static int s_mode = -1;
    if (s_mode < 0) {
        const char *e = getenv("ICO_RD_TWIN_FAKE_UNMADE");
        s_mode = e == NULL ? 0 : strcmp(e, "once") == 0 ? 2 : strcmp(e, "1") == 0 ? 1 : 0;
    }
    return s_mode;
}

uint32_t rd__pipeline_twin_queued(void)
{
    return s_twin.n + (s_twin.jobs != NULL ? s_twin.nb : 0u);
}

uint32_t rd__pipeline_twin_make_all(void)
{
    if (!g_rd.hasDevice || s_gatherOn) {
        return rd__pipeline_twin_queued();
    }
    const int fake = twinFakeUnmade();
    static bool s_fakedOnce;
    if (fake == 1 || (fake == 2 && !s_fakedOnce)) {
        s_fakedOnce = true;
        return rd__pipeline_twin_queued(); /* the tests: nothing made this time */
    }
    finJoin(); /* one background set in flight at a time */
    (void)twinEnd(true);
    /* every queued key, a batch at a time, whatever unit is on (a start-up
       check's own keys: twinUsers counts the units on in play, not the one
       whose check runs) and whatever the finisher's hold */
    while (s_twin.n > 0 && s_twin.jobs == NULL && !s_createStopped) {
        const uint32_t before = s_twin.n;
        twinBegin();
        (void)twinEnd(true);
        if (s_twin.n >= before) {
            break; /* nothing taken from the queue: no room */
        }
    }
    return rd__pipeline_twin_queued();
}

bool rd__pipeline_origin(uint32_t id, RdPipeOrigin *out)
{
    memset(out, 0, sizeof(*out));
    out->ms = -1.0f;
    if (id == 0u) {
        return false;
    }
    for (uint32_t i = 0; i < s_used; i++) {
        if (s_cache[i].pipe.id == id) {
            *out = s_origin[i];
            if (out->how == RD_PIPE_MADE_UNKNOWN) {
                out->ms = -1.0f;
            }
            return true;
        }
    }
    return false;
}

/* the batch in flight ended (its pipelines destroyed), the queue emptied */
void rd__pipeline_twin_forget_queued(void)
{
    s_twin.n = 0; /* the batch in flight, if any, is taken as before */
}

static void twinClear(void)
{
    if (s_twin.jobs != NULL && g_rd.hasDevice) {
        (void)rhi_create_pipelines_end(s_twin.jobs, true, NULL, NULL, NULL);
        s_batchNote[0] = '\0';
    }
    s_twin.jobs = NULL;
    s_twin.nb = 0;
    s_twin.n = 0;
}

/* every made pipeline whose key has a bit of mask destroyed (the queue
   emptied first) */
static uint32_t dropBits(uint8_t mask)
{
    twinClear();
    uint32_t n = 0;
    for (uint32_t i = 0; i < s_used && g_rd.hasDevice; i++) {
        if ((s_cache[i].key.gs.nodual & mask) && s_cache[i].pipe.id) {
            rhi_destroy_pipeline(s_cache[i].pipe);
            s_cache[i].pipe = (RhiPipeline){0}; /* a failed entry: never asked for again */
            s_count--;
            n++;
        }
    }
    return n;
}

uint32_t rd__pipeline_drop_twins(void)
{
    return dropBits(RD_NODUAL_NODISCARD); /* with the fast build's discard-free form */
}

uint32_t rd__pipeline_drop_fast(void)
{
    return dropBits(RD_NODUAL_FAST);
}

static uint32_t countBits(uint8_t want, uint8_t mask)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < s_used; i++) {
        n += (s_cache[i].key.gs.nodual & mask) == want && s_cache[i].pipe.id ? 1u : 0u;
    }
    return n;
}

uint32_t rd__pipeline_count_twins(void)
{
    /* the discard-free twins' own, the fast build's discard-free form not
       among them */
    return countBits(RD_NODUAL_NODISCARD, RD_NODUAL_NODISCARD | RD_NODUAL_FAST);
}

uint32_t rd__pipeline_count_fast(void)
{
    return countBits(RD_NODUAL_FAST, RD_NODUAL_FAST);
}

uint32_t rd__pipeline_count_onepass(void)
{
    return countBits(RD_NODUAL_ONEPASS, RD_NODUAL_ONEPASS);
}

uint32_t rd__pipeline_twins_background(void)
{
    return s_twin.background;
}

uint32_t rd__pipeline_mark(void)
{
    return s_used;
}

uint32_t rd__pipeline_forget_since(uint32_t mark)
{
    if (mark >= s_used) {
        return 0;
    }
    if (g_rd.hasDevice) {
        rhi_wait_idle(); /* none of them in flight */
    }
    uint32_t n = 0;
    for (uint32_t i = mark; i < s_used; i++) {
        if (s_cache[i].pipe.id) {
            if (g_rd.hasDevice) {
                rhi_destroy_pipeline(s_cache[i].pipe);
            }
            s_count--;
            n++;
        } else if (s_failedCount > 0u) {
            s_failedCount--;
        }
    }
    /* the entries after the mark gone (made again when a draw asks), the
       index over the rest rebuilt */
    s_used = mark;
    memset(s_hash, 0, sizeof(s_hash));
    for (uint32_t i = 0; i < s_used; i++) {
        bool found;
        const uint32_t at = probeKey(&s_cache[i].key, &found);
        s_hash[at] = (uint16_t)(i + 1u);
    }
    return n;
}

/* the pipelines line's words for the dynamic state in force
 * (rd__key_dynamic_normalise) */
static const char *dynamicWords(void)
{
    return g_rd.dynDepth && g_rd.dynBlend ? " (dynamic depth, blend)"
           : g_rd.dynDepth                ? " (dynamic depth)"
           : g_rd.dynBlend                ? " (dynamic blend)"
                                          : "";
}

uint32_t rd_precreate_pipelines(void)
{
    static RdPipeKeyInt keys[RD_PIPELINE_CACHE_MAX];
    if (!g_rd.hasDevice) {
        /* logged, so a call before rd_init does not pass unnoticed */
        rd__log("rd_precreate_pipelines without a device (before rd_init?): nothing created");
        return 0;
    }
    const double t0 = rd__now_ms();
    const uint32_t before = s_count;
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_CACHE_MAX);
    /* n counts the whole set, keys[] holds the first RD_PIPELINE_CACHE_MAX:
     * only those are created, and the progress counts to them */
    const uint32_t m = n < RD_PIPELINE_CACHE_MAX ? n : RD_PIPELINE_CACHE_MAX;
    /* the set against the RHI's pool: the cache holds the pool less its
       headroom (rhi_pipeline_pool.h), so a set inside the cache is inside
       the pool */
    rd__log("pipelines: the start-up set's %u keys (pool %d: the cache's %d and %d for the "
            "pipelines made outside it; %u already made)",
            n, RHI_PIPELINE_POOL_MAX, RD_PIPELINE_CACHE_MAX, RHI_PIPELINE_POOL_HEADROOM, s_count);
    {
        /* the set's families (rd__pipe_key_family): which part of it grew or shrank is
         * in a reporter's log */
        uint32_t fam[RD_KF_COUNT];
        (void)rd__pipe_family_counts(keys, n, m, fam);
        char w[160];
        size_t at = 0;
        w[0] = '\0';
        for (int f = 0; f < RD_KF_COUNT && at < sizeof(w); f++) {
            const int put = snprintf(w + at, sizeof(w) - at, "%s%s %u", f ? ", " : "",
                                     rd__pipe_family_name((RdKeyFamily)f), fam[f]);
            at += put > 0 ? (size_t)put : 0;
        }
        char sh[160];
        rd__sheet_set_words(sh, sizeof(sh));
        rd__log("pipelines: the start-up set by family: %s; %s", w, sh);
        /* the native draw's keys among them (rd_mesh.c enumerateVuDraws), the
           whole set against the cache it must fit (second review M5: a set
           past it leaves its last families to first use) */
        uint32_t nat = 0;
        for (uint32_t i = 0; i < m; i++) {
            nat += rd__vs_is_native(keys[i].vs) ? 1u : 0u;
        }
        if (rd_native_draw_on()) {
            rd__log("native draw: %u of the start-up set's %u keys are the native draw's (the "
                    "cache holds %d%s)",
                    nat, n, (int)RD_PIPELINE_CACHE_MAX,
                    n > m ? "; the set is past it: its last keys are made on first use" : "");
        }
    }
    rd__uber_set_line(n); /* GS state as shader data: the set it replaces */
    if (n > m) {
        rd__log("pipelines: the reachable set has %u keys, more than the %u the cache holds: "
                "the first %u are created",
                n, (unsigned)RD_PIPELINE_CACHE_MAX, m);
    }
    static PreTimes times;
    memset(&times, 0, sizeof(times));
    s_preLongestMs = 0.0f;
    s_setSavedMs = t0;
    PreCounts c;
    if (policySet()) {
        char pol[160];
        policyText(pol, sizeof(pol));
        rd__log("pipelines: the start-up set's policy: %s; with a budget the set stops past it or "
                "after a batch over %.0f s, the rest made on first use",
                pol, RD_SET_SLOW_BATCH_MS / 1000.0);
    }
    if (s_lowMemoryFn != NULL) {
        rd__log("pipelines: the start-up set stops at the system's low-memory signal (asked after "
                "each batch), the rest made on first use");
    }
    if (carefulSet()) {
        /* issue 161: the sprite planes builds last, each a batch of its
           own (createKeys), the cache written before each */
        const uint32_t moved = planesLast(keys, m);
        if (moved) {
            rd__log("pipelines: the careful set makes its %u sprite planes builds last, one a "
                    "batch (the cache written before each; a start that ends inside one leaves "
                    "the family out from then on)",
                    moved);
        }
    }
    /* issue 123: resumed where an earlier start's set stopped for memory
       (rd_set_pipeline_resume): from at, in smaller batches; the keys
       before it left to the pipeline cache, or made after the rest */
    static RdPipeKeyInt rot[RD_PIPELINE_CACHE_MAX];
    const RdPipeKeyInt *setKeys = keys;
    uint32_t setN = m, base = 0;
    s_setStopped = false;
    s_setBatchCap = 0;
    if (s_resume.armed) {
        const uint32_t pol = s_setPolicy.batch > 0u && s_setPolicy.batch < RD_PIPE_BATCH
                                 ? s_setPolicy.batch
                                 : RD_PIPE_BATCH;
        const uint32_t half = s_resume.batch > 0u ? s_resume.batch : pol / 2u;
        base = s_resume.at < m ? s_resume.at : 0u;
        s_setBatchCap = half > 4u ? half : 4u; /* pipe_resume.h's floor */
        if (base > 0u && s_resume.skipBefore) {
            setKeys = keys + base;
            setN = m - base;
        } else if (base > 0u) {
            memcpy(rot, keys + base, (size_t)(m - base) * sizeof(keys[0]));
            memcpy(rot + (m - base), keys, (size_t)base * sizeof(keys[0]));
            setKeys = rot;
        }
        rd__log("pipelines: the start-up set resumes at pipeline %u of %u after an earlier "
                "start's stop for memory, in batches of %u (the set's own %u)%s",
                base + 1u, m, s_setBatchCap < pol ? s_setBatchCap : pol, pol,
                base == 0u            ? ""
                : s_resume.skipBefore ? "; the pipelines before it are left to first use (the "
                                        "pipeline cache file holds them)"
                                      : "; the pipelines before it are made after the rest");
        s_resume.armed = false;
    }
    s_sizeOn = true; /* issue 215: the window's ask (rd_set_set_size_fn) */
    createKeys(setKeys, setN, false, &times, &c);
    s_sizeOn = false;
    s_setBatchCap = 0;
    if (c.budget[0]) {
        /* where it stopped in the set's own order (the rotation undone),
           for the next start's resume (the window's activity file) */
        s_setStopped = true;
        s_setStop.at =
            setKeys == keys + base && base > 0u ? base + c.stoppedAt : (base + c.stoppedAt) % m;
        s_setStop.total = m;
        s_setStop.batch = s_setBatchUsed;
        snprintf(s_setStop.why, sizeof(s_setStop.why), "%s", c.budget);
    }
    if (c.stop) {
        rd__log("pipelines: the start-up set stopped at %u of %u (the game is closing)",
                c.stoppedAt, setN);
    }
    const double ms = rd__now_ms() - t0;
    s_startupSet = true;
    rd__log("pipelines: %u of the reachable set's %u created at start-up%s in %.1f ms (%u "
            "failed); %u compiled on %u thread%s, the longest %.2f s",
            s_count - before, n, dynamicWords(), ms, c.failed, c.compiled, c.threads,
            c.threads == 1 ? "" : "s", (double)s_preLongestMs / 1000.0);
    if (c.budget[0]) {
        /* the careful policy's bound: the rest as the frames first need
           them, each batch of them written to the cache */
        rd_pipelines_lazy(c.budget);
        /* the window may finish the rest in the background (a stop at the
           free-memory floor: rd_pipelines_background_start) */
        finOffer(setKeys, setN, c.stoppedAt);
    }
    if (c.compiled) {
        preTimesLog(&times);
    }
    return s_count - before;
}

bool rd__pipeline_gathering(void)
{
    return s_gatherOn;
}

void rd__pipeline_gather(bool on)
{
    s_gatherOn = on;
    if (on) {
        s_gatherN = 0;
    }
}

uint32_t rd__pipeline_gathered(RdPipeKeyInt *out, uint32_t max)
{
    const uint32_t m = s_gatherN < max ? s_gatherN : max;
    memcpy(out, s_gather, (size_t)m * sizeof(out[0]));
    return m;
}

uint32_t rd__pipeline_create_gathered(bool *stopped)
{
    const double t0 = rd__now_ms();
    const uint32_t before = s_count, m = s_gatherN;
    PreCounts c;
    s_gatherOn = false;
    *stopped = false;
    if (m == 0 || !g_rd.hasDevice) {
        s_gatherN = 0;
        return 0;
    }
    createKeys(s_gather, m, true, NULL, &c);
    s_gatherN = 0;
    *stopped = c.stop != 0;
    rd__log("pipelines: %u of the %u keys a replay asked for created in %.1f ms (%u failed); "
            "%u compiled on %u thread%s%s",
            s_count - before, m, rd__now_ms() - t0, c.failed, c.compiled, c.threads,
            c.threads == 1 ? "" : "s", c.stop ? "; stopped (the game is closing)" : "");
    return m;
}

/* The display change's progress function (rd_set_display_progress) */
static RdPipelineProgressFn s_displayFn;
static void *s_displayCtx;

void rd_set_display_progress(RdPipelineProgressFn fn, void *ctx)
{
    s_displayFn = fn;
    s_displayCtx = fn != NULL ? ctx : NULL;
}

/* A display change (rd_core.c rd_begin_frame, after the settings and the
 * targets): the reachable set of the new state (rd__enumerate_reachable:
 * the preset, the scene scale and with it the no-planes twins, rd_pixel_plan.c)
 * against the cache, the keys it lacks made as the start-up set makes its
 * keys (createKeys: in batches on the driver's threads, under the window's
 * policy, the display change's progress function running between and
 * while they compile), before the first replay at the new state draws
 * through them.  Only after a start-up set (the window's runs; a run on
 * first use, rd_pipelines_lazy, stays one).  On a PowerVR DXT-48 phone
 * Original -> Enhanced at 2364x1080 (2.8125 x 2.41) made the vu_np_ps twins
 * on first use at 640-700 ms each on the main thread and the game stopped.
 * logAlways: a line when nothing was missing too (the targets were made
 * again). */
void rd__display_pipelines(bool logAlways)
{
    static RdPipeKeyInt keys[RD_PIPELINE_CACHE_MAX];
    static RdPipeKeyInt miss[RD_PIPELINE_CACHE_MAX];
    if (!g_rd.hasDevice || !s_startupSet || s_lazy.on) {
        if (g_rd.hasDevice && s_lazy.on && finRestart()) {
            return; /* the background set goes on with the new state's keys */
        }
        if (logAlways && g_rd.hasDevice && s_lazy.on) {
            rd__log("display change: pipelines made on first use (no start-up set on this run)");
        }
        return;
    }
    const double t0 = rd__now_ms();
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_CACHE_MAX);
    const uint32_t m = n < RD_PIPELINE_CACHE_MAX ? n : RD_PIPELINE_CACHE_MAX;
    uint32_t k = 0;
    for (uint32_t i = 0; i < m; i++) {
        RdPipeKeyInt tmp;
        bool found;
        (void)probeKey(drawKey(&keys[i], &tmp), &found);
        if (!found) {
            miss[k++] = keys[i];
        }
    }
    if (k == 0) {
        if (logAlways) {
            rd__log("display change: 0 pipelines of the new state made in 0 batches, %.1f ms (its "
                    "%u keys made already)",
                    rd__now_ms() - t0, n);
        }
        return;
    }
    const uint32_t before = s_count;
    const RdPipelineProgressFn fn = s_progressFn;
    void *const ctx = s_progressCtx;
    static PreTimes times;
    PreCounts c;
    memset(&times, 0, sizeof(times));
    s_setSavedMs = t0;
    s_progressFn = s_displayFn;
    s_progressCtx = s_displayCtx;
    createKeys(miss, k, false, &times, &c);
    s_progressFn = fn;
    s_progressCtx = ctx;
    rd__log("display change: %u pipelines of the new state made in %u batches, %.1f ms (%u of its "
            "%u keys missing, %u failed; %u compiled on %u thread%s, the longest %.2f s)%s%s",
            s_count - before, c.batches, rd__now_ms() - t0, k, n, c.failed, c.compiled, c.threads,
            c.threads == 1 ? "" : "s", times.n ? (double)times.ms[0] / 1000.0 : 0.0,
            c.stop ? "; stopped (the game is closing): the rest on first use" : "",
            c.budget[0] ? "; stopped at the policy's budget: the rest on first use" : "");
    if (c.budget[0]) {
        rd__log("display change: %s", c.budget);
    }
    if (c.compiled) {
        preTimesLog(&times);
    }
    if (!c.stop && cacheKeptPerBatch()) {
        (void)rhi_pipeline_cache_save(); /* the next change, or start, finds them */
    }
}

uint32_t rd__pipeline_count(void)
{
    return s_count;
}

uint32_t rd_pipeline_count(void)
{
    return s_count;
}

void rd_pipelines_lazy(const char *why)
{
    memset(&s_lazy, 0, sizeof(s_lazy));
    s_lazy.on = true;
    s_lazySetMade = false;
    rd__log("pipelines: no start-up set %s: pipelines are made as the game needs them%s",
            why != NULL && why[0] != '\0' ? why : "(no reason given)", dynamicWords());
    rd__log("pipelines: the pipeline cache holds %llu KB at the start; it is written after each "
            "batch of new pipelines (%.1f s without one, or %.1f s after the batch's first)",
            (unsigned long long)((rhi_pipeline_cache_size() + 1023u) / 1024u),
            RD_LAZY_QUIET_MS / 1000.0, RD_LAZY_BATCH_MS / 1000.0);
}

/* the open lazy batch closed: the cache written, then its line ("lazy
 * batch 3, pipelines 41-57 of this run (compiler E031.41.03.47): 17
 * pipelines 0.02-0.61 s, mean 0.14 s, over 1.8 s; memory 210 MB (most 214
 * MB), pipeline cache 3104 KB; slowest 0.61 s program ... (font_sheet_ps
 * ...)") to the log and the activity file (rd_set_batch_fn) */
/* The lazy batch's keys by family and how many of them the start-up set
 * holds (lazyCount): "; by family program 12, vu 17; 27 of them in the
 * start-up set" (issue 123: a resumed set made before play would have made
 * those; one outside it is a key only a frame's walk reaches) */
static void lazyBatchKeys(char *out, size_t size)
{
    size_t at = 0;
    out[0] = '\0';
    for (int f = 0; f < RD_KF_COUNT && at < size; f++) {
        if (s_lazy.fam[f] != 0) {
            const int put = snprintf(out + at, size - at, "%s %s %u", at ? "," : "; by family",
                                     rd__pipe_family_name((RdKeyFamily)f), s_lazy.fam[f]);
            at += put > 0 ? (size_t)put : 0;
        }
    }
    if (at < size) {
        const int put =
            snprintf(out + at, size - at, "; %u of them in the start-up set", s_lazy.inSet);
        (void)put;
    }
}

static void lazyBatchEnd(double now)
{
    char line[600], mem[96], w[96], mods[160], fams[192];
    (void)rhi_pipeline_cache_save();
    memoryText(mem, sizeof(mem));
    keyWords(&s_lazy.slow, w, sizeof(w));
    keyModules(&s_lazy.slow, mods, sizeof(mods));
    lazyBatchKeys(fams, sizeof(fams));
    s_lazy.batches++;
    snprintf(line, sizeof(line),
             "lazy batch %u, pipelines %u-%u of this run (compiler %s): %u pipelines %.2f-%.2f "
             "s, mean %.2f s, over %.1f s; %s; slowest %.2f s %s (%s)",
             s_lazy.batches, s_lazy.made - s_lazy.n + 1, s_lazy.made,
             s_compiler[0] ? s_compiler : "unnamed by the driver", s_lazy.n, s_lazy.lo / 1000.0,
             s_lazy.hi / 1000.0, s_lazy.sum / s_lazy.n / 1000.0, (now - s_lazy.t0) / 1000.0, mem,
             s_lazy.slowMs / 1000.0, w, mods);
    {
        /* the family words after it, cut at the line's end (copied by
           hand: a format with them all made gcc 14's -Wformat-truncation
           at -O1 with fortify see a possible cut) */
        size_t len = strlen(line);
        for (size_t i = 0; fams[i] != '\0' && len + 1 < sizeof(line); i++) {
            line[len++] = fams[i];
        }
        line[len] = '\0';
    }
    s_lazy.n = 0;
    if (s_batchFn != NULL) {
        s_batchFn(line);
    }
    rd__log("pipelines: compiled %s", line);
}

static bool finSaveTake(void);

void rd_pipelines_lazy_tick(void)
{
    if (g_rd.hasDevice && finSaveTake()) {
        /* the background set's pipelines in the file (every
           RD_FINISH_SAVE_MS and at its end), on this thread as a lazy
           batch's */
        (void)rhi_pipeline_cache_save();
    }
    if (!s_lazy.on || s_lazy.n == 0 || !g_rd.hasDevice) {
        return;
    }
    const double now = rd__now_ms();
    if (now - s_lazy.tLast < RD_LAZY_QUIET_MS && now - s_lazy.t0 < RD_LAZY_BATCH_MS) {
        return;
    }
    lazyBatchEnd(now);
}

/* the i-th made pipeline's key (failed entries skipped: a walk only
 * when there are any, which the tests that call this never have) */
const RdPipeKeyInt *rd__pipeline_key_at(uint32_t i)
{
    if (i >= s_count) {
        return NULL;
    }
    if (s_failedCount == 0) {
        return &s_cache[i].key;
    }
    for (uint32_t e = 0; e < s_used; e++) {
        if (s_cache[e].pipe.id && i-- == 0) {
            return &s_cache[e].key;
        }
    }
    return NULL;
}

/* ------------------------------------------------ the VU modules
 * docs/port/PIPELINES.md, "The fallback entries": every device draws the VU
 * programs through one module set, the record path's (vu_main_vs,
 * vu_particle_main_vs, the pre-pass's and the stages' point entries), with
 * the region rule's every step.  A draw the record path cannot take (past
 * the record, a stage pipeline that could not be made, a failed self-test,
 * the pre-pass off) draws the old way, through its program's own entry
 * with vu_ps: vu_X_vs (the extended build), or on a
 * device of the table (RhiLimits.vuFallbackPlain, the device table's row
 * adreno-740-qualcomm) and under Mesa's Turnip driver (rd__driver_is_turnip,
 * the row turnip, issue 163)
 * vu_X_plain_vs (ICO_VU_PLAIN: no card test, no tick cameras), as
 * [dev] vu_set = plain (ICO_RD_VU_SET=plain), ICO_RD_VU_PLAIN=1 or the
 * host (rd_set_vu_plain_only) ask anywhere (rd__vu_set_choose);
 * [dev] vu_set = extended (ICO_RD_VU_SET=extended) or ICO_RD_VU_EXTENDED=1
 * gives the extended ones whatever the others say.
 * One choice a run (g_rd.vsFallback), no key field: the program entries'
 * keys are in the start-up set only when the pre-pass is off. */
/* Whether the picture is not the PS2's out of the box, the Original preset
 * on a 4:3 frame at 1x (ICO_VU_EXTENDED; the region rule, vu_common.hlsli
 * vu_region_rule): the Enhanced preset, a frame wider than 4:3 or a scene
 * scale above 1.  Out of the box the PS2's behaviour stays; any other
 * state draws what a game made for that picture would draw (RENDER.md
 * "Strip joining").  rd_mesh.c asks it too, when it records a draw (the
 * card verdicts, RdVuCards). */
bool rd__vu_extended(void)
{
    return g_rd.settings.preset != RD_PRESET_ORIGINAL || g_rd.gsW > ICO_SH_FRAME_BASE_W ||
           g_rd.sceneSx > 1.0f || g_rd.sceneSy > 1.0f;
}

/* [dev] region_rule (ICO_RD_REGION_RULE): camera (unset, the default) or
 * ps2; anything else is camera, logged.  Read at each device start
 * (rd__vu_policy_init: a test may start the renderer under both), and on
 * the first ask without one (the record-only renderer) */
static int s_regionCamera = -1;

static void regionRuleRead(void)
{
    const char *e = getenv("ICO_RD_REGION_RULE");
    s_regionCamera = !(e && strcmp(e, "ps2") == 0);
    if (e && e[0] && strcmp(e, "ps2") != 0 && strcmp(e, "camera") != 0) {
        rd__log("region rule: ICO_RD_REGION_RULE=%s is not camera or ps2: camera", e);
    }
}

bool rd__region_camera(void)
{
    if (s_regionCamera < 0) {
        regionRuleRead();
    }
    return s_regionCamera != 0;
}

static char s_vuHostWhy[128];

void rd_set_vu_plain_only(const char *reason)
{
    snprintf(s_vuHostWhy, sizeof(s_vuHostWhy), "%s", reason != NULL ? reason : "");
}

const char *rd_vu_plain_only(void)
{
    return g_rd.vuFallbackPlain ? g_rd.vuPlainWhy : NULL;
}

static bool envOn(const char *name)
{
    const char *v = getenv(name);
    return v != NULL && v[0] != '\0' && v[0] != '0';
}

/* the largest of the vertex modules ids[0..n) as pipelineDesc picks them
 * (keyVsName): its name and size */
static uint32_t vuLargest(const uint8_t *ids, uint32_t n, char *name, size_t size)
{
    uint32_t best = 0;
    name[0] = '\0';
    for (uint32_t i = 0; i < n; i++) {
        RdPipeKeyInt k;
        char nm[64];
        memset(&k, 0, sizeof(k));
        k.vs = ids[i];
        keyVsName(&k, nm, sizeof(nm));
        const uint32_t w = rd__shader_words(nm);
        if (w > best) {
            best = w;
            snprintf(name, size, "%s", nm);
        }
    }
    if (!name[0]) {
        snprintf(name, size, "none in this build");
    }
    return best;
}

int rd_pipeline_cache_file(char *out, size_t cap)
{
    static uint64_t key;
    static bool made;
    if (!made) {
        RdCacheKey k;
        rd_cache_key_begin(&k, RD_PIPELINE_CACHE_FORMAT);
        for (unsigned i = 0; i < g_icoShaderCount; i++) {
            /* the zero-area cull's rule-stage builds (rd_vu_zero.h) and the
               discard-free twins (rd_nodiscard.h, "_nodual_nd") and the fast
               pixel builds (rd_fastps.h, "_nodual_fast", "_nodual_fast_nd")
               left out:
               with them the file's name is the build's without them, so a
               device keeps the cache it had (the driver's own cache checks
               each module it holds) */
            const size_t nl = strlen(g_icoShaders[i].name);
            if (strncmp(g_icoShaders[i].name, "vu_tri_rule_zero_", 17) == 0 ||
                (nl > 10 && strcmp(g_icoShaders[i].name + nl - 10, "_nodual_nd") == 0) ||
                strstr(g_icoShaders[i].name, "_nodual_fast") != NULL) {
                continue;
            }
            rd_cache_key_module(&k, g_icoShaders[i].name, g_icoShaders[i].stage,
                                g_icoShaders[i].spirv, g_icoShaders[i].spirv_len);
        }
        key = rd_cache_key_end(&k);
        made = true;
    }
    return rd_cache_file_name(out, cap, key);
}

uint32_t rd__shader_words(const char *name)
{
    const IcoShaderBlob *b = name ? ico_find_shader(name) : NULL;
    return b ? (uint32_t)(b->spirv_len / 4u) : 0u;
}

uint32_t rd__shader_instructions(const char *name)
{
    /* SPIR-V: a five-word header, then each instruction's first word
     * holds its word count in the high half */
    const IcoShaderBlob *b = name ? ico_find_shader(name) : NULL;
    if (!b || b->spirv_len < 20u) {
        return 0u;
    }
    const uint32_t words = (uint32_t)(b->spirv_len / 4u);
    uint32_t n = 0;
    for (uint32_t at = 5; at < words; n++) {
        uint32_t w;
        memcpy(&w, (const uint8_t *)b->spirv + (size_t)at * 4u, 4);
        const uint32_t len = w >> 16;
        if (len == 0) {
            break; /* not SPIR-V as expected: the count so far */
        }
        at += len;
    }
    return n;
}

void rd__vu_set_choose(const RhiLimits *lim, bool envPlain, bool envExtended, const char *hostWhy,
                       RdVuSetChoice *out)
{
    memset(out, 0, sizeof(*out));
    out->kind = "extended set (no device-table row, no Turnip driver, no lost start, no [dev] "
                "setting asks for the plain one)";
    out->brief = "";
    if (lim && lim->vuFallbackPlain) {
        snprintf(out->why, sizeof(out->why), "on this device (%s)", lim->vuFallbackPlain);
        out->kind = "plain set by the device table";
        out->brief = lim->vuFallbackPlain;
        out->noBeside = true;
    } else if (rd__driver_is_turnip(lim)) {
        /* The shape of a gate on the Mesa version (lim->mesa, parsed from the
         * driver's driverInfo, logged in the profile line's "turnip:" note):
         * this branch would read `rd__driver_is_turnip(lim) &&
         * !turnip_sliver_fixed(&lim->mesa)`, true for a build that is not
         * known fixed, where turnip_sliver_fixed is true for a version a
         * device test showed free of the sliver with the extended set ([dev]
         * vu_set = extended on a 740 or 750: Mesa 25.x, "-devel" builds
         * included, are unverified).  No version is known fixed yet, so the
         * plain set stays for every Turnip, a build that names no version
         * included; a build of Mesa's main branch ("-devel") is a version
         * between two releases, so the gate would name the build's commit
         * with it, not the number alone.
         *
         * Mesa's Turnip on an Adreno: a skinned draw's vertex thrown far off
         * Ico showed as a sliver through the extended set's clipped
         * triangles between ticks (issue 163).  The plain set drops a
         * triangle that fails the region test and reaches into the picture
         * (VU_RULE_DROP) where the extended one draws it clipped
         * (VU_RULE_STRIP), so it hides such a vertex as the stock driver's
         * row does; it does not remove its cause.  Turnip loses the card
         * test and the tick cameras' re-test on the fallback's draws. */
        snprintf(out->why, sizeof(out->why),
                 "(Turnip driver: the extended set's clipped triangles showed a stray vertex "
                 "there, issue 163; [dev] vu_set = extended asks for the extended one)");
        out->kind = "plain set";
        /* the turnip row's reason (port/rhi/rhi_device_table.c: "Turnip
           driver, issue 163") */
        const char *brief = rd_device_rows_reason("turnip", RHI_DC_VU_FALLBACK_PLAIN);
        out->brief = brief != NULL ? brief : "";
        /* the side bands would draw those dropped triangles again, clipped
         * beside the 4:3 picture (a phone's frame is always wider): the
         * sliver of a skinned draw would come back there (vuDropMode) */
        out->noBeside = true;
    } else if (envPlain) {
        snprintf(out->why, sizeof(out->why),
                 "(vu_set = plain: ICO_RD_VU_SET=plain or ICO_RD_VU_PLAIN=1)");
        out->kind = "plain set by [dev]";
        out->brief = "[dev] vu_set = plain";
    } else if (hostWhy && hostWhy[0]) {
        snprintf(out->why, sizeof(out->why), "(%s)", hostWhy);
        out->kind = "plain set after a lost start";
        out->brief = "after a lost start";
    }
    out->plain = out->why[0] != '\0';
    if (out->plain && envExtended) {
        out->plain = false;
        out->overridden = true;
        out->noBeside = false;
        out->kind = "extended set by [dev] (vu_set = extended, ICO_RD_VU_SET=extended or "
                    "ICO_RD_VU_EXTENDED=1)";
        out->brief = "";
    }
}

bool rd__vu_policy_init(const RhiLimits *lim)
{
    /* the device's compiler, as its driver names it (Qualcomm's Adreno
     * driver: "Compiler Version: E031.41.03.47"), once per rd_init */
    rd__log("device compiler: %s",
            lim && lim->compilerVersion ? lim->compilerVersion : "the driver names none");
    {
        /* "Compiler Version: E031.41.03.47" -> "E031.41.03.47" */
        const char *c = lim && lim->compilerVersion ? lim->compilerVersion : "";
        const char *v = strstr(c, "Version:");
        v = v ? v + 8 : c;
        while (*v == ' ') {
            v++;
        }
        snprintf(s_compiler, sizeof(s_compiler), "%s", v);
    }
    /* the dynamic state (rd__key_dynamic_normalise, rd__set_pipeline) */
    g_rd.dynDepth = lim != NULL && lim->dynamicDepth;
    g_rd.dynBlend = lim != NULL && lim->dynamicBlend;
    rd__log("pipelines: dynamic state: %s",
            g_rd.dynDepth && g_rd.dynBlend
                ? "depth and blend (the Z test, Z write, blend and colour mask set at each draw, "
                  "out of the pipeline keys)"
            : g_rd.dynDepth ? "depth (the Z test and Z write set at each draw, out of the pipeline "
                              "keys; the blend in the keys)"
            : g_rd.dynBlend ? "blend (the blend and colour mask set at each draw, out of the "
                              "pipeline keys; the Z test and Z write in the keys)"
                            : "none (every state in the pipeline keys)");
    /* the fallback's program entries */
    g_rd.vuFallbackPlain = false;
    g_rd.vuPlainWhy[0] = '\0';
    g_rd.vuPlainBrief = NULL;
    /* PC port: the reason's kind, for the start-up line (issues 163/164: a
     * report shows which set drew and why on its first VU line) */
    /* [dev] vu_set (ICO_RD_VU_SET): auto (unset), plain or extended, the
     * user's A/B of the two sets on a device the table leaves alone; the
     * older variables ask the same */
    const char *vuSet = getenv("ICO_RD_VU_SET");
    const bool setPlain = vuSet && strcmp(vuSet, "plain") == 0;
    const bool setExtended = vuSet && strcmp(vuSet, "extended") == 0;
    if (vuSet && vuSet[0] && !setPlain && !setExtended && strcmp(vuSet, "auto") != 0) {
        rd__log("VU shaders: ICO_RD_VU_SET=%s is not auto, plain or extended: auto", vuSet);
    }
    RdVuSetChoice choice;
    rd__vu_set_choose(lim, setPlain || envOn("ICO_RD_VU_PLAIN"),
                      setExtended || envOn("ICO_RD_VU_EXTENDED"), s_vuHostWhy, &choice);
    {
        /* the tests' stand-in for a device that keeps the plain set
         * (ICO_RD_VU_PLAIN=row, docs/port/TESTING.md): its drops as the
         * table's row and Turnip keep them (rd_plain_camera.h), on lavapipe */
        const char *vp = getenv("ICO_RD_VU_PLAIN");
        if (choice.plain && !choice.noBeside && vp && strcmp(vp, "row") == 0) {
            choice.noBeside = true;
            rd__log("VU shaders: ICO_RD_VU_PLAIN=row: the plain set's drops as on a device that "
                    "keeps it (the tests' stand-in for the device table's row)");
        }
    }
    const char *kind = choice.kind;
    snprintf(g_rd.vuPlainWhy, sizeof(g_rd.vuPlainWhy), "%s", choice.why);
    bool plain = choice.plain;
    if (choice.overridden) {
        rd__log("VU shaders: the fallback's plain program entries %s, but [dev] vu_set = extended "
                "(or ICO_RD_VU_EXTENDED=1): the extended ones are used",
                g_rd.vuPlainWhy);
        g_rd.vuPlainWhy[0] = '\0';
    }
    /* the ten mesh entries' plain modules (vu_X_vs's is vu_X_plain_vs;
     * rd_replay.c rd__gpu_shutdown destroys them), made only when the
     * fallback takes them; one missing keeps the extended ones (counted
     * into the start-up set's progress, rd_shader_plan.c) */
    if (plain) {
        rhi_plan_shaders((uint32_t)(RD_VS_VU_GRID_SPEC - RD_VS_VU_PRELIT + 1));
    }
    for (uint8_t v = RD_VS_VU_PRELIT; plain && v <= RD_VS_VU_GRID_SPEC; v++) {
        char name[64];
        const char *e = rd__vs_name(v);
        snprintf(name, sizeof(name), "%.*s_plain_vs", (int)(strlen(e) > 3 ? strlen(e) - 3 : 0), e);
        g_rd.vsPlain[v] = rd__make_shader(name);
        if (!g_rd.vsPlain[v].id) {
            rd__log("VU shaders: %s is missing: the fallback takes the extended program entries",
                    name);
            for (uint8_t u = RD_VS_VU_PRELIT; u <= v; u++) {
                if (g_rd.vsPlain[u].id) {
                    rhi_destroy_shader(g_rd.vsPlain[u]);
                }
                g_rd.vsPlain[u] = (RhiShader){0};
            }
            plain = false;
            g_rd.vuPlainWhy[0] = '\0';
            kind = "extended set (a plain module missing from this build)";
        }
    }
    /* issue 123's ladder, step 1 ([dev] vu_bones = ring, ICO_RD_VU_BONES;
     * docs/port/VU_SKIN_CHECK.md "The ladder"): the cluster entries' ring
     * builds (vu_X_ring_plain_vs, vu_common.hlsli ICO_VU_BONES_RING: the
     * bones through t5 from VuCB's mark lane, rd_replay_vu.c vuSource) in
     * place of their plain variants, the same words computed; with the plain
     * set only (they are plain variants), one missing keeps the plain ones */
    g_rd.vuBonesRing = false;
    {
        /* the window's choice in the run (rd_set_vu_bones) over the
         * environment the start exported */
        const char *vb = rd__vu_bones_asked();
        const bool want = vb && strcmp(vb, "ring") == 0;
        const char *why = NULL;
        if (vb && vb[0] && !want && strcmp(vb, "cbuffer") != 0) {
            rd__log("VU bones: ICO_RD_VU_BONES=%s is not ring or cbuffer: cbuffer", vb);
        }
        if (want && !plain) {
            why = "the program entries are the extended set, the ring builds plain variants";
        } else if (want) {
            RhiShader ring[RD_VS_VU_SKIN_DEBUG - RD_VS_VU_SKIN + 1];
            memset(ring, 0, sizeof(ring));
            bool all = true;
            rhi_plan_shaders((uint32_t)(RD_VS_VU_SKIN_DEBUG - RD_VS_VU_SKIN + 1));
            for (uint8_t v = RD_VS_VU_SKIN; v <= RD_VS_VU_SKIN_DEBUG; v++) {
                char name[64];
                rd__vu_bones_ring_name(v, name, sizeof(name));
                ring[v - RD_VS_VU_SKIN] = rd__make_shader(name);
                all = all && ring[v - RD_VS_VU_SKIN].id != 0;
            }
            for (uint8_t v = RD_VS_VU_SKIN; v <= RD_VS_VU_SKIN_DEBUG; v++) {
                RhiShader *r = &ring[v - RD_VS_VU_SKIN];
                if (all) {
                    rhi_destroy_shader(g_rd.vsPlain[v]); /* the plain build, unused */
                    g_rd.vsPlain[v] = *r;
                } else if (r->id) {
                    rhi_destroy_shader(*r);
                }
            }
            g_rd.vuBonesRing = all;
            why = all ? NULL : "a ring build is missing from this build";
        }
        /* the ring builds usable: the plain set on Vulkan (the skin
         * check's twins and the ladder run there) */
        rd__vu_bones_policy(want, g_rd.vuBonesRing, plain && rhi_backend() == RHI_BACKEND_VULKAN,
                            why);
    }
    g_rd.vuFallbackPlain = plain;
    g_rd.vuPlainBrief = plain ? choice.brief : NULL;
    /* the device's plain set (issue 163): no side bands on any VU draw (the
     * record path, where it is asked for on such a device, included); the
     * profile line says so */
    g_rd.vuNoBeside = plain && choice.noBeside;
    for (uint8_t v = RD_VS_VU_PRELIT; v <= RD_VS_VU_PARTICLE; v++) {
        g_rd.vsFallback[v] = plain && g_rd.vsPlain[v].id ? g_rd.vsPlain[v] : g_rd.vs[v];
    }
    static const uint8_t kMain[] = {RD_VS_VU_MAIN,           RD_VS_VU_PARTICLE_MAIN,
                                    RD_VS_VU_TRI_RULE_PRE,   RD_VS_VU_TRI_TICK_PRE,
                                    RD_VS_VU_TRI_PLANES_PRE, RD_VS_VU_PARTICLE_PRE};
    uint8_t entries[RD_VS_VU_PARTICLE - RD_VS_VU_PRELIT + 1];
    for (uint8_t v = RD_VS_VU_PRELIT; v <= RD_VS_VU_PARTICLE; v++) {
        entries[v - RD_VS_VU_PRELIT] = v;
    }
    char mn[64], fn[64];
    const uint32_t mw = vuLargest(kMain, (uint32_t)sizeof(kMain), mn, sizeof(mn));
    const uint32_t fw = vuLargest(entries, (uint32_t)sizeof(entries), fn, sizeof(fn));
    /* PC port: which set the program entries (and the draw merge's builds,
     * rd_replay_vu.c vuMergeInit) take and why, first (issues 163/164) */
    rd__log("VU shaders: %s%s%s: the program entries (largest %s %u words) and the mesh and grid "
            "draws' merge builds of the same set%s, in the start-up set only with the vertex "
            "pre-pass off; the record path's modules on every device (largest %s %u words), in "
            "the start-up set only with it on",
            kind, plain ? " " : "", plain ? g_rd.vuPlainWhy : "", fn, fw,
            plain ? " (no wide-screen rule and no tick cameras on those draws)" : "", mn, mw);
    /* the region rule's mode (rd_replay_vu.c vuSource; a report shows which
     * rule drew the picture on its start lines) */
    regionRuleRead();
    if (rd__region_camera() && g_rd.vuNoBeside) {
        /* the device's plain set (rd_plain_camera.h, issue 123): the
         * static meshes and grids by the camera, the skinned draws as the
         * PS2 (issue 163) */
        rd__log("%s; [dev] region_rule = ps2 keeps the PS2's drops on every draw",
                RD_PLAIN_CAMERA_START);
    } else if (rd__region_camera()) {
        rd__log("region rule: the camera decides (triangles the PS2 drops are drawn clipped when "
                "they face the eye; [dev] region_rule = ps2 keeps the PS2's drops)");
    } else {
        rd__log("region rule: the PS2's ([dev] region_rule = ps2: a triangle the VU drops stays "
                "dropped, %s)",
                g_rd.vuNoBeside ? "with no side bands on this device's plain set (issue 163)"
                                : "drawn beside the 4:3 picture on a wider frame when it faces "
                                  "the eye");
    }
    ico_attempt_decide_plain_camera(g_rd.vuNoBeside, rd__region_camera());
    return true;
}

RdPipeKeyInt rd__vu_pre_key(uint8_t preVs)
{
    /* normalised as every key (rd_state_test testEnumeration): no alpha
     * test, no blend; the program is the one the drawing keys carry
     * (rd_replay_vu.c vuDraw) */
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.gs.program = RD_PROG_PRELIT;
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.colorMask = 0xF;
    k.gs.prim = RD_PRIM_POINTS;
    k.vs = preVs;
    /* the record's write (rd_vu_record.h): the three RGBA32_UINT targets,
     * or none under the stores (the pipeline stores from its vertex
     * shader) and the compute dispatches (fs RD_FS_VU_PRE_CS, no module:
     * the key's own mark, the key having no spare byte); every kind may be
     * in the cache across the self-test's fallback */
    k.fs = rd__vu_record_compute() ? RD_FS_VU_PRE_CS : RD_FS_VU_PRE;
    k.colorFmt = rd__vu_record_buffered() ? RHI_FMT_UNKNOWN : RHI_FMT_RGBA32_UINT;
    k.depthFmt = RHI_FMT_UNKNOWN;
    return k;
}

RdPipeKeyInt rd__vu_stage_key(uint8_t vs, uint8_t colorMask)
{
    RdPipeKeyInt k = rd__vu_pre_key(vs);
    k.gs.colorMask = (uint8_t)(colorMask & 0xFu);
    return k;
}

/* The start-up set's order: the 2D keys, then the VU keys (the drawing
 * shaders', the pre-pass's and the stages'), each in its enumeration order,
 * so a driver that dies on the largest modules has built every other key
 * before it meets one, and the activity note names the class of the batch
 * it died in */
static uint32_t keyClass(const RdPipeKeyInt *k)
{
    return keyIsVu(k) ? 1u : 0u;
}

/* The families of the set (rd_internal.h RdKeyFamily), by what the key
 * holds, not by the enumerator that listed it: the DATE twins of VU and
 * screen keys count as DATE, the water's states as 2D.  The order class
 * above stays the VU/other split, so a DATE twin of a VU key is still
 * made with the VU batches. */
RdKeyFamily rd__pipe_key_family(const RdPipeKeyInt *k)
{
    switch (k->gs.stencil) {
    case RD_STENCIL_DATE_CLEAR:
    case RD_STENCIL_DATE_SET:
    case RD_STENCIL_DATE_TEST0:
    case RD_STENCIL_DATE_TEST1:
    case RD_STENCIL_DATE_TEST0_SET:
    case RD_STENCIL_DATE_TEST1_CLR:
    case RD_STENCIL_DATE_CLEAR2:
    case RD_STENCIL_TILE_MARK:
    case RD_STENCIL_DATE_SET_T:
    case RD_STENCIL_DATE_TEST0_T:
    case RD_STENCIL_DATE_TEST1_T:
        return RD_KF_DATE;
    default:
        break;
    }
    if (rd__vs_is_vu_pre(k->vs) || rd__vs_is_vu_stage(k->vs) || rd__vs_is_vu_zero(k->vs)) {
        return RD_KF_VU_POINT;
    }
    if (keyIsVu(k)) {
        return RD_KF_VU;
    }
    switch (k->fs) {
    case RD_FS_BOX_REDUCE:
    case RD_FS_SHADOW_COUNT:
    case RD_FS_SHADOW_COUNT_LOAD:
    case RD_FS_SCS3: /* the count by a fixed window (rd_count_straight.c) */
    case RD_FS_SCS4:
    case RD_FS_SCS5:
    case RD_FS_SCS6:
        return RD_KF_SHADOW;
    case RD_FS_FOG:
    case RD_FS_FOG_BUFFER:
    case RD_FS_FOG_MS:
    case RD_FS_FOG_LOCAL:
    case RD_FS_DEPTH_RESOLVE:
    case RD_FS_DEPTH_UPSAMPLE:
    case RD_FS_DEPTH_DOWN:
    case RD_FS_DEPTH_DOWN_MS:
    case RD_FS_MSAA_RESOLVE:
    case RD_FS_CRACK_FILL:
    case RD_FS_CRACK_COUNT:
    case RD_FS_CRACK_FILL1:
    case RD_FS_CRACK_STRAIGHT_22:
    case RD_FS_CRACK_STRAIGHT_32:
    case RD_FS_FOG_STRAIGHT:
    case RD_FS_FOG_ZTEST:
    case RD_FS_FOG_CRACK:
    case RD_FS_TR_FOG_UP:
        return RD_KF_FOG;
    case RD_FS_CRT_BLOOM:
    case RD_FS_CRT_BLUR:
    case RD_FS_CRT:
    case RD_FS_FSR1_EASU: /* the other present-stage filter (rd_fsr1.c) */
    case RD_FS_FSR1_RCAS:
        return RD_KF_CRT;
    case RD_FS_FX_SPRITE:
    case RD_FS_FX_SPRITE_UINT:
    case RD_FS_FX_BLUR2:
    case RD_FS_FX_BLUR4:
    case RD_FS_FX_GLOWBLUR:
    case RD_FS_FX_FRAME:
    case RD_FS_FX_PASTE:
    case RD_FS_FX_REDUCE:
    case RD_FS_FX_MBLUR:
    case RD_FS_FX_CONST:
    case RD_FS_FX_MASK:
    case RD_FS_FX_PLAIN:
    case RD_FS_FX_BLEND:
    case RD_FS_FX_BOX:
    case RD_FS_FX_STRAIGHT_AURA:
    case RD_FS_FX_STRAIGHT_MBLUR:
    case RD_FS_GLS_PASTE:
    case RD_FS_GLS_MASK:
    case RD_FS_GLS_CONST:
    case RD_FS_PL_PASTE: /* the paste's and the motion blur's lean entries (rd_post_lean.c) */
    case RD_FS_PL_MBLUR:
    case RD_FS_MBLUR_AXIS: /* the motion blur's inside by its table (rd_mblur_axis.c) */
    case RD_FS_ADR_CONST:
    case RD_FS_ADR_POINT:
    case RD_FS_ADR_BILINEAR:
    case RD_FS_ADR_MB_D1: /* the probes in the motion blur's pass (rd_adreno_rows.c) */
    case RD_FS_ADR_MB_D4:
    case RD_FS_ADR_MB_S1:
    case RD_FS_ADR_MB_FULL:
    case RD_FS_FX_MBLUR_FORMS:
    case RD_FS_FX_MBLUR_GATHER:
    case RD_FS_FX_LOCAL:
    case RD_FS_FX_LOCAL_MBLUR:
    case RD_FS_FX_AURA_ROWS:
    case RD_FS_FX_AURA_SUM:
    case RD_FS_AA0_ROWS9: /* the softening's rows into ROWS (rd_aa0_rows.c) */
    case RD_FS_AA0_ROWS13:
    case RD_FS_AURA_ROWS16: /* the aura's rows at fixed taps (rd_aura_rows.c) */
    case RD_FS_AURA_ROWS24:
    case RD_FS_AURA_ALPHA: /* the aura's AURA_WORK into WORK0 at fixed taps (rd_aura_alpha.c) */
    case RD_FS_AURA_LERP:  /* the aura's moved paste by its own entry (rd_aura_lerp.c) */
    case RD_FS_FRAME_NOLOAD:
        return RD_KF_FX;
    default:
        break;
    }
    if (k->gs.stencil == RD_STENCIL_INCR || k->gs.stencil == RD_STENCIL_DECR ||
        (k->gs.stencil >= RD_STENCIL_INCR_DB && k->gs.stencil <= RD_STENCIL_DECR_ZF_DB) ||
        k->gs.stencil == RD_STENCIL_TEST_NONZERO || k->gs.stencil == RD_STENCIL_TEST_NONZERO5) {
        return RD_KF_SHADOW;
    }
    return RD_KF_2D;
}

const char *rd__pipe_family_name(RdKeyFamily f)
{
    static const char *const kName[RD_KF_COUNT] = {"2D",  "VU",  "VU point", "shadow",
                                                   "fog", "CRT", "fx",       "DATE"};
    return (unsigned)f < RD_KF_COUNT ? kName[f] : "?";
}

uint32_t rd__pipe_family_counts(const RdPipeKeyInt *keys, uint32_t n, uint32_t max,
                                uint32_t counts[RD_KF_COUNT])
{
    memset(counts, 0, sizeof(counts[0]) * RD_KF_COUNT);
    const uint32_t m = n < max ? n : max;
    for (uint32_t i = 0; i < m; i++) {
        counts[rd__pipe_key_family(&keys[i])]++;
    }
    return m;
}

static void orderSet(RdPipeKeyInt *out, uint32_t n)
{
    static RdPipeKeyInt tmp[RD_PIPELINE_CACHE_MAX];
    if (n > RD_PIPELINE_CACHE_MAX) {
        n = RD_PIPELINE_CACHE_MAX;
    }
    uint32_t at = 0;
    for (uint32_t c = 0; c < 2; c++) {
        for (uint32_t i = 0; i < n; i++) {
            if (keyClass(&out[i]) == c) {
                tmp[at++] = out[i];
            }
        }
    }
    memcpy(out, tmp, (size_t)n * sizeof(out[0]));
}

/* -------------------------------------------------------------- reachable
 * The families the implemented programs (screen prims and the post/present
 * blits) can reach, each from the state the game uses with it:
 *
 *   UI / FULLSCREEN screen prims (GifPacket.c 2D helpers, layout_texture.c,
 *   jimaku.c, DisplayFont.c, the GsBase.c post sprites): TEST 0x30000 (20
 *   sites, "2D, post"), 0x3000C, 0x30815 (flare), 0 (one site); ZBUF on and
 *   off (the list defaults and gif_SetZWrite); ALPHA off or modes 0, 1, 2,
 *   4, 5, 6, 7 (the gif_SetAlpha literals); sprites
 *   and strips (triangles) and lines; SCENE (with depth) or a target
 *   without depth (DISPLAY, WORK, AA, FEED128, temporaries).
 *   WORLD screen prims (CPU-projected 2D: points and lines of list 2,
 *   glows): the same plus the depth-tested literals 0x50000, 0x5000D, the
 *   list 1/2 default 0x5140D (AFAIL split) and the list 4 default 0x5C000
 *   (DATE, normalised out).
 *   The DATE snapshot: blit_vs/date_snap_ps into R8.
 *   PRIM.AA1 lines and triangles: WORLD screen prims through
 *   sprite_aa1_world_vs / sprite_aa1_ps, the states stormTest.c and puddle.c
 *   draw them under (rd__enumerate_reachable_screen lists them).
 *   Blits: blit_vs/blit_ps into RGBA8 (presenter line doubling, headless
 *   output) and into the swapchain format (BGRA8 or RGBA8); blend_int into
 *   RGBA8_UINT (exact feedback blends).
 *
 * The mode 3 and Ad blends are reachable only through BGA lightning data,
 * drawn by rd_world_prims, so they are not in the screen families.
 * Each enumerated state goes through rd__plan_screen_draw, the function the
 * replayer uses, so the count is the count the cache would reach.
 *
 * rd__enumerate_reachable adds the VU program families
 * (rd__enumerate_reachable_vu, rd_mesh.c) to these; the screen and post set
 * alone stays rd__enumerate_reachable_screen. */
uint32_t rd__add_pipe_key(RdPipeKeyInt *out, uint32_t max, uint32_t n, const RdPipeKeyInt *k)
{
    for (uint32_t i = 0; i < n && i < max; i++) {
        if (keyEqual(&out[i], k)) {
            return n;
        }
    }
    if (n < max) {
        out[n] = *k;
    }
    return n + 1;
}

static uint32_t enumerateAll(RdPipeKeyInt *out, uint32_t max)
{
    uint32_t n = rd__enumerate_reachable_vu(out, max, rd__enumerate_reachable_screen(out, max));
    n = rd__enumerate_reachable_shadow(out, max, n);
    n = rd__enumerate_reachable_fog(out, max, n);
    n = rd__enumerate_reachable_water(out, max, n);
    n = rd__enumerate_reachable_crt(out, max, n);
    n = rd__enumerate_reachable_date(out, max, n); /* after every family that draws DATE */
    n = rd__enumerate_reachable_blur(out, max, n);
    n = rd__reduce_spec_keys(out, max, n); /* fx_reduce_ps's twin (rd_reduce_spec.c) */
    n = rd__mblur_spec_keys(out, max, n);  /* fx_mblur_ps's twin (rd_mblur_spec.c) */
    n = rd__mblur_forms_keys(out, max, n); /* and its forms' (rd_mblur_forms.c) */
    n = rd__mbg_keys(out, max, n);         /* and its gathers' (rd_mblur_gather.c) */
    /* the constant fold's alpha-alone twins (rd_const_spec.c), of the blur
     * family's keys of their form above */
    n = rd__const_spec_keys(out, max, n, n);
    /* the glow's mask by its own entry (rd_mask_spec.c), of the blur
     * family's alpha-alone keys above */
    n = rd__mask_spec_keys(out, max, n, n);
    /* the blur sprites without a blend by their own entry (rd_fx_plain.c) */
    n = rd__fx_plain_keys(out, max, n, n);
    /* the blended blur sprites with their destination read by their own
     * entry (rd_fx_blend.c): the twins of the same fx_sprite_ps keys */
    n = rd__fx_blend_keys(out, max, n, n);
    /* the glow's reduction at fixed taps (rd_fx_box.c): the twins of
     * fx_plain_ps's keys */
    n = rd__fx_box_keys(out, max, n, n);
    /* the straight-line entries (rd_fx_straight.c): the twins of fx_blend_ps's
     * and the motion blur's keys, once their self-test passed */
    n = rd__fx_straight_keys(out, max, n, n);
    /* the glow's paste, its mask and the constant fold by straight-line
     * entries (rd_glow_straight.c): the twins of their own entries' keys,
     * once their self-test passed */
    n = rd__glow_straight_keys(out, max, n, n);
    /* the paste's and the motion blur's lean entries (rd_post_lean.c): the
     * twins of their straight-line entries' keys above, once their self-test
     * passed */
    n = rd__post_lean_keys(out, max, n, n);
    /* the motion blur's inside by its table (rd_mblur_axis.c): the twins of
     * fx_straight_mblur_ps's keys above, once its self-test passed */
    n = rd__mblur_axis_keys(out, max, n, n);
    /* the shadow composites' and levels' twins (rd_comp_spec.c), of every key
     * above of their forms, and the reduction's above 1x (rd_reduce_hw.c) */
    const uint32_t n0 = n;
    n = rd__comp_spec_keys(out, max, n, n0);
    n = rd__reduce_hw_keys(out, max, n, n0);
    n = rd__reduce_float_keys(out, max, n, n0); /* and in float (rd_reduce_float.c) */
    /* and the softening's composite's (rd_soft_hw.c), the same module */
    n = rd__soft_hw_keys(out, max, n, n0);
    /* and an untextured screen draw's (rd_flat_hw.c), sprite_flat_ps */
    n = rd__flat_hw_keys(out, max, n, n0);
    /* and a screen draw's above 1x (rd_a1x_hw.c), sprite_a1x_ps */
    n = rd__a1x_hw_keys(out, max, n, n0);
    /* and a textured draw's of sprite_ps or font_sheet_ps (rd_menu_lean.c),
       once its self-test passed */
    n = rd__mlean_keys(out, max, n, n0);
    n = rd__soft_fold_keys(out, max, n); /* the softening in the reduction (rd_soft_fold.c) */
    /* the straight-line entries' twins of the lean, the fold's and the
       present's keys, once their self-tests passed (rd_sprite_straight.c) */
    return rd__sstr_keys(out, max, n);
}

/* In the two-pass fallback every key is what rd__expand_no_dual
 * makes of it (the families above plan with dual-source blending), so the
 * set precreated is the set the draws reach (rd_mesh.c's VU and rd_water.c's
 * families among them).  With the exact blend (rd_dst_read.c) the
 * destination-read images of the blended keys join them (the plain keys
 * stay: the MSAA epoch, other formats and the storage path's Z-writing
 * discarding draws keep the fixed-function blend).  Under GS state as
 * shader data (rd_uber.c) a key the attachment read draws is its image
 * alone and DATE's stencil keys are gone (rd_dst_read.c
 * rd__enumerate_uber). */
uint32_t rd__enumerate_reachable(RdPipeKeyInt *out, uint32_t max)
{
    const bool dyn = g_rd.dynDepth || g_rd.dynBlend;
    if (!g_rd.noDual && g_rd.dstMode == RD_BLEND_EXACT_OFF && !dyn) {
        const uint32_t n = rd__sheet_half_keys(out, max, enumerateAll(out, max));
        orderSet(out, n < max ? n : max);
        return n;
    }
    static RdPipeKeyInt raw[RD_PIPELINE_CACHE_MAX];
    static RdPipeKeyInt planned[RD_PIPELINE_CACHE_MAX];
    const uint32_t nr = enumerateAll(raw, RD_PIPELINE_CACHE_MAX);
    const uint32_t nk = nr < RD_PIPELINE_CACHE_MAX ? nr : RD_PIPELINE_CACHE_MAX;
    /* the keys as the draws plan them: the families' own, or what the
     * two-pass fallback and the exact blend make of them */
    RdPipeKeyInt *dst = dyn ? planned : out;
    const uint32_t dmax = dyn ? RD_PIPELINE_CACHE_MAX : max;
    uint32_t n = 0;
    if (rd__uber_on()) {
        n = rd__enumerate_uber(raw, nk, dst, dmax, n);
    } else if (!g_rd.noDual && g_rd.dstMode == RD_BLEND_EXACT_OFF) {
        for (uint32_t i = 0; i < nk; i++) {
            n = rd__add_pipe_key(dst, dmax, n, &raw[i]);
        }
    } else {
        for (uint32_t i = 0; i < nk; i++) {
            RdDrawPass in, ex[4];
            memset(&in, 0, sizeof(in));
            in.key = raw[i];
            const int m = rd__expand_no_dual(&in, 1, ex);
            for (int j = 0; j < m; j++) {
                n = rd__add_pipe_key(dst, dmax, n, &ex[j].key);
            }
        }
        n = rd__enumerate_dst(raw, nk, dst, dmax, n);
    }
    if (dyn) {
        /* the dynamic state's fields normalised away
         * (rd__key_dynamic_normalise, as drawKey does): the set collapses
         * to the keys the draws' pipelines are made from */
        const uint32_t np = n < RD_PIPELINE_CACHE_MAX ? n : RD_PIPELINE_CACHE_MAX;
        n = 0;
        for (uint32_t i = 0; i < np; i++) {
            RdPipeKeyInt k = planned[i];
            rd__key_dynamic_normalise(&k);
            n = rd__add_pipe_key(out, max, n, &k);
        }
    }
    n = rd__sheet_half_keys(out, max, n); /* the sheets target's twins (rd_sheet_half.h) */
    orderSet(out, n < max ? n : max);
    return n;
}

/* the CRT filter (rd_crt.c): the glow passes into RGBA16F, the composite on
 * the headless output (RGBA8) and the swapchain (BGRA8); the virtual
 * source's box reduction is the shadow family's key */
uint32_t rd__enumerate_reachable_crt(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    const RdPipeKeyInt keys[4] = {rd__post_key(RD_VS_CRT, RD_FS_CRT_BLOOM, RHI_FMT_RGBA16F),
                                  rd__post_key(RD_VS_CRT, RD_FS_CRT_BLUR, RHI_FMT_RGBA16F),
                                  rd__post_key(RD_VS_CRT, RD_FS_CRT, RHI_FMT_RGBA8_UNORM),
                                  rd__post_key(RD_VS_CRT, RD_FS_CRT, RHI_FMT_BGRA8_UNORM)};
    for (int i = 0; i < 4; i++) {
        n = rd__add_pipe_key(out, max, n, &keys[i]);
    }
    return n;
}

/* ------------------------------------------------------------------- fog */

int rd__fog_plan(const RdStateBlock *s, RhiFormat colorFmt, int path, RdDrawPass out[2])
{
    const int np = rd__plan_screen_draw(s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME, colorFmt,
                                        RHI_FMT_UNKNOWN, out);
    for (int i = 0; i < np; i++) {
        out[i].key.gs.program = RD_PROG_POST;
        out[i].key.fs = path == RD_FOG_BUFFER  ? RD_FS_FOG_BUFFER
                        : path == RD_FOG_LOCAL ? RD_FS_FOG_LOCAL
                                               : RD_FS_FOG;
        if (path == RD_FOG_LOCAL) {
            /* the scene pass's depth bound (the input attachment the shader
             * reads), its test ALWAYS and no write: the shader tests Z */
            out[i].key.depthFmt = RHI_FMT_D32F_S8;
            out[i].key.gs.ztst = RD_ZTST_ALWAYS;
            out[i].key.gs.zwrite = RD_ZWRITE_OFF;
        }
    }
    return np;
}

uint32_t rd__enumerate_reachable_fog(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    /* fog_DrawFog: TEST 0x50000, ZBUF with ZMSK, ALPHA 0x44, PRIM 0x156 (ABE)
     * into SCENE (RGBA8) */
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    /* the shader of the path the self-test picks, or the override; the
     * local read's where the profile has it (rd_fog_path.c) */
    const int local = g_rd.profile.fogLocal &&
                      (g_rd.fs[RD_FS_FOG_LOCAL].id != 0 || g_rd.fsNoDual[RD_FS_FOG_LOCAL].id != 0);
    static const int kPaths[3] = {RD_FOG_INPLACE, RD_FOG_BUFFER, RD_FOG_LOCAL};
    for (int j = 0; j < 2 + local; j++) {
        RdDrawPass dp[2];
        const int np = rd__fog_plan(&s, RHI_FMT_RGBA8_UNORM, kPaths[j], dp);
        for (int i = 0; i < np; i++) {
            n = rd__add_pipe_key(out, max, n, &dp[i].key);
        }
    }
    /* the fog with SCENE's depth bound (rd_fog_early.c) */
    n = rd__fog_early_keys(out, max, n);
    /* the fog's one case by its own entry, once its self-test passed
     * (rd_fog_straight.c) */
    n = rd__fog_straight_keys(out, max, n, n);
    /* the crack filler before the fog above 1x (rd_crack_fill.c) */
    if (g_rd.fs[RD_FS_CRACK_FILL].id && g_rd.fs[RD_FS_CRACK_COUNT].id) {
        /* the fills, the count, and each fill's RGB alone (after the
         * glow's alpha) */
        static const int kKinds[5] = {RD_CRACK_KEY_FILL, RD_CRACK_KEY_COUNT, RD_CRACK_KEY_FILL1,
                                      RD_CRACK_KEY_FILL | RD_CRACK_KEY_RGB,
                                      RD_CRACK_KEY_FILL1 | RD_CRACK_KEY_RGB};
        for (int c = 0; c < 5; c++) {
            if ((kKinds[c] & 3) == RD_CRACK_KEY_FILL1 && !g_rd.fs[RD_FS_CRACK_FILL1].id) {
                continue;
            }
            const RdPipeKeyInt k = rd__crack_fill_key(kKinds[c]);
            n = rd__add_pipe_key(out, max, n, &k);
        }
        /* the fills' depth twins for list 11's pass (rd_fill11.c) */
        n = rd__fill11_enumerate(out, max, n);
        /* the fog after the fill in its own pass (rd_fog_one.c) */
        n = rd__fog_fill_keys(out, max, n, n);
        /* the fill's inside by its straight-line entries, once their
         * self-test passed (rd_crack_straight.c) */
        n = rd__crack_straight_keys(out, max, n, n);
    }
    /* the MSAA epoch's single-sampled resolves into SCENE (rd_replay.c
     * msaaEnd): the colour and depth together, the depth alone */
    for (int d = 0; d < 2; d++) {
        if (g_rd.fs[d ? RD_FS_DEPTH_RESOLVE : RD_FS_MSAA_RESOLVE].id) {
            const RdPipeKeyInt k = rd__msaa_resolve_key(d);
            n = rd__add_pipe_key(out, max, n, &k);
        }
    }
    return n;
}

RdPipeKeyInt rd__msaa_resolve_key(int depthOnly)
{
    RdPipeKeyInt k = depthOnly ? rd__post_key(RD_VS_BLIT, RD_FS_DEPTH_RESOLVE, RHI_FMT_UNKNOWN)
                               : rd__post_key(RD_VS_BLIT, RD_FS_MSAA_RESOLVE, RHI_FMT_RGBA8_UNORM);
    k.depthFmt = RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_ON;
    return k;
}

RdPipeKeyInt rd__crack_fill_key(int kind)
{
    /* colour alone: the fill is drawn after lists 4-6 in a pass of SCENE's
     * colour, its depth sampled (rd_crack_fill.c fillWork); after the
     * glow's sprites of SCENE's alpha its RGB alone (RD_CRACK_KEY_RGB) */
    const int k = kind & 3;
    RdPipeKeyInt key = rd__post_key(RD_VS_BLIT,
                                    k == RD_CRACK_KEY_COUNT   ? RD_FS_CRACK_COUNT
                                    : k == RD_CRACK_KEY_FILL1 ? RD_FS_CRACK_FILL1
                                                              : RD_FS_CRACK_FILL,
                                    RHI_FMT_RGBA8_UNORM);
    if ((kind & RD_CRACK_KEY_RGB) && k != RD_CRACK_KEY_COUNT) {
        key.gs.colorMask = 7u;
    }
    return key;
}

/* --------------------------------------------------------------- DATE */

RdPipeKeyInt rd__date_setup_key(uint8_t mode, RhiFormat colorFmt)
{
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT,
                                  mode == RD_STENCIL_DATE_CLEAR || mode == RD_STENCIL_DATE_CLEAR2
                                      ? RD_FS_DATE_CLEAR
                                  : mode == RD_STENCIL_TILE_MARK ? RD_FS_SHADOW_TILE_MARK
                                                                 : RD_FS_DATE_STENCIL,
                                  colorFmt);
    k.depthFmt = RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.gs.colorMask = 0;
    k.gs.stencil = mode;
    return k;
}

bool rd__date_stencil_pass(RdDrawPass *p)
{
    RdPipeKeyInt *k = &p->key;
    /* the planner keeps the key's date off and DATE in the flags (rd__plan_screen_draw) */
    if (!(p->flags & ICO_DF_DATE) || k->gs.stencil != RD_STENCIL_OFF ||
        k->depthFmt == RHI_FMT_UNKNOWN) {
        return false;
    }
    k->gs.stencil = (p->flags & ICO_DF_DATM) ? RD_STENCIL_DATE_TEST1 : RD_STENCIL_DATE_TEST0;
    k->gs.date = RD_DATE_OFF;
    p->flags &= ~(uint32_t)(ICO_DF_DATE | ICO_DF_DATM);
    return true;
}

/* DATE through the stencil bit (RdProfile.dateStencil, its shaders in the
 * table): the twins of rd__date_stencil_pass of the draws the game makes
 * with DATE (rd_state.h's literal TEST words with DATE: the shadow
 * composite's 0x3400D, the aura's 0x34000 and 0x34003, the puddle's
 * 0x3F000 and 0x3F001, Z ALWAYS; the list 4 default 0x5C000, Z GEQUAL)
 * through the screen families' planner (UI and world space, triangles and
 * lines, Z write on and off, every blend the families list, the scene
 * depth, sprite_ps and its TEXA twin); the VU draws' twins of the
 * enumerated VU keys under Z GEQUAL with the scene depth (the list 4
 * default: DATM 1; not the keys of a material TEST's RGB_ONLY half, whose
 * TEST has no DATE); the PRIM.AA1 strips' DATM 1 pairs (TEST1 and
 * TEST1_CLR); and the two setup keys (RGBA8: the scene class).
 * Keys missing here are made on first use. */
uint32_t rd__enumerate_reachable_date(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!g_rd.profile.dateStencil || !g_rd.fs[RD_FS_DATE_STENCIL].id ||
        !g_rd.fs[RD_FS_DATE_CLEAR].id) {
        return n;
    }
    /* one TEST word and one blend for each key they plan to, so no
     * candidate is planned only to be found twice: RD_TEST_DATE0 (ATE off)
     * and RD_TEST_AT_ALWAYS_DATE0 (ATE ALWAYS) plan to RD_TEST_AT_GT0_DATE0's
     * keys (AFAIL KEEP: one pass, the test in its modeZ, not in the key);
     * the families' blends 0, 1, 2 and 7 to 5, 6, 4 and 4 (canonicalBlend:
     * one key per blend path, FIX in the pass's flags) */
    static const uint64_t kTests[] = {RD_TEST_AT_GT0_DATE0, RD_TEST_RGBONLY_DATE1,
                                      RD_TEST_NEVER_RGBONLY_DATE1, RD_TEST_DATE1_Z_GEQUAL};
    static const int kBlends[] = {-1, 4, 5, 6};
    static const uint8_t kPrims[] = {RD_PRIM_TRIANGLES, RD_PRIM_LINES};
    const uint32_t n0 = n < max ? n : max;
    /* the shadow tiles' keys where they may be drawn (rd_shadow_tile.c) */
    const bool tiles = rd__shadow_tile_keys_wanted();
    for (size_t t = 0; t < sizeof(kTests) / sizeof(kTests[0]); t++) {
        for (int space = 0; space < 2; space++) {
            for (int zw = 0; zw < 2; zw++) {
                for (size_t b = 0; b < sizeof(kBlends) / sizeof(kBlends[0]); b++) {
                    for (size_t pr = 0; pr < sizeof(kPrims); pr++) {
                        RdStateBlock st;
                        rd__reset_state_block(&st);
                        st.ds.test = rd_test_from_gs(kTests[t]);
                        st.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
                        st.ds.abe = kBlends[b] >= 0;
                        st.ds.blend = (uint8_t)(kBlends[b] >= 0 ? kBlends[b] : 0);
                        RdDrawPass dp[2];
                        const int np = rd__plan_screen_draw(
                            &st, kPrims[pr], space ? RD_SPACE_WORLD : RD_SPACE_UI,
                            RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
                        for (int i = 0; i < np; i++) {
                            RdDrawPass kt = dp[i];
                            kt.key.fs = RD_FS_SPRITE_TEXA;
                            if (rd__date_stencil_pass(&dp[i])) {
                                n = rd__add_pipe_key(out, max, n, &dp[i].key);
                                /* the shadow composite's TEST word without a Z
                                 * write: its twin over the tile mask */
                                if (t == 0 && !zw && tiles) {
                                    RdPipeKeyInt tk = dp[i].key;
                                    rd__shadow_tile_test_key(&tk);
                                    n = rd__add_pipe_key(out, max, n, &tk);
                                }
                            }
                            if (rd__date_stencil_pass(&kt)) {
                                n = rd__add_pipe_key(out, max, n, &kt.key);
                                if (t == 0 && !zw && tiles) {
                                    RdPipeKeyInt tk = kt.key;
                                    rd__shadow_tile_test_key(&tk);
                                    n = rd__add_pipe_key(out, max, n, &tk);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    for (uint32_t i = 0; i < n0; i++) {
        const RdPipeKeyInt *k = &out[i];
        const int vu =
            (k->vs >= RD_VS_VU_FIRST && k->vs <= RD_VS_VU_LAST) || rd__vs_is_vu_main(k->vs);
        /* not the RGB_ONLY halves (mask 7: rd_mesh.c enumerateVuDraws): a
         * material's own TEST takes the list 4 default's place, DATE with it */
        if (vu && k->depthFmt != RHI_FMT_UNKNOWN && k->gs.stencil == RD_STENCIL_OFF &&
            k->gs.ztst == RD_ZTST_GEQUAL && k->dst == RHI_DST_READ_NONE && k->gs.colorMask == 0xF) {
            RdPipeKeyInt t = *k;
            t.gs.stencil = RD_STENCIL_DATE_TEST1;
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    /* the PRIM.AA1 strips under DATE DATM 1 (the puddle's ripples, TEST
     * 0x3F000: rd__enumerate_reachable_screen's AA1 keys with the depth):
     * the pair each primitive draws with through the bit (rd_replay_aa1.inc
     * aa1DateDraw: TEST1, and TEST1_CLR clearing it), Z write on and off,
     * the AA1 blends (three blend paths) */
    static const int kAa1Blends[] = {0, 1, 2, 4, 5, 6, 7};
    for (int zw = 0; zw < 2; zw++) {
        for (size_t b = 0; b < sizeof(kAa1Blends) / sizeof(kAa1Blends[0]); b++) {
            RdStateBlock st;
            rd__reset_state_block(&st);
            st.ds.test = rd_test_from_gs(RD_TEST_RGBONLY_DATE1);
            st.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            st.ds.abe = 1;
            st.ds.blend = (uint8_t)kAa1Blends[b];
            st.aa1 = 1;
            RdDrawPass dp[2];
            const int np = rd__plan_screen_draw_ex(&st, RD_PRIM_TRIANGLES, 1, RD_SPACE_WORLD,
                                                   RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, dp);
            for (int i = 0; i < np; i++) {
                if (rd__date_stencil_pass(&dp[i])) {
                    n = rd__add_pipe_key(out, max, n, &dp[i].key);
                    dp[i].key.gs.stencil = RD_STENCIL_DATE_TEST1_CLR;
                    n = rd__add_pipe_key(out, max, n, &dp[i].key);
                }
            }
        }
    }
    const RdPipeKeyInt clear = rd__date_setup_key(RD_STENCIL_DATE_CLEAR, RHI_FMT_RGBA8_UNORM);
    const RdPipeKeyInt set = rd__date_setup_key(RD_STENCIL_DATE_SET, RHI_FMT_RGBA8_UNORM);
    n = rd__add_pipe_key(out, max, n, &clear);
    if (tiles) {
        /* the tiled set-up's three keys and the mask's */
        static const uint8_t kTileModes[] = {RD_STENCIL_DATE_CLEAR2, RD_STENCIL_TILE_MARK,
                                             RD_STENCIL_DATE_SET_T};
        for (size_t i = 0; i < sizeof kTileModes; i++) {
            const RdPipeKeyInt k = rd__date_setup_key(kTileModes[i], RHI_FMT_RGBA8_UNORM);
            n = rd__add_pipe_key(out, max, n, &k);
        }
        const RdPipeKeyInt mask = rd__shadow_tile_mask_key();
        n = rd__add_pipe_key(out, max, n, &mask);
    }
    return rd__add_pipe_key(out, max, n, &set);
}

/* --------------------------------------------------------------- shadows */

/* the volume pipeline as the state asks for it: sprite_world_vs with
 * sprite_ps (the start-up set's and the self-test's general form) */
static RdPipeKeyInt shadowVolumeGeneral(const RdStateBlock *s, RhiFormat colorFmt, int decr)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.gs.program = RD_PROG_SHADOW_VOLUME;
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.date = RD_DATE_OFF;
    k.gs.ztst = s->ds.test.zte ? s->ds.test.ztst : RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF; /* the count never writes Z (ZBUF.ZMSK in shadow_Reset) */
    k.gs.colorMask = 0;
    k.gs.stencil = decr ? RD_STENCIL_DECR : RD_STENCIL_INCR;
    k.gs.targetFmt = tfmtOf(colorFmt);
    k.gs.prim = RD_PRIM_TRIANGLES;
    k.vs = RD_VS_SPRITE_WORLD;
    k.fs = RD_FS_SPRITE;
    k.colorFmt = (uint8_t)colorFmt;
    k.depthFmt = RHI_FMT_D32F_S8;
    return k;
}

/* the volume draw's key (rd_replay.c doShadowStripIn): the general form, or
 * its twin by date_clear_ps where the stencil-only entry is taken
 * (rd_volume_fs.c: no colour output and no discard, the same stencil) */
RdPipeKeyInt rd__shadow_volume_key(const RdStateBlock *s, RhiFormat colorFmt, int decr)
{
    const RdPipeKeyInt k = shadowVolumeGeneral(s, colorFmt, decr);
    return rd__volume_fs_turn(&k, decr);
}

/* The box reduction of the scaled count to the GS size
 * (rd_replay.c shadowReduce): RGBA8 like the count. */
RdPipeKeyInt rd__shadow_reduce_key(void)
{
    return rd__post_key(RD_VS_BLIT, RD_FS_BOX_REDUCE, RHI_FMT_RGBA8_UNORM);
}

/* The count in one draw (rd_replay.c shadowCountOne): RGBA8 like the
 * count, no depth attachment (the stencil is read through its view); the
 * loads-only build where the loads are read (rd__shadow_count_loads) */
RdPipeKeyInt rd__shadow_count_key(void)
{
    const bool load = rd__shadow_count_loads() && g_rd.fs[RD_FS_SHADOW_COUNT_LOAD].id;
    return rd__post_key(RD_VS_BLIT, load ? RD_FS_SHADOW_COUNT_LOAD : RD_FS_SHADOW_COUNT,
                        RHI_FMT_RGBA8_UNORM);
}

RdPipeKeyInt rd__shadow_resolve_key(int pass, uint32_t step)
{
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, RD_FS_BLIT, RHI_FMT_RGBA8_UNORM);
    k.depthFmt = RHI_FMT_D32F_S8;
    if (pass < 6) {
        /* additive (ONE, ONE): the six bits' 4 << k sum to 4 n, at most
         * 252, the step 8's five bits' 8 << k to 8 n, at most 248 (the
         * colour is the DrawCB's: the bit keys are the same for both) */
        k.gs.blend = RD_BLEND_CS_AS_ADD_CD;
        k.gs.colorMask = 0x7;
        k.gs.stencil = (uint8_t)(RD_STENCIL_RESOLVE_BIT0 + pass);
    } else {
        k.gs.colorMask = 0x8;
        k.gs.stencil = step == 8 ? RD_STENCIL_TEST_NONZERO5 : RD_STENCIL_TEST_NONZERO;
    }
    return k;
}

uint32_t rd__enumerate_reachable_shadow(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL); /* shadow_Reset's TEST 0x50000 */
    /* the volumes' keys of both Z tests (the game's GEQUAL, the self-tests'
     * ALWAYS) by sprite_ps, and their date_clear_ps twins where the
     * stencil-only entry is offered (rd_volume_fs.c) */
    RdPipeKeyInt vol[4];
    uint32_t nv = 0;
    for (int decr = 0; decr < 2; decr++) {
        const RdPipeKeyInt k = shadowVolumeGeneral(&s, RHI_FMT_RGBA8_UNORM, decr);
        n = rd__add_pipe_key(out, max, n, &k);
        vol[nv++] = k;
    }
    for (int p = 0; p < RD_SHADOW_RESOLVE_PASSES; p++) {
        const RdPipeKeyInt k = rd__shadow_resolve_key(p, 4);
        n = rd__add_pipe_key(out, max, n, &k);
    }
    /* the step 8's A pass where the running disc counts by 8 (its bit
     * passes are the step 4's keys); the European set keeps its count */
    if (rd__shadow_disc_step() == 8) {
        const RdPipeKeyInt k8 = rd__shadow_resolve_key(RD_SHADOW_RESOLVE_PASSES - 1, 8);
        n = rd__add_pipe_key(out, max, n, &k8);
    }
    const RdPipeKeyInt kr = rd__shadow_reduce_key(); /* box reduction to the GS size */
    n = rd__add_pipe_key(out, max, n, &kr);
    /* the count in one draw where the profile has it; the seven draws and
     * the reduction above stay in the set, its fallback (a self-test that
     * turns the one draw off, [dev] shadow_count) */
    if (g_rd.profile.shadowOne && g_rd.fs[RD_FS_SHADOW_COUNT].id) {
        const RdPipeKeyInt k1 = rd__shadow_count_key();
        n = rd__add_pipe_key(out, max, n, &k1);
        /* the loads-only build too: the self-test's second replay, and
         * the form a device whose gathers it finds wrong keeps */
        if (g_rd.fs[RD_FS_SHADOW_COUNT_LOAD].id) {
            const RdPipeKeyInt kl =
                rd__post_key(RD_VS_BLIT, RD_FS_SHADOW_COUNT_LOAD, RHI_FMT_RGBA8_UNORM);
            n = rd__add_pipe_key(out, max, n, &kl);
        }
        /* the self-test's volumes (rd_shadow_selftest.c SB_TEST: TEST
         * 0x30000, every face counts), into SCENE's RGBA8 colour: the
         * phone's two first-use lines in list 3 at start (ztst 1, stencil 1
         * and 2) */
        RdStateBlock sa;
        rd__reset_state_block(&sa);
        sa.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
        for (int decr = 0; decr < 2; decr++) {
            const RdPipeKeyInt kt = shadowVolumeGeneral(&sa, RHI_FMT_RGBA8_UNORM, decr);
            n = rd__add_pipe_key(out, max, n, &kt);
        }
    }
    /* the twins: the game's GEQUAL pair and the ALWAYS pair the volumes'
     * own self-test draws (its frame, rd_shadow_selftest.c, under both) */
    RdStateBlock sz;
    rd__reset_state_block(&sz);
    sz.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    for (int decr = 0; decr < 2; decr++) {
        vol[nv++] = shadowVolumeGeneral(&sz, RHI_FMT_RGBA8_UNORM, decr);
    }
    n = rd__volume_fs_keys(out, max, n, vol, nv);
    return rd__volume_bounds_keys(out, max, n); /* their bounded twins (rd_volume_bounds.c) */
}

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

uint32_t rd__enumerate_reachable_blur(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    /* staticBlur.c draws with Z ALWAYS or GEQUAL (TEST 0x30000, 0x50000,
     * 0x5000D, 0x30815, 0x34003, 0x34000, 0x3000C, 0) and ZMSK; the list-7
     * and list-8 defaults it can inherit add Z write on; colour mask full */
    static const uint8_t kZ[3] = {RD_ZTST_ALWAYS, RD_ZTST_GEQUAL, RD_ZTST_GREATER};
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.colorMask = 0xF;
    /* the UINT twins where a target can have the view (rd_core.c
     * rd__target_create_gpu: the profile's flags, the device's view) */
    const int twins = (g_rd.profile.uintViewWork || g_rd.profile.uintViewScene) && g_rd.hasDevice &&
                      rhi_limits()->uintView && g_rd.fs[RD_FS_FX_SPRITE_UINT].id != 0;
    for (int zw = 0; zw < 2; zw++) {
        for (int z = 0; z < 3; z++) {
            s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
            s.ds.test.ztst = kZ[z];
            s.ds.zwrite = zw ? RD_ZWRITE_ON : RD_ZWRITE_OFF;
            for (int u = 0; u <= twins; u++) {
                const RdPipeKeyInt k =
                    rd__blur_key(&s, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, u);
                n = rd__add_pipe_key(out, max, n, &k);
            }
        }
    }
    /* the fold of a blur pair (rd_replay_tiler.c rd__replay_blur_fold) where the profile
     * folds: Z ALWAYS, no Z write, no depth, colour mask whole */
    if (g_rd.profile.blurFold && g_rd.fs[RD_FS_FX_BLUR2].id) {
        s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
        s.ds.zwrite = RD_ZWRITE_OFF;
        RdPipeKeyInt k = rd__blur_fold_key(&s, RHI_FMT_RGBA8_UNORM);
        n = rd__add_pipe_key(out, max, n, &k);
        /* and of two pairs where the lamps' FOLD4 is asked for (rd_lamps.h) */
        if (g_rd.fs[RD_FS_FX_BLUR4].id && (rd__lamps_wanted() & RD_LAMPS_FOLD4)) {
            k.fs = RD_FS_FX_BLUR4;
            n = rd__add_pipe_key(out, max, n, &k);
        }
    }
    /* the glow's blur chain in two passes (rd_glow_blur.c) where it is asked for: the fold's
     * key with fx_glowblur_ps */
    if (rd__glow_blur_on()) {
        s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
        s.ds.zwrite = RD_ZWRITE_OFF;
        const RdPipeKeyInt kg = rd__glow_blur_key(&s);
        n = rd__add_pipe_key(out, max, n, &kg);
    }
    /* the lamps' WORK2 depth at the GS size above 1x (rd_lamps.c LOWRES), and the reduced
     * sheets target's (rd_sheet_half.c): a depth-only blit */
    if (g_rd.fs[RD_FS_DEPTH_DOWN].id && (rd__lamps_lowres_on() || rd__sheet_half_asked())) {
        RdPipeKeyInt kd = rd__post_key(RD_VS_BLIT, RD_FS_DEPTH_DOWN, RHI_FMT_UNKNOWN);
        kd.depthFmt = RHI_FMT_D32F_S8;
        kd.gs.ztst = RD_ZTST_ALWAYS;
        kd.gs.zwrite = RD_ZWRITE_ON;
        n = rd__add_pipe_key(out, max, n, &kd);
        /* and per sample in the multisampled lamps pass (LOWRESMS): RGBA8,
         * no colour written, 4 samples */
        if (g_rd.fs[RD_FS_DEPTH_DOWN_MS].id && rd__lamps_lowres_ms()) {
            RdPipeKeyInt km = rd__post_key(RD_VS_BLIT, RD_FS_DEPTH_DOWN_MS, RHI_FMT_RGBA8_UNORM);
            km.depthFmt = RHI_FMT_D32F_S8;
            km.gs.ztst = RD_ZTST_ALWAYS;
            km.gs.zwrite = RD_ZWRITE_ON;
            km.gs.colorMask = 0;
            km.gs.msaa = 4;
            n = rd__add_pipe_key(out, max, n, &km);
            /* and fx_frame_ps's alpha alone (the glow's mask, rd_fx_plan.c)
             * drawn in that pass: rd__fx_enumerate's key at Z ALWAYS without
             * the Z write, no depth, as rd__get_pipeline turns it for a
             * 4-sample pass (the PowerVR phone made it on first use in
             * v0.11.6-rc1, 594.6 ms in list 7) */
            if (g_rd.profile.fxPlan && g_rd.fs[RD_FS_FX_FRAME].id) {
                RdStateBlock sm;
                rd__reset_state_block(&sm);
                sm.ds.colorMask = 0xF;
                sm.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
                sm.ds.test.ztst = RD_ZTST_ALWAYS;
                sm.ds.zwrite = RD_ZWRITE_OFF;
                RdPipeKeyInt kf = rd__blur_key(&sm, RHI_FMT_RGBA8_UNORM, RHI_FMT_D32F_S8, NULL, 0);
                kf.fs = RD_FS_FX_FRAME;
                kf.gs.msaa = 4;
                n = rd__add_pipe_key(out, max, n, &kf);
            }
        }
    }
    n = rd__aura_box_keys(out, max, n);   /* the aura's read in two passes (rd_aura_box.c) */
    return rd__fx_enumerate(out, max, n); /* the frame-size post sprites (rd_fx_plan.c) */
}

RdPipeKeyInt rd__blur_fold_key(const RdStateBlock *s, RhiFormat colorFmt)
{
    RdPipeKeyInt k = rd__blur_key(s, colorFmt, RHI_FMT_UNKNOWN, NULL, 0);
    k.fs = RD_FS_FX_BLUR2;
    return k;
}

/* rd_vu_zero.h: fragment module fs's made pipelines made again from its
   module now (made again, rd_crack_straight.c); the count */
uint32_t rd__pipeline_remake_fs(uint8_t fs)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < s_used && g_rd.hasDevice; i++) {
        if (s_cache[i].key.fs == fs && s_cache[i].pipe.id) {
            rhi_destroy_pipeline(s_cache[i].pipe);
            s_cache[i].pipe = createPipeline(&s_cache[i].key);
            s_count -= s_cache[i].pipe.id == 0u;
            n++;
        }
    }
    return n;
}
