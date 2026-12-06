/*
 * port/render/rd_bench.h
 *
 * The rc-only bench, the renderer's side (docs/port/ANDROID_DIAGNOSTICS.md,
 * "The bench"): a frame kept as its dump's bytes (rd_dump_retained_frame_mem)
 * is loaded again into the context (rd__load_frame: its textures, meshes and
 * temporary targets made anew), its commands classified once, and replayed
 * through the renderer's own path (rd__replay_frame_async: the passes,
 * pipelines, waits and present of play) as variants:
 *
 *   knock-outs  commands of a class made NOPs in the bench's own copy of
 *               the lists (the frame's commands restored from a copy before
 *               each variant), as rd_replay_tool's --nop does: no pipeline
 *               or target changes, so a variant needs nothing new; a list's,
 *               list 0's and list 3's knock-outs are pinned instead (their
 *               commands kept for every scan, passed over at the walk:
 *               rd_bench_skip.h, RdBenchVariant.pin)
 *   switches    the renderer's own switches the tests use (the no-volume
 *               modes, DATE's shared set-up, the volumes' own pass, the
 *               lamps' samples and size, the filter, the present from
 *               SCENE, the crack fill, the volumes' stencil-only entry, the
 *               glow paste's own entry), set before a variant and every one
 *               restored after it
 *
 * Two sets of variants (rd_bench_variants_of): the parts (every knock-out
 * and switch above, rd_replay_tool --bench) and the candidates (the
 * release's candidate changes against the baseline, the phone's bench:
 * rd_bench_candidates), each candidate marked exact (its picture must be
 * the baseline's: the picture check, rd_bench_run.h) or priced (it changes
 * the picture by design and is only timed).
 *
 * Nothing of the game's: a bench frame is not in the frame ring, the game
 * thread's state is not read or written, and the kept frame's resources
 * are destroyed when the frame is freed.  The classes follow the perf
 * classes' own walk (rd_replay.c: an effect named by a post sprite's kind
 * runs until the next target; the soften and aura effects by their
 * targets), with the glow split by the targets it draws on.  In ico_render
 * (every build): nothing calls it unless the rc build's window
 * (window_bench.c) or rd_replay_tool's --bench does, so a release program
 * does not link it.
 */
#ifndef ICO_RD_BENCH_H
#define ICO_RD_BENCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../platform/bench_rows.h" /* ICO_BENCH_FAM_* */
#include "rd_bench_run.h"           /* RD_BENCH_SET_* */
#include "rd_internal.h"

/* the classes a command can be in (bits of uint32_t) */
enum {
    RD_BENCH_C_ACTION = 0,  /* any action (the lists' knock-outs) */
    RD_BENCH_C_VOLUMES,     /* RDC_SHADOW_STRIP: the shadow volumes' draws */
    RD_BENCH_C_WINDOW,      /* RDC_SHADOW_RESET and RDC_SHADOW_RESOLVE: the window and its count */
    RD_BENCH_C_LEVELS,      /* an action on SHADOW0, 1 or 2: the levels */
    RD_BENCH_C_COMPOSITES,  /* an action on SCENE reading SHADOW0, 1 or 2 */
    RD_BENCH_C_FOG,         /* the fog's effect */
    RD_BENCH_C_LAMPS_SETUP, /* the glow on WORK2 or WORK2_PAD, not a VU draw: clears, depth fill */
    RD_BENCH_C_LAMPS,       /* a VU draw on WORK2 or WORK2_PAD: the lamps' meshes */
    RD_BENCH_C_MASK,        /* the glow on SCENE not reading WORK3: the glow mask */
    RD_BENCH_C_CHAIN,       /* the glow on WORK0, WORK1 or WORK3: the blur chain */
    RD_BENCH_C_PASTE,       /* SCENE reading WORK3 or WORK3_HELD: the glow's paste */
    RD_BENCH_C_GLOW_OTHER,  /* the glow's other draws */
    RD_BENCH_C_AURA,
    RD_BENCH_C_REDUCTION,
    RD_BENCH_C_MOTION_BLUR,
    RD_BENCH_C_DOF,
    RD_BENCH_C_SOFTEN,
    RD_BENCH_C_L0_ALPHA, /* list 0's VU draws with the alpha test or blending on */
    RD_BENCH_C_L0_LARGE, /* list 0's mesh draws whose screen box covers over a quarter */
    /* the shadow chain one draw at a time (rows only, not in the parts' sum):
     * the count's draw alone (RDC_SHADOW_RESOLVE, also in WINDOW), each level
     * by its destination (also in LEVELS), each composite by its source
     * (also in COMPOSITES) */
    RD_BENCH_C_RESOLVE,
    RD_BENCH_C_LEVEL0,
    RD_BENCH_C_LEVEL1,
    RD_BENCH_C_LEVEL2,
    RD_BENCH_C_COMP0,
    RD_BENCH_C_COMP1,
    RD_BENCH_C_COMP2,
    /* the softening a part at a time (the cost split's rows, rd_post_cost.h;
     * also in SOFTEN): the decimation into AA0, the pass into AA1, the
     * composites onto SCENE reading AA0 or AA1 */
    RD_BENCH_C_SOFT_AA0,
    RD_BENCH_C_SOFT_AA1,
    RD_BENCH_C_SOFT_COMP,
    /* the fog apart from lists 4-6's sheets (rows only, not in the parts'
     * sum): the fog's own commands (in FOG, not a VU draw of lists 4-6),
     * and every other action of lists 4-6 (the sheets after the fog among
     * them) */
    RD_BENCH_C_FOG_ALONE,
    RD_BENCH_C_L46_REST,
    /* the fog's own sprite (the RD_POST_FOG command: doFog's table sprite
     * and the crack fill it arms; also in FOG and FOG_ALONE, rows only): its
     * offset sprite apart, priced as FOG_ALONE's row less this one */
    RD_BENCH_C_FOG_SPRITE,
    RD_BENCH_C_COUNT
};

_Static_assert(RD_BENCH_C_COUNT <= 32, "a command's classes are the bits of a uint32_t");

#define RD_BENCH_BIT(c) (1u << (c))
/* list 0's large draws: the box's area over the target's GS area */
#define RD_BENCH_LARGE_SHARE 0.25

/* the target a texture id is a view of (an RdTarget id), 0 none */
typedef uint32_t (*RdBenchSrcFn)(uint32_t texId, void *user);
/* a list 0 draw's screen box's share of its target's area, < 0 unknown */
typedef double (*RdBenchAreaFn)(const RdFrame *f, const RdCmd *c, const RdStateBlock *st,
                                void *user);

/* Every command of f classified into cls[l][i] (the arrays as long as
   the lists), walking the state from f->startState; src and area NULL:
   the renderer's (the texture records, the culler's box under the draw's
   VU matrix) */
void rd_bench_classify(const RdFrame *f, RdBenchSrcFn src, RdBenchAreaFn area, void *user,
                       uint32_t *const cls[RD_LIST_COUNT]);
/* f's lists made orig's again, then every action of a list in listMask
   (bit l) and every command in a class of classMask made a NOP; the count
   made NOPs */
