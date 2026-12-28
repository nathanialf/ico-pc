/*
 * port/render/rd_bench.c
 *
 * The rc-only bench, the renderer's side (rd_bench.h).
 */
#include "rd_bench.h"
#include "rd_log_repeat.h" /* rd__log_repeat_quiet */
#if ICO_DIAG179
#include "../platform/diag179_plan.h" /* the test build's steps' switches */
#include "rd_ab_run.h"                /* rd__ab_bench_force */
#include "rd_vu_compact.h"            /* rd__vu_compact_diag_gate */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_fs.h"
#include "rd_date_one.h"
#include "rd_lamps.h"
#include "rd_late_pass.h" /* rd__late_pass_bits: the join's row */
#include "rd_layer.h"     /* PRE_HELD (rd_bench_held_read) */
#include "rd_mesh.h"
#include "rd_native.h"       /* the native draw's switch */
#include "rd_native_share.h" /* its skinned and later-marked shared vertices */
#include "rd_vtx_pos.h"      /* its position-only stream, the grids' shared vertices */
#include "rd_onepass.h"      /* the one-pass blend's candidate */
#include "rd_nodual_bench.h" /* the scene without dual-source blending */
#include "rd_bench_pipes.h"  /* the lamp frames' undoings (rd_bench_undo.c) */
#include "rd_bench_skip.h"   /* the pinned rows' actions passed over at the walk */
#include "rd_why_fake.h"
#include "rd_comp_spec.h"
#include "rd_alpha_drop.h"
#include "rd_const_spec.h"
#include "rd_fog_one.h"
#include "rd_paste_spec.h"
#include "rd_hold.h"
#include "rd_reduce_hw.h"
#include "rd_mblur_spec.h"
#include "rd_soft_hw.h"
#include "rd_flat_hw.h"
#include "rd_mask_spec.h"
#include "rd_a1x_hw.h"
#include "rd_fx_plain.h"
#include "rd_fx_blend.h"
#include "rd_fx_box.h"
#include "rd_fx_straight.h"
#include "rd_crack_nofog.h"
#include "rd_crack_straight.h"
#include "rd_fog_straight.h"
#include "rd_sprite_straight.h"
#include "rd_glow_straight.h"
#include "rd_aa0_rows.h"
#include "rd_aura_rows.h"
#include "rd_vu_pm.h"
#include "rd_vu_early.h"     /* their early twins (RD_BENCH_S_VU_EARLY) */
#include "rd_snap_tile.h"    /* the composites over the live tiles (RD_BENCH_S_SNAP_TILE) */
#include "rd_aura_alpha.h"   /* the aura's AURA_WORK into WORK0 (RD_BENCH_S_AURA_ALPHA) */
#include "rd_aura_lerp.h"    /* the moved paste's own entry (RD_BENCH_S_AC_LEAN) */
#include "rd_vu_early.h"     /* their early twins (RD_BENCH_S_VU_EARLY) */
#include "rd_snap_tile.h"    /* the composites over the live tiles (RD_BENCH_S_SNAP_TILE) */
#include "rd_zero_cut.h"     /* lists 4-6's zero work (RD_BENCH_S_ZERO_CUT) */
#include "rd_sheet_add.h"    /* their additive sheets within 2 levels (RD_BENCH_S_SHEET_ADD_*) */
#include "rd_zhide.h"        /* what SCENE's depth hides wholly (RD_BENCH_S_ZHIDE_*) */
#include "rd_vu_early.h"     /* their early twins (RD_BENCH_S_VU_EARLY) */
#include "rd_snap_tile.h"    /* the composites over the live tiles (RD_BENCH_S_SNAP_TILE) */
#include "rd_shadow_rects.h" /* the count and composites over rectangles (RD_BENCH_S_SHADOW_RECTS) */
#include "rd_date_area.h"    /* the DATE snapshot's pass over its area (RD_BENCH_S_DATE_AREA) */
#include "rd_glow_cleanup.h"  /* the glow's clean-up skipped (RD_BENCH_S_GLOW_CLEANUP_*) */
#include "rd_reduce_window.h" /* STRUCT: the reduction into the window (RD_BENCH_S_RWIN_*) */
#include "rd_fold_dead.h"     /* LETTERBOX: list 11's dead last sprites (RD_BENCH_S_FOLD_DEAD_*) */
#include "rd_glow_rows.h"  /* GLOWROWS: the glow's paste over its rows (RD_BENCH_S_GLOW_ROWS_*) */
#include "rd_vu_pp_rows.h" /* PREPASS: the VU pre-pass's rows (RD_BENCH_S_PP0..) */
#include "rd_ro_stencil.h" /* PASSBREAK: the read-only pass's stencil (RD_BENCH_S_RO_STENCIL_*) */
#include "rd_sheet_half.h" /* lists 4-6's sheets at reduced size (RD_BENCH_S_SHEET_HALF) */
#include "rd_menu_lean.h"
#include "rd_shadow_box.h"     /* the triangles clipped (RD_BENCH_S_SB_CLIP) */
#include "rd_count_straight.h" /* the count by a fixed window (RD_BENCH_S_COUNT_STRAIGHT) */
#include "rd_glow_box.h"       /* the glow's reduction in two passes (RD_BENCH_S_GLOW_BOX) */
#include "rd_glow_band.h"      /* the glow's rows over the lamps' rows (RD_BENCH_S_GLOW_BAND) */
#include "rd_depth_alone.h"    /* the depth copied without its stencil (RD_BENCH_S_DEPTH_ALONE) */
#include "rd_post_lean.h"  /* the paste's and the motion blur's lean entries (RD_BENCH_S_PL_*) */
#include "rd_mblur_axis.h" /* the motion blur's inside by its table (RD_BENCH_S_MBLUR_AXIS) */
#include "rd_tail_depth.h" /* the last step without SCENE's dead depth (RD_BENCH_S_TAIL_*) */
#include "rd_post_lean.h"  /* the paste's and the motion blur's lean entries (RD_BENCH_S_PL_*) */
#include "rd_fog_early.h"
#include "rd_fog_ro.h"
#include "rd_volume_bounds.h"
#include "rd_volume_pairs.h" /* the shared side quads left out (RD_BENCH_S_VOLUME_PAIRS_ON, _OFF, _ALL) */
#include "rd_clear_due.h"
#include "rd_turn_all.h"
#include "rd_mblur_pass.h"
#include "rd_aura_move.h"
#include "rd_aura_cost.h"   /* the aura's move's and list 11's cost split */
#include "rd_cost_split.h"  /* list 3's, list 0's and the glow's cost split */
#include "rd_floor.h"       /* the floor's account of a picture */
#include "rd_adreno_rows.h" /* the adreno rows: one mechanism of a tiler each */
#include "rd_sheet_price.h" /* SHEETPRICE: the sheet fold's price (RD_BENCH_S_SP*) */
#include "rd_l0_price.h"    /* LIST0PRICE: list 0's fragment work priced (RD_BENCH_S_L0P*) */
#include "rd_try_rows.h"    /* TRYREV: the experiment rows (RD_BENCH_S_TR*) */
#include "rd_vtx_price.h"   /* VTXPRICE: the vertex and binning side priced (RD_BENCH_S_VTXP*) */
#include "rd_vfetch_rows.h" /* the vertex fetch rows (RD_BENCH_S_VF*) */
#include "rd_reduce_rows.h" /* the reduction rows */
#include "rd_aa0_pairs.h"   /* the softening's AA0 by bilinear pairs */
#include "rd_aa0_quads.h"   /* and by bilinear quads */
#include "rd_aa0_fixed.h"   /* and at fixed taps */
#include "rd_a1x_form.h"    /* and one entry a form */
#include "rd_cost_rows.h"   /* the fixed-cost rows */
#include "rd_f2b.h"         /* list 0's opaque runs front to back */
#include "rd_zfirst.h"      /* the alpha-test splits by depth first, the alpha plan's row */
#include "rd_vu_lean.h"     /* list 0's lean pixel entries' rows */
#include "rd_mblur_forms.h" /* the motion blur's forms */
#include "rd_mblur_gather.h"
#include "rd_reduce_float.h"
#include "rd_mblur_local.h"
#include "rd_soft_fold.h"
#include "rd_post_cost.h" /* the motion blur's and the softening's cost split */
#include "rd_reduce_spec.h"
#include "rd_shadowres.h" /* the shadow levels' tent forms */
#include "rd_present_scene.h"
#include "rd_vis.h"
#include "rd_volume_fs.h"
#include "rhi_native.h"     /* rhi_bench_scopes */
#include "rd_drawjoin.h"    /* the two-pass runs drawn pass by pass */
#include "rhi_bind_cache.h" /* the sets bound together */
#include "rd_walk_keep.h"   /* the VU passes' DrawCBs kept by their inputs */

/* ------------------------------------------------------- classification */

static uint32_t srcOfTex(uint32_t texId, void *user)
{
    (void)user;
    const RdTexRec *t = texId ? rd__tex_rec(texId) : NULL;
    return t && t->kind == RD_TEXKIND_TARGET ? t->target : 0u;
}

/* list 0's mesh draw's screen box under its VU matrix (rd_vis.c
   cmdVerdict's bound of the whole stream, rd_vis_hiz.c's area of it) */
static double benchAreaOf(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, void *user)
{
    (void)user;
    if (c->type != RDC_MESH || !f->payload) {
        return -1.0;
    }
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);
    const uint64_t after = sizeof(RdVuPayload) + sizeof(RdVuBlock);
    if (!m || !m->vu || !m->stream || !m->vertexCount || !m->qwPerVertex || c->u[2] < after ||
        (uint64_t)c->u[1] + c->u[2] > f->payloadSize) {
        return -1.0;
    }
    RdVuPayload p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    if (p.clip != RD_VU_CLIP_REGION && p.clip != RD_VU_CLIP_SCISSOR) {
        return -1.0;
    }
    float mem[36][4];
    memcpy(mem, f->payload + c->u[1] + sizeof(RdVuPayload), sizeof(mem));
    RdVisBox box;
    double area = 0.0;
    if (!rd__vis_box((const float (*)[4])m->stream, m->vertexCount, m->qwPerVertex, &box) ||
        !box.n ||
        !rd__vis_hiz_screen_area((const float (*)[4]) & mem[16], &box, p.clip == RD_VU_CLIP_SCISSOR,
                                 &area)) {
        return -1.0;
    }
    const double target = (double)st->gsW * (double)st->gsH;
    return target > 0.0 ? area / target : -1.0;
}

/* rd_try_rows.c's L2_LARGEST: benchAreaOf as the measure rd__tr_plan is handed */
static double trArea(const RdFrame *f, const RdCmd *c, const RdStateBlock *st)
{
    return f && c && st ? benchAreaOf(f, c, st, NULL) : -1.0;
}

static uint32_t tid(RdTargetId t)
{
    return rd_target(t).id;
}

/* rd_replay.c perfTargetPost: the effect a target names (before the state
   takes it) */
static int targetPost(const RdStateBlock *st, const RdCmd *c)
{
    const uint32_t col = c->u[0];
    const uint32_t aa0 = tid(RD_TARGET_AA0), aa1 = tid(RD_TARGET_AA1);
    if (col == aa0 || col == aa1 ||
        (col == tid(RD_TARGET_SCENE) && (st->color == aa0 || st->color == aa1))) {
        return RD_PERF_POST_SOFTEN;
    }
    if (col == tid(RD_TARGET_AURA_WORK) || col == tid(RD_TARGET_AURA_TAP) ||
        col == tid(RD_TARGET_FEED128)) {
        return RD_PERF_POST_AURA;
    }
    return -1;
}

static bool isShadowLevel(uint32_t t)
{
    return t && (t == tid(RD_TARGET_SHADOW0) || t == tid(RD_TARGET_SHADOW1) ||
                 t == tid(RD_TARGET_SHADOW2));
}

/* the class of level t alone (first: RD_BENCH_C_LEVEL0 or RD_BENCH_C_COMP0) */
static uint32_t levelBit(uint32_t t, int first)
{
    const int k = t == tid(RD_TARGET_SHADOW0) ? 0 : t == tid(RD_TARGET_SHADOW1) ? 1 : 2;
    return RD_BENCH_BIT(first + k);
}

/* the class of an effect the perf classes name (RD_PERF_POST_*), 0 none */
static uint32_t effectBit(int post)
{
    switch (post) {
    case RD_PERF_POST_FOG:
        return RD_BENCH_BIT(RD_BENCH_C_FOG);
    case RD_PERF_POST_AURA:
        return RD_BENCH_BIT(RD_BENCH_C_AURA);
    case RD_PERF_POST_REDUCTION:
        return RD_BENCH_BIT(RD_BENCH_C_REDUCTION);
    case RD_PERF_POST_MOTION_BLUR:
        return RD_BENCH_BIT(RD_BENCH_C_MOTION_BLUR);
    case RD_PERF_POST_DOF:
        return RD_BENCH_BIT(RD_BENCH_C_DOF);
    case RD_PERF_POST_SOFTEN:
        return RD_BENCH_BIT(RD_BENCH_C_SOFTEN);
    default:
        return 0;
    }
}

/* the softening's part (the cost split's rows): the decimation into AA0,
   the pass into AA1, a composite onto SCENE reading AA0 or AA1; 0 else */
static uint32_t softBit(uint32_t dst, uint32_t src)
{
    const uint32_t aa0 = tid(RD_TARGET_AA0), aa1 = tid(RD_TARGET_AA1);
    if (dst == aa0) {
        return RD_BENCH_BIT(RD_BENCH_C_SOFT_AA0);
    }
    if (dst == aa1) {
        return RD_BENCH_BIT(RD_BENCH_C_SOFT_AA1);
    }
    return dst == tid(RD_TARGET_SCENE) && src && (src == aa0 || src == aa1)
               ? RD_BENCH_BIT(RD_BENCH_C_SOFT_COMP)
               : 0u;
}

static uint32_t classOf(const RdFrame *f, int l, const RdCmd *c, const RdStateBlock *st, int post,
                        uint32_t src, RdBenchAreaFn area, void *user)
{
    uint32_t k = RD_BENCH_BIT(RD_BENCH_C_ACTION);
    const bool vu = c->type >= RDC_MESH && c->type <= RDC_PARTICLES;
    const uint32_t dst = st->color;
    const uint32_t scene = tid(RD_TARGET_SCENE);
    const bool work2 = dst == tid(RD_TARGET_WORK2) || dst == tid(RD_TARGET_WORK2_PAD);
    /* an effect other than the glow in force (the fog, the aura, ...): its
       own, whatever texture the state still names */
    const bool effect = post >= 0 && post != RD_PERF_POST_GLOW;
    if (c->type == RDC_SHADOW_STRIP) {
        k |= RD_BENCH_BIT(RD_BENCH_C_VOLUMES);
    } else if (c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_RESOLVE) {
        k |= RD_BENCH_BIT(RD_BENCH_C_WINDOW);
        if (c->type == RDC_SHADOW_RESOLVE) {
            k |= RD_BENCH_BIT(RD_BENCH_C_RESOLVE);
        }
    } else if (effect) {
        k |= effectBit(post) | (post == RD_PERF_POST_SOFTEN ? softBit(dst, src) : 0u);
    } else if (isShadowLevel(dst)) {
        k |= RD_BENCH_BIT(RD_BENCH_C_LEVELS) | levelBit(dst, RD_BENCH_C_LEVEL0);
    } else if (dst == scene && isShadowLevel(src)) {
        k |= RD_BENCH_BIT(RD_BENCH_C_COMPOSITES) | levelBit(src, RD_BENCH_C_COMP0);
    } else if (dst == scene && src &&
               (src == tid(RD_TARGET_WORK3) || src == tid(RD_TARGET_WORK3_HELD))) {
        k |= RD_BENCH_BIT(RD_BENCH_C_PASTE);
    } else if (post == RD_PERF_POST_GLOW || (vu && work2)) {
        if (work2) {
            k |= RD_BENCH_BIT(vu ? RD_BENCH_C_LAMPS : RD_BENCH_C_LAMPS_SETUP);
        } else if (dst == tid(RD_TARGET_WORK0) || dst == tid(RD_TARGET_WORK1) ||
                   dst == tid(RD_TARGET_WORK3)) {
            k |= RD_BENCH_BIT(RD_BENCH_C_CHAIN);
        } else if (dst == scene) {
            k |= RD_BENCH_BIT(RD_BENCH_C_MASK);
        } else {
            k |= RD_BENCH_BIT(RD_BENCH_C_GLOW_OTHER);
        }
    }
    if (l == 0 && vu && (st->ds.test.ate || st->ds.abe)) {
        k |= RD_BENCH_BIT(RD_BENCH_C_L0_ALPHA);
    }
    if (l == 0 && c->type == RDC_MESH && area && area(f, c, st, user) > RD_BENCH_LARGE_SHARE) {
        k |= RD_BENCH_BIT(RD_BENCH_C_L0_LARGE);
    }
    /* the fog apart from lists 4-6's sheets (the reduced sheets' rows,
       rd_sheet_half.h): the fog's own commands, the rest of lists 4-6 */
    const bool l46 = l >= RD_SHEET_HALF_LIST_FIRST && l <= RD_SHEET_HALF_LIST_LAST;
    const bool fogOwn = (k & RD_BENCH_BIT(RD_BENCH_C_FOG)) && !(vu && l46);
    k |= fogOwn ? RD_BENCH_BIT(RD_BENCH_C_FOG_ALONE) : l46 ? RD_BENCH_BIT(RD_BENCH_C_L46_REST) : 0u;
    if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_FOG) {
        k |= RD_BENCH_BIT(RD_BENCH_C_FOG_SPRITE); /* the table sprite apart from its offset */
    }
    return k;
}

void rd_bench_classify(const RdFrame *f, RdBenchSrcFn src, RdBenchAreaFn area, void *user,
                       uint32_t *const cls[RD_LIST_COUNT])
{
    if (!src) {
        src = srcOfTex;
    }
    if (!area) {
        area = benchAreaOf;
    }
    RdStateBlock st = f->startState;
    int post = -1, targetEffect = -1;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            cls[l][i] = 0;
            if (c->type == RDC_TARGET) {
                post = targetEffect = targetPost(&st, c);
            }
            if (rd__cmd_is_state(c->type)) {
                (void)rd__apply_state(&st, c);
                continue;
            }
            if (c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT) {
                continue;
            }
            if (c->type == RDC_POST_STUB && rd__perf_post_of_kind(c->b[0]) >= 0) {
                post = rd__perf_post_of_kind(c->b[0]);
            }
            uint32_t from = st.ds.texEnabled ? src(st.tex, user) : 0u;
            if (c->type == RDC_POST_STUB && f->payload &&
                (uint64_t)c->u[1] + sizeof(RdPostRec) <= f->payloadSize) {
                RdPostRec p;
                memcpy(&p, f->payload + c->u[1], sizeof(p));
                if (p.src) {
                    from = p.src; /* a source the record names (rd_no_volume.c reads it so) */
                }
            }
            cls[l][i] = classOf(f, l, c, &st, post, from, area, user);
        }
        /* the next list's work is the effect of the target in force */
        post = targetEffect;
    }
}

uint32_t rd_bench_mask(RdFrame *f, RdCmd *const orig[RD_LIST_COUNT],
                       uint32_t *const cls[RD_LIST_COUNT], uint32_t classMask, uint32_t listMask)
{
    uint32_t n = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        RdCmdList *list = &f->lists[l];
        if (!list->count || !orig[l]) {
            continue;
        }
        memcpy(list->cmds, orig[l], (size_t)list->count * sizeof(RdCmd));
        const bool whole = ((listMask >> l) & 1u) != 0;
        for (uint32_t i = 0; i < list->count; i++) {
            const uint32_t k = cls[l][i];
            if ((whole && (k & RD_BENCH_BIT(RD_BENCH_C_ACTION))) || (k & classMask)) {
                list->cmds[i].type = RDC_NOP;
                n++;
            }
        }
    }
    return n;
}

/* ------------------------------------------------------------ switches */

/* the cost split's switches (rd_post_cost.h), one mode each in its order */
#define PC_FIRST RD_BENCH_S_PC_MB_NO_DRAW
#define PC_LAST RD_BENCH_S_PC_SOFT_ONE_TAP
#define AC_FIRST RD_BENCH_S_AC_SPLIT /* rd_aura_cost.h's modes, in its order */
#define AC_LAST RD_BENCH_S_AC_LEAN

/* what each switch was before the bench changed it (taken at its first
   change, given back by rd_bench_switches_restore) */
static struct {
    bool taken;
    uint8_t filter;
    uint32_t crack;
    bool passes; /* [dev] perf_passes as it was */
    bool set[RD_BENCH_S_COUNT];
} s_sw;

static void takeBefore(void)
{
    if (!s_sw.taken) {
        s_sw.taken = true;
        s_sw.filter = g_rd.filterUpgrade;
        s_sw.crack = rd__crack_fill_bench_save();
        s_sw.passes = rd_perf_passes_mode();
    }
}

/* the tests' fake (RD_BENCH_S_FAKE): its applications so far */
static unsigned s_fakeApplied;

static void switchesRestore(void);

/* a unit's state line its switch and restore repeat at every row: written
   the first time alone (rd_start_checks.h rd__log_repeat_quiet) */
void rd_bench_switches_restore(void)
{
    rd__log_repeat_quiet(true);
    switchesRestore();
    rd__log_repeat_quiet(false);
    rd__crack_nofog_bench(false);
}