uint32_t rd_bench_mask(RdFrame *f, RdCmd *const orig[RD_LIST_COUNT],
                       uint32_t *const cls[RD_LIST_COUNT], uint32_t classMask, uint32_t listMask);

/* ------------------------------------------------------------ switches */

/* the structural switches (rd_bench.c: switchSet sets one, rd_bench_switches_restore
   puts every one back, rd_bench_variants lists the frame's).  Another
   package's switch is a value here, a case in each of the two and a row in
   the third: "the glow paste by its specialised entry" when LAMPS4's lands */
enum {
    RD_BENCH_S_NONE = 0,
    RD_BENCH_S_NV_BREAK,   /* the no-volume break mode, the other way */
    RD_BENCH_S_NV_OPEN,    /* the open no-volume mode (SCENE's pass not ended), break off */
    RD_BENCH_S_DATE_ONE,   /* DATE's shared set-up, the other way */
    RD_BENCH_S_OWN_PASS,   /* the shadow volumes in a pass of their own */
    RD_BENCH_S_LAMPS_1X,   /* the lamps' 4-sample pass at 1 sample */
    RD_BENCH_S_LAMPS_FULL, /* the lamps' target at full size, not the GS size */
    RD_BENCH_S_FILTER,     /* the texture filter: trilinear and anisotropic swapped */
    RD_BENCH_S_SCENE,      /* the present from SCENE (no reduction) */
    RD_BENCH_S_NO_CRACK,   /* the crack fill off (a knock-out) */
    RD_BENCH_S_VOLUME_FS,  /* the volumes' stencil-only entry (rd_volume_fs.c), the other way */
    RD_BENCH_S_PASTE_SPEC, /* the glow's paste by its own entry (rd_paste_spec.c), the other way */
    RD_BENCH_S_COMP_SPEC,  /* the shadow composites' own entry (rd_comp_spec.c), the other way */
    RD_BENCH_S_NO_DATE_SETUP, /* DATE's stencil set-ups not drawn (rd_comp_spec.c's force,
                                 rd_replay_tiler.c): each DATE draw tests the bit as it was */
    RD_BENCH_S_NO_BOX,        /* the shadow box off (rd_shadow_box.c's force): the count and
                                 the composites drawn whole, no empty composite skipped */
    RD_BENCH_S_REDUCE_SPEC,   /* the reduction by its own entry at scale 1 (rd_reduce_spec.c),
                                 the other way */
    RD_BENCH_S_CONST_SPEC,    /* the constant fold's alpha alone by its own entry
                                 (rd_const_spec.c), the other way */
    RD_BENCH_S_ALPHA_DROP,    /* the shadow composites' alpha passes not drawn where proven
                                 (rd_alpha_drop.c), the other way */
    RD_BENCH_S_FOG_FILL,      /* the crack fill in the fog's own pass (rd_fog_one.c), the
                                 other way: priced (the picture within its gate) */
    /* the candidates (rd_bench_candidates) */
    RD_BENCH_S_SCOPES,     /* the barrier scopes the other way (rhi_native.h rhi_bench_scopes):
                               narrow to wide only (wide to narrow is the scopes that lost the
                               device on a Mali-G52 and an Adreno 710: never offered) */
    RD_BENCH_S_CLEAR_DUE,  /* AURA_WORK's lazy clear pended at its first touch
                               (rd_pass_cut.c, the tests' ICO_RD_CLEAR_DUE), on */
    RD_BENCH_S_PASSES,     /* the per-pass timing stamps on every replay, the other way
                               ([dev] perf_passes, rd_perf.c rd__set_perf_passes) */
    RD_BENCH_S_CULL,       /* the occlusion test the other way ([dev] cull, rd_vis.c) */
    RD_BENCH_S_SHADOW_PS2, /* the shadow levels at the PS2's sizes (rd_shadowres.c, the
                               tests' ICO_RD_SHADOW_FINE=0) */
    RD_BENCH_S_NATIVE,     /* the native draw the other way (rd_native.h): off where it is on
                               (every command held: the reference path), on where it is off
                               (rd__native_bench_on); timed, its picture held to the native
                               draw's gate against the baseline's (RdBenchVariant.gated) */
    RD_BENCH_S_ONEPASS,    /* the one-pass blend off (rd_onepass.h rd__op_bench_off): every
                               pair in two passes, the reference's and the native draws';
                               exact (its picture must be the baseline's) */
    /* the scene without dual-source blending on a device that has it
       (rd_nodual_bench.h, a form each, in this order; exact, each): the
       two-pass blend alone, with the one-pass blend, with the composites'
       alpha passes not drawn where proven, with the fast pixel build, with
       the three */
    RD_BENCH_S_NO_DUAL,
    RD_BENCH_S_NO_DUAL_ONEPASS,
    RD_BENCH_S_NO_DUAL_ADROP,
    RD_BENCH_S_NO_DUAL_FASTPS,
    RD_BENCH_S_NO_DUAL_ALL,
    /* and the one-pass blend on without the screen draws' and the fog's pairs
       (rd_onepass_screen.h): its row against the one-pass row prices them */
    RD_BENCH_S_NO_DUAL_NARROW,
    /* and the three together without one of this release's no-dual forms
       each (rd_nodual_bench.h NOLEAN, NOAPART, LEANOLD): its row against the
       three-together row prices it */
    RD_BENCH_S_NO_DUAL_NOLEAN,
    RD_BENCH_S_NO_DUAL_NOAPART,
    RD_BENCH_S_NO_DUAL_LEANOLD,
    RD_BENCH_S_RUN_PASSES, /* the two-pass runs each drawn whole, not pass by pass after the
                               run before (rd_drawjoin.h rd__dj_bench_force), exact */
    RD_BENCH_S_SETS_APART, /* the descriptor sets bound one a call, not together
                               (rhi_bind_cache.h rhi_bind_join_force), exact */
    RD_BENCH_S_FAKE,       /* the tests' fake (ICO_RD_BENCH_FAKE=1): marked exact, the
                               first list with actions knocked out at every second
                               application, so the picture check must catch it */
    RD_BENCH_S_WHY_FAKE,   /* the why steps' planted fault (the tests' ICO_RD_WHY_FAKE,
                               rd_why_fake.h): marked exact, on in its run alone */
    /* the lamp scene's rise between two release candidates, each suspect
       undone on a lamps frame (rd_bench_pipes.h; exact, each) */
    RD_BENCH_S_PIPES_FRESH,  /* the frame's pipelines made again without the driver's cache */
    RD_BENCH_S_PIPES_CACHED, /* the frame's pipelines made again through it */
    RD_BENCH_S_PIPES_LAMPS4, /* the lamps' 4-sample pipelines made at first use, without it */
    RD_BENCH_S_ARENA_OLD,    /* the frame's meshes where the old arena placed them, written
                                in place (the arena before its retired spans) */
    RD_BENCH_S_HELD_TWICE,   /* the bytes the live check holds held once more */
#if ICO_DIAG179
    /* issue 179's test build's (rd_bench_run.h rd_bench_one_set) */
    RD_BENCH_S_CUT_CARRY,     /* the clear carry the other way (rd__pass_cut_force) */
    RD_BENCH_S_CUT_SKIP,      /* the clear skip the other way */
    RD_BENCH_S_CUT_LAST,      /* the last store the other way */
    RD_BENCH_S_SCOPES_NARROW, /* the barrier scopes narrow where the device runs wide (the
                                 form that lost a Mali-G52's device: the test build's
                                 breadcrumbs on) */
    RD_BENCH_S_AB_ZERO,       /* the in-play judge's subject at its on arm alone (rd_ab_run.h
                                 rd__ab_bench_force), the zero-area cull */
    RD_BENCH_S_AB_NODISCARD,  /* the discard-free twins' proven classes */
    RD_BENCH_S_AB_FASTPS,     /* the fast pixel build */
    RD_BENCH_S_AB_ND_CAMERA,  /* the twins' camera rule class */
    RD_BENCH_S_AB_ONEPASS,    /* the one-pass blend (the start's form) */
    RD_BENCH_S_COMPACT,       /* the index compaction drawn under the step's filter
                                 (rd_vu_compact.c rd__vu_compact_diag_gate) */
#endif
    RD_BENCH_S_NATIVE_SHARE, /* the native draw's shared vertices of the skinned and
                                later-marked meshes off (rd_native_share.h), exact: each
                                corner its own value, the same pixels */
    RD_BENCH_S_TENT_SKIP,    /* the shadow levels' tent with its empty skip, the other way
                                (rd_shadowres.c, the tests' ICO_RD_SHADOW_FINE_SKIP=1);
                                priced (slower on the PowerVR phone): the switch kept, not
                                among the candidates */
    RD_BENCH_S_TENT_TWO,     /* the shadow levels' tent in two passes (the default) the
                                other way: the one pass (rd_shadowres.c, the tests'
                                ICO_RD_SHADOW_FINE_TENT=1), exact */
    RD_BENCH_S_STEP_HOIST,   /* the shadow levels' first step with its columns once, the
                                other way (rd_shadowres.c, the tests'
                                ICO_RD_SHADOW_FINE_STEP=hoist), exact */
    RD_BENCH_S_CRACK_EARLY,  /* the crack fill's early leave off (rd_crack_fill.c CRACKTAP),
                                exact: every tap of the runs read, the same verdict */
    RD_BENCH_S_CRACK_TAPS,   /* the crack fill at a reach of 0 (no texel a crack: its pass
                                and copy alone), priced */
    RD_BENCH_S_REDUCE_HW,    /* the reduction above 1x by its own entry (rd_reduce_hw.c), the
                                other way, exact */
    RD_BENCH_S_CRACK_GATHER, /* the crack fill's early test by two gathers (rd_crack_fill.c
                                CRACKGATHER), the other way, exact */
    RD_BENCH_S_MBLUR_SPEC,   /* the motion blur by its own entry (rd_mblur_spec.c), the other
                                way, exact */
    RD_BENCH_S_SOFT_HW,      /* the softening's composite by the lean sprite entry
                                (rd_soft_hw.c), the other way, exact */
    RD_BENCH_S_FOG_EARLY,    /* the fog inside SCENE's pass from the depth's early copy
                                (rd_fog_early.c), the other way, exact */
    RD_BENCH_S_TURN_ALL,     /* the present turned whole in one pass (rd_turn_all.c), the
                                other way; priced (its gate, not bytes) */
    RD_BENCH_S_MBLUR_PASS,   /* the motion blur by the constant blend in SCENE's open pass
                                (rd_mblur_pass.c), the other way; priced (its gate, not bytes) */
    RD_BENCH_S_AURA_MOVE,    /* the aura's small passes at the shadow break, its paste in
                                SCENE's open pass (rd_aura_move.c), the other way; priced */
    RD_BENCH_S_SOFT_FOLD,    /* the softening applied in the reduction (rd_soft_fold.c), the
                                other way; priced (within its gate, not the same bytes) */
    RD_BENCH_S_MBLUR_LOCAL,  /* the motion blur on the local read by its own entry
                                (rd_mblur_local.c), the other way, exact */
    RD_BENCH_S_SHADOW_UNCAP, /* the shadow levels at the scene's scale above the cap of 3
                                (rd_shadowres.c rd__shadow_fine_uncap_force), where the frame's
                                count was above it; priced (the picture changes), never a
                                default */
    RD_BENCH_S_VTX_POS,      /* the native draw's position-only stream and its grids' shared
                                vertices off (rd_vtx_pos.h), exact: the whole vertex read and
                                each corner its own value, the same pixels */
    RD_BENCH_S_WALK_KEEP,    /* the VU passes' DrawCBs filled every time, not kept by their
                                inputs (rd_walk_keep.h rd__walk_keep_bench_force), exact */
    /* the motion blur's and the softening's cost split (rd_post_cost.h), each a mode of
       rd__post_cost_force in this order (RD_PC_MB_NO_DRAW on): COPY and
       LOAD exact, the others priced (the picture changes) */
    RD_BENCH_S_PC_MB_NO_DRAW,    /* its swap taken, its draw not drawn */
    RD_BENCH_S_PC_MB_OFF,        /* no swap, no draw */
    RD_BENCH_S_PC_MB_NEAREST,    /* DISPLAY read at the nearest texel */
    RD_BENCH_S_PC_MB_NO_DISPLAY, /* untextured at its blend: DISPLAY not read */
    RD_BENCH_S_PC_MB_NO_SCENE,   /* no blend: no swap, SCENE's old colour not read */
    RD_BENCH_S_PC_MB_COPY,       /* a copy of SCENE into its snapshot, not the swap */
    RD_BENCH_S_PC_MB_LOAD,       /* the pass after the swap loaded */
    RD_BENCH_S_PC_SOFT_ONE_TAP,  /* the softening's read of SCENE into AA0 by one tap */
    /* the aura's move's and list 11's cost split (rd_aura_cost.h), each a mode of
       rd__aura_cost_force in this order (RD_AC_SPLIT on), all but the last with the move
       forced on (rd__aura_move_force); priced, each */
    RD_BENCH_S_AC_SPLIT,      /* the moved paste split by rows as its break's is */
    RD_BENCH_S_AC_GS_TAPS,    /* the moved paste by the GS's own taps, not the above-1x kernel */
    RD_BENCH_S_AC_UNBLENDED,  /* the moved paste with the blend off */
    RD_BENCH_S_AC_NO_SMALL,   /* the move without its small passes (the paste alone) */
    RD_BENCH_S_AC_NO_PASTE,   /* the move without its paste (the small passes alone) */
    RD_BENCH_S_AC_OPEN,       /* FEED128 readable after the small passes: the paste in the pass */
    RD_BENCH_S_AC_NO_LOAD,    /* SCENE begun again after the small passes without its loads */
    RD_BENCH_S_AC_L11_JOIN,   /* list 11's draws joining the open pass without SCENE's depth */
    RD_BENCH_S_AC_SNAP_PASTE, /* the small passes moved, the paste by its snapshot (exact) */
    RD_BENCH_S_AC_UNTEXTURED, /* the moved paste reading no texture */
    RD_BENCH_S_AC_DUMMY_TEX,  /* the moved paste reading a 1 x 1 texture */
    RD_BENCH_S_AC_NO_DEPTH,   /* the moved paste without a depth */
    RD_BENCH_S_AC_NEAREST,    /* the moved paste at the nearest texel (one load) */
    RD_BENCH_S_AC_NOLOAD,     /* the moved paste by fx_frame_noload_ps (no texture read) */
    RD_BENCH_S_AC_LEAN,       /* the moved paste by fx_aura_lerp_ps (exact against the move) */
    /* the cost split's rows (rd_cost_split.h): row k of the frame's plan
       (rd__cost_split_plan) is RD_BENCH_S_CS0 + k; priced, each */
    RD_BENCH_S_CS0,
    RD_BENCH_S_CS_LAST = RD_BENCH_S_CS0 + 31,
    RD_BENCH_S_AA0_PAIRS,     /* the softening's SCENE into AA0 by bilinear pairs (rd_aa0_pairs.c),
                             the other way; priced (within its gate, not the same bytes) */
    RD_BENCH_S_FLAT_HW,       /* untextured screen draws (the pause menu's dim) by their own entry
                             (rd_flat_hw.c), the other way, exact */
    RD_BENCH_S_FLAT_EXT,      /* the flat entry's depth-writing and part-mask forms (the letterbox's
                                bars, an As 0 sprite: rd_flat_hw.c) by sprite_ps; exact */
    RD_BENCH_S_MASK_SPEC,     /* the glow's mask by its own entry (rd_mask_spec.c), the other
                             way, exact */
    RD_BENCH_S_A1X_HW,        /* screen draws above 1x (the softening's SCENE into AA0) by their
                             own entry (rd_a1x_hw.c), the other way, exact */
    RD_BENCH_S_FX_PLAIN,      /* blur sprites without a blend (the glow's WORK2 into WORK0) by
                             their own entry (rd_fx_plain.c), the other way, exact */
    RD_BENCH_S_GLOW_FOLD,     /* the glow's mask computed in its reduction (rd_glow_fold.c
                             rd__glow_fold_force), the other way; the same bytes on DISPLAY */
    RD_BENCH_S_MB_FORMS_OFF,  /* the motion blur by fx_mblur_ps, every form of
                                fx_mblur_forms_ps off (rd_mblur_forms.c), exact */
    RD_BENCH_S_MB_TWO,        /* its DISPLAY read by two hardware taps, the other way
                                (rd_mblur_forms.c RD_MBF_TWO), held to the same bytes */
    RD_BENCH_S_MB_ONE,        /* its DISPLAY read by one hardware tap (RD_MBF_ONE); priced
                                (within its gate, not the same bytes) */
    RD_BENCH_S_AA0_QUADS,     /* the softening's SCENE into AA0 by bilinear quads
                                (rd_aa0_quads.c), the other way; priced (within its gate) */
    RD_BENCH_S_ZFIRST,        /* the alpha-test splits by depth first (rd_zfirst.c), the
                                other way; exact */
    RD_BENCH_S_ALPHA_PLAN,    /* the alpha plan off (rd_zfirst.c rd__zf_bench_alpha_plan:
                                no draw proven one pass by its As range); priced (the native
                                draw's forms read the same range) */
    RD_BENCH_S_LAMPS_AREA,    /* the lamps' pass on WORK2 over its area (rd_lamps.c
                                rd__lamps_area_force), the other way, behind AREA's
                                self-test; exact */
    RD_BENCH_S_FX_BLEND,      /* blended blur sprites with their destination read (the aura's
                                paste drawn whole) by their own entry (rd_fx_blend.c), the other
                                way, exact */
    RD_BENCH_S_MB_GATHER,     /* the motion blur's DISPLAY by three gathers (rd_mblur_forms.c
                                RD_MBF_GATHER), the other way; exact */
    RD_BENCH_S_VU_LEAN,       /* list 0's no-planes passes by vu_np_ps, not the lean entries
                                (rd_vu_lean.c rd__vl_force 0), exact */
    RD_BENCH_S_VU_LEAN_ND,    /* the lean entries without the discard-free one (rd__vl_force 2:
                                its passes by vu_np_lean_ps, late depth), exact */
    RD_BENCH_S_F2B_NEAR,      /* list 0's opaque runs nearest first (rd_f2b.c rd__f2b_force 1),
                                or in the game's order where that is on; exact */
    RD_BENCH_S_F2B_FAR,       /* list 0's opaque runs farthest first (rd__f2b_force 2), the
                                order's other end; exact */
    RD_BENCH_S_FOG_NO_DRAW,   /* the fog's table sprite's draw left out, its pass, table copy and
                                crack fill kept (rd_cost_rows.h); priced */
    RD_BENCH_S_FOG_ONE_PIXEL, /* the fog's table sprite under a one-pixel scissor; priced */
    RD_BENCH_S_DATE_SKIP,     /* the DATE snapshot's pass not drawn, SCENE's pass left open
                                (rd_cost_rows.h); the snapshots it left out counted
                                (RdPerfRecord rowReplaced); priced */
    RD_BENCH_S_CRACK_SWAP,    /* the crack fill's snapshot by a copy of SCENE and its pass
                                loaded, not the swap (rd_crack_fill.c rd__crack_swap_force),
                                the other way, exact */
    RD_BENCH_S_AA0_FIXED,     /* the softening's SCENE into AA0 by the box's taps at fixed
                                offsets (rd_aa0_fixed.c), the other way, exact; with it on, the
                                pairs', quads' rows draw their loops with it off */
    /* the softening's SCENE into AA0 by one form's own entry for every draw
       it can take (rd_a1x_form.c rd__a1x_form_force), priced, each */
    RD_BENCH_S_A1XF_LOADS,   /* sprite_a1x_loads_ps */
    RD_BENCH_S_A1XF_PAIRS,   /* sprite_a1x_pairs_ps */
    RD_BENCH_S_A1XF_QUADS,   /* sprite_a1x_quads_ps */
    RD_BENCH_S_A1XF_FIXED,   /* the fixed taps at the draw's own steps */
    RD_BENCH_S_A1XF_GENERAL, /* sprite_a1x_ps, every form a run-time arm */
    RD_BENCH_S_FX_BOX,       /* the glow's WORK2 into WORK0 at fixed taps (rd_fx_box.c), the other
                                way: fx_plain_ps whole; exact */
    /* the straight-line entries over their inside (rd_fx_straight.c
       rd__fx_straight_force), each the other way; exact */
    RD_BENCH_S_FXS_AURA,       /* the aura's paste drawn whole: fx_straight_aura_ps */
    RD_BENCH_S_FXS_MBLUR,      /* the motion blur: fx_straight_mblur_ps */
    RD_BENCH_S_CRACK_STRAIGHT, /* the crack fill's inside by crack_straight_22_ps and
                                  crack_straight_32_ps (rd_crack_straight.c), the other way;
                                  exact */
    RD_BENCH_S_FOG_STRAIGHT,   /* the fog's one case by fog_straight_ps (rd_fog_straight.c), the
                                other way; exact */
    /* the screen sprites', the fold's and the present's straight-line
       entries (rd_sprite_straight.c rd__sstr_force), a group each, the other
       way; exact.  RD_BENCH_S_SSTR0 + group (RD_SSTR_G_*) */
    RD_BENCH_S_SSTR0,
    RD_BENCH_S_SSTR_LAST = RD_BENCH_S_SSTR0 + 6,
    /* the reduction's sprite, its run flushed by its own command, by the
       straight-line entry of its case through its own run
       (rd_sprite_straight.c rd__sstr_own_force), the other way; exact; the
       draws it changes counted (RdPerfRecord rowReplaced) */
    RD_BENCH_S_SSTR_OWN,
    /* the reduction's draw at one SCENE texel a pixel by its float bodies
       (rd_reduce_float.c rd__reduce_float_force), the other way; exact; the
       draws it changes counted (RdPerfRecord rowReplaced) */
    RD_BENCH_S_REDUCE_FLOAT,
    /* the paused scene's copy of SCENE at list 11 taken while the scene
       moves under the menu (rd_hold.c rd__hold_moving_force), the other
       way; exact (the copy is read by held pictures alone) */
    RD_BENCH_S_HOLD_MOVING,
    /* the glow's paste, its mask and the constant fold by straight-line
       entries over their inside (rd_glow_straight.c rd__glow_straight_force),
       each the other way; exact */
    RD_BENCH_S_GLS_PASTE, /* fx_paste_straight_ps */
    RD_BENCH_S_GLS_MASK,  /* fx_mask_straight_ps */
    RD_BENCH_S_GLS_CONST, /* fx_const_straight_ps */
    /* the softening's SCENE into AA0 in two steps, rows then column
       (rd_aa0_rows.c rd__aa0_rows_force), the other way; exact */
    RD_BENCH_S_AA0_ROWS,
    /* the aura's SCENE into ROWBOX at fixed taps (rd_aura_rows.c
       rd__aura_rows_force), the other way; exact */
    RD_BENCH_S_AURA_ROWS,
    /* the premultiplied VU passes by vu_np_ps, not their lean entries
       (rd_vu_pm.c rd__vpm_force); exact */
    RD_BENCH_S_VU_PM,
    /* the premultiplied VU passes with FBA (the boat scene's sea) by vu_np_ps, not their
       lean entries (rd_vu_pm.c rd__vpm_force_fba); exact */
    RD_BENCH_S_VU_PM_FBA,
    /* the floor's rows (rd_floor.h): row k of the frame's plan (rd__floor_plan)
       is RD_BENCH_S_FL0 + k */
    RD_BENCH_S_FL0,
    RD_BENCH_S_FL_LAST = RD_BENCH_S_FL0 + 31,
    /* the adreno rows (rd_adreno_rows.h): row k (RD_ADR_*) is RD_BENCH_S_ADR0 + k */
    RD_BENCH_S_ADR0,
    RD_BENCH_S_ADR_LAST = RD_BENCH_S_ADR0 + 26,
    /* the pause menu's textured screen draws by their own entries
       (rd_menu_lean.c rd__mlean_force), the other way; exact */
    RD_BENCH_S_MENU_LEAN,
    /* the shadow count's box from the volumes' triangles clipped to the
       picture (rd_shadow_box.c rd__shadow_box_clip_force), the other way:
       their vertices' extent; exact */
    RD_BENCH_S_SB_CLIP,
    /* the shadow count by a fixed window of stencil gathers (rd_count_straight.c
       rd__count_straight_force), the other way; exact */
    RD_BENCH_S_COUNT_STRAIGHT,
    /* the glow's WORK2 into WORK0 in two passes (rd_glow_box.c rd__glow_box_force), the other
       way; exact */
    RD_BENCH_S_GLOW_BOX,
    /* the depth copies with their stencil or without (rd_depth_alone.c
       rd__depth_alone_force), the other way; exact */
    RD_BENCH_S_DEPTH_ALONE,
    /* the glow's paste's and the motion blur's insides by their lean entries
       (rd_post_lean.c rd__post_lean_force), each the other way: their
       straight-line entries; exact */
    RD_BENCH_S_PL_PASTE, /* fx_paste_lean_ps */
    RD_BENCH_S_PL_MBLUR, /* fx_mblur_lean_ps */
    /* the motion blur's inside by its table's entry (rd_mblur_axis.c
       rd__mblur_axis_force), the other way: the entry it stands in for; exact */
    RD_BENCH_S_MBLUR_AXIS,
    /* the last step's dead Z writes and SCENE's depth kept (rd_tail_depth.c
       rd__tail_depth_force 0), and its passes with the depth attached, the
       writes still off (force 1); exact */
    RD_BENCH_S_TAIL_DEPTH,
    RD_BENCH_S_TAIL_DEPTH_ATTACHED,
    /* list 11 in a pass of its own while SCENE's depth is read after the
       step (rd_tail_depth.c rd__tail_depth_l11_force), the other way; exact */
    RD_BENCH_S_L11_PASS,
    /* the premultiplied VU passes with a discard by their premultiplied
       entries, not the early twins (rd_vu_early.c rd__vez_force 0): the
       depth test after the pixel; exact */
    RD_BENCH_S_VU_EARLY,
    /* the glow's rows pass over the lamps' rows alone (rd_glow_band.c
       rd__glow_band_force), the other way: over every row of WORK2; exact */
    RD_BENCH_S_GLOW_BAND,
    /* the shadow composites on DATE's snapshot path drawn whole, not over
       the live tiles' stencil bit (rd_snap_tile.c rd__snap_tile_force 0);
       exact */
    RD_BENCH_S_SNAP_TILE,
    /* the aura's AURA_WORK into WORK0 at fixed taps (rd_aura_alpha.c
       rd__aura_alpha_force), the other way: by fx_frame_ps; exact */
    RD_BENCH_S_AURA_ALPHA,
    /* lists 4-6's additive and subtractive VU commands drawn whole, not
       their zero work left out (rd_zero_cut.c rd__zc_force 0); exact */
    RD_BENCH_S_ZERO_CUT,
    /* the shadow count and composites over the volumes' box, not their
       rectangles (rd_shadow_rects.c rd__shadow_rects_force 0); exact */
    RD_BENCH_S_SHADOW_RECTS,
    /* the DATE snapshot's pass over the whole target, loaded, or over the
       texels it takes alone (rd_date_area.c rd__date_area_force), the other
       way; exact */
    RD_BENCH_S_DATE_AREA,
    /* lists 4-6's sheets at full size, or reduced (rd_sheet_half.c
       rd__sheet_half_force), the other way; priced (the picture changes) */
    RD_BENCH_S_SHEET_HALF,
    /* the fog reading SCENE's depth in its read-only pass, or from a copy
       (rd_fog_ro.c rd__fog_ro_force), the other way; exact */
    RD_BENCH_S_FOG_RO,
    /* the fog's depth read in place by the narrowed tests (the DATE draws'
       stencil where the profile's DATE path writes it, list 5's Z write as
       drawn: rd_fog_ro.c rd__fog_ro_wide_force 0) and by today's wider ones
       (1); each counts the fogs whose verdict the two differ on, read in
       place or copied (RdPerfRecord rowReplaced); exact */
    RD_BENCH_S_FOG_RO_NARROW,
    RD_BENCH_S_FOG_RO_WIDE,
    /* the shadow volumes' closed groups under the depth bounds, or drawn
       whole (rd_volume_bounds.c rd__volume_bounds_force), the other way;
       exact */
    RD_BENCH_S_VOLUME_BOUNDS,
    /* the shadow volumes' shared side quads left out, or drawn
       (rd_volume_pairs.c rd__volume_pairs_force), the other way; priced
       (within its self-test's bound, not exact) */
    RD_BENCH_S_VOLUME_PAIRS,
    /* the glow's clean-up skipped in a lamps picture (rd_glow_cleanup.c
       rd__glow_cleanup_force) forced on and off; each counts the sprites
       it turned (RdPerfRecord rowReplaced); exact (the effects family) */
    RD_BENCH_S_GLOW_CLEANUP_ON,
    RD_BENCH_S_GLOW_CLEANUP_OFF,
    /* lists 4-6's additive sheets within 2 levels left out (rd_sheet_add.c
       rd__sadd_force) forced on past its self-test and forced off (every
       candidate drawn); each counts the draws it left out or drew
       (RdPerfRecord rowReplaced); priced (within 2 levels, not exact; the
       scene family) */
    RD_BENCH_S_SHEET_ADD_ON,
    RD_BENCH_S_SHEET_ADD_OFF,
    /* SHEETFOLD3: the run of stacked additive sheets folded into one draw
       (rd_sheet_fold_draw.c rd__sfd_force) forced on past its self-test and
       forced off (the run drawn as today); each counts the run's members it
       folded or drew (RdPerfRecord rowReplaced); priced (within 2 levels by
       measure, not exact; the scene family) */
    RD_BENCH_S_SHEET_FOLD_ON,
    RD_BENCH_S_SHEET_FOLD_OFF,
    /* FOLDSTATIC: the fold's other forms, priced against the ON row (the
       split form: rd_sheet_fold_draw.h RD_SFD_FORM_*), each isolating one
       construct: LOOP the lean form (a loop over the layers, the indices
       the loop's, branches); SPLIT8 the split with every slot evaluated
       (its uniform branch apart); S19 19 layers straight, every test a
       weight (the loop and the branches apart); S19_BRANCH the 19 unrolled
       with the lean form's branches (the indexing apart from the branches);
       S19_BOX each outline its box (the outline's cost); S19_BOX_TILE the
       tile mask as a weight; S19_BOX_LEVEL the taps SampleLevel; SPLIT32
       the split at 32 rectangles (the regions' count apart); each
       counts the members folded (rowReplaced) */
    RD_BENCH_S_SHEET_FOLD_LOOP,
    RD_BENCH_S_SHEET_FOLD_SPLIT8,
    RD_BENCH_S_SHEET_FOLD_S19,
    RD_BENCH_S_SHEET_FOLD_S19_BRANCH,
    RD_BENCH_S_SHEET_FOLD_S19_BOX,
    RD_BENCH_S_SHEET_FOLD_S19_BOX_TILE,
    RD_BENCH_S_SHEET_FOLD_S19_BOX_LEVEL,
    RD_BENCH_S_SHEET_FOLD_SPLIT32,
    /* lists 4-6's draws, and apart their triangles, that SCENE's depth hides
       wholly left out (rd_zhide.h: decided once for the frame on the CPU,
       the triangles marked hidden in their meshes); each counts the
       draws or triangles it left out (RdPerfRecord rowReplaced); exact (the
       scene family) */
    RD_BENCH_S_ZHIDE_DRAWS,
    RD_BENCH_S_ZHIDE_TRIS,
    /* list 0's occlusion test (rd_vis.c, frustum + Hi-Z) forced on, as a
       tile-based GPU's profile leaves it off, and forced off (the frustum
       skip alone); the on row counts the list 0 draws it left out, the off
       row the draws the test leaves out on the frame (worked out once at
       the row's apply), drawn (RdPerfRecord rowReplaced); exact (the scene
       family) */
    RD_BENCH_S_HIZ0_ON,
    RD_BENCH_S_HIZ0_OFF,
    /* the reduction rows (rd_reduce_rows.h): the reduction's draw by another
       body, row k (RD_RDR_*) is RD_BENCH_S_RDR0 + k; the effects family */
    RD_BENCH_S_RDR0,
    RD_BENCH_S_RDR_LAST = RD_BENCH_S_RDR0 + 7,
    /* CLEARDUE's block: AURA_WORK's lazy clear pended at its first touch
       forced on (rd_pass_cut.c rd__clear_due_bench_force 1) and off (0:
       drawn at the replay's start), where its start-up self-test passed;
       each counts the clears it moved (RdPerfRecord rowReplaced: pended on,
       drawn at the start off); exact (the self-test proves the bytes) */
    RD_BENCH_S_CLEAR_DUE_ON,
    RD_BENCH_S_CLEAR_DUE_OFF,
    /* LETTERBOX's block: list 11's dead last sprites (the dim at As 0 the
       brightness writes again) left out where the fades fold is refused,
       then drawn (rd_fold_dead.c rd__fold_dead_bench); each counts the
       sprites it left out or kept (RdPerfRecord rowReplaced); exact (the
       effects family) */
    RD_BENCH_S_FOLD_DEAD_ON,
    RD_BENCH_S_FOLD_DEAD_OFF,
    /* SHEETPRICE's block: the price of folding a run of stacked additive
       sheets into one draw (rd_sheet_price.h): row k (RD_SP_*) is
       RD_BENCH_S_SP0 + k; each counts the run's members it replaced or
       changed (RdPerfRecord rowReplaced); priced (the adreno family) */
    RD_BENCH_S_SP0,
    RD_BENCH_S_SP_LAST = RD_BENCH_S_SP0 + 2,
    /* GLOWROWS's block: the glow's paste onto SCENE over the rows its glow
       can reach in a lamps picture (rd_glow_rows.c rd__glow_rows_force)
       forced on and off; each counts the pastes it turned (RdPerfRecord
       rowReplaced); exact (the glow family) */
    RD_BENCH_S_GLOW_ROWS_ON,
    RD_BENCH_S_GLOW_ROWS_OFF,
    /* PASSBREAK's block: SCENE's read-only pass after the shadow break
       leaves its stencil untouched (rd_ro_stencil.c rd__ro_stencil_force)
       forced on and off; each counts the passes it turned (RdPerfRecord
       rowReplaced); exact (the shadows family) */
    RD_BENCH_S_RO_STENCIL_ON,
    RD_BENCH_S_RO_STENCIL_OFF,
    /* LIST0PRICE's block: list 0's fragment work priced by the lean passes'
       price entries (rd_l0_price.h): row k (RD_L0P_*) is RD_BENCH_S_L0P0 + k;
       each counts the passes it turned (RdPerfRecord rowReplaced); priced
       (the scene family) */
    RD_BENCH_S_L0P0,
    RD_BENCH_S_L0P_LAST = RD_BENCH_S_L0P0 + 3,
    /* TRYREV's block: the experiment rows (rd_try_rows.h): row k (RD_TR_*)
       is RD_BENCH_S_TR0 + k; each counts what it changed (RdPerfRecord
       rowReplaced); priced, most change the picture (the adreno family
       alone: run where ROWS names them, ROWS=try) */
    RD_BENCH_S_TR0,
    RD_BENCH_S_TR_LAST = RD_BENCH_S_TR0 + 15,
    /* PREPASS's block: the VU pre-pass priced (rd_vu_pp_rows.h): row k
       (RD_PPR_*: off, on, twice, compute, stores, skin) is RD_BENCH_S_PP0 + k;
       each counts what it turned (RdPerfRecord rowReplaced: the VU commands
       drawn the old way, the entries recorded, recorded again or recorded
       the other way, the skinned commands given to the native draw); exact,
       the picture the same, but the skin row priced (the scene family;
       ROWS=VU_pre-pass) */
    RD_BENCH_S_PP0,
    RD_BENCH_S_PP_LAST = RD_BENCH_S_PP0 + 5,
    /* VTXPRICE's block: the vertex, binning and draw side of SCENE's two big
       passes priced (rd_vtx_price.h): row k (RD_VTXP_*) is RD_BENCH_S_VTXP0 +
       k; each counts the GPU draws it changed (RdPerfRecord rowReplaced);
       TWICE and SPLIT exact, the others priced (the scene family) */
    RD_BENCH_S_VTXP0,
    RD_BENCH_S_VTXP_LAST = RD_BENCH_S_VTXP0 + 8,
    RD_BENCH_S_COUNT
};