static void switchesRestore(void)
{
    if (!s_sw.taken) {
        return;
    }
    if (s_sw.set[RD_BENCH_S_NV_BREAK] || s_sw.set[RD_BENCH_S_NV_OPEN]) {
        rd__no_volume_bench_force(-1, -1);
    }
    if (s_sw.set[RD_BENCH_S_DATE_ONE]) {
        rd__date_one_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_OWN_PASS]) {
        rd__shadow_merge_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_LAMPS_1X] || s_sw.set[RD_BENCH_S_LAMPS_FULL]) {
        rd__lamps_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FILTER]) {
        g_rd.filterUpgrade = s_sw.filter;
    }
    if (s_sw.set[RD_BENCH_S_SCENE]) {
        rd__present_scene_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_NO_CRACK]) {
        rd__crack_fill_bench_restore(s_sw.crack);
    }
    if (s_sw.set[RD_BENCH_S_VOLUME_FS]) {
        rd__volume_fs_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_PASTE_SPEC]) {
        rd__paste_spec_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_REDUCE_SPEC]) {
        rd__reduce_spec_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_CONST_SPEC]) {
        rd__const_spec_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_ALPHA_DROP]) {
        rd__adrop_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FOG_FILL]) {
        rd__fog_fill_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_COMP_SPEC]) {
        rd__comp_spec_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_NO_DATE_SETUP]) {
        rd__date_setup_bench_skip(0);
    }
    if (s_sw.set[RD_BENCH_S_NO_BOX]) {
        rd__shadow_box_bench_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_SCOPES]) {
        (void)rhi_bench_scopes(-1);
    }
    if (s_sw.set[RD_BENCH_S_CLEAR_DUE] || s_sw.set[RD_BENCH_S_CLEAR_DUE_ON] ||
        s_sw.set[RD_BENCH_S_CLEAR_DUE_OFF]) {
        rd__clear_due_bench_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_PASSES]) {
        rd__set_perf_passes(s_sw.passes);
    }
    if (s_sw.set[RD_BENCH_S_CULL]) {
        rd__vis_set_mode(-1);
    }
    if (s_sw.set[RD_BENCH_S_SHADOW_PS2]) {
        rd__shadow_fine_bench_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_SHADOW_UNCAP]) {
        rd__shadow_fine_uncap_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_MBLUR_LOCAL]) {
        rd__mblur_local_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_TENT_SKIP] || s_sw.set[RD_BENCH_S_TENT_TWO]) {
        rd__shadow_fine_tent_bench_force(-1, -1);
    }
    if (s_sw.set[RD_BENCH_S_STEP_HOIST]) {
        rd__shadow_fine_step_bench_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_WHY_FAKE]) {
        rd__why_fake_on(0);
    }
    if (s_sw.set[RD_BENCH_S_NATIVE]) {
        (void)rd__native_hold_only(NULL, -1);
        (void)rd__native_bench_on(-1);
    }
    if (s_sw.set[RD_BENCH_S_RUN_PASSES]) {
        rd__dj_bench_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_SETS_APART]) {
        (void)rhi_bind_join_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_NATIVE_SHARE]) {
        (void)rd__native_share_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_VTX_POS]) {
        (void)rd__vtx_pos_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_CRACK_EARLY]) {
        rd__crack_bench_early_off(0);
    }
    if (s_sw.set[RD_BENCH_S_CRACK_TAPS]) {
        rd__crack_bench_no_taps(0);
    }
    if (s_sw.set[RD_BENCH_S_REDUCE_HW]) {
        rd__reduce_hw_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_MBLUR_SPEC]) {
        rd__mblur_spec_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_SOFT_HW]) {
        rd__soft_hw_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FLAT_HW]) {
        rd__flat_hw_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FLAT_EXT]) {
        rd__flat_hw_ext_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_MASK_SPEC]) {
        rd__mask_spec_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_A1X_HW]) {
        rd__a1x_hw_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FX_PLAIN]) {
        rd__fx_plain_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_GLOW_FOLD]) {
        rd__glow_fold_force(-1);
    }
    for (int sw = RD_BENCH_S_MB_FORMS_OFF; sw <= RD_BENCH_S_MB_ONE; sw++) {
        if (s_sw.set[sw]) {
            rd__mblur_forms_bench(-1); /* the motion blur's forms (rd_mblur_forms.c) */
        }
    }
    if (s_sw.set[RD_BENCH_S_AA0_QUADS]) {
        rd__aa0_quads_force(-1);
        rd__aa0_fixed_force(-1); /* the quads drawn with the fixed taps off */
    }
    if (s_sw.set[RD_BENCH_S_AA0_FIXED]) {
        rd__aa0_fixed_force(-1);
    }
    for (int sw = RD_BENCH_S_A1XF_LOADS; sw <= RD_BENCH_S_A1XF_GENERAL; sw++) {
        if (s_sw.set[sw]) {
            rd__a1x_form_force(-1); /* the softening's AA0 form (rd_a1x_form.c) */
        }
    }
    if (s_sw.set[RD_BENCH_S_ZFIRST]) {
        rd__zf_force(-1); /* the alpha-test splits by depth first (rd_zfirst.c) */
    }
    if (s_sw.set[RD_BENCH_S_ALPHA_PLAN]) {
        rd__zf_bench_alpha_plan(-1);
    }
    if (s_sw.set[RD_BENCH_S_LAMPS_AREA]) {
        rd__lamps_area_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FX_BLEND]) {
        rd__fx_blend_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_MB_GATHER]) {
        rd__mblur_gather_bench(-1); /* the motion blur's three gathers (rd_mblur_gather.c) */
    }
    if (s_sw.set[RD_BENCH_S_VU_LEAN] || s_sw.set[RD_BENCH_S_VU_LEAN_ND]) {
        rd__vl_force(-1); /* list 0's lean pixel entries (rd_vu_lean.c) */
    }
    if (s_sw.set[RD_BENCH_S_F2B_NEAR] || s_sw.set[RD_BENCH_S_F2B_FAR]) {
        rd__f2b_force(-1); /* list 0's opaque runs front to back (rd_f2b.c) */
    }
    if (s_sw.set[RD_BENCH_S_FOG_NO_DRAW] || s_sw.set[RD_BENCH_S_FOG_ONE_PIXEL]) {
        rd__cost_rows_fog_force(-1); /* the fog's table sprite as drawn (rd_cost_rows.c) */
    }
    if (s_sw.set[RD_BENCH_S_DATE_SKIP]) {
        rd__cost_rows_date_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_CRACK_SWAP]) {
        rd__crack_swap_force(-1); /* the crack fill's swap (rd_crack_fill.c) */
    }
    if (s_sw.set[RD_BENCH_S_FX_BOX]) {
        rd__fx_box_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FXS_AURA]) {
        rd__fx_straight_force(RD_FXS_AURA, -1); /* rd_fx_straight.c */
    }
    if (s_sw.set[RD_BENCH_S_FXS_MBLUR]) {
        rd__fx_straight_force(RD_FXS_MBLUR, -1);
    }
    if (s_sw.set[RD_BENCH_S_CRACK_STRAIGHT]) {
        rd__crack_straight_force(-1); /* rd_crack_straight.c */
    }
    if (s_sw.set[RD_BENCH_S_FOG_STRAIGHT]) {
        rd__fog_straight_force(-1); /* rd_fog_straight.c */
    }
    for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
        if (s_sw.set[RD_BENCH_S_SSTR0 + g]) {
            rd__sstr_force(g, -1); /* rd_sprite_straight.c */
        }
    }
    if (s_sw.set[RD_BENCH_S_SSTR_OWN]) {
        rd__sstr_own_force(-1); /* rd_sprite_straight.c, the reduction's own run */
    }
    if (s_sw.set[RD_BENCH_S_REDUCE_FLOAT]) {
        rd__reduce_float_force(-1); /* rd_reduce_float.c, the reduction in float */
    }
    if (s_sw.set[RD_BENCH_S_HOLD_MOVING]) {
        rd__hold_moving_force(-1); /* rd_hold.c, the copy while the scene moves */
    }
    for (int e = 0; e < RD_GLS_COUNT; e++) {
        if (s_sw.set[RD_BENCH_S_GLS_PASTE + e]) {
            rd__glow_straight_force(e, -1); /* rd_glow_straight.c */
        }
    }
    if (s_sw.set[RD_BENCH_S_AA0_ROWS]) {
        rd__aa0_rows_force(-1); /* rd_aa0_rows.c */
    }
    if (s_sw.set[RD_BENCH_S_VU_PM]) {
        rd__vpm_force(-1); /* rd_vu_pm.c */
        rd__vpm_force_fba(-1);
    }
    if (s_sw.set[RD_BENCH_S_VU_PM_FBA]) {
        rd__vpm_force_fba(-1); /* rd_vu_pm.c */
    }
    if (s_sw.set[RD_BENCH_S_VU_EARLY]) {
        rd__vez_force(-1); /* rd_vu_early.c */
    }
    if (s_sw.set[RD_BENCH_S_SNAP_TILE]) {
        rd__snap_tile_force(-1); /* rd_snap_tile.c */
    }
    if (s_sw.set[RD_BENCH_S_ZERO_CUT]) {
        rd__zc_force(-1); /* rd_zero_cut.c */
    }
    if (s_sw.set[RD_BENCH_S_SHEET_ADD_ON] || s_sw.set[RD_BENCH_S_SHEET_ADD_OFF]) {
        rd__sadd_force(-1); /* rd_sheet_add.c */
    }
    if (s_sw.set[RD_BENCH_S_ZHIDE_DRAWS] || s_sw.set[RD_BENCH_S_ZHIDE_TRIS]) {
        rd__zhide_bench_set(NULL, RD_ZHIDE_OFF); /* rd_zhide_model.c: the lists put back */
    }
    if (s_sw.set[RD_BENCH_S_HIZ0_ON] || s_sw.set[RD_BENCH_S_HIZ0_OFF]) {
        rd__vis_bench_row(0, 0u); /* rd_vis.c: list 0's Hi-Z rows */
        rd__vis_set_mode(-1);
    }
    if (s_sw.set[RD_BENCH_S_SHADOW_RECTS]) {
        rd__shadow_rects_force(-1); /* rd_shadow_rects.c */
    }
    if (s_sw.set[RD_BENCH_S_DATE_AREA]) {
        rd__date_area_force(-1); /* rd_date_area.c */
    }
    if (s_sw.set[RD_BENCH_S_SHEET_HALF]) {
        rd__sheet_half_force(-1); /* rd_sheet_half.c */
    }
    if (s_sw.set[RD_BENCH_S_AURA_ROWS]) {
        rd__aura_rows_force(-1); /* rd_aura_rows.c */
    }
    if (s_sw.set[RD_BENCH_S_AURA_ALPHA]) {
        rd__aura_alpha_force(-1); /* rd_aura_alpha.c */
    }
    if (s_sw.set[RD_BENCH_S_MENU_LEAN]) {
        rd__mlean_force(-1); /* rd_menu_lean.c */
    }
    if (s_sw.set[RD_BENCH_S_SB_CLIP]) {
        rd__shadow_box_clip_force(-1); /* rd_shadow_box.c */
    }
    if (s_sw.set[RD_BENCH_S_COUNT_STRAIGHT]) {
        rd__count_straight_force(-1); /* rd_count_straight.c */
    }
    if (s_sw.set[RD_BENCH_S_GLOW_BOX]) {
        rd__glow_box_force(-1); /* rd_glow_box.c */
    }
    if (s_sw.set[RD_BENCH_S_GLOW_BAND]) {
        rd__glow_band_force(-1); /* rd_glow_band.c */
    }
    if (s_sw.set[RD_BENCH_S_DEPTH_ALONE]) {
        rd__depth_alone_force(-1); /* rd_depth_alone.c */
    }
    if (s_sw.set[RD_BENCH_S_TAIL_DEPTH] || s_sw.set[RD_BENCH_S_TAIL_DEPTH_ATTACHED]) {
        rd__tail_depth_force(-1); /* rd_tail_depth.c */
    }
    if (s_sw.set[RD_BENCH_S_L11_PASS]) {
        rd__tail_depth_l11_force(-1); /* rd_tail_depth.c, list 11 apart */
    }
    for (int e = 0; e < RD_PL_COUNT; e++) {
        if (s_sw.set[RD_BENCH_S_PL_PASTE + e]) {
            rd__post_lean_force(e, -1); /* rd_post_lean.c */
        }
    }
    if (s_sw.set[RD_BENCH_S_MBLUR_AXIS]) {
        rd__mblur_axis_force(-1); /* rd_mblur_axis.c */
    }
    if (s_sw.set[RD_BENCH_S_FOG_EARLY]) {
        rd__fog_early_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_FOG_RO]) {
        rd__fog_ro_force(-1); /* rd_fog_ro.c */
    }
    if (s_sw.set[RD_BENCH_S_FOG_RO_NARROW] || s_sw.set[RD_BENCH_S_FOG_RO_WIDE]) {
        rd__fog_ro_wide_force(-1); /* rd_fog_ro.c, the narrowed tests or today's */
    }
    if (s_sw.set[RD_BENCH_S_VOLUME_BOUNDS]) {
        rd__volume_bounds_force(-1); /* rd_volume_bounds.c */
    }
    if (s_sw.set[RD_BENCH_S_VOLUME_PAIRS_ON] || s_sw.set[RD_BENCH_S_VOLUME_PAIRS_OFF] ||
        s_sw.set[RD_BENCH_S_VOLUME_PAIRS_ALL]) {
        rd__volume_pairs_force(-1); /* rd_volume_pairs.c */
    }
    if (s_sw.set[RD_BENCH_S_GLOW_CLEANUP_ON] || s_sw.set[RD_BENCH_S_GLOW_CLEANUP_OFF]) {
        rd__glow_cleanup_force(-1); /* rd_glow_cleanup.c */
    }
    /* LETTERBOX's block */
    if (s_sw.set[RD_BENCH_S_FOLD_DEAD_ON] || s_sw.set[RD_BENCH_S_FOLD_DEAD_OFF]) {
        rd__fold_dead_bench(-1); /* rd_fold_dead.c */
    }
    /* STRUCT's block */
    if (s_sw.set[RD_BENCH_S_RWIN_ON] || s_sw.set[RD_BENCH_S_RWIN_OFF]) {
        rd__rwin_force(-1); /* rd_reduce_window.c */
    }
    /* GLOWROWS's block */
    if (s_sw.set[RD_BENCH_S_GLOW_ROWS_ON] || s_sw.set[RD_BENCH_S_GLOW_ROWS_OFF]) {
        rd__glow_rows_force(-1); /* rd_glow_rows.c */
    }
    /* PASSBREAK's block */
    if (s_sw.set[RD_BENCH_S_RO_STENCIL_ON] || s_sw.set[RD_BENCH_S_RO_STENCIL_OFF]) {
        rd__ro_stencil_force(-1); /* rd_ro_stencil.c */
    }
    if (s_sw.set[RD_BENCH_S_TURN_ALL]) {
        rd__turn_all_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_MBLUR_PASS]) {
        rd__mblur_pass_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_AURA_MOVE]) {
        rd__aura_move_force(-1);
        rd__aura_lerp_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_SOFT_FOLD]) {
        rd__soft_fold_force(-1);
    }
    if (s_sw.set[RD_BENCH_S_WALK_KEEP]) {
        rd__walk_keep_bench_force(-1);
    }
    for (int sw = PC_FIRST; sw <= PC_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__post_cost_force(RD_PC_NONE); /* the cost split's mode off */
        }
    }
    if (s_sw.set[RD_BENCH_S_AA0_PAIRS]) {
        rd__aa0_pairs_force(-1);
        rd__aa0_fixed_force(-1); /* the loops drawn with the fixed taps off */
    }
    for (int sw = RD_BENCH_S_CS0; sw <= RD_BENCH_S_CS_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__cost_split_force(-1); /* the cost split's row off */
        }
    }
    for (int sw = RD_BENCH_S_FL0; sw <= RD_BENCH_S_FL_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__floor_force(-1); /* the floor's row off, its switches put back */
        }
    }
    for (int sw = RD_BENCH_S_ADR0; sw <= RD_BENCH_S_ADR_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__adreno_force(-1); /* the adreno row off, the constant form put back */
        }
    }
    for (int sw = RD_BENCH_S_SP0; sw <= RD_BENCH_S_SP_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__sprice_force(-1); /* SHEETPRICE: the sheet fold's row off */
        }
    }
    for (int sw = RD_BENCH_S_L0P0; sw <= RD_BENCH_S_L0P_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__l0p_force(-1); /* LIST0PRICE: the price row off */
        }
    }
    for (int sw = RD_BENCH_S_TR0; sw <= RD_BENCH_S_TR_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__tr_force(-1); /* TRYREV: the experiment row off */
        }
    }
    for (int sw = RD_BENCH_S_PP0; sw <= RD_BENCH_S_PP_LAST; sw++) {
        if (s_sw.set[sw]) {
            (void)rd__ppr_force(-1); /* PREPASS: the run's own pre-pass back */
        }
    }
    for (int sw = RD_BENCH_S_VTXP0; sw <= RD_BENCH_S_VTXP_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__vtxp_force(-1); /* VTXPRICE: the vertex price row off */
        }
    }
    for (int sw = RD_BENCH_S_VF0; sw <= RD_BENCH_S_VF_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__vf_force(-1); /* the vertex fetch row off (rd_vfetch_rows.h) */
        }
    }
    for (int sw = RD_BENCH_S_RDR0; sw <= RD_BENCH_S_RDR_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__reduce_rows_force(-1); /* the reduction's draw by today's entry */
        }
    }
    for (int sw = AC_FIRST; sw <= AC_LAST; sw++) {
        if (s_sw.set[sw]) {
            rd__aura_cost_force(RD_AC_NONE); /* the aura's split's mode off */
            if (sw != RD_BENCH_S_AC_L11_JOIN) {
                rd__aura_move_force(-1);
                rd__aura_lerp_force(-1);
            }
        }
    }
    if (s_sw.set[RD_BENCH_S_CRACK_GATHER]) {
        rd__crack_bench_gather(-1);
    }
    if (s_sw.set[RD_BENCH_S_ONEPASS]) {
        rd__op_bench_off(0);
    }
    for (int sw = RD_BENCH_S_NO_DUAL; sw <= RD_BENCH_S_NO_DUAL_LEANOLD; sw++) {
        if (s_sw.set[sw]) {
            rd__ndb_force(RD_NDB_NONE); /* the rows without dual-source blending */
        }
    }
    for (int sw = RD_BENCH_S_PIPES_FRESH; sw <= RD_BENCH_S_HELD_TWICE; sw++) {
        if (s_sw.set[sw]) {
            rd__bench_undo_unset(sw); /* the lamp frames' undoings (rd_bench_undo.c) */
        }
    }
#if ICO_DIAG179
    if (s_sw.set[RD_BENCH_S_CUT_CARRY]) {
        rd__pass_cut_force(RD_CUT_CARRY, -1);
    }
    if (s_sw.set[RD_BENCH_S_CUT_SKIP]) {
        rd__pass_cut_force(RD_CUT_SKIP, -1);
    }
    if (s_sw.set[RD_BENCH_S_CUT_LAST]) {
        rd__pass_cut_force(RD_CUT_LAST, -1);
    }
    if (s_sw.set[RD_BENCH_S_SCOPES_NARROW]) {
        (void)rhi_bench_scopes(-1);
    }
    for (int sw = RD_BENCH_S_AB_ZERO; sw <= RD_BENCH_S_AB_ONEPASS; sw++) {
        if (s_sw.set[sw]) {
            rd__ab_bench_force(-1);
        }
    }
    if (s_sw.set[RD_BENCH_S_COMPACT]) {
        rd__vu_compact_diag_gate(0);
    }
#endif
    memset(&s_sw, 0, sizeof(s_sw));
}

/* the variant's switch set (after every other restored) */
static void switchSetHere(int sw);

static void switchSet(int sw)
{
    rd__log_repeat_quiet(true); /* as rd_bench_switches_restore */
    switchSetHere(sw);
    rd__log_repeat_quiet(false);
}