/* ------------------------------------------------------------ the frame */

typedef struct RdBenchFrame {
    RdFrame f;
    RdCmd *orig[RD_LIST_COUNT];
    uint32_t *cls[RD_LIST_COUNT];
    uint32_t classCount[RD_BENCH_C_COUNT];
    uint32_t listActions[RD_LIST_COUNT];
    uint32_t commands;
    uint32_t statueDraws, guardDraws; /* draws of the hall's statue and guards (the names) */
    size_t bytes;                     /* the dump's */
    bool owned; /* loaded here: its textures and meshes destroyed at the free */
    /* a pinned row's actions passed over at the walk (rd_bench_skip.h), a
       byte a command of each list */
    uint8_t *skip[RD_LIST_COUNT];
} RdBenchFrame;

/* kept bytes (a dump of rd_dump_retained_frame_mem) written to path, loaded
   (rd__load_frame), the file removed, the commands copied and classified;
   false with nothing made */
bool rd_bench_frame_load(RdBenchFrame *b, const void *bytes, size_t len, const char *path);
/* rd_replay_tool's loaded frame used as it is (shallow: its lists are the
   tool's, restored at the free; nothing destroyed) */
bool rd_bench_frame_adopt(RdBenchFrame *b, const RdFrame *f);
/* the GPU idle, the frame's lists restored, what the load made destroyed
   (and what the lamp frames' undoings made for it: their pipelines, their
   places, their held bytes) */