static void switchSetHere(int sw)
{
    if (sw <= RD_BENCH_S_NONE || sw >= RD_BENCH_S_COUNT) {
        return;
    }
    takeBefore();
    s_sw.set[sw] = true;
    if (sw >= RD_BENCH_S_CS0 && sw <= RD_BENCH_S_CS_LAST) {
        rd__cost_split_force(sw - RD_BENCH_S_CS0); /* rd_cost_split.h: the plan's row */
        return;
    }
    if (sw >= RD_BENCH_S_FL0 && sw <= RD_BENCH_S_FL_LAST) {
        rd__floor_force(sw - RD_BENCH_S_FL0); /* rd_floor.h: the plan's row */
        return;
    }
    if (sw >= RD_BENCH_S_ADR0 && sw <= RD_BENCH_S_ADR_LAST) {
        rd__adreno_force(sw - RD_BENCH_S_ADR0); /* rd_adreno_rows.h: RD_ADR_* */
        return;
    }
    if (sw >= RD_BENCH_S_SP0 && sw <= RD_BENCH_S_SP_LAST) {
        rd__sprice_force(sw - RD_BENCH_S_SP0); /* SHEETPRICE: rd_sheet_price.h RD_SP_* */
        return;
    }
    if (sw >= RD_BENCH_S_L0P0 && sw <= RD_BENCH_S_L0P_LAST) {
        rd__l0p_force(sw - RD_BENCH_S_L0P0); /* LIST0PRICE: rd_l0_price.h RD_L0P_* */
        return;
    }
    if (sw >= RD_BENCH_S_TR0 && sw <= RD_BENCH_S_TR_LAST) {
        rd__tr_force(sw - RD_BENCH_S_TR0); /* TRYREV: rd_try_rows.h RD_TR_* */
        return;
    }
    if (sw >= RD_BENCH_S_PP0 && sw <= RD_BENCH_S_PP_LAST) {
        (void)rd__ppr_force(sw - RD_BENCH_S_PP0); /* PREPASS: rd_vu_pp_rows.h RD_PPR_* */
        return;
    }
    if (sw >= RD_BENCH_S_VTXP0 && sw <= RD_BENCH_S_VTXP_LAST) {
        rd__vtxp_force(sw - RD_BENCH_S_VTXP0); /* VTXPRICE: rd_vtx_price.h RD_VTXP_* */
        return;
    }
    if (sw >= RD_BENCH_S_VF0 && sw <= RD_BENCH_S_VF_LAST) {
        rd__vf_force(sw - RD_BENCH_S_VF0); /* rd_vfetch_rows.h RD_VF_* */
        return;
    }
    if (sw >= RD_BENCH_S_RDR0 && sw <= RD_BENCH_S_RDR_LAST) {
        rd__reduce_rows_force(sw - RD_BENCH_S_RDR0); /* rd_reduce_rows.h: RD_RDR_* */
        return;
    }
    switch (sw) {
    case RD_BENCH_S_NV_BREAK:
        rd__no_volume_bench_force(0, rd__no_volume_bench_mode() == 1 ? 0 : 1);
        break;
    case RD_BENCH_S_NV_OPEN:
        rd__no_volume_bench_force(1, 0);
        break;
    case RD_BENCH_S_DATE_ONE:
        rd__date_one_force(rd__date_one_mode() ? 0 : 1);
        break;
    case RD_BENCH_S_OWN_PASS:
        rd__shadow_merge_force(0);
        break;
    case RD_BENCH_S_LAMPS_1X:
        rd__lamps_force((int)(rd__lamps_bits() & ~(RD_LAMPS_LOWRESMS | RD_LAMPS_LOWRESMS8)));
        break;
    case RD_BENCH_S_LAMPS_FULL:
        rd__lamps_force((int)(rd__lamps_bits() & ~RD_LAMPS_LOWRES_ANY));
        break;
    case RD_BENCH_S_FILTER:
        g_rd.filterUpgrade =
            (uint8_t)(s_sw.filter == RD_FILTER_UPGRADE_ANISOTROPIC ? RD_FILTER_UPGRADE_TRILINEAR
                                                                   : RD_FILTER_UPGRADE_ANISOTROPIC);
        break;
    case RD_BENCH_S_SCENE:
        rd__present_scene_force(rd__present_scene_on() ? 0 : 1); /* the other way */
        break;
    case RD_BENCH_S_NO_CRACK:
        rd__crack_fill_set_enabled(false);
        break;
    case RD_BENCH_S_VOLUME_FS:
        rd__volume_fs_force(rd__volume_fs_on() ? 0 : 1);
        break;
    case RD_BENCH_S_PASTE_SPEC:
        rd__paste_spec_force(rd__paste_spec_on() ? 0 : 1);
        break;
    case RD_BENCH_S_REDUCE_SPEC:
        rd__reduce_spec_force(rd__reduce_spec_on() ? 0 : 1);
        break;
    case RD_BENCH_S_CONST_SPEC:
        rd__const_spec_force(rd__const_spec_on() ? 0 : 1);
        break;
    case RD_BENCH_S_ALPHA_DROP:
        rd__adrop_force(rd__adrop_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FOG_FILL:
        rd__fog_fill_force(rd__fog_fill_on() ? 0 : 1);
        break;
    case RD_BENCH_S_COMP_SPEC:
        rd__comp_spec_force(rd__comp_spec_on() ? 0 : 1);
        break;
    case RD_BENCH_S_NO_DATE_SETUP:
        rd__date_setup_bench_skip(1);
        break;
    case RD_BENCH_S_NO_BOX:
        rd__shadow_box_bench_force(1);
        break;
    case RD_BENCH_S_SCOPES:
        (void)rhi_bench_scopes(1); /* narrow to wide alone (rd_bench_candidates) */
        break;
    case RD_BENCH_S_CLEAR_DUE:
        /* the other way: off where its self-test turned it on (rd_clear_due.h) */
        rd__clear_due_bench_force(rd__clear_due_default(NULL) ? 0 : 1);
        break;
    case RD_BENCH_S_CLEAR_DUE_ON: /* CLEARDUE's pair: pended, past the self-test */
        rd__clear_due_bench_force(1);
        break;
    case RD_BENCH_S_CLEAR_DUE_OFF: /* drawn at the replay's start */
        rd__clear_due_bench_force(0);
        break;
    case RD_BENCH_S_PASSES:
        rd__set_perf_passes(!s_sw.passes);
        break;
    case RD_BENCH_S_CULL:
        rd__vis_set_mode(rd__vis_mode() == RD_VIS_FULL ? RD_VIS_FRUSTUM : RD_VIS_FULL);
        break;
    case RD_BENCH_S_SHADOW_PS2:
        rd__shadow_fine_bench_force(1);
        break;
    case RD_BENCH_S_SHADOW_UNCAP:
        rd__shadow_fine_uncap_force(1);
        break;
    case RD_BENCH_S_MBLUR_LOCAL:
        rd__mblur_local_force(rd__mblur_local_on() ? 0 : 1);
        break;
    case RD_BENCH_S_TENT_SKIP:
        rd__shadow_fine_tent_bench_force(rd__shadow_fine_skip_default() ? 0 : 1, -1);
        break;
    case RD_BENCH_S_TENT_TWO:
        rd__shadow_fine_tent_bench_force(-1, rd__shadow_fine_two_default() ? 0 : 1);
        break;
    case RD_BENCH_S_STEP_HOIST:
        rd__shadow_fine_step_bench_force(rd__shadow_fine_hoist_default() ? 0 : 1);
        break;
    case RD_BENCH_S_WHY_FAKE:
        rd__why_fake_on(1);
        break;
    case RD_BENCH_S_NATIVE:
        /* off where it draws (every command held at its verdict, so kept in
           the pre-pass: the reference path), on where it is off */
        if (rd_native_draw_on()) {
            (void)rd__native_hold_only(NULL, 0);
        } else {
            (void)rd__native_bench_on(1);
        }
        break;
    case RD_BENCH_S_RUN_PASSES:
        rd__dj_bench_force(0); /* each run's two passes together */
        break;
    case RD_BENCH_S_SETS_APART:
        (void)rhi_bind_join_force(0); /* one call a set */
        break;
    case RD_BENCH_S_NATIVE_SHARE:
        (void)rd__native_share_force(0); /* each corner its own value again */
        break;
    case RD_BENCH_S_VTX_POS:
        (void)rd__vtx_pos_force(0); /* the whole vertex read, each grid corner its own value */
        break;
    case RD_BENCH_S_CRACK_EARLY:
        rd__crack_bench_early_off(1); /* every tap of the runs read */
        break;
    case RD_BENCH_S_CRACK_TAPS:
        rd__crack_bench_no_taps(1); /* a reach of 0: no texel a crack */
        break;
    case RD_BENCH_S_REDUCE_HW:
        rd__reduce_hw_force(rd__reduce_hw_on() ? 0 : 1);
        break;
    case RD_BENCH_S_MBLUR_SPEC:
        rd__mblur_spec_force(rd__mblur_spec_on() ? 0 : 1);
        break;
    case RD_BENCH_S_SOFT_HW:
        rd__soft_hw_force(rd__soft_hw_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FLAT_HW:
        rd__flat_hw_force(rd__flat_hw_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FLAT_EXT:
        rd__flat_hw_ext_force(0);
        break;
    case RD_BENCH_S_MASK_SPEC:
        rd__mask_spec_force(rd__mask_spec_on() ? 0 : 1);
        break;
    case RD_BENCH_S_A1X_HW:
        rd__a1x_hw_force(rd__a1x_hw_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FX_PLAIN:
        rd__fx_plain_force(rd__fx_plain_on() ? 0 : 1);
        break;
    case RD_BENCH_S_GLOW_FOLD:
        rd__glow_fold_force(rd__glow_fold_on() ? 0 : 1);
        break;
    case RD_BENCH_S_MB_FORMS_OFF:
        rd__mblur_forms_bench(RD_MBF_BENCH_ALL_OFF);
        break;
    case RD_BENCH_S_MB_TWO:
        rd__mblur_forms_bench(RD_MBF_BENCH_TWO_FLIP);
        break;
    case RD_BENCH_S_MB_ONE:
        rd__mblur_forms_bench(RD_MBF_BENCH_ONE_ON);
        break;
    case RD_BENCH_S_AA0_QUADS:
        /* the fixed taps come first in sprite_a1x_ps: off, so the quads draw */
        if (rd__aa0_fixed_on()) {
            rd__aa0_fixed_force(0);
        }
        rd__aa0_quads_force(rd__aa0_quads_on() ? 0 : 1);
        break;
    case RD_BENCH_S_AA0_FIXED:
        rd__aa0_fixed_force(rd__aa0_fixed_on() ? 0 : 1);
        break;
    case RD_BENCH_S_A1XF_LOADS:
        rd__a1x_form_force(RD_A1XF_LOADS);
        break;
    case RD_BENCH_S_A1XF_PAIRS:
        rd__a1x_form_force(RD_A1XF_PAIRS);
        break;
    case RD_BENCH_S_A1XF_QUADS:
        rd__a1x_form_force(RD_A1XF_QUADS);
        break;
    case RD_BENCH_S_A1XF_FIXED:
        rd__a1x_form_force(RD_A1XF_FIX240); /* the draw's own steps' entry (rd_a1x_form.c) */
        break;
    case RD_BENCH_S_A1XF_GENERAL:
        rd__a1x_form_force(RD_A1XF_GENERAL);
        break;
    case RD_BENCH_S_ZFIRST:
        rd__zf_force(rd__zf_on() ? 0 : 1);
        break;
    case RD_BENCH_S_ALPHA_PLAN:
        rd__zf_bench_alpha_plan(1);
        break;
    case RD_BENCH_S_LAMPS_AREA:
        rd__lamps_area_force((rd__lamps_bits() & RD_LAMPS_AREA) ? 0 : 1);
        break;
    case RD_BENCH_S_FX_BLEND:
        rd__fx_blend_force(rd__fx_blend_on() ? 0 : 1);
        break;
    case RD_BENCH_S_MB_GATHER:
        rd__mblur_gather_bench(1);
        break;
    case RD_BENCH_S_VU_LEAN:
        rd__vl_force(0); /* vu_np_ps for every pass */
        break;
    case RD_BENCH_S_VU_LEAN_ND:
        rd__vl_force(2); /* vu_np_lean_ps for the discard-free entry's passes */
        break;
    case RD_BENCH_S_F2B_NEAR:
        rd__f2b_force(rd__f2b_on() ? 0 : 1);
        break;
    case RD_BENCH_S_F2B_FAR:
        rd__f2b_force(2);
        break;
    case RD_BENCH_S_FOG_NO_DRAW:
        rd__cost_rows_fog_force(RD_CR_FOG_NO_DRAW);
        break;
    case RD_BENCH_S_FOG_ONE_PIXEL:
        rd__cost_rows_fog_force(RD_CR_FOG_ONE_PIXEL);
        break;
    case RD_BENCH_S_DATE_SKIP:
        rd__cost_rows_date_force(1);
        break;
    case RD_BENCH_S_CRACK_SWAP:
        rd__crack_swap_force(rd__crack_swap_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FX_BOX:
        rd__fx_box_force(rd__fx_box_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FXS_AURA:
        rd__fx_straight_force(RD_FXS_AURA, rd__fx_straight_on(RD_FXS_AURA) ? 0 : 1);
        break;
    case RD_BENCH_S_FXS_MBLUR:
        rd__fx_straight_force(RD_FXS_MBLUR, rd__fx_straight_on(RD_FXS_MBLUR) ? 0 : 1);
        break;
    case RD_BENCH_S_CRACK_STRAIGHT:
        rd__crack_straight_force(rd__crack_straight_on(RD_CRS_22) ? 0 : 1);
        break;
    case RD_BENCH_S_FOG_STRAIGHT:
        rd__fog_straight_force(rd__fog_straight_on() ? 0 : 1);
        break;
    case RD_BENCH_S_SSTR0:
    case RD_BENCH_S_SSTR0 + 1:
    case RD_BENCH_S_SSTR0 + 2:
    case RD_BENCH_S_SSTR0 + 3:
    case RD_BENCH_S_SSTR0 + 4:
    case RD_BENCH_S_SSTR0 + 5:
    case RD_BENCH_S_SSTR_LAST:
        rd__sstr_force(sw - RD_BENCH_S_SSTR0, rd__sstr_group_on(sw - RD_BENCH_S_SSTR0) ? 0 : 1);
        break;
    case RD_BENCH_S_SSTR_OWN:
        rd__sstr_own_force(rd__sstr_own_on() ? 0 : 1);
        break;
    case RD_BENCH_S_REDUCE_FLOAT:
        rd__reduce_float_force(rd__reduce_float_on() ? 0 : 1);
        break;
    case RD_BENCH_S_HOLD_MOVING:
        rd__hold_moving_force(rd__hold_moving_on() ? 0 : 1);
        break;
    case RD_BENCH_S_AA0_ROWS:
        rd__aa0_rows_force(rd__aa0_rows_on() ? 0 : 1);
        break;
    case RD_BENCH_S_VU_PM:
        rd__vpm_force(0); /* vu_np_ps for every premultiplied pass */
        rd__vpm_force_fba(0);
        break;
    case RD_BENCH_S_VU_PM_FBA:
        rd__vpm_force_fba(0); /* vu_np_ps for the FBA entries' passes alone */
        break;
    case RD_BENCH_S_VU_EARLY:
        rd__vez_force(0); /* the premultiplied entries, the depth test after the pixel */
        break;
    case RD_BENCH_S_SNAP_TILE:
        rd__snap_tile_force(0); /* the composites drawn whole */
        break;
    case RD_BENCH_S_ZERO_CUT:
        rd__zc_force(0); /* every list 4-6 command drawn whole */
        break;
    case RD_BENCH_S_SHEET_ADD_ON:
        rd__sadd_force(1); /* the sheets within the budget left out, past the self-test */
        break;
    case RD_BENCH_S_SHEET_ADD_OFF:
        rd__sadd_force(0); /* every candidate drawn, counted */
        break;
    case RD_BENCH_S_SHADOW_RECTS:
        rd__shadow_rects_force(0); /* the count and composites over their box */
        break;
    case RD_BENCH_S_DATE_AREA:
        rd__date_area_force(rd__date_area_on() ? 0 : 1);
        break;
    case RD_BENCH_S_SHEET_HALF:
        rd__sheet_half_force(rd__sheet_half_on() ? 0 : 1);
        break;
    case RD_BENCH_S_AURA_ROWS:
        rd__aura_rows_force(rd__aura_rows_on() ? 0 : 1);
        break;
    case RD_BENCH_S_AURA_ALPHA:
        rd__aura_alpha_force(rd__aura_alpha_on() ? 0 : 1);
        break;
    case RD_BENCH_S_MENU_LEAN:
        rd__mlean_force(rd__mlean_on() ? 0 : 1);
        break;
    case RD_BENCH_S_SB_CLIP:
        rd__shadow_box_clip_force(rd__shadow_box_clip_mode() == 1 ? 0 : 1);
        break;
    case RD_BENCH_S_COUNT_STRAIGHT:
        rd__count_straight_force(rd__count_straight_on() ? 0 : 1);
        break;
    case RD_BENCH_S_GLOW_BOX:
        rd__glow_box_force(rd__glow_box_wanted() ? 0 : 1);
        break;
    case RD_BENCH_S_GLOW_BAND:
        rd__glow_band_force(rd__glow_band_on() ? 0 : 1);
        break;
    case RD_BENCH_S_DEPTH_ALONE:
        rd__depth_alone_force(rd__depth_alone_on() ? 0 : 1);
        break;
    case RD_BENCH_S_TAIL_DEPTH:
        rd__tail_depth_force(0); /* both forms off: the depth and its writes kept */
        break;
    case RD_BENCH_S_TAIL_DEPTH_ATTACHED:
        rd__tail_depth_force(1); /* the writes off, the depth attached */
        break;
    case RD_BENCH_S_L11_PASS:
        rd__tail_depth_l11_force(rd__tail_depth_l11_on() ? 0 : 1);
        break;
    case RD_BENCH_S_PL_PASTE:
    case RD_BENCH_S_PL_MBLUR: {
        const int e = sw - RD_BENCH_S_PL_PASTE;
        rd__post_lean_force(e, rd__post_lean_on(e) ? 0 : 1);
        break;
    }
    case RD_BENCH_S_MBLUR_AXIS:
        rd__mblur_axis_force(rd__mblur_axis_on() ? 0 : 1);
        break;
    case RD_BENCH_S_GLS_PASTE:
    case RD_BENCH_S_GLS_MASK:
    case RD_BENCH_S_GLS_CONST:
    case RD_BENCH_S_GLS_BLUR: {
        const int e = sw - RD_BENCH_S_GLS_PASTE;
        rd__glow_straight_force(e, rd__glow_straight_on(e) ? 0 : 1);
        break;
    }
    case RD_BENCH_S_FOG_EARLY:
        rd__fog_early_force(rd__fog_early_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FOG_RO:
        rd__fog_ro_force(rd__fog_ro_on() ? 0 : 1);
        break;
    case RD_BENCH_S_FOG_RO_NARROW:
        rd__fog_ro_wide_force(0); /* the narrowed tests: read in place where they allow it */
        break;
    case RD_BENCH_S_FOG_RO_WIDE:
        rd__fog_ro_wide_force(1); /* today's tests: the depth copied where they refuse */
        break;
    case RD_BENCH_S_VOLUME_BOUNDS:
        rd__volume_bounds_force(rd__volume_bounds_on() ? 0 : 1);
        break;
    case RD_BENCH_S_VOLUME_PAIRS_ON:
        rd__volume_pairs_force(1); /* the exact pairs left out */
        break;
    case RD_BENCH_S_VOLUME_PAIRS_OFF:
        rd__volume_pairs_force(0); /* every side quad drawn */
        break;
    case RD_BENCH_S_VOLUME_PAIRS_ALL:
        rd__volume_pairs_force(2); /* every shared pair left out, not exact */
        break;
    case RD_BENCH_S_GLOW_CLEANUP_ON:
        rd__glow_cleanup_force(1); /* the clean-up left out, past the self-test */
        break;
    case RD_BENCH_S_GLOW_CLEANUP_OFF:
        rd__glow_cleanup_force(0); /* the clean-up drawn */
        break;
    case RD_BENCH_S_FOLD_DEAD_ON: /* LETTERBOX's block */
        rd__fold_dead_bench(1);   /* the dead sprites left out */
        break;
    case RD_BENCH_S_FOLD_DEAD_OFF:
        rd__fold_dead_bench(0); /* drawn */
        break;
    case RD_BENCH_S_RWIN_ON: /* STRUCT's block */
        rd__rwin_force(1);   /* the reduction into the window */
        break;
    case RD_BENCH_S_RWIN_OFF:
        rd__rwin_force(0); /* the reduction into DISPLAY, the present reads it */
        break;
    case RD_BENCH_S_GLOW_ROWS_ON: /* GLOWROWS's block */
        rd__glow_rows_force(1);   /* the paste's pass over its rows */
        break;
    case RD_BENCH_S_GLOW_ROWS_OFF:
        rd__glow_rows_force(0); /* the paste's pass whole */
        break;
    case RD_BENCH_S_RO_STENCIL_ON: /* PASSBREAK's block */
        rd__ro_stencil_force(1);   /* the read-only pass's stencil untouched */
        break;
    case RD_BENCH_S_RO_STENCIL_OFF:
        rd__ro_stencil_force(0); /* loaded */
        break;
    case RD_BENCH_S_TURN_ALL:
        rd__turn_all_force(rd__turn_all_on() ? 0 : 1);
        break;
    case RD_BENCH_S_MBLUR_PASS:
        rd__mblur_pass_force(rd__mblur_pass_on() ? 0 : 1);
        break;
    case RD_BENCH_S_AURA_MOVE:
        rd__aura_move_force(rd__aura_move_on() ? 0 : 1);
        rd__aura_lerp_force(0); /* the moved paste by fx_frame_ps, as rc5 priced it */
        break;
    case RD_BENCH_S_SOFT_FOLD:
        rd__soft_fold_force(rd__soft_fold_on() ? 0 : 1);
        break;
    case RD_BENCH_S_WALK_KEEP:
        rd__walk_keep_bench_force(0); /* every DrawCB filled */
        break;
    case RD_BENCH_S_PC_MB_NO_DRAW:
    case RD_BENCH_S_PC_MB_OFF:
    case RD_BENCH_S_PC_MB_NEAREST:
    case RD_BENCH_S_PC_MB_NO_DISPLAY:
    case RD_BENCH_S_PC_MB_NO_SCENE:
    case RD_BENCH_S_PC_MB_COPY:
    case RD_BENCH_S_PC_MB_LOAD:
    case RD_BENCH_S_PC_SOFT_ONE_TAP:
        rd__post_cost_force(sw - PC_FIRST + RD_PC_MB_NO_DRAW); /* rd_post_cost.h's order */
        break;
    case RD_BENCH_S_AC_SPLIT:
    case RD_BENCH_S_AC_GS_TAPS:
    case RD_BENCH_S_AC_UNBLENDED:
    case RD_BENCH_S_AC_NO_SMALL:
    case RD_BENCH_S_AC_NO_PASTE:
    case RD_BENCH_S_AC_OPEN:
    case RD_BENCH_S_AC_NO_LOAD:
    case RD_BENCH_S_AC_SNAP_PASTE:
    case RD_BENCH_S_AC_UNTEXTURED:
    case RD_BENCH_S_AC_DUMMY_TEX:
    case RD_BENCH_S_AC_NO_DEPTH:
    case RD_BENCH_S_AC_NEAREST:
    case RD_BENCH_S_AC_NOLOAD:
    case RD_BENCH_S_AC_LEAN:
        rd__aura_move_force(1);                           /* the move, behind its self-test */
        rd__aura_cost_force(sw - AC_FIRST + RD_AC_SPLIT); /* rd_aura_cost.h's order */
        /* the moved paste by fx_frame_ps but in its own entry's row
           (rd_aura_lerp.c), so each row prices the draw rc5 priced */
        rd__aura_lerp_force(sw == RD_BENCH_S_AC_LEAN ? 1 : 0);
        break;
    case RD_BENCH_S_AC_L11_JOIN:
        rd__aura_cost_force(RD_AC_L11_JOIN);
        break;
    case RD_BENCH_S_AA0_PAIRS:
        /* the fixed taps come first in sprite_a1x_ps: off, so the loops draw */
        if (rd__aa0_fixed_on()) {
            rd__aa0_fixed_force(0);
        }
        rd__aa0_pairs_force(rd__aa0_pairs_on() ? 0 : 1);
        break;
    case RD_BENCH_S_CRACK_GATHER:
        rd__crack_bench_gather(rd__crack_gather_on() ? 0 : 1);
        break;
    case RD_BENCH_S_ONEPASS:
        rd__op_bench_off(1); /* every pair in two passes */
        break;
    case RD_BENCH_S_NO_DUAL:
    case RD_BENCH_S_NO_DUAL_ONEPASS:
    case RD_BENCH_S_NO_DUAL_ADROP:
    case RD_BENCH_S_NO_DUAL_FASTPS:
    case RD_BENCH_S_NO_DUAL_ALL:
    case RD_BENCH_S_NO_DUAL_NARROW:
    case RD_BENCH_S_NO_DUAL_NOLEAN:
    case RD_BENCH_S_NO_DUAL_NOAPART:
    case RD_BENCH_S_NO_DUAL_LEANOLD:
        rd__ndb_force(rd__ndb_form_of(sw)); /* rd_nodual_bench.h */
        break;
    case RD_BENCH_S_PIPES_FRESH:
    case RD_BENCH_S_PIPES_CACHED:
    case RD_BENCH_S_PIPES_LAMPS4:
    case RD_BENCH_S_ARENA_OLD:
    case RD_BENCH_S_HELD_TWICE:
        rd__bench_undo_set(sw);
        break;
#if ICO_DIAG179
    case RD_BENCH_S_CUT_CARRY:
        rd__pass_cut_force(RD_CUT_CARRY, rd__pass_cut_on(RD_CUT_CARRY) ? 0 : 1);
        break;
    case RD_BENCH_S_CUT_SKIP:
        rd__pass_cut_force(RD_CUT_SKIP, rd__pass_cut_on(RD_CUT_SKIP) ? 0 : 1);
        break;
    case RD_BENCH_S_CUT_LAST:
        rd__pass_cut_force(RD_CUT_LAST, rd__pass_cut_on(RD_CUT_LAST) ? 0 : 1);
        break;
    case RD_BENCH_S_SCOPES_NARROW:
        (void)rhi_bench_scopes(0); /* wide to narrow: the test build's risky step */
        break;
    case RD_BENCH_S_AB_ZERO:
        rd__ab_bench_force(RD_AB_ZERO);
        break;
    case RD_BENCH_S_AB_NODISCARD:
        rd__ab_bench_force(RD_AB_NODISCARD);
        break;
    case RD_BENCH_S_AB_FASTPS:
        rd__ab_bench_force(RD_AB_FASTPS);
        break;
    case RD_BENCH_S_AB_ND_CAMERA:
        rd__ab_bench_force(RD_AB_ND_CAMERA);
        break;
    case RD_BENCH_S_AB_ONEPASS:
        rd__ab_bench_force(RD_AB_ONEPASS);
        break;
    case RD_BENCH_S_COMPACT:
        rd__vu_compact_diag_gate(1);
        break;
#endif
    default:
        break;
    }
}

/* ------------------------------------------------------------ the frame */

static bool prepare(RdBenchFrame *b)
{
    bool ok = true;
    for (int l = 0; l < RD_LIST_COUNT && ok; l++) {
        const uint32_t n = b->f.lists[l].count;
        if (!n) {
            continue;
        }
        b->orig[l] = malloc((size_t)n * sizeof(RdCmd));
        b->cls[l] = calloc(n, sizeof(uint32_t));
        b->skip[l] = calloc(n, 1);
        ok = b->orig[l] && b->cls[l] && b->skip[l];
        if (ok) {
            memcpy(b->orig[l], b->f.lists[l].cmds, (size_t)n * sizeof(RdCmd));
        }
        b->commands += n;
    }
    if (!ok) {
        return false;
    }
    rd_bench_classify(&b->f, NULL, NULL, NULL, b->cls);
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < b->f.lists[l].count; i++) {
            const uint32_t k = b->cls[l][i];
            for (int c = 0; c < RD_BENCH_C_COUNT; c++) {
                b->classCount[c] += (k >> c) & 1u;
            }
            b->listActions[l] += k & 1u;
        }
    }
    rd_bench_named_draws(&b->f, &b->statueDraws, &b->guardDraws);
    return true;
}

/* ------------------------------------------------- the held targets' read */

uint32_t rd_bench_held_read(const RdFrame *f, int *list, uint32_t *cmd)
{
    /* a tick's first present writes these for the later ones (rd_interp.c
       feedback, rd_glow_hold.c, rd_layer.h); a frame's dump never holds
       their bytes (rd_dump.c) */
    const uint32_t held[] = {
        rd_target(RD_TARGET_FEED_HELD).id, rd_target(RD_TARGET_DISPLAY_HELD).id,
        rd_target(RD_TARGET_WORK3_HELD).id, rd__layer_id(RD_LAYER_SLOT_PRE_HELD)};

    enum { N = (int)(sizeof(held) / sizeof(held[0])) };

    bool written[N] = {false};
    if (list) {
        *list = -1;
    }
    if (cmd) {
        *cmd = 0;
    }
    if (!f) {
        return 0;
    }
    RdStateBlock st = f->startState;
    for (int l = rd__first_list((int)f->keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        for (uint32_t i = 0; i < cl->count; i++) {
            const RdCmd *c = &cl->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            for (int k = 0; k < N; k++) {
                if (held[k] == 0 || written[k]) {
                    continue;
                }
                if (rd__interp_reads(c, &st, held[k])) {
                    if (list) {
                        *list = l;
                    }
                    if (cmd) {
                        *cmd = i;
                    }
                    return held[k];
                }
                written[k] = rd__interp_writes(c, &st, held[k]) != 0;
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------- the hall's models */

void rd_bench_named_draws(const RdFrame *f, uint32_t *statue, uint32_t *guards)
{
    static const size_t ks = sizeof(RD_BENCH_STATUE_PREFIX) - 1u,
                        kg = sizeof(RD_BENCH_GUARD_PREFIX) - 1u;
    *statue = *guards = 0;
    for (int l = 0; f && l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (c->type != RDC_MESH && c->type != RDC_SKINNED) {
                continue;
            }
            const RdMeshRec *m = rd__mesh_rec(c->u[0]);
            if (!m) {
                continue;
            }
            if (strncmp(m->name, RD_BENCH_STATUE_PREFIX, ks) == 0) {
                (*statue)++;
            } else if (strncmp(m->name, RD_BENCH_GUARD_PREFIX, kg) == 0) {
                (*guards)++;
            }
        }
    }
}

bool rd_frame_retained_named(uint32_t number, uint32_t *statue, uint32_t *guards)
{
    const RdFrame *f = rd__retained_frame(number);
    *statue = *guards = 0;
    if (!f || !f->closed) {
        return false;
    }
    rd_bench_named_draws(f, statue, guards);
    return true;
}

static void releaseCopies(RdBenchFrame *b)
{
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        if (b->orig[l] && b->f.lists[l].cmds && b->f.lists[l].count) {
            memcpy(b->f.lists[l].cmds, b->orig[l], (size_t)b->f.lists[l].count * sizeof(RdCmd));
        }
        free(b->orig[l]);
        free(b->cls[l]);
        free(b->skip[l]);
        b->orig[l] = NULL;
        b->cls[l] = NULL;
        b->skip[l] = NULL;
    }
    rd__bench_skip_clear(); /* nothing of this frame read at a walk after it */
}

bool rd_bench_frame_load(RdBenchFrame *b, const void *bytes, size_t len, const char *path)
{
    memset(b, 0, sizeof(*b));
    if (!bytes || !len || !path || !g_rd.hasDevice) {
        return false;
    }
    FILE *fp = ico_fopen(path, "wb");
    if (!fp) {
        return false;
    }
    const bool wrote = fwrite(bytes, 1, len, fp) == len;
    const bool closed = fclose(fp) == 0;
    const bool loaded = wrote && closed && rd__load_frame(path, &b->f);
    (void)ico_remove(path);
    if (!loaded) {
        return false;
    }
    b->owned = true;
    b->bytes = len;
    if (!prepare(b)) {
        rd_bench_frame_free(b);
        return false;
    }
    return true;
}

bool rd_bench_frame_adopt(RdBenchFrame *b, const RdFrame *f)
{
    memset(b, 0, sizeof(*b));
    if (!f) {
        return false;
    }
    b->f = *f;
    b->owned = false;
    if (!prepare(b)) {
        releaseCopies(b);
        return false;
    }
    return true;
}

/* the load's images (named "dump" by rd__load_frame) and meshes, each
   once */
static void destroyMade(RdBenchFrame *b)
{
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &b->f.lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (c->type == RDC_TEXTURE) {
                RdTexRec *t = rd__tex_rec(c->u[0]);
                if (t && t->live && t->kind == RD_TEXKIND_IMAGE && strcmp(t->name, "dump") == 0) {
                    rd_destroy_texture((RdTex){c->u[0]});
                }
            } else if (c->type == RDC_MESH || c->type == RDC_SKINNED) {
                const RdMeshRec *m = rd__mesh_rec(c->u[0]);
                if (m && m->live) {
                    rd_destroy_vu_mesh((RdMesh){c->u[0]});
                }
            }
        }
    }
    const uint32_t st[2] = {b->f.startState.tex, b->f.endState.tex};
    for (int k = 0; k < 2; k++) {
        RdTexRec *t = st[k] ? rd__tex_rec(st[k]) : NULL;
        if (t && t->live && t->kind == RD_TEXKIND_IMAGE && strcmp(t->name, "dump") == 0) {
            rd_destroy_texture((RdTex){st[k]});
        }
    }
}

void rd_bench_frame_free(RdBenchFrame *b)
{
    rd_bench_settle();
    rd__bench_undo_forget(); /* the undoings' pipelines, places and bytes (the frame's run put
                                each back) */
    releaseCopies(b);
    if (b->owned) {
        if (g_rd.hasDevice && !rhi_device_lost()) {
            rhi_wait_idle(); /* nothing in flight reads what goes */
        }
        destroyMade(b);
        rd__frame_free(&b->f);
    }
    memset(b, 0, sizeof(*b));
}

/* ------------------------------------------------------------- variants */

/* the candidates the last set could not hold (rd_bench_dropped): their
   count and names */
static struct {
    int n;
    size_t at;
    char text[768];
} s_drop;

/* whether the host's rows take a row, while the variants are listed (rd_bench_variants_rows),
   or NULL */
static int (*s_rowsNamed)(const char *name, unsigned fam);

void rd_bench_variants_rows(int (*taken)(const char *name, unsigned fam))
{
    s_rowsNamed = taken;
}

static void bench_put(RdBenchVariant *out, int max, int *n, const char *name, uint32_t classes,
                      uint32_t lists, int sw, int knock, int sum)
{
    if (s_rowsNamed && *n > 0) {
        /* a row the host's rows do not take, by its words or its families: not listed, so
           the bench's cap of variants counts the rows the run takes (VTXPRICE: rows past 160
           were never offered on a frame with many rows; ROWS=floor: the floor's rows fell past
           it once every other candidate was listed before them) */
        static RdBenchVariant t;
        memset(&t, 0, sizeof(t));
        snprintf(t.name, sizeof(t.name), "%s", name);
        t.classes = classes;
        t.lists = lists;
        t.sw = sw;
        rd_bench_variant_marks(&t);
        if (!s_rowsNamed(name, t.fam)) {
            return;
        }
    }
    if (*n >= max) {
        s_drop.n++;
        if (s_drop.at < sizeof(s_drop.text)) {
            const int w =
                snprintf(s_drop.text + s_drop.at, sizeof(s_drop.text) - s_drop.at,
                         "%s%s (past the bench's %d variants)", s_drop.at ? ", " : "", name, max);
            s_drop.at += w > 0 ? (size_t)w : 0u;
        }
        return;
    }
    RdBenchVariant *v = &out[(*n)++];
    memset(v, 0, sizeof(*v));
    snprintf(v->name, sizeof(v->name), "%s", name);
    v->classes = classes;
    v->lists = lists;
    v->sw = sw;
    v->knock = (uint8_t)knock;
    v->sum = (uint8_t)sum;
}

#define HAS(c) (b->classCount[(c)] != 0)
#define BIT(c) RD_BENCH_BIT(c)

int rd_bench_variants(const RdBenchFrame *b, RdBenchVariant *out, int max)
{
    int n = 0;
    char name[96];
    bench_put(out, max, &n, "baseline", 0, 0, RD_BENCH_S_NONE, 0, 0);
    /* the lists, each whole */
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        if (b->listActions[l]) {
            snprintf(name, sizeof(name), "without list %d", l);
            bench_put(out, max, &n, name, 0, 1u << l, RD_BENCH_S_NONE, 1, 1);
        }
    }
    /* the parts (sum 2: disjoint; the volumes and the levels lie inside the
       window's knock-out, list 0's alpha and large draws inside list 0's) */
    if (HAS(RD_BENCH_C_VOLUMES)) {
        bench_put(out, max, &n, "without the shadow volumes' draws", BIT(RD_BENCH_C_VOLUMES), 0,
                  RD_BENCH_S_NONE, 1, 0);
    }
    if (HAS(RD_BENCH_C_WINDOW)) {
        bench_put(out, max, &n, "without the shadow window (reset, volumes, count, levels)",
                  BIT(RD_BENCH_C_WINDOW) | BIT(RD_BENCH_C_VOLUMES) | BIT(RD_BENCH_C_LEVELS), 0,
                  RD_BENCH_S_NONE, 1, 2);
    }
    if (HAS(RD_BENCH_C_LEVELS)) {
        bench_put(out, max, &n, "without the shadow levels", BIT(RD_BENCH_C_LEVELS), 0,
                  RD_BENCH_S_NONE, 1, 0);
    }

    /* the shadow chain a draw at a time (not in the parts' sum): the count's
     * draw (the levels then read the count target as an earlier replay left
     * it, the same shadow), each level (the composites read it as it was),
     * each composite (the one after it takes DATE's shared set-up) */
    static const struct {
        int c;
        const char *name;
    } kChain[] = {
        {RD_BENCH_C_RESOLVE,
         "without the shadow count's draw (the levels read the count as it was)"},
        {RD_BENCH_C_LEVEL0, "without the shadow level SHADOW0"},
        {RD_BENCH_C_LEVEL1, "without the shadow level SHADOW1"},
        {RD_BENCH_C_LEVEL2, "without the shadow level SHADOW2"},
        {RD_BENCH_C_COMP2, "without the shadow composite of SHADOW2 (the first)"},
        {RD_BENCH_C_COMP1, "without the shadow composite of SHADOW1 (the second)"},
        {RD_BENCH_C_COMP0, "without the shadow composite of SHADOW0 (the third)"},
    };

    for (size_t i = 0; i < sizeof(kChain) / sizeof(kChain[0]); i++) {
        if (HAS(kChain[i].c)) {
            bench_put(out, max, &n, kChain[i].name, BIT(kChain[i].c), 0, RD_BENCH_S_NONE, 1, 0);
        }
    }

    static const struct {
        int c;
        const char *name;
    } kParts[] = {
        {RD_BENCH_C_COMPOSITES, "without the shadow composites"},
        {RD_BENCH_C_FOG, "without the fog (and the crack fill it arms)"},
        {RD_BENCH_C_LAMPS_SETUP, "without the lamps' set-up (WORK2's clears, the depth fill)"},
        {RD_BENCH_C_LAMPS, "without the lamps' meshes"},
        {RD_BENCH_C_MASK, "without the glow mask"},
        {RD_BENCH_C_CHAIN, "without the blur chain"},
        {RD_BENCH_C_PASTE, "without the glow paste"},
        {RD_BENCH_C_GLOW_OTHER, "without the glow's other draws"},
        {RD_BENCH_C_AURA, "without the aura"},
        {RD_BENCH_C_MOTION_BLUR, "without the motion blur"},
        {RD_BENCH_C_DOF, "without the depth of field"},
        {RD_BENCH_C_SOFTEN, "without the softening"},
        {RD_BENCH_C_REDUCTION, "without the reduction (its draws: DISPLAY not drawn)"},
    };

    for (size_t i = 0; i < sizeof(kParts) / sizeof(kParts[0]); i++) {
        if (HAS(kParts[i].c)) {
            bench_put(out, max, &n, kParts[i].name, BIT(kParts[i].c), 0, RD_BENCH_S_NONE, 1, 2);
        }
    }
    if (HAS(RD_BENCH_C_FOG) && g_rd.hasDevice) {
        bench_put(out, max, &n, "without the crack fill", 0, 0, RD_BENCH_S_NO_CRACK, 1, 0);
    }
    if (HAS(RD_BENCH_C_L0_ALPHA)) {
        bench_put(out, max, &n, "list 0 without its alpha-tested and blended draws",
                  BIT(RD_BENCH_C_L0_ALPHA), 0, RD_BENCH_S_NONE, 1, 0);
    }
    if (HAS(RD_BENCH_C_L0_LARGE)) {
        bench_put(out, max, &n, "list 0 without its draws over a quarter of the picture",
                  BIT(RD_BENCH_C_L0_LARGE), 0, RD_BENCH_S_NONE, 1, 0);
    }
    /* the structural switches (no device: none) */
    if (!g_rd.hasDevice) {
        return n;
    }
    if (HAS(RD_BENCH_C_WINDOW)) {
        const int mode = rd__no_volume_bench_mode();
        bench_put(out, max, &n,
                  mode == 1 ? "the no-volume break mode off" : "the no-volume break mode on", 0, 0,
                  RD_BENCH_S_NV_BREAK, 0, 0);
        if (mode != 2) {
            bench_put(out, max, &n,
                      "the open no-volume mode (SCENE's pass not ended; pictures not "
                      "kept)",
                      0, 0, RD_BENCH_S_NV_OPEN, 0, 0);
        }
    }
    if (HAS(RD_BENCH_C_COMPOSITES)) {
        bench_put(out, max, &n,
                  rd__date_one_mode() ? "DATE's shared set-up off" : "DATE's shared set-up on", 0,
                  0, RD_BENCH_S_DATE_ONE, 0, 0);
    }
    if (HAS(RD_BENCH_C_VOLUMES) && rd__shadow_merge_on()) {
        bench_put(out, max, &n, "the shadow volumes in a pass of their own", 0, 0,
                  RD_BENCH_S_OWN_PASS, 0, 0);
    }
    if (HAS(RD_BENCH_C_LAMPS)) {
        const uint32_t bits = rd__lamps_bits();
        if (bits & (RD_LAMPS_LOWRESMS | RD_LAMPS_LOWRESMS8)) {
            bench_put(out, max, &n, "the lamps' pass at 1 sample", 0, 0, RD_BENCH_S_LAMPS_1X, 0, 0);
        }
        if (bits & RD_LAMPS_LOWRES_ANY) {
            bench_put(out, max, &n, "the lamps' target at full size (not the GS size)", 0, 0,
                      RD_BENCH_S_LAMPS_FULL, 0, 0);
        }
    }
    if (g_rd.filterUpgrade == RD_FILTER_UPGRADE_TRILINEAR ||
        g_rd.filterUpgrade == RD_FILTER_UPGRADE_ANISOTROPIC) {
        bench_put(out, max, &n,
                  g_rd.filterUpgrade == RD_FILTER_UPGRADE_ANISOTROPIC
                      ? "the texture filter trilinear (not anisotropic)"
                      : "the texture filter anisotropic (not trilinear)",
                  0, 0, RD_BENCH_S_FILTER, 0, 0);
    }
    if (HAS(RD_BENCH_C_REDUCTION)) {
        bench_put(out, max, &n,
                  rd__present_scene_on() ? "the present from DISPLAY (the reduction drawn)"
                                         : "the present from SCENE (no reduction where it may)",
                  0, 0, RD_BENCH_S_SCENE, 0, 0);
    }
    /* the volumes' stencil-only entry (rd_volume_fs.c) and the glow's paste
       by its own entry (rd_paste_spec.c), each the other way, where its
       self-test passed (a force cannot take either past its self-test) */
    if (HAS(RD_BENCH_C_VOLUMES) && rd__volume_fs_test_state(NULL) == 1) {
        bench_put(out, max, &n,
                  rd__volume_fs_on()
                      ? "the shadow volumes by sprite_ps (not the stencil-only entry)"
                      : "the shadow volumes by the stencil-only entry (date_clear_ps)",
                  0, 0, RD_BENCH_S_VOLUME_FS, 0, 0);
    }
    if (HAS(RD_BENCH_C_PASTE) && rd__paste_spec_test_state(NULL) == 1) {
        bench_put(out, max, &n,
                  rd__paste_spec_on() ? "the glow paste by fx_frame_ps (not its own entry)"
                                      : "the glow paste by its own entry (fx_paste_ps)",
                  0, 0, RD_BENCH_S_PASTE_SPEC, 0, 0);
    }
    /* the reduction by its own entry at scale 1 (rd_reduce_spec.c), the
     * other way, where its self-test passed: exact, so its picture must be
     * the baseline's */
    if (HAS(RD_BENCH_C_REDUCTION) && rd__reduce_spec_test_state(NULL) == 1) {
        bench_put(out, max, &n,
                  rd__reduce_spec_on() ? "the reduction by fx_sprite_ps (not its own entry)"
                                       : "the reduction by its own entry (fx_reduce_ps)",
                  0, 0, RD_BENCH_S_REDUCE_SPEC, 0, 0);
    }
    /* the constant fold's alpha alone by its own entry (rd_const_spec.c: the
     * aura's paste over the rows proven alpha 0), the other way, where its
     * self-test passed: exact, so its picture must be the baseline's */
    if (HAS(RD_BENCH_C_AURA) && rd__const_spec_test_state(NULL) == 1) {
        bench_put(out, max, &n,
                  rd__const_spec_on() ? "the alpha alone by fx_sprite_ps (not its own entry)"
                                      : "the alpha alone by its own entry (fx_const_ps)",
                  0, 0, RD_BENCH_S_CONST_SPEC, 0, 0);
    }
    /* the shadow composites' alpha passes not drawn where proven
     * (rd_alpha_drop.c), the other way, on a device without dual-source
     * blending: exact, so its picture must be the baseline's */
    if (HAS(RD_BENCH_C_COMPOSITES) && g_rd.noDual) {
        bench_put(out, max, &n,
                  rd__adrop_on() ? "the shadow composites' alpha passes all drawn"
                                 : "the shadow composites' alpha passes not drawn where proven",
                  0, 0, RD_BENCH_S_ALPHA_DROP, 0, 0);
    }
    /* the shadow composites' and levels' own entry (rd_comp_spec.c), the
     * other way, where its self-test passed */
    if ((HAS(RD_BENCH_C_COMPOSITES) || HAS(RD_BENCH_C_LEVELS)) &&
        rd__comp_spec_test_state(NULL) == 1) {
        bench_put(out, max, &n,
                  rd__comp_spec_on() ? "the shadow composites by sprite_ps (not their own entry)"
                                     : "the shadow composites by their own entry (sprite_comp_ps)",
                  0, 0, RD_BENCH_S_COMP_SPEC, 0, 0);
    }
    /* what the composites' cost follows (the phone's bench: the volumes' knock-out took
     * the composites with it, the empty composites skipped): DATE's set-ups
     * alone; the volumes out with the composites still drawn over the whole
     * picture (the box off, so nothing is skipped: the composites then read
     * levels of zeros and discard every fragment); the box off alone */
    if (HAS(RD_BENCH_C_COMPOSITES)) {
        bench_put(out, max, &n,
                  "without DATE's stencil set-ups (each DATE draw tests the bit as it was)", 0, 0,
                  RD_BENCH_S_NO_DATE_SETUP, 1, 0);
        bench_put(out, max, &n, "the shadow box off (the count and the composites drawn whole)", 0,
                  0, RD_BENCH_S_NO_BOX, 0, 0);
        if (HAS(RD_BENCH_C_VOLUMES)) {
            bench_put(out, max, &n,
                      "without the shadow volumes' draws, the composites drawn whole (the box off)",
                      BIT(RD_BENCH_C_VOLUMES), 0, RD_BENCH_S_NO_BOX, 1, 0);
        }
    }
    /* another package's switch is a row here: an RD_BENCH_S_* value
       (rd_bench.h), its case in switchSet (the variant's value) and in
       rd_bench_switches_restore (its force back to -1), and a bench_put() here
       when the frame has the class it acts on */
    return n;
}

/* a candidate (exact: its picture must be the baseline's; else priced) */
static void cand(RdBenchVariant *out, int max, int *n, const char *name, int sw, int exact)
{
    bench_put(out, max, n, name, 0, 0, sw, 0, 0);
    if (*n > 0 && out[*n - 1].sw == sw) {
        out[*n - 1].exact = (uint8_t)(exact != 0);
        out[*n - 1].priced = (uint8_t)(exact == 0);
    }
}

/* a priced candidate that knocks the commands of classes out (the cost
   split's softening rows): timed only, the picture changes */
static void candKnock(RdBenchVariant *out, int max, int *n, const char *name, uint32_t classes)
{
    const int was = *n;
    bench_put(out, max, n, name, classes, 0, RD_BENCH_S_NONE, 0, 0);
    if (*n > was) {
        out[*n - 1].priced = 1;
    }
}

/* TRYREV's row k (rd_try_rows.h), priced but for the exact rows (the fog by
   the depth test on and off: held to the baseline's picture): its switch,
   and the classes the bench knocks out with it (RD_TR_V124_PASTE_CRACK: the
   glow's paste) */
static void candTr(RdBenchVariant *out, int max, int *n, int k)
{
    const uint32_t classes = k == RD_TR_V124_PASTE_CRACK ? RD_BENCH_BIT(RD_BENCH_C_PASTE) : 0u;
    /* RD_TR_V125_LISTS12: lists 1 and 2 knocked out (pinned) */
    const uint32_t lists = k == RD_TR_V125_LISTS12 ? (1u << 1) | (1u << 2) : 0u;
    const int was = *n;
    bench_put(out, max, n, rd__tr_name(k), classes, lists, RD_BENCH_S_TR0 + k, 0, 0);
    if (*n > was) {
        out[*n - 1].priced = rd__tr_exact(k) ? 0 : 1;
    }
}

int rd_bench_dropped(const char **variants, const char **rows)
{
    const char *t = NULL;
    const int nr = rd__cost_split_dropped(&t);
    if (variants) {
        *variants = s_drop.text;
    }
    if (rows) {
        *rows = nr > 0 ? t : "";
    }
    return s_drop.n + nr;
}

/* the softening's AA0 rows by each form's entry: sprite_a1x_ps draws the
   decimation and the loads and pairs entries passed their self-test */
static bool formRows(void)
{
    return rd__a1x_hw_on() && rd__a1x_form_usable(RD_A1XF_LOADS) &&
           rd__a1x_form_usable(RD_A1XF_PAIRS);
}

/* ------------------------------------- the hidden-by-depth rows (rd_zhide.h) */

/* ------------------------------------- list 0's Hi-Z rows (rd_vis.h rd__vis_bench_row) */

/* f holds a list 0 VU mesh draw (the rows are offered) */
static bool hiz0FrameHas(const RdFrame *f)
{
    for (uint32_t i = 0; i < f->lists[0].count; i++) {
        const uint8_t t = f->lists[0].cmds[i].type;
        if (t == RDC_MESH || t == RDC_SKINNED || t == RDC_GRID) {
            return true;
        }
    }
    return false;
}

/* the row's mode for b's frame; the off row's count worked out here, by the
   test run once on the frame on the CPU */
static void hiz0Apply(RdBenchFrame *b, int sw)
{
    if (sw == RD_BENCH_S_HIZ0_ON) {
        rd__vis_set_mode(RD_VIS_FULL);
        rd__vis_bench_row(1, 0u);
    } else if (sw == RD_BENCH_S_HIZ0_OFF) {
        rd__vis_bench_row(0, 0u);
        rd__vis_set_mode(RD_VIS_FULL);
        (void)rd__vis_frame(&b->f, (int)b->f.keep);
        RdVisCounts c;
        rd__vis_counts(&c);
        rd__vis_set_mode(RD_VIS_FRUSTUM);
        rd__vis_bench_row(2, c.occluded);
    }
}

/* f holds a list 4-6 VU mesh drawn on SCENE (the rows are offered) */
static bool zhideFrameHas(const RdFrame *f)
{
    for (int l = 4; l <= 6 && l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            if (f->lists[l].cmds[i].type == RDC_MESH) {
                return true;
            }
        }
    }
    return false;
}

/* the row's choice made for b's frame (the model kept for it), after the
   switches were set */
static void zhideApply(RdBenchFrame *b, int sw)
{
    if (sw == RD_BENCH_S_ZHIDE_DRAWS || sw == RD_BENCH_S_ZHIDE_TRIS) {
        rd__zhide_bench_set(&b->f, sw == RD_BENCH_S_ZHIDE_DRAWS ? RD_ZHIDE_DRAWS : RD_ZHIDE_TRIS);
    }
}

int rd_bench_candidates(const RdBenchFrame *b, RdBenchVariant *out, int max)
{
    int n = 0;
    bench_put(out, max, &n, "baseline", 0, 0, RD_BENCH_S_NONE, 0, 0);
    if (!g_rd.hasDevice) {
        return n;
    }
    /* TRYREV's experiment rows first where ROWS names them (rd_try_rows.h:
       ahead of the cap of variants), else at the block's place below; the
       frame's list 2 walked for the v125 rows' offers first */
    rd__tr_plan(&b->f, trArea);
    for (int k = 0; rd__tr_first_get() && k < RD_TR_ROWS; k++) {
        if (rd__tr_offer(k, b->listActions)) {
            candTr(out, max, &n, k);
        }
    }
    /* PREPASS's rows first where ROWS names them (rd_vu_pp_rows.h) */
    for (int k = 0; rd__ppr_first_get() && k < RD_PPR_COUNT; k++) {
        if (rd__ppr_can(k) && rd__ppr_frame_has(&b->f)) {
            cand(out, max, &n, rd__ppr_name(k), RD_BENCH_S_PP0 + k, k != RD_PPR_SKIN);
        }
    }
    /* exact: the order and the work change, the picture must not */
    if (rhi_backend() == RHI_BACKEND_VULKAN && !rhi_limits()->wideBarriers) {
        cand(out, max, &n, "the barrier scopes wide (not the narrow ones)", RD_BENCH_S_SCOPES, 1);
    }
    if (HAS(RD_BENCH_C_AURA) && rd__pass_cut_on(RD_CUT_SKIP)) {
        cand(out, max, &n,
             rd__clear_due_default(NULL)
                 ? "AURA_WORK's clear drawn at the replay's start (not pended at its first touch)"
                 : "AURA_WORK's clear pended at its first touch (the clear cut on)",
             RD_BENCH_S_CLEAR_DUE, 1);
    }
    /* CLEARDUE's pair, where the pending's self-test passed: forced on and
     * off, each counting the clears it moved, so the phone prices the
     * clear-only pass whatever the run's default; exact */
    if (HAS(RD_BENCH_C_AURA) && rd__pass_cut_on(RD_CUT_SKIP) &&
        rd__clear_due_test_state(NULL) == 1) {
        cand(out, max, &n, "AURA_WORK's clear pended at its first touch (no clear-only pass): on",
             RD_BENCH_S_CLEAR_DUE_ON, 1);
        cand(out, max, &n,
             "AURA_WORK's clear pended at its first touch: off (drawn at the replay's start)",
             RD_BENCH_S_CLEAR_DUE_OFF, 1);
    }
    if (rhi_timestamps_supported()) {
        cand(out, max, &n,
             rd_perf_passes_mode() ? "the per-pass timing stamps off (not on every replay)"
                                   : "the per-pass timing stamps on every replay",
             RD_BENCH_S_PASSES, 1);
    }
    if (rd__vis_mode() != RD_VIS_OFF) {
        cand(out, max, &n,
             rd__vis_mode() == RD_VIS_FULL ? "the occlusion test off (the frustum skip alone)"
                                           : "the occlusion test on",
             RD_BENCH_S_CULL, 1);
    }
    /* the native draw the other way: timed, its picture held to the gate
       (gated: the A/B of the path on the frame, rd_native.h) */
    if (rd_native_draw_on() && !rd__native_held()) {
        cand(out, max, &n, "the native draw off (the reference path; held to the native gate)",
             RD_BENCH_S_NATIVE, 0);
        out[n - 1].gated = out[n - 1].sw == RD_BENCH_S_NATIVE;
    } else if (rd__native_bench_can_on()) {
        cand(out, max, &n, "the native draw on (not the reference path; held to the native gate)",
             RD_BENCH_S_NATIVE, 0);
        out[n - 1].gated = out[n - 1].sw == RD_BENCH_S_NATIVE;
    }
    /* the draw joins (rd_drawjoin.h): where they are on, off; exact */
    if (g_rd.noDual && rd__dj_batch_on()) {
        cand(out, max, &n, "the two-pass runs each drawn whole (not pass by pass)",
             RD_BENCH_S_RUN_PASSES, 1);
    }
    if (rhi_backend() == RHI_BACKEND_VULKAN && rhi_bind_join_enabled()) {
        cand(out, max, &n, "the descriptor sets bound one a call (not together)",
             RD_BENCH_S_SETS_APART, 1);
    }
    /* exact: the native draw's skinned and later-marked meshes' shared
       vertices off (each corner its own value: the same pixels, more vertex
       invocations), where the path draws with them */
    if (rd_native_draw_on() && !rd__native_held() && rd__native_share_on()) {
        cand(out, max, &n, "the native draw's skinned and later-marked shared vertices off",
             RD_BENCH_S_NATIVE_SHARE, 1);
    }
    /* exact: the native draw's position-only stream and its grids' shared
       vertices off (the whole vertex read, each grid corner its own value:
       the same pixels), where the path draws with them */
    if (rd_native_draw_on() && !rd__native_held() && rd__vtx_pos_on()) {
        cand(out, max, &n, "the native draw's position-only stream and grids' shared vertices off",
             RD_BENCH_S_VTX_POS, 1);
    }
    /* the one-pass blend off where it draws pairs in one pass (exact: the
       same bytes in two passes, rd_onepass.h), so its saving is priced on
       the frame */
    if (rd__op_triable()) {
        cand(out, max, &n, "the one-pass blend off (every pair in two passes)", RD_BENCH_S_ONEPASS,
             1);
    }
    /* the scene without dual-source blending, on a device that has it, alone
       and with each of the two-pass blend's own ways (rd_nodual_bench.h;
       exact, each) */
    n = rd__ndb_candidates(out, max, n);
    /* the lamp scene's rise between two release candidates (rc21 to rc22 on
       the PowerVR phone), each suspect undone on a lamps frame, exact
       (rd_bench_pipes.h, rd_bench_undo.c): the pipelines the frame binds
       made again without and with the driver's cache, the lamps' 4-sample
       pipelines made at first use as before they were in the start-up set,
       the meshes where the arena placed them before its retired spans, the
       live check's held bytes held once more */
    if (HAS(RD_BENCH_C_LAMPS) && rhi_backend() == RHI_BACKEND_VULKAN) {
        cand(out, max, &n, "the frame's pipelines made again without the driver's cache",
             RD_BENCH_S_PIPES_FRESH, 1);
        cand(out, max, &n, "the frame's pipelines made again through the driver's cache",
             RD_BENCH_S_PIPES_CACHED, 1);
        if (rd__lamps_lowres_ms()) {
            cand(out, max, &n,
                 "the lamps' 4-sample pipelines made at first use (not at start-up, "
                 "without the driver's cache)",
                 RD_BENCH_S_PIPES_LAMPS4, 1);
        }
    }
    if (HAS(RD_BENCH_C_LAMPS)) {
        cand(out, max, &n, "the frame's meshes where the old arena placed them (written in place)",
             RD_BENCH_S_ARENA_OLD, 1);
        if (rd__bench_held_bytes_now() > 0) {
            cand(out, max, &n, "the live check's held bytes held once more", RD_BENCH_S_HELD_TWICE,
                 1);
        }
    }
    /* the shadow levels' tent the other way where the frame has levels and
       the cuts are on (exact: the one pass's bytes; two passes the default
       since the PowerVR phone priced them 2.2 ms faster on the frames with
       large levels).  The empty skip is priced (slower there,
       owner-rc27-bench.csv) and not offered */
    if (HAS(RD_BENCH_C_LEVELS) && rd__shadow_fine_cuts()) {
        cand(out, max, &n,
             rd__shadow_fine_two_default()
                 ? "the shadow levels' tent in one pass (not across, then down)"
                 : "the shadow levels' tent in two passes (across, then down)",
             RD_BENCH_S_TENT_TWO, 1);
        /* the first step's columns once (exact: the same operations in the
           same order; SHADOW0's step 2.6 ms of a shadowed picture there, and
           the tent's price says such a pass's arithmetic is its cost) */
        cand(out, max, &n,
             rd__shadow_fine_hoist_default()
                 ? "the shadow levels' first step with its columns at every row"
                 : "the shadow levels' first step with its columns once (not at every row)",
             RD_BENCH_S_STEP_HOIST, 1);
    }
    /* priced: they change the picture by design, so they are timed only */
    if (HAS(RD_BENCH_C_LEVELS)) {
        cand(out, max, &n, "the shadow levels at the PS2's sizes (priced: the picture changes)",
             RD_BENCH_S_SHADOW_PS2, 0);
    }
    /* the levels at the scene's scale above the cap (the owner: "we want the
       shadows to scale"), where the frame's count was above it and the cap
       is in force: what removing the cap costs, priced (the picture changes:
       the scaled levels' shadow, not the PS2 sizes') */
    if (HAS(RD_BENCH_C_LEVELS) && rd__shadow_fine_above_cap() && !rd__shadow_fine_uncapped()) {
        cand(out, max, &n,
             "the shadow levels at the scene's scale above the cap of 3 (priced: the picture "
             "changes)",
             RD_BENCH_S_SHADOW_UNCAP, 0);
    }
    if (HAS(RD_BENCH_C_FOG)) {
        cand(out, max, &n, "the crack fill off (priced: the picture changes)", RD_BENCH_S_NO_CRACK,
             0);
        /* the crack fill in the fog's own pass the other way, where its
           self-test's case without a draw after the fog passed (rd_fog_one.c:
           off by default in every build, its case with a draw after the fog
           refuses it; a release candidate runs the self-test for this row) */
        if (rd__fog_fill_bench_ok()) {
            cand(out, max, &n,
                 rd__fog_fill_on() ? "the crack fill in a pass of its own after lists 4-6 (not "
                                     "in the fog's pass; priced: the cracks' colour)"
                                   : "the crack fill first in the fog's own pass (priced: the "
                                     "cracks' colour)",
                 RD_BENCH_S_FOG_FILL, 0);
        }
        /* what the fill's cost is (PIXFILL): its taps, or its pass and copy;
           the early leave off is exact (the same verdict at every texel), a
           reach of 0 fills no crack */
        if (rd__crack_bench_early_on()) {
            cand(out, max, &n, "the crack fill's early leave off (every tap of its runs read)",
                 RD_BENCH_S_CRACK_EARLY, 1);
        }
        cand(out, max, &n,
             "the crack fill's taps off (its pass and copy alone; priced: the picture changes)",
             RD_BENCH_S_CRACK_TAPS, 0);
        /* the fill's inside by its straight-line entries the other way, where
           their self-test passed (rd_crack_straight.c: exact); the row changes
           only the fills a straight-line entry takes (crack_fill_ps draws them
           whole instead) */
        if (rd__crack_straight_test_state(NULL) == 1) {
            cand(out, max, &n,
                 rd__crack_straight_on(RD_CRS_22)
                     ? "the crack fill by crack_fill_ps alone (not crack_straight_22_ps, _32_ps "
                       "over its inside)"
                     : "the crack fill's inside by crack_straight_22_ps, _32_ps (not "
                       "crack_fill_ps alone)",
                 RD_BENCH_S_CRACK_STRAIGHT, 1);
        }
        /* the fog's one case by its own entry the other way, where its
           self-test passed (rd_fog_straight.c: exact); the row changes only
           the fog's pipeline (fog_lut_ps draws it instead) */
        if (rd__fog_straight_test_state(NULL) == 1) {
            cand(out, max, &n,
                 rd__fog_straight_on()
                     ? "the fog by fog_lut_ps (not its own entry fog_straight_ps)"
                     : "the fog by its own entry fog_straight_ps (not fog_lut_ps)",
                 RD_BENCH_S_FOG_STRAIGHT, 1);
        }
        /* the early test by two gathers (exact where its self-test passed) */
        if (rd__crack_gather_test() == 1) {
            cand(out, max, &n,
                 rd__crack_gather_on() ? "the crack fill's early test by its loads (not gathers)"
                                       : "the crack fill's early test by two gathers",
                 RD_BENCH_S_CRACK_GATHER, 1);
        }
        /* the fill's snapshot the other way, where the swap's self-test
           passed (rd_crack_fill.c FILLSWAP: the same bytes): with the swap
           no copy of SCENE and no load, the fill writing every texel; without
           it SCENE copied into its snapshot and the fill's pass loaded */
        if (rd__crack_swap_test() == 1) {
            cand(out, max, &n,
                 rd__crack_swap_on() ? "the crack fill's snapshot by a copy of SCENE, its pass "
                                       "loaded (not the swap)"
                                     : "the crack fill's snapshot by the swap: no copy of SCENE, "
                                       "no load, every texel written",
                 RD_BENCH_S_CRACK_SWAP, 1);
        }
    }
    /* the reduction's per-pixel work split (rd_reduce_rows.h): its draw by
     * the plain copy, in its state, by Load, with the tint and fold in float,
     * and without the fold's steps; each replaces the reduction's draw alone */
    if (HAS(RD_BENCH_C_REDUCTION) && rd__reduce_rows_offer()) {
        for (int k = 0; k < RD_RDR_ROWS && k <= RD_BENCH_S_RDR_LAST - RD_BENCH_S_RDR0; k++) {
            cand(out, max, &n, rd__reduce_rows_name(k), RD_BENCH_S_RDR0 + k,
                 rd__reduce_rows_exact(k) ? 1 : 0);
        }
    }
    /* the reduction above 1x by its own entry the other way, where its
     * self-test passed: exact */
    if (HAS(RD_BENCH_C_REDUCTION) && rd__reduce_hw_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__reduce_hw_on() ? "the reduction above 1x by sprite_ps (not its own entry)"
                                : "the reduction above 1x by its own entry (sprite_reduce_ps)",
             RD_BENCH_S_REDUCE_HW, 1);
    }
    /* the motion blur by its own entry the other way, where its self-test
     * passed: exact */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__mblur_spec_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__mblur_spec_on() ? "the motion blur by fx_sprite_ps (not its own entry)"
                                 : "the motion blur by its own entry (fx_mblur_ps)",
             RD_BENCH_S_MBLUR_SPEC, 1);
    }
    /* the softening's composite by the lean sprite entry the other way,
     * where its self-test passed: exact */
    if (HAS(RD_BENCH_C_SOFTEN) && rd__soft_hw_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__soft_hw_on() ? "the softening's composite by sprite_ps (not the lean entry)"
                              : "the softening's composite by the lean entry (sprite_reduce_ps)",
             RD_BENCH_S_SOFT_HW, 1);
    }
    /* the fog inside SCENE's pass the other way, where its self-test
     * passed: exact */
    if (HAS(RD_BENCH_C_FOG) && rd__fog_early_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__fog_early_on() ? "the fog in its own pass (not inside SCENE's pass)"
                                : "the fog inside SCENE's pass (the depth copied early)",
             RD_BENCH_S_FOG_EARLY, 1);
    }
    /* the fog's depth read in place in SCENE's read-only pass the other
     * way, where its self-test passed: exact */
    if (HAS(RD_BENCH_C_FOG) && rd__fog_ro_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__fog_ro_on() ? "the fog by a copy of the depth (not read in place)"
                             : "the fog reading the depth in place (its pass read-only)",
             RD_BENCH_S_FOG_RO, 1);
    }
    /* the fog's depth by the narrowed tests and by today's, where its
     * self-test passed: exact; each row counts the fogs the two differ on */
    if (HAS(RD_BENCH_C_FOG) && rd__fog_ro_test_state(NULL) == 1) {
        cand(out, max, &n,
             ("the fog's depth read in place where the narrowed tests allow it (list 3's DATE "
              "draws and list 5's Z write judged as drawn)"),
             RD_BENCH_S_FOG_RO_NARROW, 1);
        cand(out, max, &n,
             ("the fog's depth copied where today's tests refuse the read in place (every DATE "
              "draw a stencil write, the GS's Z write)"),
             RD_BENCH_S_FOG_RO_WIDE, 1);
    }
    /* the shadow volumes' closed groups under the depth bounds the other
     * way, where its self-test passed: exact */
    if (HAS(RD_BENCH_C_VOLUMES) && rd__volume_bounds_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__volume_bounds_on()
                 ? "the shadow volumes drawn whole (not their closed groups under the depth bounds)"
                 : "the shadow volumes' closed groups under the depth bounds",
             RD_BENCH_S_VOLUME_BOUNDS, 1);
    }
    /* the shadow volumes' shared side quads, where the self-test passed:
     * the exact pairs left out and every quad drawn (exact), and every
     * shared pair left out (priced: within its bound, not exact) */
    if (HAS(RD_BENCH_C_VOLUMES) && rd__volume_pairs_test_state(NULL) == 1) {
        cand(out, max, &n,
             "the shadow volumes' exact shared side quads left out (the same primitives; exact)",
             RD_BENCH_S_VOLUME_PAIRS_ON, 1);
        cand(out, max, &n, "the shadow volumes' shared side quads all drawn (exact)",
             RD_BENCH_S_VOLUME_PAIRS_OFF, 1);
        cand(out, max, &n,
             ("the shadow volumes' shared side quads all left out, the release candidates' "
              "earlier form (priced: within its bound)"),
             RD_BENCH_S_VOLUME_PAIRS_ALL, 0);
    }
    /* the present turned whole the other way, where its self-test passed:
     * priced (held to its gate, not to bytes) */
    if (rd__turn_all_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__turn_all_on() ? "the present with its turn pass (not turned in one pass)"
                               : "the present turned in one pass (priced: within its gate)",
             RD_BENCH_S_TURN_ALL, 0);
    }
    /* the motion blur by the constant blend in SCENE's open pass, where its
     * self-test held SCENE to the gate (a release candidate runs it with the
     * path off: it priced slower than the swap on the Adreno 640, and its
     * gate does not hold on the shown picture): priced (not held to bytes
     * or to the shown picture's gate) */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__mblur_pass_bench_ok()) {
        cand(out, max, &n,
             rd__mblur_pass_on()
                 ? "the motion blur by its swap (not by the constant blend in the open pass)"
                 : "the motion blur by the constant blend in the open pass (not its swap)",
             RD_BENCH_S_MBLUR_PASS, 0);
    }
    /* the motion blur's one full-target draw split into its parts
     * (rd_post_cost.h): 22 to 30 ms on the Pixel 4 XL in its swap form,
     * where the fog's draw is 0.2 ms.  The swap's parts where the motion
     * blur takes the swap; the copy for the swap and the swap's pass
     * loaded are the same bytes (exact), the rest priced */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && g_rd.hasDevice) {
        if (rd__post_cost_mblur_swaps()) {
            cand(out, max, &n,
                 "the motion blur's draw not drawn, its swap kept (priced: the picture changes)",
                 RD_BENCH_S_PC_MB_NO_DRAW, 0);
            cand(out, max, &n,
                 "the motion blur by a copy of SCENE into its snapshot (not the swap)",
                 RD_BENCH_S_PC_MB_COPY, 1);
            cand(out, max, &n, "the motion blur's pass after its swap loaded (not DONT_CARE)",
                 RD_BENCH_S_PC_MB_LOAD, 1);
        }
        /* DISPLAY's loads or the snapshot's load left out of the draw as it
         * is, in fx_mblur_forms_ps (rd_post_cost.h): before, these rows
         * changed the draw's state and so its entry (fx_sprite_ps, fx_plain_ps
         * and, without the blend, no swap), which the rows priced too */
        if (rd__mblur_forms_ready()) {
            cand(out, max, &n,
                 rd__mblur_gather_on()
                     ? "the motion blur without DISPLAY's read: its four loads left out in "
                       "fx_mblur_forms_ps, not the gathers' entry (priced: the picture changes)"
                     : "the motion blur without DISPLAY's read: its four loads left out (priced: "
                       "the picture changes)",
                 RD_BENCH_S_PC_MB_NO_DISPLAY, 0);
            cand(out, max, &n,
                 rd__mblur_gather_on()
                     ? "the motion blur without SCENE's read: the snapshot's load left out in "
                       "fx_mblur_forms_ps, not the gathers' entry (priced: the picture changes)"
                     : "the motion blur without SCENE's read: the snapshot's load left out "
                       "(priced: the picture changes)",
                 RD_BENCH_S_PC_MB_NO_SCENE, 0);
        }
        cand(out, max, &n, "the motion blur off: no swap, no draw (priced: the picture changes)",
             RD_BENCH_S_PC_MB_OFF, 0);
        cand(out, max, &n,
             "the motion blur reading DISPLAY nearest, 1 load not 4 (priced: the picture changes)",
             RD_BENCH_S_PC_MB_NEAREST, 0);
    }
    /* the softening split into its parts (rd_post_cost.h): about 60 ms a
     * picture on the Pixel 4 XL, 50 of it its composites' pass on SCENE.
     * Each part's commands knocked out, and the decimation's area box
     * (8 or 9 by 7 or 8 loads an AA0 texel there) for one bilinear tap */
    if (HAS(RD_BENCH_C_SOFTEN)) {
        candKnock(out, max, &n, "the softening not drawn (priced: the picture changes)",
                  BIT(RD_BENCH_C_SOFTEN));
        if (HAS(RD_BENCH_C_SOFT_AA0)) {
            candKnock(out, max, &n,
                      "the softening's AA0 decimation not drawn (priced: the picture changes)",
                      BIT(RD_BENCH_C_SOFT_AA0));
        }
        if (HAS(RD_BENCH_C_SOFT_AA1)) {
            candKnock(out, max, &n,
                      "the softening's AA1 pass not drawn (priced: the picture changes)",
                      BIT(RD_BENCH_C_SOFT_AA1));
        }
        if (HAS(RD_BENCH_C_SOFT_COMP)) {
            candKnock(
                out, max, &n,
                "the softening's composites onto SCENE not drawn (priced: the picture changes)",
                BIT(RD_BENCH_C_SOFT_COMP));
        }
        if (HAS(RD_BENCH_C_SOFT_AA0) && g_rd.hasDevice) {
            cand(out, max, &n,
                 "the softening's AA0 read of SCENE by one bilinear tap (priced: the picture "
                 "changes)",
                 RD_BENCH_S_PC_SOFT_ONE_TAP, 0);
        }
        /* the decimation in two steps the other way, where its self-test
         * passed (rd_aa0_rows.c: exact): with it on, the row draws the
         * decimation by the entry the form note gives without it (the fixed
         * taps in a release candidate) and no rows pass */
        if (HAS(RD_BENCH_C_SOFT_AA0) && rd__aa0_rows_test_state(NULL) == 1) {
            cand(out, max, &n,
                 rd__aa0_rows_on()
                     ? "the softening's SCENE into AA0 in one pass by its form's entry (not its "
                       "rows into ROWS, then its column: aa0_rows_ps, aa0_col_ps)"
                     : "the softening's SCENE into AA0 in two passes: its rows into ROWS, then "
                       "its column (aa0_rows_ps, aa0_col_ps)",
                 RD_BENCH_S_AA0_ROWS, 1);
        }
        /* the box's x by bilinear pairs the other way, where its self-test
         * passed (rd_aa0_pairs.c): priced (held to its gate, not to bytes) */
        if (HAS(RD_BENCH_C_SOFT_AA0) && rd__aa0_pairs_test_state(NULL) == 1 && !formRows()) {
            cand(out, max, &n,
                 rd__aa0_pairs_on()
                     ? "the softening's AA0 read of SCENE by loads alone (not bilinear pairs)"
                     : "the softening's AA0 read of SCENE by bilinear pairs (priced: within a "
                       "level)",
                 RD_BENCH_S_AA0_PAIRS, 0);
        }
    }
    /* the aura at the shadow break the other way, where its self-test
     * passed (a release candidate runs it with the path off: it priced
     * slower than its break on the Adreno 640): priced (held to its gate,
     * not to bytes) */
    if (HAS(RD_BENCH_C_AURA) && rd__aura_move_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__aura_move_on()
                 ? "the aura with its break (not at the shadow break)"
                 : "the aura at the shadow break and its paste in the open pass (not with its "
                   "break)",
             RD_BENCH_S_AURA_MOVE, 0);
        /* what the move's paste costs, a part at a time (rd_aura_cost.h),
         * the move forced on: priced, each */
        cand(out, max, &n,
             "the aura at the shadow break, its paste split by rows (the alpha alone where "
             "FEED128 is 0)",
             RD_BENCH_S_AC_SPLIT, 0);
        cand(out, max, &n,
             "the aura at the shadow break, its paste by the GS's own taps (no above-1x kernel, "
             "priced)",
             RD_BENCH_S_AC_GS_TAPS, 0);
        cand(out, max, &n,
             "the aura at the shadow break, its paste unblended (priced: the picture changes)",
             RD_BENCH_S_AC_UNBLENDED, 0);
        /* where the move's 37 to 40 GPU ms go (a release candidate's bench on the Pixel 4
         * XL: its passes, loads and stores the same as its break's): its small passes
         * alone, its paste alone, its paste in the open pass (FEED128 readable before SCENE
         * begins again), SCENE begun again after them without its loads; priced, each */
        cand(out, max, &n,
             "the aura at the shadow break without its small passes (the paste alone, priced: "
             "the picture changes)",
             RD_BENCH_S_AC_NO_SMALL, 0);
        cand(out, max, &n,
             "the aura at the shadow break without its paste (the small passes alone, priced: "
             "the picture changes)",
             RD_BENCH_S_AC_NO_PASTE, 0);
        cand(out, max, &n,
             "the aura at the shadow break, FEED128 readable before SCENE begins again (its paste "
             "in the open pass)",
             RD_BENCH_S_AC_OPEN, 0);
        cand(out, max, &n,
             "the aura at the shadow break, SCENE begun again after its small passes without its "
             "loads (priced: the picture changes)",
             RD_BENCH_S_AC_NO_LOAD, 0);
        /* the moved paste's draw taken apart (rc3: every row drawing it 34 to 39 ms
         * slower, the CPU's own time the same): today's paste after the moved small
         * passes (exact), no texture, a 1 x 1 texture, no depth; priced but the first */
        cand(out, max, &n,
             "the aura's small passes at the shadow break, its paste by its snapshot as in place "
             "(the same picture)",
             RD_BENCH_S_AC_SNAP_PASTE, 1);
        cand(out, max, &n,
             "the aura at the shadow break, its paste reading no texture (priced: the picture "
             "changes)",
             RD_BENCH_S_AC_UNTEXTURED, 0);
        cand(out, max, &n,
             "the aura at the shadow break, its paste reading a 1x1 texture (priced: the picture "
             "changes)",
             RD_BENCH_S_AC_DUMMY_TEX, 0);
        cand(out, max, &n,
             "the aura at the shadow break, its paste without a depth (priced where it had one)",
             RD_BENCH_S_AC_NO_DEPTH, 0);
        /* fx_frame_ps's textured path taken apart (rc5: +34 to +40 ms reading FEED128, +33
         * to +38 a 1x1 texture, +8 to +11 none): one load not four, the addresses with no
         * load, and the paste by its own entry (exact against the move; offered where
         * its self-test passed) */
        cand(out, max, &n,
             "the aura at the shadow break, its paste at the nearest texel (one load, priced: the "
             "picture changes)",
             RD_BENCH_S_AC_NEAREST, 0);
        cand(out, max, &n,
             "the aura at the shadow break, its paste's addresses without its loads "
             "(fx_frame_noload_ps, priced)",
             RD_BENCH_S_AC_NOLOAD, 0);
        if (rd__aura_lerp_test_state(NULL) == 1) {
            cand(out, max, &n,
                 "the aura at the shadow break, its paste by fx_aura_lerp_ps (its own entry, not "
                 "fx_frame_ps)",
                 RD_BENCH_S_AC_LEAN, 0);
        }
    }
    /* bounds (priced: the picture changes, never a default): the aura's
     * commands not drawn, the fog's (the title's whole-picture fog where the
     * frame is the title screen) */
    if (HAS(RD_BENCH_C_AURA)) {
        candKnock(out, max, &n, "the aura not drawn (a bound, priced: the picture changes)",
                  BIT(RD_BENCH_C_AURA));
    }
    if (HAS(RD_BENCH_C_FOG)) {
        candKnock(out, max, &n,
                  "the fog not drawn (and the crack fill it arms; a bound, priced: the picture "
                  "changes)",
                  BIT(RD_BENCH_C_FOG));
    }
    /* the fog and lists 4-6's sheets apart (rd_sheet_half.h): the fog's own
     * commands not drawn, the rest of lists 4-6 not drawn, and the reduced
     * sheets the other way where their self-test passed; priced, each */
    if (HAS(RD_BENCH_C_FOG_ALONE) && HAS(RD_BENCH_C_L46_REST)) {
        candKnock(out, max, &n,
                  "the fog alone not drawn (lists 4-6's sheets drawn; priced: the picture "
                  "changes)",
                  BIT(RD_BENCH_C_FOG_ALONE));
    }
    /* the fog's table sprite apart from its offset sprite (ZFog.c
     * fog_DrawFog's second sprite, fogOffsetA): the sprite not drawn, so
     * neither the crack fill it arms; the offset's own cost is this row's
     * difference to "the fog alone not drawn" */
    if (HAS(RD_BENCH_C_FOG_SPRITE) && HAS(RD_BENCH_C_FOG_ALONE)) {
        candKnock(out, max, &n,
                  "the fog's table sprite not drawn (and the crack fill it arms; its offset sprite "
                  "drawn; priced: the picture changes)",
                  BIT(RD_BENCH_C_FOG_SPRITE));
    }
    /* the table sprite's fixed cost named (rd_cost_rows.h): its draw alone left out, and
     * its draw under a one-pixel scissor; its pass break, table copy and crack fill kept */
    if (HAS(RD_BENCH_C_FOG_SPRITE)) {
        cand(out, max, &n,
             "the fog's table sprite not drawn, the crack fill kept (its pass and table copy kept; "
             "priced: the picture changes)",
             RD_BENCH_S_FOG_NO_DRAW, 0);
        cand(out, max, &n,
             "the fog's table sprite under a one-pixel scissor (its pass, table copy and crack "
             "fill kept; priced: the picture changes)",
             RD_BENCH_S_FOG_ONE_PIXEL, 0);
    }
    /* the DATE snapshot's own cost: its copy and its pass not drawn, SCENE's pass left
     * open (the snapshot the replay before took read again) */
    if (HAS(RD_BENCH_C_COMPOSITES)) {
        cand(out, max, &n,
             "list 3: the DATE snapshot's pass not drawn (SCENE's pass left open, the snapshot "
             "before read; priced)",
             RD_BENCH_S_DATE_SKIP, 0);
    }
    if (HAS(RD_BENCH_C_L46_REST)) {
        candKnock(out, max, &n,
                  "lists 4-6 without the fog not drawn (the sheets and the lists' other actions; "
                  "priced: the picture changes)",
                  BIT(RD_BENCH_C_L46_REST));
        if (rd__sheet_half_test_state(NULL) == 1) {
            cand(out, max, &n,
                 rd__sheet_half_on()
                     ? "lists 4-6's sheets at full size (not reduced; priced: the picture changes)"
                     : "lists 4-6's sheets reduced (rd_sheet_half; priced: the picture changes)",
                 RD_BENCH_S_SHEET_HALF, 0);
        }
    }
    /* the untextured sprites over the whole frame (the fog's offset in list
     * 4, the pause menu's dim in list 11) by their own entry the other way,
     * where its self-test passed: exact (rd_flat_hw.c) */
    if ((HAS(RD_BENCH_C_FOG) || b->listActions[11]) && rd__flat_hw_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__flat_hw_on() ? "untextured sprites (the fog's offset, the pause dim) by "
                                "sprite_ps (not their own entry)"
                              : "untextured sprites (the fog's offset, the pause dim) by their "
                                "own entry (sprite_flat_ps)",
             RD_BENCH_S_FLAT_HW, 1);
    }
    /* list 11's depth-writing and part-mask full-picture sprites (the
     * letterbox's bars under a Z write, a LERP As sprite at As 0 whose
     * colour mask is A alone) by sprite_ps, where the flat entry draws
     * them: exact (rd_flat_hw.c's second form) */
    if (b->listActions[11] && rd__flat_hw_on() && rd__flat_hw_ext_on()) {
        cand(out, max, &n,
             ("list 11's depth-writing and alpha-only full-picture sprites (the letterbox's "
              "bars) by sprite_ps (not the flat entry)"),
             RD_BENCH_S_FLAT_EXT, 1);
    }
    /* the glow's paste, its mask and the constant fold by their
     * straight-line entries the other way, each where its self-test passed
     * (rd_glow_straight.c: exact); each row changes only its own entry's
     * inside (the entry it replaces draws the whole sprite instead) */
    if (HAS(RD_BENCH_C_PASTE) && rd__glow_straight_test_state(RD_GLS_PASTE, NULL) == 1) {
        cand(out, max, &n,
             rd__glow_straight_on(RD_GLS_PASTE)
                 ? "the glow's paste by fx_paste_ps alone (not fx_paste_straight_ps inside)"
                 : "the glow's paste with its inside by fx_paste_straight_ps",
             RD_BENCH_S_GLS_PASTE, 1);
    }
    if ((HAS(RD_BENCH_C_LAMPS_SETUP) || HAS(RD_BENCH_C_CHAIN)) &&
        rd__glow_straight_test_state(RD_GLS_MASK, NULL) == 1) {
        cand(out, max, &n,
             rd__glow_straight_on(RD_GLS_MASK)
                 ? "the glow's mask by fx_mask_ps alone (not fx_mask_straight_ps inside)"
                 : "the glow's mask with its inside by fx_mask_straight_ps",
             RD_BENCH_S_GLS_MASK, 1);
    }
    if ((HAS(RD_BENCH_C_AURA) || HAS(RD_BENCH_C_CHAIN) || HAS(RD_BENCH_C_PASTE)) &&
        rd__glow_straight_test_state(RD_GLS_CONST, NULL) == 1) {
        cand(out, max, &n,
             rd__glow_straight_on(RD_GLS_CONST)
                 ? "the constant fold by fx_const_ps alone (not fx_const_straight_ps inside)"
                 : "the constant fold with its inside by fx_const_straight_ps",
             RD_BENCH_S_GLS_CONST, 1);
    }
    if (HAS(RD_BENCH_C_CHAIN) && rd__glow_straight_test_state(RD_GLS_BLUR, NULL) == 1) {
        cand(out, max, &n,
             rd__glow_straight_on(RD_GLS_BLUR)
                 ? "the blur's steps by fx_plain_ps alone (not fx_paste_straight_ps inside)"
                 : "the blur's steps with their inside by fx_paste_straight_ps",
             RD_BENCH_S_GLS_BLUR, 1);
    }
    /* the glow's mask by its own entry the other way, where its self-test
     * passed: exact (rd_mask_spec.c) */
    if ((HAS(RD_BENCH_C_LAMPS_SETUP) || HAS(RD_BENCH_C_CHAIN)) &&
        rd__mask_spec_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__mask_spec_on() ? "the glow's mask by fx_frame_ps (not its own entry)"
                                : "the glow's mask by its own entry (fx_mask_ps)",
             RD_BENCH_S_MASK_SPEC, 1);
    }
    /* the glow's mask computed in its reduction the other way (off on the
     * tile-based class by its profile: rd_internal.h RdProfile.glowFold),
     * where the fx plan can draw it: the same bytes on DISPLAY (WORK2's own
     * bytes are not the mask then; the next picture's fill covers them) */
    if ((HAS(RD_BENCH_C_LAMPS_SETUP) || HAS(RD_BENCH_C_CHAIN)) && g_rd.profile.fxPlan &&
        g_rd.fs[RD_FS_FX_FRAME].id) {
        cand(out, max, &n,
             rd__glow_fold_on() ? "the glow fold off (the mask drawn into WORK2)"
                                : "the glow fold on (the mask computed in its reduction)",
             RD_BENCH_S_GLOW_FOLD, 1);
    }
    /* the motion blur's forms (rd_mblur_forms.c): every form off (exact),
     * its two hardware taps the other way (held to the same bytes by its
     * self-test: the picture check holds it too), one hardware tap (priced:
     * within a level); each where its self-test passed */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__mblur_forms_ready()) {
        /* not where the gathers' entry is on: it takes fx_mblur_ps's draw
         * too (rd_mblur_gather.c), so the row would change nothing */
        if (!rd__mblur_gather_on()) {
            cand(out, max, &n,
                 "the motion blur by fx_mblur_ps (not fx_mblur_forms_ps: its taps by their "
                 "general addressing, four loads)",
                 RD_BENCH_S_MB_FORMS_OFF, 1);
        }
        if (rd__mblur_forms_test_state(RD_MBF_TWO, NULL) == 1) {
            cand(out, max, &n,
                 rd__mblur_forms_on(RD_MBF_TWO)
                     ? "the motion blur's DISPLAY by four loads (not two hardware taps)"
                     : "the motion blur's DISPLAY by two hardware taps, one a row (the same bytes)",
                 RD_BENCH_S_MB_TWO, 1);
        }
        if (rd__mblur_forms_test_state(RD_MBF_ONE, NULL) == 1 && !rd__mblur_forms_on(RD_MBF_ONE)) {
            cand(out, max, &n,
                 "the motion blur's DISPLAY by one hardware bilinear tap (priced: within a level)",
                 RD_BENCH_S_MB_ONE, 0);
        }
    }
    /* the motion blur's three gathers by their own entry the other way
     * (rd_mblur_gather.c; exact: the same texels), its delta the gathers'
     * entry against the four loads of the entry that draws it otherwise
     * (fx_mblur_direct_ps's direct taps, or fx_mblur_ps) */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__mblur_gather_test_state(NULL) == 1 &&
        !rd__mblur_forms_on(RD_MBF_TWO) && !rd__mblur_forms_on(RD_MBF_ONE)) {
        cand(out, max, &n,
             rd__mblur_gather_on()
                 ? "the motion blur's DISPLAY by four loads in its other entry (not "
                   "fx_mblur_gather_ps's three gathers)"
                 : "the motion blur's DISPLAY by three gathers in fx_mblur_gather_ps (not four "
                   "loads)",
             RD_BENCH_S_MB_GATHER, 1);
    }
    /* the softening's SCENE into AA0 by each form's own entry (rd_a1x_form.c),
     * one switch each, every row against the same baseline on the same
     * frame: a row less the pairs entry's row prices that entry against the
     * pairs entry; the sprite_a1x_ps row prices the one module of run-time
     * arms; priced (the forms are held to their gates, not to one another's
     * bytes) */
    if (HAS(RD_BENCH_C_SOFT_AA0) && formRows()) {
        cand(out, max, &n, "the softening's SCENE into AA0 by sprite_a1x_loads_ps (priced)",
             RD_BENCH_S_A1XF_LOADS, 0);
        cand(out, max, &n, "the softening's SCENE into AA0 by sprite_a1x_pairs_ps (priced)",
             RD_BENCH_S_A1XF_PAIRS, 0);
        if (rd__aa0_quads_test_state(NULL) == 1 && rd__a1x_form_usable(RD_A1XF_QUADS)) {
            cand(out, max, &n,
                 "the softening's SCENE into AA0 by sprite_a1x_quads_ps (priced: within a level)",
                 RD_BENCH_S_A1XF_QUADS, 0);
        }
        if (rd__a1x_form_usable(RD_A1XF_FIX240) || rd__a1x_form_usable(RD_A1XF_FIX239) ||
            rd__a1x_form_usable(RD_A1XF_FIX380)) {
            cand(out, max, &n,
                 "the softening's SCENE into AA0 by sprite_a1x_fixed_<steps>_ps, the frame's "
                 "steps' entry (priced)",
                 RD_BENCH_S_A1XF_FIXED, 0);
        }
        cand(out, max, &n,
             "the softening's SCENE into AA0 by sprite_a1x_ps, every form a run-time arm "
             "(priced)",
             RD_BENCH_S_A1XF_GENERAL, 0);
    }
    /* list 0's alpha-test splits by depth first the other way, where its
     * self-test passed (rd_zfirst.c: the same bytes), and the alpha plan off
     * (what its proofs save; priced: the plan's own passes are the same
     * bytes, but the native draw's forms read the same As range and some of
     * them are held to a gate, not to the bytes) */
    if (HAS(RD_BENCH_C_L0_ALPHA) && rd__zf_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__zf_on() ? "list 0's alpha-test splits as two passes (not by depth first)"
                         : "list 0's alpha-test splits by depth first: the passing pixels' "
                           "depth, every pixel's colour without the discard, then the failing "
                           "pixels (the same bytes)",
             RD_BENCH_S_ZFIRST, 1);
    }
    if (HAS(RD_BENCH_C_L0_ALPHA) && g_rd.profile.alphaPlan) {
        cand(out, max, &n, "the alpha plan off: no draw made one pass by its As range (priced)",
             RD_BENCH_S_ALPHA_PLAN, 0);
    }
    /* list 0's lean pixel entries the other way, where their self-test
     * passed (rd_vu_lean.c: the same bytes): every vu_np_ps pass by vu_np_ps,
     * and the discard-free entry's passes by vu_np_lean_ps (late depth) */
    if (HAS(RD_BENCH_C_L0_ALPHA) && rd__vl_bench_can(false)) {
        cand(out, max, &n,
             "list 0's no-planes passes by vu_np_ps (not the lean entries vu_np_lean_ps and "
             "vu_np_lean_nd_ps)",
             RD_BENCH_S_VU_LEAN, 1);
    }
    if (HAS(RD_BENCH_C_L0_ALPHA) && rd__vl_bench_can(true)) {
        cand(out, max, &n,
             "list 0's one-pass native draws by vu_np_lean_ps (not the discard-free "
             "vu_np_lean_nd_ps: their depth tested after shading)",
             RD_BENCH_S_VU_LEAN_ND, 1);
    }
    /* list 0's opaque runs reordered both ways (rd_f2b.c: draws whose order
     * cannot change a byte; the same bytes): nearest first (or the game's
     * order where that is on), and farthest first, the order's other end */
    if (HAS(RD_BENCH_C_L0_ALPHA)) {
        cand(out, max, &n,
             rd__f2b_on() ? "list 0's opaque draws in the game's order (not nearest first)"
                          : "list 0's opaque draws nearest first where the order cannot change "
                            "a byte (the same bytes)",
             RD_BENCH_S_F2B_NEAR, 1);
        cand(out, max, &n,
             "list 0's opaque draws farthest first where the order cannot change a byte (the "
             "order's other end; the same bytes)",
             RD_BENCH_S_F2B_FAR, 1);
    }
    /* the lamps' pass on WORK2 over its area the other way (the PowerVR's
     * and the desktop classes' form; on the other tile-based classes in a
     * release candidate alone, behind the same self-test: rd_lamps.h
     * rd__lamps_area_force): exact (the rest of WORK2 holds the fill's
     * (0, 0, 0, 0) already); a frame whose lamp's box is not known (a
     * vertex at or behind the eye) is drawn whole either way, and the
     * area's first frame after the switch is drawn whole to learn the
     * region (the warm-up replays) */
    if (HAS(RD_BENCH_C_LAMPS) && rhi_backend() == RHI_BACKEND_VULKAN &&
        rd__lamps_area_test_state() == 1) {
        cand(out, max, &n,
             (rd__lamps_bits() & RD_LAMPS_AREA) ? "the lamps' pass on WORK2 whole (not its area)"
                                                : "the lamps' pass on WORK2 over its area (the "
                                                  "PowerVR's form)",
             RD_BENCH_S_LAMPS_AREA, 1);
    }
    /* the blended blur sprites with their destination read by their own
     * entry the other way, where its self-test passed: exact (rd_fx_blend.c) */
    if ((HAS(RD_BENCH_C_AURA) || HAS(RD_BENCH_C_CHAIN)) && rd__fx_blend_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__fx_blend_on()
                 ? "blended sprites (the aura's paste drawn whole) by fx_sprite_ps (not their own "
                   "entry)"
                 : "blended sprites (the aura's paste drawn whole) by fx_blend_ps",
             RD_BENCH_S_FX_BLEND, 1);
    }
    /* the blur sprites without a blend by their own entry the other way,
     * where its self-test passed: exact (rd_fx_plain.c) */
    if ((HAS(RD_BENCH_C_CHAIN) || HAS(RD_BENCH_C_AURA)) && rd__fx_plain_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__fx_plain_on()
                 ? (rd__fx_box_on()
                        ? "the glow's WORK2 into WORK0 and other unblended sprites by fx_sprite_ps "
                          "(not their own entries: fx_plain_ps and the reduction's fixed taps)"
                        : "the glow's WORK2 into WORK0 and other unblended sprites by fx_sprite_ps "
                          "(not their own entry)")
                 : "the glow's WORK2 into WORK0 and other unblended sprites by fx_plain_ps",
             RD_BENCH_S_FX_PLAIN, 1);
    }
    /* the glow's reduction at fixed taps the other way, where its self-test
     * passed: exact (rd_fx_box.c); with fx_plain_ps on (the split needs it) */
    if (HAS(RD_BENCH_C_CHAIN) && rd__fx_box_test_state(NULL) == 1 && rd__fx_plain_on()) {
        cand(out, max, &n,
             rd__fx_box_on() ? "the glow's WORK2 into WORK0 by fx_plain_ps whole (not its fixed "
                               "taps, fx_box9x13_ps)"
                             : "the glow's WORK2 into WORK0 at fixed taps (fx_box9x13_ps)",
             RD_BENCH_S_FX_BOX, 1);
    }
    /* the aura's rows at fixed taps the other way, where its self-test
     * passed and the aura's read is drawn in two passes (rd_aura_rows.c:
     * exact); the row changes only the rows pass's entry */
    if (HAS(RD_BENCH_C_AURA) && rd__aura_rows_test_state(NULL) == 1 && rd__aura_box_on()) {
        cand(out, max, &n,
             rd__aura_rows_on()
                 ? "the aura's SCENE into ROWBOX by fx_aura_rows_ps (not its fixed taps, "
                   "fx_aura_rows16_ps, fx_aura_rows24_ps)"
                 : "the aura's SCENE into ROWBOX at fixed taps (fx_aura_rows16_ps, "
                   "fx_aura_rows24_ps; not fx_aura_rows_ps)",
             RD_BENCH_S_AURA_ROWS, 1);
    }
    /* the aura's AURA_WORK into WORK0 at fixed taps the other way, where its
     * self-test passed (rd_aura_alpha.c: exact); the row changes only that
     * sprite's entry, drawn only where an aura object drew into AURA_WORK
     * (elsewhere the constant read draws it untextured: the row reads 0) */
    if (HAS(RD_BENCH_C_AURA) && rd__aura_alpha_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__aura_alpha_on()
                 ? "the aura's AURA_WORK into WORK0 by fx_frame_ps (not its fixed taps, "
                   "fx_aura_alpha_ps)"
                 : "the aura's AURA_WORK into WORK0 at fixed taps (fx_aura_alpha_ps; not "
                   "fx_frame_ps)",
             RD_BENCH_S_AURA_ALPHA, 1);
    }
    /* the premultiplied VU passes' lean entries the other way, where their
     * self-test passed and the frame draws such a pass on SCENE
     * (rd_vu_pm.c: exact); the row changes only those passes' entry */
    if (rd__vpm_on() && rd__vpm_test_state() == 1 && rd__vpm_frame_has(&b->f)) {
        cand(out, max, &n,
             "the additive and subtractive VU passes by vu_np_ps and vu_ps (not their lean "
             "entries vu_np_pm*_ps, vu_pm*_lod_*_ps)",
             RD_BENCH_S_VU_PM, 1);
    }
    /* the same passes with FBA (the boat scene's sea, list 2) by vu_np_ps,
     * where an FBA entry passed the self-test and the frame draws such a
     * pass (rd_vu_pm.c: exact); the row changes only those passes' entry */
    if (rd__vpm_on() && rd__vpm_fba_can() && rd__vpm_frame_has_fba(&b->f)) {
        cand(out, max, &n,
             ("the additive and subtractive VU passes with FBA (the boat scene's sea) by "
              "vu_np_ps (not their lean entries vu_np_pm_fba_*_ps)"),
             RD_BENCH_S_VU_PM_FBA, 1);
    }
    /* the same passes' early twins the other way, where both self-tests
     * passed and the frame draws such a pass (rd_vu_early.c: exact); the row
     * changes only the entry of the passes with a discard and no depth or
     * stencil written (the depth test after the pixel, as without the unit) */
    if (rd__vez_on() && rd__vez_test_state() == 1 &&
        ((rd__vpm_on() && rd__vpm_test_state() == 1 && rd__vpm_frame_has(&b->f)) ||
         (rd__vl_on() && rd__vez_frame_has_lean(&b->f)))) {
        cand(out, max, &n,
             "the early twins vu_early_*_ps off: the VU passes with a discard that write no "
             "depth by their lean entries, the depth test after the pixel (list 2's splits, lists "
             "4-6)",
             RD_BENCH_S_VU_EARLY, 1);
    }
    /* the shadow composites on the snapshot path drawn whole, where its
     * self-test passed and the frame has a boxed composite (rd_snap_tile.c:
     * exact); the row changes only whether bit 7 culls the composites'
     * fragments outside the live tiles (its clear and quads not drawn) */
    if (HAS(RD_BENCH_C_COMPOSITES) && rd__snap_tile_on() && rd__snap_tile_test_state(NULL) == 1) {
        cand(out, max, &n,
             "the shadow composites drawn whole on the snapshot path (not over the live tiles "
             "of their level's mask, the stencil's bit 7)",
             RD_BENCH_S_SNAP_TILE, 1);
    }
    /* the glow's clean-up skipped in a lamps picture (rd_glow_cleanup.c),
     * where the frame has the paste: on and off; exact (its self-test
     * proves the bytes); each row counts the sprites it turned, so a row
     * that changed nothing (not a lamps picture, or the row the run's own
     * state) is flagged */
    if (HAS(RD_BENCH_C_PASTE) && g_rd.hasDevice) {
        cand(out, max, &n,
             "the glow's clean-up (two sprites of SCENE's alpha alone) left out in a lamps "
             "picture whose paste rewrites the alpha: on",
             RD_BENCH_S_GLOW_CLEANUP_ON, 1);
        cand(out, max, &n, "the glow's clean-up left out in a lamps picture: off (drawn)",
             RD_BENCH_S_GLOW_CLEANUP_OFF, 1);
    }
    /* LETTERBOX's block: list 11's dead last sprites where the fades fold is
     * refused (rd_fold_dead.c: exact by its rule), where the frame's list 11
     * has a lerp of factor 0 on SCENE: on and off; each row counts the
     * sprites it left out or kept, so a row that changed nothing is flagged */
    if (rd__fold_dead_frame_has(&b->f)) {
        cand(out, max, &n,
             "list 11's dead last sprites (a lerp of factor 0 whose alpha a later sprite "
             "writes again) left out where the fades fold is refused: on",
             RD_BENCH_S_FOLD_DEAD_ON, 1);
        cand(out, max, &n, "list 11's dead last sprites: off (drawn)", RD_BENCH_S_FOLD_DEAD_OFF, 1);
    }
    /* GLOWROWS's block: the glow's paste over the rows its glow can reach in
     * a lamps picture (rd_glow_rows.c: exact by its bound), where the frame
     * has a paste: on and off; each row counts the pastes it turned, so a row
     * that changed nothing (not a lamps picture, the pass area off) is flagged */
    /* STRUCT's block: the reduction drawn straight into the window's image
     * where only the present reads DISPLAY (rd_reduce_window.c: exact), on
     * every frame where its module is made: on and off; each row counts the
     * reductions it left undrawn or kept, so a row that changed nothing (the
     * plan refused: the present from SCENE's line says why) is flagged */
    if (g_rd.hasDevice && rd__rwin_fs() >= 0) {
        cand(out, max, &n,
             "the reduction drawn straight into the window's image in the present's pass "
             "(DISPLAY's pass not drawn where only the present reads it): on",
             RD_BENCH_S_RWIN_ON, 1);
        cand(out, max, &n, "the reduction into the window: off (into DISPLAY, then the present)",
             RD_BENCH_S_RWIN_OFF, 1);
    }
    if (HAS(RD_BENCH_C_PASTE) && g_rd.hasDevice) {
        cand(out, max, &n,
             "the glow's paste onto SCENE over the rows its glow can reach in a lamps picture "
             "(the lamps' rows through the chain's reach; the pass's area): on",
             RD_BENCH_S_GLOW_ROWS_ON, 1);
        cand(out, max, &n, "the glow's paste over its rows: off (the pass whole)",
             RD_BENCH_S_GLOW_ROWS_OFF, 1);
    }
    /* PASSBREAK's block: SCENE's read-only pass after the shadow break
     * leaves the stencil the count has read untouched (rd_ro_stencil.c:
     * exact, no draw of the pass reads it), where the frame has a shadow
     * window and the device the load op: on and off; each row counts the
     * passes it turned, so a row that changed nothing is flagged */
    if (HAS(RD_BENCH_C_WINDOW) && g_rd.hasDevice &&
        (rhi_limits()->loadOpNone || rhi_limits()->stencilAttachRo)) {
        cand(out, max, &n,
             "SCENE's read-only pass after the shadow break: its stencil (the count's, read "
             "already) neither loaded nor stored: on",
             RD_BENCH_S_RO_STENCIL_ON, 1);
        cand(out, max, &n, "SCENE's read-only pass after the shadow break: its stencil loaded: off",
             RD_BENCH_S_RO_STENCIL_OFF, 1);
    }
    /* lists 4-6's zero work drawn, where its self-test passed and the frame
     * has a list 4-6 command on SCENE it may take (rd_zero_cut.c: exact); the
     * row changes only whether those commands are drawn whole (their FIX 0
     * meshes, their sprites that add nothing, their texels outside the live
     * boxes' scissors) */
    if (rd__zc_on() && rd__zc_test_state() == 1 && rd__zc_frame_has(&b->f)) {
        cand(out, max, &n,
             "lists 4-6's zero work drawn: FIX 0 meshes, particle sprites and texels that add "
             "nothing, drawn whole (not left out where SCENE's alpha is dead)",
             RD_BENCH_S_ZERO_CUT, 1);
    }
    /* lists 4-6's additive sheets within 2 levels left out, on and off, where
     * its self-test passed and the frame has a candidate (rd_sheet_add.c:
     * priced, not exact); each row counts the draws it left out or drew, so
     * a row that changed nothing is flagged */
    if (rd__sadd_on() && rd__sadd_test_state() == 1 && rd__sadd_frame_has(&b->f)) {
        cand(out, max, &n,
             "lists 4-6's additive sheets whose summed bound stays within 2 levels at every cell "
             "left out: on",
             RD_BENCH_S_SHEET_ADD_ON, 0);
        cand(out, max, &n, "lists 4-6's additive sheets within 2 levels: off (drawn)",
             RD_BENCH_S_SHEET_ADD_OFF, 0);
    }
    /* lists 4-6's draws and triangles that SCENE's depth hides wholly left
     * out, where the frame has a list 4-6 VU mesh on SCENE (rd_zhide.h: the
     * choice is made on the CPU at the row's apply, once for the frame);
     * exact; each row counts what it left out, so one that left out nothing
     * is flagged */
    if (zhideFrameHas(&b->f)) {
        cand(out, max, &n, "lists 4-6's draws wholly hidden by depth left out",
             RD_BENCH_S_ZHIDE_DRAWS, 1);
        /* the triangles row (RD_BENCH_S_ZHIDE_TRIS) is not offered: on
         * lavapipe's stage 40 sandstorm frame its marks changed the picture
         * from before list 5 and the baselines after it (exact on the boat);
         * offered again once that is found */
    }
    /* list 0's occlusion test forced on (a tile-based GPU's profile leaves
     * it off) and off, where the frame has a list 0 VU draw (rd_vis.h
     * rd__vis_bench_row); exact; each counts the draws it left out or the
     * test's draws it drew */
    if (hiz0FrameHas(&b->f) && rd__vis_mode() != RD_VIS_OFF) {
        cand(out, max, &n, "list 0: the Hi-Z test on (tile profile)", RD_BENCH_S_HIZ0_ON, 1);
        cand(out, max, &n, "list 0: the Hi-Z test off (the frustum skip alone)",
             RD_BENCH_S_HIZ0_OFF, 1);
    }
    /* the shadow count and composites over the volumes' box, where its
     * self-test passed and the frame has a composite (rd_shadow_rects.c:
     * exact); the row changes only the scissors the count's draw and the
     * composites' runs are drawn with (one draw over the box, not one a
     * rectangle) */
    if (HAS(RD_BENCH_C_COMPOSITES) && rd__shadow_rects_on() &&
        rd__shadow_rects_test_state(NULL) == 1) {
        cand(out, max, &n,
             "the shadow count and composites over the volumes' box (not once a rectangle of "
             "the volumes' own boxes)",
             RD_BENCH_S_SHADOW_RECTS, 1);
    }
    /* the DATE snapshot's pass the other way, where its self-test passed and
     * the frame has a composite (rd_date_area.c: exact); the row changes
     * only the snapshot pass's render area and its colour's load op */
    if (HAS(RD_BENCH_C_COMPOSITES) && rd__date_area_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__date_area_on()
                 ? "the DATE snapshot's pass over the whole target, loaded (not over the texels "
                   "it takes alone)"
                 : "the DATE snapshot's pass over the texels it takes alone, not loaded (not the "
                   "whole target)",
             RD_BENCH_S_DATE_AREA, 1);
    }
    /* the pause menu's textured draws by their own entries the other way,
     * where its self-test passed and list 11 draws (rd_menu_lean.c: exact);
     * the row changes only the fragment entry of sprite_ps's image draws and
     * font_sheet_ps's scaled strips */
    if (b->listActions[11] && rd__mlean_test_state(NULL) == 1) {
        cand(
            out, max, &n,
            rd__mlean_on()
                ? "the pause menu's textured draws by sprite_ps, font_sheet_ps (not menu_tex_ps, menu_sheet*_ps)"
                : "the pause menu's textured draws by menu_tex_ps, menu_sheet*_ps (not sprite_ps, font_sheet_ps)",
            RD_BENCH_S_MENU_LEAN, 1);
    }
    /* the shadow count's box from the volumes' triangles clipped to the
     * picture the other way (rd_shadow_box.c): exact; the row moves only the
     * count's box and what follows it (the levels', the composites', their
     * DATE snapshot's areas) */
    if (HAS(RD_BENCH_C_COMPOSITES) && HAS(RD_BENCH_C_VOLUMES)) {
        cand(out, max, &n,
             rd__shadow_box_clip_mode() == 1
                 ? "the shadow count's box from the volumes' vertices (not their triangles "
                   "clipped to the picture)"
                 : "the shadow count's box from the volumes' triangles clipped to the picture",
             RD_BENCH_S_SB_CLIP, 1);
    }
    /* the shadow count by a fixed window the other way, where its self-test
     * passed (rd_count_straight.c): exact; the row changes only the count's
     * entry at its GS size */
    if (HAS(RD_BENCH_C_VOLUMES) && rd__count_straight_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__count_straight_on()
                 ? "the shadow count by shadow_count_ps (not its fixed window, "
                   "shadow_count_straight3_ps to _6_ps)"
                 : "the shadow count by its fixed window (shadow_count_straight3_ps to _6_ps; "
                   "not shadow_count_ps)",
             RD_BENCH_S_COUNT_STRAIGHT, 1);
    }
    /* the glow's reduction in two passes the other way (rd_glow_box.c):
     * exact; the row changes only how WORK2 is read into WORK0 */
    if (HAS(RD_BENCH_C_CHAIN)) {
        cand(out, max, &n,
             rd__glow_box_wanted()
                 ? "the glow's WORK2 into WORK0 in one pass (not two: its rows into ROWBOX, then "
                   "their sum)"
                 : "the glow's WORK2 into WORK0 in two passes (its rows into ROWBOX, then their "
                   "sum)",
             RD_BENCH_S_GLOW_BOX, 1);
    }
    /* the glow's rows pass over the lamps' rows alone the other way, where
     * its self-test passed and the reduction is drawn in two passes
     * (rd_glow_band.c): exact; the row changes only which of ROWBOX's rows
     * the rows pass draws (the rest cleared to the 0 their rows give) */
    if (HAS(RD_BENCH_C_CHAIN) && rd__glow_box_wanted() && rd__glow_band_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__glow_band_on()
                 ? "the glow's rows pass over every row of WORK2 (not the lamps' rows alone, the "
                   "rest of ROWBOX cleared)"
                 : "the glow's rows pass over the lamps' rows of WORK2 alone (the rest of ROWBOX "
                   "cleared)",
             RD_BENCH_S_GLOW_BAND, 1);
    }
    /* the depth copies the other way, where the self-test passed
     * (rd_depth_alone.c): exact; the row changes only whether a depth copy
     * (the fog's, taken at the shadow break or at the fog) carries its
     * stencil, which nothing reads */
    if (HAS(RD_BENCH_C_FOG) && rd__depth_alone_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__depth_alone_on()
                 ? "the depth copies with their stencil (both aspects, not the depth alone)"
                 : "the depth copies without their stencil (the depth alone)",
             RD_BENCH_S_DEPTH_ALONE, 1);
    }
    /* the last step with SCENE's dead depth, where the self-test passed and
     * list 11 draws (rd_tail_depth.c): exact; the first row draws the last
     * step's dead Z writes and keeps the depth attached (both forms off),
     * the second keeps the depth attached with the writes off (form 2 off) */
    if (b->listActions[11] && rd__tail_depth_test_state(NULL) == 1 && rd__tail_depth_on()) {
        cand(out, max, &n,
             "the last step's dead Z writes drawn and SCENE's depth attached (not left out)",
             RD_BENCH_S_TAIL_DEPTH, 1);
        if (rd__tail_depth_form2()) {
            cand(out, max, &n,
                 "the last step's passes with SCENE's depth attached (its dead Z writes off)",
                 RD_BENCH_S_TAIL_DEPTH_ATTACHED, 1);
        }
        /* list 11 in a pass of its own that does not change SCENE's depth
           while the depth is read after the step (the upscale point, an
           effects program), the other way: exact (rd_tail_depth.h, "List 11 apart") */
        cand(out, max, &n,
             rd__tail_depth_l11_on()
                 ? "list 11 in SCENE's pass with its depth loaded and stored (not in a pass "
                   "without SCENE's depth or with it read-only)"
                 : "list 11 in a pass without SCENE's depth (or with it read-only where a draw "
                   "tests it), not with the depth loaded and stored",
             RD_BENCH_S_L11_PASS, 1);
    }
    /* the glow's paste's and the motion blur's insides by their lean entries
     * the other way, each where its self-test passed (rd_post_lean.c:
     * exact); each row changes only its own entry's inside (its
     * straight-line entry draws it instead), never the split */
    if (HAS(RD_BENCH_C_PASTE) && rd__post_lean_test_state(RD_PL_PASTE, NULL) == 1) {
        cand(out, max, &n,
             rd__post_lean_on(RD_PL_PASTE)
                 ? "the glow's paste's inside by fx_paste_straight_ps (not its lean entry "
                   "fx_paste_lean_ps)"
                 : "the glow's paste's inside by its lean entry fx_paste_lean_ps (not "
                   "fx_paste_straight_ps)",
             RD_BENCH_S_PL_PASTE, 1);
    }
    /* (not offered while the motion blur's table takes its inside: the lean
       entry's row would change nothing there) */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__post_lean_test_state(RD_PL_MBLUR, NULL) == 1 &&
        !rd__mblur_axis_on()) {
        cand(out, max, &n,
             rd__post_lean_on(RD_PL_MBLUR)
                 ? "the motion blur's inside by fx_straight_mblur_ps (not its lean entry "
                   "fx_mblur_lean_ps)"
                 : "the motion blur's inside by its lean entry fx_mblur_lean_ps (not "
                   "fx_straight_mblur_ps)",
             RD_BENCH_S_PL_MBLUR, 1);
    }
    /* the motion blur's inside by its table's entry the other way, where its
     * self-test passed (rd_mblur_axis.c: exact); the row changes only that
     * inside's entry (the one it stands in for draws it: fx_mblur_lean_ps
     * where that is on), never the split */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__mblur_axis_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__mblur_axis_on()
                 ? (rd__post_lean_on(RD_PL_MBLUR)
                        ? "the motion blur's inside by fx_mblur_lean_ps (not its table's entry "
                          "fx_mblur_axis_ps)"
                        : "the motion blur's inside by fx_straight_mblur_ps (not its table's "
                          "entry fx_mblur_axis_ps)")
                 : "the motion blur's inside by its table's entry fx_mblur_axis_ps (not the "
                   "entry it stands in for)",
             RD_BENCH_S_MBLUR_AXIS, 1);
    }
    /* the straight-line entries the other way, each where its self-test
     * passed: exact (rd_fx_straight.c); each row changes only its own entry's
     * inside (the entry it replaces draws the whole sprite instead) */
    if (HAS(RD_BENCH_C_AURA) && rd__fx_straight_test_state(RD_FXS_AURA, NULL) == 1 &&
        rd__fx_blend_on()) {
        cand(out, max, &n,
             rd__fx_straight_on(RD_FXS_AURA)
                 ? "the aura's paste drawn whole by fx_blend_ps alone (not its straight-line "
                   "entry fx_straight_aura_ps over its inside)"
                 : "the aura's paste drawn whole with its inside by its straight-line entry "
                   "fx_straight_aura_ps (not fx_blend_ps alone)",
             RD_BENCH_S_FXS_AURA, 1);
    }
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__fx_straight_test_state(RD_FXS_MBLUR, NULL) == 1) {
        cand(out, max, &n,
             rd__fx_straight_on(RD_FXS_MBLUR)
                 ? "the motion blur by its own entry alone (not its straight-line entry "
                   "fx_straight_mblur_ps over its inside)"
                 : "the motion blur with its inside by its straight-line entry "
                   "fx_straight_mblur_ps (not its own entry alone)",
             RD_BENCH_S_FXS_MBLUR, 1);
    }
    /* the screen sprites', the fold's and the present's straight-line
     * entries the other way, a group each where its self-test passed: exact
     * (rd_sprite_straight.c); each row changes only its own group's entries
     * (the lean entry draws those draws instead) */
    {
        static const char *const kOn[RD_SSTR_G_COUNT] = {
            "the reduction and the shadow levels by their lean entries alone (not their "
            "straight-line entry sprite_straight_tex_ps)",
            "the softening's composites by sprite_reduce_ps alone (not their straight-line entry "
            "sprite_straight_tex_fix_ps)",
            "the shadow composites by sprite_comp_date_ps alone (not their straight-line entry "
            "sprite_straight_date_gt_ps)",
            "untextured sprites (the fog's offset, the pause dim) by sprite_flat_ps alone (not "
            "their straight-line entries sprite_straight_flat_ps)",
            "the softening in the reduction by soft_fold_ps alone (not its straight-line entries "
            "soft_fold_one_ps, soft_fold_two_ps and their fades forms)",
            "the present by blit_ps alone (not its straight-line entry blit_copy_ps)",
            "the reduction with the fades fold by sprite_reduce_ps (not its straight-line entry)",
        };
        static const char *const kOff[RD_SSTR_G_COUNT] = {
            "the reduction and the shadow levels by their straight-line entry "
            "sprite_straight_tex_ps (not their lean entries alone)",
            "the softening's composites by their straight-line entry sprite_straight_tex_fix_ps "
            "(not sprite_reduce_ps alone)",
            "the shadow composites by their straight-line entry sprite_straight_date_gt_ps (not "
            "sprite_comp_date_ps alone)",
            "untextured sprites (the fog's offset, the pause dim) by their straight-line entries "
            "sprite_straight_flat_ps (not sprite_flat_ps alone)",
            "the softening in the reduction by its straight-line entries soft_fold_one_ps, "
            "soft_fold_two_ps and their fades forms (not soft_fold_ps alone)",
            "the present by its straight-line entry blit_copy_ps (not blit_ps alone)",
            ("the reduction with the fades fold by its straight-line entry "
             "sprite_straight_tex_fades_ps (not sprite_reduce_ps)"),
        };
        const bool has[RD_SSTR_G_COUNT] = {
            HAS(RD_BENCH_C_REDUCTION) || HAS(RD_BENCH_C_LEVELS),
            HAS(RD_BENCH_C_SOFTEN),
            HAS(RD_BENCH_C_COMPOSITES),
            HAS(RD_BENCH_C_FOG) || b->listActions[11],
            HAS(RD_BENCH_C_SOFTEN) && rd__soft_fold_on(),
            true,
            /* the reduction carries the fades fold where list 11's fade
               sprites were folded in (rd_fades_fold.c) and the softening is
               not in the reduction (soft_fold_ps draws it then) */
            HAS(RD_BENCH_C_REDUCTION) && rd__fades_fold_on() &&
                !(HAS(RD_BENCH_C_SOFTEN) && rd__soft_fold_on()),
        };
        for (int g = 0; g < RD_SSTR_G_COUNT; g++) {
            if (has[g] && rd__sstr_test_state(rd__sstr_group_test(g), NULL) == 1) {
                cand(out, max, &n, rd__sstr_group_on(g) ? kOn[g] : kOff[g], RD_BENCH_S_SSTR0 + g,
                     1);
            }
        }
        /* the reduction's sprite through its own run (its run flushed by its
           own command): where its own entry draws it and a straight-line
           entry of its case passed its self-test; exact, its draws counted */
        if (HAS(RD_BENCH_C_REDUCTION) && rd__reduce_hw_on() &&
            (rd__sstr_test_state(RD_SSTR_T_SPRITE, NULL) == 1 ||
             rd__sstr_test_state(RD_SSTR_T_FADES, NULL) == 1)) {
            cand(out, max, &n,
                 rd__sstr_own_on()
                     ? ("the reduction's sprite by its lean entry (its own run not turned to its "
                        "straight-line entry)")
                     : ("the reduction's sprite by its straight-line entry through its own run "
                        "(not its lean entry)"),
                 RD_BENCH_S_SSTR_OWN, 1);
        }
        /* the reduction's draw in float (Load and g in float, the identity's
           plain copy): where its self-test passed; exact, its draws counted */
        if (HAS(RD_BENCH_C_REDUCTION) && rd__reduce_float_test_state(NULL) == 1) {
            cand(out, max, &n,
                 rd__reduce_float_on()
                     ? ("the reduction's draw by today's entry (not its float bodies: Load and g "
                        "in float, the identity's plain copy)")
                     : ("the reduction's draw by its float bodies: Load and g in float, the "
                        "identity's plain copy (not today's entry)"),
                 RD_BENCH_S_REDUCE_FLOAT, 1);
        }
    }
    /* the softening's SCENE into AA0 above 1x by its own entry the other
     * way, where its self-test passed: exact (rd_a1x_hw.c) */
    if (HAS(RD_BENCH_C_SOFT_AA0) && rd__a1x_hw_test_state(NULL) == 1) {
        /* sprite_ps draws the pairs or the loads; the lean entry may draw the
           fixed taps (the box's bytes) or the quads (within a level): the
           row is exact where both draw the same form */
        const bool on = rd__a1x_hw_on(), pairs = rd__aa0_pairs_on();
        const bool fixedAny = rd__aa0_fixed_on(), quadsAny = !fixedAny && rd__aa0_quads_on();
        const bool fixed = on && fixedAny, quads = on && quadsAny;
        (void)fixed;
        cand(out, max, &n,
             !on     ? "the softening's SCENE into AA0 by its own entry (sprite_a1x_ps)"
             : quads ? "the softening's SCENE into AA0 by sprite_ps (not its own entry with the "
                       "quads; priced: within a level)"
             : formRows()
                 ? "the softening's SCENE into AA0 by sprite_ps (not its own entries; priced)"
                 : "the softening's SCENE into AA0 by sprite_ps (not its own entry)",
             RD_BENCH_S_A1X_HW, (fixedAny && pairs) || quadsAny || formRows() ? 0 : 1);
    }
    /* list 11 (the pause menu over the paused picture): its draws joined
     * to the open pass without SCENE's depth where the fx plan does not
     * read by the local read (rd_late_pass.c refuses it there), and the
     * list not drawn: priced, each (rd_aura_cost.h) */
    if (b->listActions[11] && g_rd.hasDevice) {
        if (!(g_rd.profile.fxDstLocal && g_rd.profile.fxPlan) &&
            (rd__late_pass_bits() & RD_LATE_JOIN) && !rd__aura_cost_lost()) {
            cand(out, max, &n,
                 "list 11 joined to the open pass without SCENE's depth (priced: the join's "
                 "bound)",
                 RD_BENCH_S_AC_L11_JOIN, 0);
        }
        /* the paused scene's copy at list 11 while the scene moves: exact;
           a frame benched alone repeats its lists, so the row changes a
           copy only where the run's pictures move */
        if (b->f.paused) {
            cand(out, max, &n,
                 rd__hold_moving_on()
                     ? ("the paused scene's copy at list 11 taken while the scene moves under the "
                        "menu (not left out)")
                     : ("the paused scene's copy at list 11 left out while the scene moves under "
                        "the menu (not taken)"),
                 RD_BENCH_S_HOLD_MOVING, 1);
        }
        const int was = n;
        bench_put(out, max, &n, "list 11 not drawn (the pause menu, priced: the picture changes)",
                  0, 1u << 11, RD_BENCH_S_NONE, 0, 0);
        if (n > was) {
            out[n - 1].priced = 1;
        }
    }
    /* the motion blur on the local read by its own entry the other way,
     * where its self-test passed: exact */
    if (HAS(RD_BENCH_C_MOTION_BLUR) && rd__mblur_local_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__mblur_local_on()
                 ? "the motion blur on the local read by fx_local_ps (not its own entry)"
                 : "the motion blur on the local read by its own entry (fx_local_mblur_ps)",
             RD_BENCH_S_MBLUR_LOCAL, 1);
    }
    /* the softening applied in the reduction the other way, where its
     * start-up check passed: within its gate, so priced, not checked byte
     * for byte */
    if (HAS(RD_BENCH_C_SOFTEN) && rd__soft_fold_test_state(NULL) == 1) {
        cand(out, max, &n,
             rd__soft_fold_on()
                 ? "the softening in its own pass, not in the reduction (priced: within two levels)"
                 : "the softening applied in the reduction (priced: within two levels)",
             RD_BENCH_S_SOFT_FOLD, 0);
    }
    /* the VU passes' DrawCBs kept by their inputs (rd_walk_keep.h): where
     * on, off; exact (the same DrawCBs, so the picture must be the
     * baseline's) */
    if (rd__walk_keep_on()) {
        cand(out, max, &n, "the VU passes' DrawCBs filled every time (not kept)",
             RD_BENCH_S_WALK_KEEP, 1);
    }
    if (HAS(RD_BENCH_C_REDUCTION)) {
        /* the softening's fold into the reduction refuses the present from
           SCENE (rd_soft_fold.c RD_SF_WHY_PRESENT): where it folds, this row
           also draws the softening's composite pass again (the Pixel 4 XL:
           +1 pass, +2 draws, as the softening's own-pass row), so its name
           says so */
        const bool unfolds =
            !rd__present_scene_on() && HAS(RD_BENCH_C_SOFTEN) && rd__soft_fold_on();
        cand(out, max, &n,
             rd__present_scene_on()
                 ? "the present from DISPLAY, the reduction drawn (priced: the picture changes)"
             : unfolds ? "the present from SCENE, the softening then in its own pass (priced: the "
                         "picture changes)"
                       : "the present from SCENE (priced: the picture changes)",
             RD_BENCH_S_SCENE, 0);
    }
    /* list 3, list 0 and the glow split into their parts (rd_cost_split.h):
     * a knock-out of classes, or the plan's row as a switch; priced, each */
    const int rows = rd__cost_split_plan(b);
    for (int k = 0; k < rows && k <= RD_BENCH_S_CS_LAST - RD_BENCH_S_CS0; k++) {
        const RdCostSplitRow *row = rd__cost_split_row(k);
        if (row->kind == RD_CS_KNOCK) {
            candKnock(out, max, &n, row->name, row->classes);
        } else {
            cand(out, max, &n, row->name, RD_BENCH_S_CS0 + k, 0);
        }
    }
    /* the adreno rows (rd_adreno_rows.h): one mechanism of a tile-based
     * GPU each; run only where the host's ROWS names them */
    rd__adreno_plan();
    for (int k = 0; k < RD_ADR_ROWS && k <= RD_BENCH_S_ADR_LAST - RD_BENCH_S_ADR0; k++) {
        if (rd__adreno_offer(k, HAS(RD_BENCH_C_MOTION_BLUR), b->listActions[0] != 0,
                             b->listActions[3] != 0)) {
            cand(out, max, &n, rd__adreno_name(k), RD_BENCH_S_ADR0 + k,
                 rd__adreno_exact(k) ? 1 : 0);
        }
    }
    /* the vertex fetch rows (rd_vfetch_rows.h): a synthetic scene of their
     * own after the walk, read a different way in each; their own family
     * (vfetch), run only where ROWS names them; exact, each */
    rd__vf_plan();
    for (int k = 0; k < RD_VF_ROWS && k <= RD_BENCH_S_VF_LAST - RD_BENCH_S_VF0; k++) {
        if (rd__vf_offer(k)) {
            cand(out, max, &n, rd__vf_name(k), RD_BENCH_S_VF0 + k, 1);
        }
    }
    /* SHEETPRICE's block: the sheet fold's price (rd_sheet_price.h), where
     * the frame has a run of stacked additive sheets; the adreno family's
     * rule (run only where ROWS names them); priced, each */
    rd__sprice_plan(&b->f);
    for (int k = 0; k < RD_SP_ROWS && k <= RD_BENCH_S_SP_LAST - RD_BENCH_S_SP0; k++) {
        if (rd__sprice_offer(k)) {
            cand(out, max, &n, rd__sprice_name(k), RD_BENCH_S_SP0 + k, 0);
        }
    }
    /* LIST0PRICE's block: list 0's fragment work priced (rd_l0_price.h),
     * where the frame has list 0's actions and the lean entries and their
     * price entries can draw; priced, each */
    if (b->listActions[0] && rd__l0p_can()) {
        for (int k = 0; k < RD_L0P_ROWS && k <= RD_BENCH_S_L0P_LAST - RD_BENCH_S_L0P0; k++) {
            cand(out, max, &n, rd__l0p_name(k), RD_BENCH_S_L0P0 + k, 0);
        }
    }
    /* TRYREV's block: the experiment rows (rd_try_rows.h), where each can
     * change the frame; the adreno family's rule (run only where ROWS names
     * them); priced, each */
    for (int k = 0; k < RD_TR_ROWS && k <= RD_BENCH_S_TR_LAST - RD_BENCH_S_TR0; k++) {
        if (!rd__tr_first_get() && rd__tr_offer(k, b->listActions)) {
            candTr(out, max, &n, k);
        }
    }
    /* PREPASS's block: the VU pre-pass off, on, recorded twice and its
     * record the other buffered way (rd_vu_pp_rows.h), where the frame has a
     * VU command and the row can run; exact, each (the picture the same) */
    for (int k = 0; !rd__ppr_first_get() && k < RD_PPR_COUNT; k++) {
        /* the record's other buffered way only where ROWS names the family
           (rd__ppr_default_offer: a mode no start-up self-test judged) */
        if (rd__ppr_default_offer(k) && rd__ppr_can(k) && rd__ppr_frame_has(&b->f)) {
            cand(out, max, &n, rd__ppr_name(k), RD_BENCH_S_PP0 + k, k != RD_PPR_SKIN);
        }
    }
    /* VTXPRICE's block: the vertex and binning side of SCENE's two big passes
     * (rd_vtx_price.h), where the frame has list 0's actions; TWICE and
     * SPLIT exact, the others priced */
    if (b->listActions[0] && g_rd.hasDevice) {
        for (int k = 0; k < RD_VTXP_ROWS && k <= RD_BENCH_S_VTXP_LAST - RD_BENCH_S_VTXP0; k++) {
            cand(out, max, &n, rd__vtxp_name(k), RD_BENCH_S_VTXP0 + k, rd__vtxp_exact(k));
        }
    }
    /* the floor's account of the picture (rd_floor.h): timed, each; the
     * two extra passes exact */
    const int floors = rd__floor_plan(b);
    for (int k = 0; k < floors && k <= RD_BENCH_S_FL_LAST - RD_BENCH_S_FL0; k++) {
        cand(out, max, &n, rd__floor_name(k), RD_BENCH_S_FL0 + k, rd__floor_exact(k) ? 1 : 0);
    }
    /* the tests' fake: a difference the check must catch, box and save */
    const char *fake = getenv("ICO_RD_BENCH_FAKE");
    if (fake && strcmp(fake, "1") == 0) {
        cand(out, max, &n, "a fake exact variant (the tests' ICO_RD_BENCH_FAKE)", RD_BENCH_S_FAKE,
             1);
    }
    /* the why steps' planted fault (rd_why_fake.h) */
    if (rd__why_fake_mode() != RD_WHY_FAKE_NONE) {
        cand(out, max, &n, "a planted fault (the tests' ICO_RD_WHY_FAKE)", RD_BENCH_S_WHY_FAKE, 1);
    }
    return rd__ndb_only(out, n); /* the tests' ICO_RD_BENCH_NODUAL_ONLY=1 */
}

#if ICO_DIAG179
/* issue 179's test build: the one switch its step runs (rd_bench_one_set) */
static struct {
    int sw, exact;
    char name[96];
} s_one;

/* a step's switch (diag179_plan.h) as the bench's, -1 none in this build */
static int fromStep(int d)
{
    switch (d) {
    case ICO_D179_SW_NONE:
        return RD_BENCH_S_NONE;
    case ICO_D179_SW_PASSES:
        return RD_BENCH_S_PASSES;
    case ICO_D179_SW_OCCLUSION:
        return RD_BENCH_S_CULL;
    case ICO_D179_SW_DATE_ONE:
        return RD_BENCH_S_DATE_ONE;
    case ICO_D179_SW_DATE_SETUP:
        return RD_BENCH_S_NO_DATE_SETUP;
    case ICO_D179_SW_VOLUME_FS:
        return RD_BENCH_S_VOLUME_FS;
    case ICO_D179_SW_OWN_PASS:
        return RD_BENCH_S_OWN_PASS;
    case ICO_D179_SW_SHADOW_BOX:
        return RD_BENCH_S_NO_BOX;
    case ICO_D179_SW_PASTE_SPEC:
        return RD_BENCH_S_PASTE_SPEC;
    case ICO_D179_SW_LAMPS_1X:
        return RD_BENCH_S_LAMPS_1X;
    case ICO_D179_SW_LAMPS_FULL:
        return RD_BENCH_S_LAMPS_FULL;
    case ICO_D179_SW_CLEAR_DUE:
        return RD_BENCH_S_CLEAR_DUE;
    case ICO_D179_SW_CRACK_OFF:
        return RD_BENCH_S_NO_CRACK;
    case ICO_D179_SW_SCENE_PRESENT:
        return RD_BENCH_S_SCENE;
    case ICO_D179_SW_CUT_CARRY:
        return RD_BENCH_S_CUT_CARRY;
    case ICO_D179_SW_CUT_SKIP:
        return RD_BENCH_S_CUT_SKIP;
    case ICO_D179_SW_CUT_LAST:
        return RD_BENCH_S_CUT_LAST;
    case ICO_D179_SW_SCOPES_NARROW:
        return RD_BENCH_S_SCOPES_NARROW;
    case ICO_D179_SW_AB_ZERO:
        return RD_BENCH_S_AB_ZERO;
    case ICO_D179_SW_AB_NODISCARD:
        return RD_BENCH_S_AB_NODISCARD;
    case ICO_D179_SW_AB_FASTPS:
        return RD_BENCH_S_AB_FASTPS;
    case ICO_D179_SW_AB_ND_CAMERA:
        return RD_BENCH_S_AB_ND_CAMERA;
    case ICO_D179_SW_AB_ONEPASS:
        return RD_BENCH_S_AB_ONEPASS;
    case ICO_D179_SW_COMPACT:
        return RD_BENCH_S_COMPACT;
    case ICO_D179_SW_WHY_FAKE:
        return RD_BENCH_S_WHY_FAKE;
    default:
        return -1;
    }
}