void rd_bench_frame_free(RdBenchFrame *b);

/* The lamp frames' undoings (RD_BENCH_S_PIPES_*, ARENA_OLD, HELD_TWICE):
 * what each did on the frame so far (bench_plan.h IcoBenchUndo, kind NONE
 * for any other switch), read after the frame's run (rd_bench_run.h
 * rd_bench_held_bytes sets HELD_TWICE's bytes) */
void rd_bench_undo_of(int sw, IcoBenchUndo *out);

/* a variant */
typedef struct RdBenchVariant {
    /* the whole name, the row's identity (bench_plan.h ICO_BENCH_NAME_MAX) */
    char name[ICO_BENCH_NAME_MAX];
    uint32_t classes; /* RD_BENCH_BIT mask: knocked out */
    uint32_t lists;   /* bit l: list l's actions knocked out */
    int sw;           /* RD_BENCH_S_*, NONE */
    uint8_t knock;    /* a part knocked out (ranked) */
    uint8_t sum;      /* 1 a list, 2 a part of the parts' sum (bench_plan.h) */
    uint8_t exact;    /* a candidate whose picture must be the baseline's (the check) */
    uint8_t priced;   /* a candidate that changes the picture: timed only */
    uint8_t gated;    /* priced, and its picture held to the native draw's gate (rd_native.h
                         rd_native_gate) against the baseline's after the picture check */
    /* set by rd_bench_variants_of (rd_bench_variant_marks): */
    uint8_t pin;      /* its knock-out passed over at the walk, every plan the baseline's
                        (rd_bench_skip.h): a list whole, list 0's and list 3's classes */
    uint8_t removes;  /* it leaves work out (its name says "not drawn", "off", "without",
                        "left out"): its passes, draws and loaded bytes must not rise */
    uint8_t fam;      /* its families (../platform/bench_rows.h ICO_BENCH_FAM_*), the
                        host's choice of rows */
    uint8_t floor;    /* a floor row's place in the account (bench_plan.h ICO_BENCH_FLOOR_*),
                        0 none (rd_floor.h) */
    uint8_t replaces; /* it replaces draws by its own body (the reduction rows): the draws
                         it replaced counted (RdPerfRecord rowReplaced), none flagged */
} RdBenchVariant;