int rd_bench_one_set(int d179sw, int exact, const char *name)
{
    const int sw = fromStep(d179sw);
    s_one.sw = sw < 0 ? RD_BENCH_S_NONE : sw;
    s_one.exact = exact != 0;
    snprintf(s_one.name, sizeof(s_one.name), "%s", name ? name : "the step's switch");
    return sw < 0 ? -1 : 0;
}

int rd_bench_one_switch(void)
{
    return s_one.sw;
}

bool rd_bench_one_applies(const RdBenchFrame *b, int sw)
{
    switch (sw) {
    case RD_BENCH_S_PASSES:
        return rhi_timestamps_supported();
    case RD_BENCH_S_CULL:
        return rd__vis_mode() != RD_VIS_OFF;
    case RD_BENCH_S_DATE_ONE:
    case RD_BENCH_S_NO_DATE_SETUP:
    case RD_BENCH_S_NO_BOX:
        return HAS(RD_BENCH_C_COMPOSITES);
    case RD_BENCH_S_VOLUME_FS:
    case RD_BENCH_S_OWN_PASS:
        return HAS(RD_BENCH_C_VOLUMES);
    case RD_BENCH_S_PASTE_SPEC:
        return HAS(RD_BENCH_C_PASTE);
    case RD_BENCH_S_REDUCE_SPEC:
        return HAS(RD_BENCH_C_REDUCTION) && rd__reduce_spec_test_state(NULL) == 1;
    case RD_BENCH_S_CONST_SPEC:
        return HAS(RD_BENCH_C_AURA) && rd__const_spec_test_state(NULL) == 1;
    case RD_BENCH_S_ALPHA_DROP:
        return HAS(RD_BENCH_C_COMPOSITES) && g_rd.noDual;
    case RD_BENCH_S_LAMPS_1X:
    case RD_BENCH_S_LAMPS_FULL:
        return HAS(RD_BENCH_C_LAMPS);
    case RD_BENCH_S_CLEAR_DUE:
        return HAS(RD_BENCH_C_AURA) && rd__pass_cut_on(RD_CUT_SKIP);
    case RD_BENCH_S_CLEAR_DUE_ON:
    case RD_BENCH_S_CLEAR_DUE_OFF:
        return HAS(RD_BENCH_C_AURA) && rd__pass_cut_on(RD_CUT_SKIP) &&
               rd__clear_due_test_state(NULL) == 1;
    case RD_BENCH_S_NO_CRACK:
        return HAS(RD_BENCH_C_FOG);
    case RD_BENCH_S_FOG_FILL:
        return HAS(RD_BENCH_C_FOG) && rd__fog_fill_bench_ok();
    case RD_BENCH_S_SCENE:
        return HAS(RD_BENCH_C_REDUCTION);
    case RD_BENCH_S_SCOPES_NARROW:
        return rhi_backend() == RHI_BACKEND_VULKAN && rhi_limits()->wideBarriers;
    case RD_BENCH_S_AB_ZERO:
        return rd__ab_bench_triable(RD_AB_ZERO);
    case RD_BENCH_S_AB_NODISCARD:
        return rd__ab_bench_triable(RD_AB_NODISCARD);
    case RD_BENCH_S_AB_FASTPS:
        return rd__ab_bench_triable(RD_AB_FASTPS);
    case RD_BENCH_S_AB_ND_CAMERA:
        return rd__ab_bench_triable(RD_AB_ND_CAMERA);
    case RD_BENCH_S_AB_ONEPASS:
        return rd__ab_bench_triable(RD_AB_ONEPASS);
    case RD_BENCH_S_COMPACT:
        return rd_bench_cmp_state() == 0;
    default:
        return sw > RD_BENCH_S_NONE && sw < RD_BENCH_S_COUNT;
    }
}

/* the baseline, and the step's switch where it can change this frame */
static int oneSet(const RdBenchFrame *b, RdBenchVariant *out, int max)
{
    int n = 0;
    bench_put(out, max, &n, "baseline", 0, 0, RD_BENCH_S_NONE, 0, 0);
    if (g_rd.hasDevice && s_one.sw > RD_BENCH_S_NONE && rd_bench_one_applies(b, s_one.sw)) {
        cand(out, max, &n, s_one.name, s_one.sw, s_one.exact);
    }
    return n;
}
#endif

int rd_bench_variants_of(const RdBenchFrame *b, int set, RdBenchVariant *out, int max)
{
    memset(&s_drop, 0, sizeof(s_drop));
#if ICO_DIAG179
    if (set == RD_BENCH_SET_ONE) {
        return oneSet(b, out, max);
    }
#endif
    const int n = set == RD_BENCH_SET_CANDIDATES ? rd_bench_candidates(b, out, max)
                                                 : rd_bench_variants(b, out, max);
    for (int v = 0; v < n; v++) {
        rd_bench_variant_marks(&out[v]); /* pin, removes, families */
    }
    return n;
}

#undef HAS
#undef BIT

void rd_bench_switch_add(int sw)
{
    rd_bench_settle();
    if (sw > RD_BENCH_S_NONE && sw < RD_BENCH_S_COUNT && !s_sw.set[sw]) {
        switchSet(sw);
    }
}