/* a knock-out of these classes and lists is pinned (RdBenchVariant.pin):
   every class in classes is a part of the picture without a plan of its own
   (list 0's, list 3's), or a list is knocked out; an effect's knock-out
   (the fog, the glow, the aura, the motion blur, the softening, the
   reduction) is not: its plan is its own work */
bool rd_bench_pins(uint32_t classes, uint32_t lists);
/* the pinned form of a knock-out already made in f (its NOPs against
   orig): every action made a NOP put back and marked in skip[l][i]
   (lists as long as f's, cleared first); the count marked */
uint32_t rd_bench_pin_skips(RdFrame *f, RdCmd *const orig[RD_LIST_COUNT],
                            uint8_t *const skip[RD_LIST_COUNT]);
/* v's pin, removes and fam from its classes, lists, switch and name */
void rd_bench_variant_marks(RdBenchVariant *v);

/* the sets (rd_bench_variants_of): RD_BENCH_SET_* (rd_bench_run.h) */

/* The variants this frame can run, the baseline first (a class with no
   command, a list with no action and a switch that cannot change here are
   left out); the count */
int rd_bench_variants(const RdBenchFrame *b, RdBenchVariant *out, int max);
/* the host's rows while rd_bench_variants_of lists the variants: named(name) false for a row
   they do not name, which is then not listed, so the cap counts the named rows; NULL lists every
   row (rd_bench_run.c sets it around each listing where the rows name words alone) */
void rd_bench_variants_rows(int (*named)(const char *name));
/* The candidates this frame can run, the baseline first: the barrier scopes
   wide (where the device runs narrow), AURA_WORK's clear pended at its first
   touch (where the clear skip runs and the frame has the aura), the per-pass
   stamps the other way, the occlusion test the other way, the two-pass
   runs each drawn whole (where they are drawn pass by pass, rd_drawjoin.h),
   the descriptor sets bound one a call (Vulkan, where they are bound
   together), the one-pass blend off (where it is on and not in a check)
   (exact, each); the native draw the other way (held to its gate);
   the shadow levels' tent in one pass and their first step with its
   columns once (where the frame has levels and the cuts are on; exact,
   each);
   the shadow levels at the PS2's sizes (where the frame has levels), the
   crack fill off (where it has the fog), the present from SCENE (where it
   has the reduction and it is off) (priced, each); and the tests' fake
   (ICO_RD_BENCH_FAKE=1).  The count */
int rd_bench_candidates(const RdBenchFrame *b, RdBenchVariant *out, int max);
/* what the last rd_bench_variants_of left out (rows a frame offers that
   no variant holds): the count; *variants the ones past its max, *rows
   the cost split's rows its plan left out (rd__cost_split_dropped), each
   their names with why ("" none) */