/* the why's planted fault's target (rd_why_fake.h): a mesh on the picture
   that nothing drawn after it covers.  Every VU draw of the scene's lists
   (0 to 10) is boxed: its mesh's stream box (rd__vis_box) through its
   draw's matrix (VU memory 16..19), clipped to its target's GS rectangle;
   none when every corner is behind the eye, not known when some are.  A candidate is a static mesh
   draw (not code 36, whose first draw is its cut alone) of a mesh drawn
   once in the frame (the state fault's first draw of it is this one);
   its score the area of its box no later draw's box on the same target
   covers (16 x 16 samples; a later draw not boxed, a skinned, grid or
   particle draw or one across the eye, covers its whole target); at most
   WHY_PICK_MAX draws, run only with a fault planted (the tests); the highest score, a tie to the later draw, then the most
   vertices.  The most vertices of list 0 alone picked a mesh the picture
   never shows (fx-phone-4657's 6813-vertex room model: its generated cube
   lies behind the eye, culled), and a mesh a later one is drawn over
   (that frame's models are drawn again in later lists at the same place)
   can hide its fault */
#define WHY_PICK_MAX 4096
#define WHY_PICK_GRID 16

/* WhyBox.boxed: no pixel on its target (off the rectangle, every corner
   behind the eye), its box, or not known (anything else: it may cover its
   whole target) */
enum { WHY_BOX_NONE = 0, WHY_BOX_YES, WHY_BOX_ANY };

typedef struct WhyBox {
    uint32_t mesh, color;
    uint8_t type, clip, boxed;
    double x0, y0, x1, y1;
} WhyBox;

typedef struct WhyPick {
    const RdFrame *f;
    WhyBox *b;
    uint32_t *later; /* a candidate's later boxes that overlap it */
    uint32_t n;
} WhyPick;

static uint8_t whyBoxOf(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, WhyBox *o)
{
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);
    const RdTargetRec *tc = st->color ? rd__target_rec(st->color) : NULL;
    const uint64_t after = sizeof(RdVuPayload) + sizeof(RdVuBlock);
    if (c->type != RDC_MESH || !f->payload || !m || !m->vu || m->transient || !m->stream ||
        !m->vertexCount || !m->qwPerVertex || !tc || c->u[2] < after ||
        (uint64_t)c->u[1] + c->u[2] > f->payloadSize) {
        return WHY_BOX_ANY;
    }
    RdVuPayload p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    o->clip = p.clip;
    RdVisBox box;
    if (!rd__vis_box((const float (*)[4])m->stream, m->vertexCount, m->qwPerVertex, &box) ||
        box.n == 0) {
        return WHY_BOX_ANY;
    }
    float mem[36][4];
    memcpy(mem, f->payload + c->u[1] + sizeof(RdVuPayload), sizeof(mem));
    const RdVisRect r = rd__vis_rect(st->gsW, st->gsH, tc->w, tc->h);
    int front = 0;
    for (int k = 0; k < 8; k++) {
        const double v[4] = {k & 1 ? box.hi[0] : box.lo[0], k & 2 ? box.hi[1] : box.lo[1],
                             k & 4 ? box.hi[2] : box.lo[2], 1.0};
        double h[4];
        for (int a = 0; a < 4; a++) {
            h[a] = (double)mem[16][a] * v[0] + (double)mem[17][a] * v[1] +
                   (double)mem[18][a] * v[2] + (double)mem[19][a] * v[3];
        }
        if (!(h[3] > 1e-6)) {
            continue; /* a corner behind the eye (or not finite) */
        }
        const double x = h[0] / h[3], y = h[1] / h[3];
        o->x0 = front == 0 || x < o->x0 ? x : o->x0;
        o->x1 = front == 0 || x > o->x1 ? x : o->x1;
        o->y0 = front == 0 || y < o->y0 ? y : o->y0;
        o->y1 = front == 0 || y > o->y1 ? y : o->y1;
        front++;
    }
    if (front == 0) {
        return WHY_BOX_NONE; /* wholly behind the eye: nothing drawn */
    }
    if (front < 8) {
        return WHY_BOX_ANY; /* across the eye: its box on the screen is not known */
    }
    o->x0 = o->x0 > r.x0 ? o->x0 : r.x0;
    o->y0 = o->y0 > r.y0 ? o->y0 : r.y0;
    o->x1 = o->x1 < r.x1 ? o->x1 : r.x1;
    o->y1 = o->y1 < r.y1 ? o->y1 : r.y1;
    return o->x1 > o->x0 + 1.0 && o->y1 > o->y0 + 1.0 ? WHY_BOX_YES : WHY_BOX_NONE;
}