int rd_bench_dropped(const char **variants, const char **rows);
/* set's variants (RD_BENCH_SET_*) */
int rd_bench_variants_of(const RdBenchFrame *b, int set, RdBenchVariant *out, int max);
#if ICO_DIAG179
/* whether bench switch sw (RD_BENCH_S_*) can change frame b on this
   device (issue 179's test build: RD_BENCH_SET_ONE then holds the
   baseline alone; rd_bench_run.h rd_bench_one_set) */
bool rd_bench_one_applies(const RdBenchFrame *b, int sw);
#endif
/* the variant's commands and switches in force (every switch of the
   variant before restored first); the count of commands made NOPs */
uint32_t rd_bench_apply(RdBenchFrame *b, const RdBenchVariant *v);
/* every switch back to what it was before the bench */
void rd_bench_switches_restore(void);
/* one more switch (RD_BENCH_S_*) set over the variant rd_bench_apply set
   (the picture check's conditions: a factor changed beside the variant),
   put back with the others by rd_bench_switches_restore; the threads idle */
void rd_bench_switch_add(int sw);
/* one replay of the frame with its present, posted as play posts one
   (rd__replay_frame_async); false when it could not be posted or the
   device is gone */
bool rd_bench_post(RdBenchFrame *b);
/* the render and submit threads idle (their last picture recorded and
   handed over); before the bench changes the frame's commands */
void rd_bench_settle(void);

/* ---------------------------------------- the switches' own (their files) */
/* rd_no_volume.c: the environment words ICO_RD_NO_VOLUME (open) and
   ICO_RD_NO_VOLUME_BREAK (brk) as if set (0 or 1), -1 each the
   environment's again; the mode in force: 1 break, 2 open, 0 neither */
void rd__no_volume_bench_force(int open, int brk);
int rd__no_volume_bench_mode(void);
/* rd_crack_fill.c: the fill's switch as it stands, and back to it */
uint32_t rd__crack_fill_bench_save(void);
void rd__crack_fill_bench_restore(uint32_t saved);
/* rd_crack_fill.c: the general fill shader's early leave off (1) or as the
 * environment has it (0), whether it is on; every fill drawn at a reach of 0
 * (1: each texel its own snapshot texel, the fill's pass and copy alone) or
 * at its own (0) */
void rd__crack_bench_early_off(int off);
bool rd__crack_bench_early_on(void);
void rd__crack_bench_no_taps(int on);
/* rd_crack_fill.c CRACKGATHER: the bench's variant (0 off, 1 on, -1 the
 * environment's and the default), in force, its self-test (0 not run, 1
 * passed, 2 failed); the early leave's own self-test */
void rd__crack_bench_gather(int v);
bool rd__crack_gather_on(void);
int rd__crack_gather_test(void);
int rd__crack_early_test(void);
uint64_t rd__crack_gather_draws(void);
/* rd_crack_fill.c FILLSWAP (also in rd_replay.h): the bench's variant (0
 * the copy, 1 the swap, -1 the environment's), in force, its self-test */
void rd__crack_swap_force(int on);
bool rd__crack_swap_on(void);
int rd__crack_swap_test(void);
/* rd_shadow_box.c: the box as if ICO_RD_SHADOW_BOX were 0 (1), the
 * environment's again (-1) */
void rd__shadow_box_bench_force(int off);
/* rd_comp_spec.c: DATE's stencil set-ups left out (1) or drawn (0); read by
 * rd_replay_tiler.c rd__replay_date_take (the bench's alone) */
void rd__date_setup_bench_skip(int skip);
bool rd__date_setup_bench_skipped(void);
/* rd_pass_cut.c: AURA_WORK's lazy clear pended at its first touch (1), not
 * (0), ICO_RD_CLEAR_DUE's again (-1) */
void rd__clear_due_bench_force(int on);
/* rd_shadowres.c: the shadow levels at the PS2's sizes (1), the rule's
 * again (-1) */
void rd__shadow_fine_bench_force(int off);
/* rd_shadowres.c: the levels' tent with the empty skip (skip 1) or without
 * it (0), in two passes (two 1) or in one (0); -1 each the environment's
 * again */
void rd__shadow_fine_tent_bench_force(int skip, int two);
/* rd_shadowres.c: the first step with its columns once (1) or at every row
 * (0); -1 the environment's again */
void rd__shadow_fine_step_bench_force(int on);

/* ------------------------------------------------- the held targets' read */
/* The held target frame f reads before any of its commands writes it, 0
 * none: FEED_HELD, DISPLAY_HELD, WORK3_HELD or the display layer's PRE_HELD,
 * which only a tick's first present writes (rd_interp.c feedback: FEED128
 * and DISPLAY as that present found them; rd_glow_hold.c: its glow) and the
 * later presents of the tick copy back at their head.  Such a frame (a
 * picture between ticks after its tick's first) draws from bytes its dump
 * does not carry (rd_dump.c: no target's contents), and a quiet redraw of it
 * reads whatever the held target holds then, the same at every redraw (none
 * of the frame's commands writes it), so the live check cannot compare it
 * (rd_bench_live.h).  *list and *cmd (each may be NULL) the reading
 * command's place, -1 and 0 with none.  Pure: the frame's commands and the
 * targets' fixed ids (PRE_HELD's id 0 while the layer's slot is not made). */
uint32_t rd_bench_held_read(const RdFrame *f, int *list, uint32_t *cmd);

/* ------------------------------------------- the hall's models (the picks) */
/* The model names the hall cutscenes' fault was seen on (the PowerVR phone,
 * stages 43 and 45: the statue sekizo01, the guards sinkan_a_model,
 * sinkanb_model, sinkanc_model), matched by these prefixes of the mesh's name
 * (RdMeshRec.name, the game's packet name) */
#define RD_BENCH_STATUE_PREFIX "sekizo"
#define RD_BENCH_GUARD_PREFIX "sinkan"
/* The draws of the statue and of the guards in frame f (VU mesh draws whose
   mesh name has the prefix) into *statue and *guards */
void rd_bench_named_draws(const RdFrame *f, uint32_t *statue, uint32_t *guards);
/* (rd_frame_retained_named, the same for a frame the renderer still holds:
   rd.h) */

#endif /* ICO_RD_BENCH_H */