static void whyPickWalk(void *user, int list, uint32_t index, const RdCmd *c,
                        const RdStateBlock *st)
{
    (void)index;
    WhyPick *w = user;
    if (list > 10 ||
        (c->type != RDC_MESH && c->type != RDC_SKINNED && c->type != RDC_GRID &&
         c->type != RDC_PARTICLES) ||
        w->n >= WHY_PICK_MAX) {
        return;
    }
    WhyBox *o = &w->b[w->n++];
    memset(o, 0, sizeof(*o));
    o->type = c->type;
    o->mesh = c->type == RDC_MESH || c->type == RDC_SKINNED ? c->u[0] : 0u;
    o->color = st->color;
    o->boxed = c->type == RDC_MESH ? whyBoxOf(w->f, c, st, o) : (uint8_t)WHY_BOX_ANY;
}

static void whyFakeTarget(const RdFrame *f)
{
    WhyPick w = {f, calloc(WHY_PICK_MAX, sizeof(WhyBox)), calloc(WHY_PICK_MAX, sizeof(uint32_t)),
                 0};
    if (!w.b || !w.later) {
        free(w.b);
        free(w.later);
        rd__why_fake_target(0);
        return;
    }
    RdStateBlock st = f->startState;
    rd__walk(f, 0, &st, whyPickWalk, &w);
    uint32_t best = 0, verts = 0;
    double score = 0.0;
    for (uint32_t i = 0; i < w.n; i++) {
        const WhyBox *c = &w.b[i];
        uint32_t draws = 0;
        for (uint32_t j = 0; j < w.n && c->boxed == WHY_BOX_YES; j++) {
            draws += w.b[j].mesh == c->mesh;
        }
        if (c->boxed != WHY_BOX_YES || c->clip == RD_VU_CLIP_SCISSOR || draws != 1) {
            continue;
        }
        /* the later draws on its target that can cover it: none when one
           is not boxed */
        uint32_t nl = 0;
        bool any = false;
        for (uint32_t j = i + 1; j < w.n && !any; j++) {
            const WhyBox *l = &w.b[j];
            if (l->color != c->color || l->boxed == WHY_BOX_NONE) {
                continue;
            }
            any = l->boxed == WHY_BOX_ANY;
            if (!any && l->x0 < c->x1 && l->x1 > c->x0 && l->y0 < c->y1 && l->y1 > c->y0) {
                w.later[nl++] = j;
            }
        }
        uint32_t open = 0;
        for (int gy = 0; gy < WHY_PICK_GRID && !any; gy++) {
            for (int gx = 0; gx < WHY_PICK_GRID; gx++) {
                const double x = c->x0 + (c->x1 - c->x0) * (gx + 0.5) / WHY_PICK_GRID;
                const double y = c->y0 + (c->y1 - c->y0) * (gy + 0.5) / WHY_PICK_GRID;
                bool covered = false;
                for (uint32_t k = 0; k < nl && !covered; k++) {
                    const WhyBox *l = &w.b[w.later[k]];
                    covered = x >= l->x0 && x <= l->x1 && y >= l->y0 && y <= l->y1;
                }
                open += !covered;
            }
        }
        const double s = (c->x1 - c->x0) * (c->y1 - c->y0) * open / (WHY_PICK_GRID * WHY_PICK_GRID);
        const RdMeshRec *m = rd__mesh_rec(c->mesh);
        const uint32_t nv = m ? m->vertexCount : 0u;
        if (s > 0.0 && (s > score || (s == score && nv >= verts))) {
            score = s;
            verts = nv;
            best = c->mesh;
        }
    }
    free(w.b);
    free(w.later);
    rd__why_fake_target(best);
}

uint32_t rd_bench_apply(RdBenchFrame *b, const RdBenchVariant *v)
{
    rd_bench_settle();
    rd_bench_switches_restore();
    /* a row without the fog is without the crack fill the fog arms */
    rd__crack_nofog_bench(b->classCount[RD_BENCH_C_FOG] != 0);
    if (rd__why_fake_mode() != RD_WHY_FAKE_NONE) {
        whyFakeTarget(&b->f);
    }
    uint32_t lists = v->lists;
    if (v->sw == RD_BENCH_S_FAKE) {
        /* every second application: the first list with actions out */
        if ((s_fakeApplied++ & 1u) != 0u) {
            for (int l = 0; l < RD_LIST_COUNT; l++) {
                if (b->listActions[l]) {
                    lists = 1u << l;
                    break;
                }
            }
        }
    }
    rd__bench_skip_clear(); /* the threads idle: no walk reads it now */
    const uint32_t n = rd_bench_mask(&b->f, b->orig, b->cls, v->classes, lists);
    rd__bench_undo_frame(&b->f); /* the frame the lamp frames' undoings act on */
    switchSet(v->sw);
    zhideApply(b, v->sw); /* the hidden-by-depth rows' choice for this frame (rd_zhide.h) */
    hiz0Apply(b, v->sw);  /* list 0's Hi-Z rows' mode (rd_vis.h rd__vis_bench_row) */
    const uint32_t k = rd__cost_split_knock(&b->f); /* a cost split row's commands */
    uint32_t fl = 0;
    if (rd__floor_apply(b, &fl)) {
        return fl; /* a floor row: its walk skips and draws left out (rd_floor.h) */
    }
    if (v->pin) {
        /* the pinned form: the commands back in the frame for every scan,
           passed over at the walk (rd_bench_skip.h) */
        const uint32_t m = rd_bench_pin_skips(&b->f, b->orig, b->skip);
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            rd__bench_skip_set(l, b->skip[l], b->f.lists[l].count);
        }
        return m;
    }
    return n + k;
}

/* ------------------------------------------------- pinned rows, the marks */

#define PIN_CLASSES                                                                                \
    (RD_BENCH_BIT(RD_BENCH_C_ACTION) | RD_BENCH_BIT(RD_BENCH_C_VOLUMES) |                          \
     RD_BENCH_BIT(RD_BENCH_C_WINDOW) | RD_BENCH_BIT(RD_BENCH_C_LEVELS) |                           \
     RD_BENCH_BIT(RD_BENCH_C_COMPOSITES) | RD_BENCH_BIT(RD_BENCH_C_RESOLVE) |                      \
     RD_BENCH_BIT(RD_BENCH_C_LEVEL0) | RD_BENCH_BIT(RD_BENCH_C_LEVEL1) |                           \
     RD_BENCH_BIT(RD_BENCH_C_LEVEL2) | RD_BENCH_BIT(RD_BENCH_C_COMP0) |                            \
     RD_BENCH_BIT(RD_BENCH_C_COMP1) | RD_BENCH_BIT(RD_BENCH_C_COMP2) |                             \
     RD_BENCH_BIT(RD_BENCH_C_L0_ALPHA) | RD_BENCH_BIT(RD_BENCH_C_L0_LARGE))

bool rd_bench_pins(uint32_t classes, uint32_t lists)
{
    if (lists != 0u) {
        return true;
    }
    return classes != 0u && (classes & ~PIN_CLASSES) == 0u;
}

uint32_t rd_bench_pin_skips(RdFrame *f, RdCmd *const orig[RD_LIST_COUNT],
                            uint8_t *const skip[RD_LIST_COUNT])
{
    uint32_t n = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        RdCmdList *list = &f->lists[l];
        if (!list->count || !orig[l] || !skip[l]) {
            continue;
        }
        memset(skip[l], 0, list->count);
        for (uint32_t i = 0; i < list->count; i++) {
            if (list->cmds[i].type == RDC_NOP && orig[l][i].type != RDC_NOP &&
                !rd__cmd_is_state(orig[l][i].type)) {
                list->cmds[i] = orig[l][i];
                skip[l][i] = 1;
                n++;
            }
        }
    }
    return n;
}

/* a switch's families (../platform/bench_rows.h) */
static unsigned swFamily(int sw)
{
    switch (sw) {
    case RD_BENCH_S_NV_BREAK:
    case RD_BENCH_S_NV_OPEN:
    case RD_BENCH_S_DATE_ONE:
    case RD_BENCH_S_OWN_PASS:
    case RD_BENCH_S_VOLUME_FS:
    case RD_BENCH_S_COMP_SPEC:
    case RD_BENCH_S_NO_DATE_SETUP:
    case RD_BENCH_S_NO_BOX:
    case RD_BENCH_S_SHADOW_PS2:
    case RD_BENCH_S_SHADOW_UNCAP:
    case RD_BENCH_S_TENT_SKIP:
    case RD_BENCH_S_TENT_TWO:
    case RD_BENCH_S_STEP_HOIST:
    case RD_BENCH_S_SB_CLIP:
    case RD_BENCH_S_COUNT_STRAIGHT:
    case RD_BENCH_S_DATE_AREA:
    case RD_BENCH_S_SHADOW_RECTS: /* the count and composites over rectangles */
    case RD_BENCH_S_SNAP_TILE:    /* the composites over the live tiles */
    case RD_BENCH_S_DATE_SKIP:    /* the DATE snapshot's pass not drawn */
    case RD_BENCH_S_VOLUME_BOUNDS:
    case RD_BENCH_S_VOLUME_PAIRS_ON:
    case RD_BENCH_S_VOLUME_PAIRS_OFF:
    case RD_BENCH_S_VOLUME_PAIRS_ALL:
    case RD_BENCH_S_RO_STENCIL_ON: /* PASSBREAK's block: the read-only pass's stencil */
    case RD_BENCH_S_RO_STENCIL_OFF:
        return ICO_BENCH_FAM_SHADOWS;
    case RD_BENCH_S_ALPHA_DROP:
        return ICO_BENCH_FAM_SHADOWS | ICO_BENCH_FAM_NODUAL;
    case RD_BENCH_S_LAMPS_1X:
    case RD_BENCH_S_LAMPS_FULL:
    case RD_BENCH_S_PASTE_SPEC:
    case RD_BENCH_S_MASK_SPEC:
    case RD_BENCH_S_GLOW_FOLD:
    case RD_BENCH_S_LAMPS_AREA:
    case RD_BENCH_S_PIPES_FRESH:
    case RD_BENCH_S_PIPES_CACHED:
    case RD_BENCH_S_PIPES_LAMPS4:
    case RD_BENCH_S_ARENA_OLD:
    case RD_BENCH_S_HELD_TWICE:
    case RD_BENCH_S_GLOW_BOX:
    case RD_BENCH_S_GLOW_BAND:
    case RD_BENCH_S_GLOW_ROWS_ON: /* GLOWROWS's block: the paste over its rows */
    case RD_BENCH_S_GLOW_ROWS_OFF:
        return ICO_BENCH_FAM_GLOW;
    case RD_BENCH_S_RWIN_ON: /* STRUCT's block: the reduction into the window */
    case RD_BENCH_S_RWIN_OFF:
        return ICO_BENCH_FAM_SCENE;
    case RD_BENCH_S_FX_PLAIN:
    case RD_BENCH_S_FX_BLEND:
    case RD_BENCH_S_FX_BOX:
    case RD_BENCH_S_GLOW_CLEANUP_ON: /* the clean-up skipped in a lamps picture */
    case RD_BENCH_S_GLOW_CLEANUP_OFF:
        return ICO_BENCH_FAM_GLOW | ICO_BENCH_FAM_EFFECTS;
    case RD_BENCH_S_FOLD_DEAD_ON: /* LETTERBOX's block: list 11's dead last sprites */
    case RD_BENCH_S_FOLD_DEAD_OFF:
        return ICO_BENCH_FAM_EFFECTS;
    case RD_BENCH_S_FILTER:
    case RD_BENCH_S_SCOPES:
    case RD_BENCH_S_PASSES:
    case RD_BENCH_S_CULL:
    case RD_BENCH_S_NATIVE:
    case RD_BENCH_S_NATIVE_SHARE:
    case RD_BENCH_S_VTX_POS:
    case RD_BENCH_S_SETS_APART:
    case RD_BENCH_S_WALK_KEEP:
    case RD_BENCH_S_ZFIRST:
    case RD_BENCH_S_ALPHA_PLAN:
    case RD_BENCH_S_VU_LEAN:
    case RD_BENCH_S_VU_LEAN_ND:
    case RD_BENCH_S_F2B_NEAR:
    case RD_BENCH_S_F2B_FAR:
    case RD_BENCH_S_VU_PM_FBA:    /* list 2's sea */
    case RD_BENCH_S_SHEET_ADD_ON: /* lists 4-6's additive sheets (rd_sheet_add.c) */
    case RD_BENCH_S_SHEET_ADD_OFF:
    case RD_BENCH_S_ZHIDE_DRAWS: /* what SCENE's depth hides wholly (rd_zhide.h) */
    case RD_BENCH_S_ZHIDE_TRIS:
    case RD_BENCH_S_HIZ0_ON: /* list 0's Hi-Z test (rd_vis.h rd__vis_bench_row) */
    case RD_BENCH_S_HIZ0_OFF:
        return ICO_BENCH_FAM_SCENE;
    case RD_BENCH_S_ONEPASS:
    case RD_BENCH_S_RUN_PASSES:
        return ICO_BENCH_FAM_SCENE | ICO_BENCH_FAM_NODUAL;
    case RD_BENCH_S_NO_DUAL:
    case RD_BENCH_S_NO_DUAL_ONEPASS:
    case RD_BENCH_S_NO_DUAL_ADROP:
    case RD_BENCH_S_NO_DUAL_FASTPS:
    case RD_BENCH_S_NO_DUAL_ALL:
    case RD_BENCH_S_NO_DUAL_NARROW:
    case RD_BENCH_S_NO_DUAL_NOLEAN:
    case RD_BENCH_S_NO_DUAL_NOAPART:
    case RD_BENCH_S_NO_DUAL_LEANOLD:
        return ICO_BENCH_FAM_NODUAL;
    case RD_BENCH_S_FAKE:
    case RD_BENCH_S_WHY_FAKE:
        return ICO_BENCH_FAM_ALL; /* the tests' planted rows: run under every choice */
    case RD_BENCH_S_NONE:
        return 0u;
    default:
        /* the effects' own forms and splits: the present, the crack fill and the
           fog, the reduction, the motion blur, the softening, the aura, the pause
           menu's dim, the clear cut of AURA_WORK, the post cost and aura cost
           rows */
        return ICO_BENCH_FAM_EFFECTS;
    }
}

/* classes' families */
static unsigned classFamily(uint32_t classes)
{
    unsigned fam = 0;
    const uint32_t shadows =
        PIN_CLASSES & ~(RD_BENCH_BIT(RD_BENCH_C_ACTION) | RD_BENCH_BIT(RD_BENCH_C_L0_ALPHA) |
                        RD_BENCH_BIT(RD_BENCH_C_L0_LARGE));
    const uint32_t glow = RD_BENCH_BIT(RD_BENCH_C_LAMPS_SETUP) | RD_BENCH_BIT(RD_BENCH_C_LAMPS) |
                          RD_BENCH_BIT(RD_BENCH_C_MASK) | RD_BENCH_BIT(RD_BENCH_C_CHAIN) |
                          RD_BENCH_BIT(RD_BENCH_C_PASTE) | RD_BENCH_BIT(RD_BENCH_C_GLOW_OTHER);
    const uint32_t scene = RD_BENCH_BIT(RD_BENCH_C_L0_ALPHA) | RD_BENCH_BIT(RD_BENCH_C_L0_LARGE);
    fam |= (classes & shadows) ? ICO_BENCH_FAM_SHADOWS : 0u;
    fam |= (classes & glow) ? ICO_BENCH_FAM_GLOW : 0u;
    fam |= (classes & scene) ? ICO_BENCH_FAM_SCENE : 0u;
    fam |= (classes & ~(shadows | glow | scene | RD_BENCH_BIT(RD_BENCH_C_ACTION)))
               ? ICO_BENCH_FAM_EFFECTS
               : 0u;
    return fam;
}

/* name begins with prefix */
static bool starts(const char *name, const char *prefix)
{
    return strncmp(name, prefix, strlen(prefix)) == 0;
}

void rd_bench_variant_marks(RdBenchVariant *v)
{
    unsigned fam = classFamily(v->classes);
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        if ((v->lists >> l) & 1u) {
            fam |= l == 3   ? ICO_BENCH_FAM_SHADOWS
                   : l <= 6 ? ICO_BENCH_FAM_SCENE
                   : l == 7 ? ICO_BENCH_FAM_GLOW | ICO_BENCH_FAM_EFFECTS
                            : ICO_BENCH_FAM_EFFECTS;
        }
    }
    bool removes = v->classes != 0u || v->lists != 0u;
    if (v->sw >= RD_BENCH_S_CS0 && v->sw <= RD_BENCH_S_CS_LAST) {
        /* the cost split's rows: their family by their name's head, all but
           the extra break leave work out (rd_cost_split.h) */
        const RdCostSplitRow *row = rd__cost_split_row(v->sw - RD_BENCH_S_CS0);
        fam |= starts(v->name, "list 3")     ? ICO_BENCH_FAM_SHADOWS
               : starts(v->name, "list 0")   ? ICO_BENCH_FAM_SCENE
               : starts(v->name, "the glow") ? ICO_BENCH_FAM_GLOW
                                             : ICO_BENCH_FAM_EFFECTS;
        removes = row == NULL || row->kind != RD_CS_BREAK;
    } else if (v->sw >= RD_BENCH_S_ADR0 && v->sw <= RD_BENCH_S_ADR_LAST) {
        /* the adreno rows: their own family alone, none leaves work out
           (rd_adreno_rows.h) */
        fam |= ICO_BENCH_FAM_ADRENO;
        removes = false;
    } else if (v->sw >= RD_BENCH_S_PP0 && v->sw <= RD_BENCH_S_PP_LAST) {
        /* PREPASS: the scene family, no work left out (rd_vu_pp_rows.h) */
        fam |= ICO_BENCH_FAM_SCENE;
        removes = false;
    } else if (v->sw >= RD_BENCH_S_VF0 && v->sw <= RD_BENCH_S_VF_LAST) {
        /* the vertex fetch rows: their own family alone (not in adreno's runs), nothing left
           out (rd_vfetch_rows.h) */
        fam |= ICO_BENCH_FAM_VFETCH;
        removes = false;
    } else if (v->sw >= RD_BENCH_S_TR0 && v->sw <= RD_BENCH_S_TR_LAST) {
        /* TRYREV: the experiment rows, the adreno family alone (rd_try_rows.h);
           the paste and crack fill row leaves both out, its knocked class's
           family not taken (run only where ROWS names it); the tint row and
           the one-draw passes' rows leave draws out */
        fam = ICO_BENCH_FAM_ADRENO;
        removes = v->sw == RD_BENCH_S_TR0 + RD_TR_V124_PASTE_CRACK ||
                  v->sw == RD_BENCH_S_TR0 + RD_TR_V124_TINT ||
                  v->sw == RD_BENCH_S_TR0 + RD_TR_V124_L0_ONE ||
                  v->sw == RD_BENCH_S_TR0 + RD_TR_V124_L3_ONE ||
                  v->sw == RD_BENCH_S_TR0 + RD_TR_V125_LISTS12 ||
                  v->sw == RD_BENCH_S_TR0 + RD_TR_V125_L2_SECOND ||
                  v->sw == RD_BENCH_S_TR0 + RD_TR_V125_L2_LARGEST;
    } else if (v->sw >= RD_BENCH_S_L0P0 && v->sw <= RD_BENCH_S_L0P_LAST) {
        /* LIST0PRICE: the scene family, no work left out (rd_l0_price.h) */
        fam |= ICO_BENCH_FAM_SCENE;
        removes = false;
    } else if (v->sw >= RD_BENCH_S_VTXP0 && v->sw <= RD_BENCH_S_VTXP_LAST) {
        /* VTXPRICE: the scene family; the draws each row changes counted as
           replaced, the half and empty rows' too (rd_vtx_price.h) */
        fam |= ICO_BENCH_FAM_SCENE;
        removes = false;
    } else if (v->sw >= RD_BENCH_S_SP0 && v->sw <= RD_BENCH_S_SP_LAST) {
        /* SHEETPRICE: the sheet fold's rows, the adreno family alone; the
           knock-out leaves the run out (rd_sheet_price.h) */
        fam |= ICO_BENCH_FAM_ADRENO;
        removes = v->sw == RD_BENCH_S_SP0 + RD_SP_KNOCK;
    } else if (v->sw >= RD_BENCH_S_FL0 && v->sw <= RD_BENCH_S_FL_LAST) {
        /* the floor's rows: their own family alone (rd_floor.h) */
        const int k = v->sw - RD_BENCH_S_FL0;
        fam |= ICO_BENCH_FAM_FLOOR;
        removes = rd__floor_removes(k);
        v->floor = (uint8_t)rd__floor_place(k);
    } else if (v->sw != RD_BENCH_S_NONE) {
        fam |= swFamily(v->sw);
        switch (v->sw) {
        case RD_BENCH_S_NO_CRACK:
        case RD_BENCH_S_CRACK_TAPS:
        case RD_BENCH_S_NO_DATE_SETUP:
        case RD_BENCH_S_PC_MB_NO_DRAW:
        case RD_BENCH_S_PC_MB_OFF:
        case RD_BENCH_S_PC_MB_NEAREST:
        case RD_BENCH_S_PC_MB_NO_DISPLAY:
        case RD_BENCH_S_PC_MB_NO_SCENE:
        case RD_BENCH_S_PC_SOFT_ONE_TAP:
        case RD_BENCH_S_ZHIDE_DRAWS: /* draws left out (the triangles row uploads a list) */
        case RD_BENCH_S_HIZ0_ON:     /* list 0's draws the occlusion test leaves out */
            removes = true;
            break;
        default:
            break;
        }
    }
    v->fam = (uint8_t)(strcmp(v->name, "baseline") == 0 ? ICO_BENCH_FAM_ALL : fam);
    v->removes = (uint8_t)(removes && v->sw != RD_BENCH_S_FAKE);
    /* the reduction rows replace the reduction's draw: counted (rd_reduce_rows.c) */
    v->replaces =
        (uint8_t)((v->sw >= RD_BENCH_S_RDR0 && v->sw <= RD_BENCH_S_RDR_LAST) ||
                  v->sw == RD_BENCH_S_SSTR_OWN ||      /* rd_sprite_straight.c */
                  v->sw == RD_BENCH_S_REDUCE_FLOAT ||  /* rd_reduce_float.c */
                  v->sw == RD_BENCH_S_FOG_RO_NARROW || /* rd_fog_ro.c */
                  v->sw == RD_BENCH_S_FOG_RO_WIDE ||
                  v->sw == RD_BENCH_S_VOLUME_PAIRS_ON || /* rd_volume_pairs.c */
                  v->sw == RD_BENCH_S_VOLUME_PAIRS_OFF || v->sw == RD_BENCH_S_VOLUME_PAIRS_ALL ||
                  v->sw == RD_BENCH_S_GLOW_CLEANUP_ON || /* rd_glow_cleanup.c */
                  v->sw == RD_BENCH_S_GLOW_CLEANUP_OFF || v->sw == RD_BENCH_S_SHEET_ADD_ON ||
                  v->sw == RD_BENCH_S_SHEET_ADD_OFF ||
                  v->sw == RD_BENCH_S_ZHIDE_DRAWS || /* rd_zhide.h */
                  v->sw == RD_BENCH_S_ZHIDE_TRIS ||
                  v->sw == RD_BENCH_S_HIZ0_ON || /* rd_vis.h rd__vis_bench_row */
                  v->sw == RD_BENCH_S_HIZ0_OFF ||
                  v->sw == RD_BENCH_S_DATE_SKIP || /* the snapshots it left out (rd_date_cut.c) */
                  v->sw == RD_BENCH_S_CLEAR_DUE_ON || /* CLEARDUE: the clears moved */
                  v->sw == RD_BENCH_S_CLEAR_DUE_OFF ||
                  v->sw == RD_BENCH_S_FOLD_DEAD_ON || /* LETTERBOX (rd_fold_dead.c) */
                  v->sw == RD_BENCH_S_FOLD_DEAD_OFF ||
                  (v->sw >= RD_BENCH_S_SP0 && /* SHEETPRICE (rd_sheet_price.c) */
                   v->sw <= RD_BENCH_S_SP_LAST) ||
                  v->sw == RD_BENCH_S_GLOW_ROWS_ON || /* GLOWROWS (rd_glow_rows.c) */
                  v->sw == RD_BENCH_S_GLOW_ROWS_OFF ||
                  v->sw == RD_BENCH_S_RWIN_ON || /* STRUCT (rd_reduce_window.c) */
                  v->sw == RD_BENCH_S_RWIN_OFF ||
                  v->sw == RD_BENCH_S_RO_STENCIL_ON || /* PASSBREAK (rd_ro_stencil.c) */
                  v->sw == RD_BENCH_S_RO_STENCIL_OFF ||
                  (v->sw >= RD_BENCH_S_L0P0 && /* LIST0PRICE (rd_l0_price.c) */
                   v->sw <= RD_BENCH_S_L0P_LAST) ||
                  (v->sw >= RD_BENCH_S_VTXP0 && /* VTXPRICE (rd_vtx_price.c) */
                   v->sw <= RD_BENCH_S_VTXP_LAST) ||
                  /* TRYPASS: the break rows' attachment ops (rd__cost_split_break_ops) */
                  (v->sw >= RD_BENCH_S_CS0 && v->sw <= RD_BENCH_S_CS_LAST &&
                   rd__cost_split_row(v->sw - RD_BENCH_S_CS0) &&
                   rd__cost_split_row(v->sw - RD_BENCH_S_CS0)->breakOps) ||
                  (v->sw >= RD_BENCH_S_TR0 && /* TRYREV (rd_try_rows.c) */
                   v->sw <= RD_BENCH_S_TR_LAST) ||
                  (v->sw >= RD_BENCH_S_PP0 && /* PREPASS (rd_vu_pp_rows.c) */
                   v->sw <= RD_BENCH_S_PP_LAST));
    v->pin = (uint8_t)(v->sw != RD_BENCH_S_FAKE && rd_bench_pins(v->classes, v->lists));
    if (v->sw >= RD_BENCH_S_FL0 && v->sw <= RD_BENCH_S_FL_LAST) {
        v->pin = (uint8_t)rd__floor_pinned(v->sw - RD_BENCH_S_FL0);
    }
}

bool rd_bench_post(RdBenchFrame *b)
{
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return false;
    }
    return rd__replay_frame_async(&b->f, 0, true);
}

void rd_bench_settle(void)
{
    (void)rd_thread_drain();
}
