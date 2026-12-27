/* rd_start_checks.c: the start-up checks' one order, each check's time and
 * SCENE size, and the rule that no unit makes or draws anything outside its
 * turn (rd_start_checks.h). */
#include "rd_start_checks.h"
#include "rd_change_line.h" /* rd__change_forget */
#include "rd_change_plan.h"
#include "rd_check_kept.h"
#include "rd_check_record.h" /* the kept results, the start's line */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rhi_checks.h" /* the backend's measures leave the checks out */
#include "rd_replay.h"  /* rd__crack_swap_selftest */
#include "rd_volume_fs.h"
#include "rd_comp_spec.h"
#include "rd_turn_fold.h"
#include "rd_turn_all.h"
#include "rd_lamps.h"
#include "rd_fill11.h"
#include "rd_crack_straight.h"
#include "rd_fog_straight.h"
#include "rd_glow_straight.h"
#include "rd_aa0_rows.h"
#include "rd_aura_rows.h"
#include "rd_menu_lean.h"
#include "rd_post_lean.h"
#include "rd_mblur_axis.h"
#include "rd_count_straight.h"
#include "rd_depth_alone.h"
#include "rd_snap_tile.h"
#include "rd_aura_alpha.h"
#include "rd_aura_lerp.h"
#include "rd_shadow_rects.h"
#include "rd_glow_cleanup.h"
#include "rd_date_area.h"
#include "rd_sheet_half.h"
#include "rd_onepass_check.h"
#include "rd_tail_depth.h"
#include "rd_glow_band.h"
#include "rd_vu_early.h"
#include "rd_sheet_add.h"
#include "rd_zero_cut.h"
#include "rd_paste_spec.h"
#include "rd_reduce_spec.h"
#include "rd_reduce_hw.h"
#include "rd_reduce_float.h"
#include "rd_soft_hw.h"
#include "rd_flat_hw.h"
#include "rd_mblur_spec.h"
#include "rd_soft_fold.h"
#include "rd_const_spec.h"
#include "rd_mask_spec.h"
#include "rd_a1x_hw.h"
#include "rd_a1x_form.h"
#include "rd_aa0_fixed.h"
#include "rd_fx_plain.h"
#include "rd_fx_blend.h"
#include "rd_fx_box.h"
#include "rd_mblur_forms.h"
#include "rd_mblur_gather.h"
#include "rd_fx_straight.h"
#include "rd_sprite_straight.h"
#include "rd_stencil_selftest.h"
#include "rd_shadow_tile.h"
#include "rd_fog_early.h"
#include "rd_mblur_pass.h"
#include "rd_aura_move.h"
#include "rd_mblur_local.h"
#include "rd_aa0_pairs.h"
#include "rd_aa0_quads.h"
#include "rd_fog_one.h"
#include "rd_glow_box.h"
#include "rd_clear_due.h"
#include "rd_volume_bounds.h"
#include "rd_volume_pairs.h"
#include "rd_fog_ztest.h"
#include "rd_aura_band.h"
#include "rd_aura_local.h"

/* the units: a unit's checks share its name's pointer (the two-way line is
 * the lean entries' own) */
static const char kLean[] = "vu lean";

typedef struct CheckEntry {
    const char *name; /* the check's, in the lines */
    const char *unit; /* its unit's (NULL: the check's own name) */
    bool (*fn)(void); /* run from the table (rd__checks_run); NULL: bracketed where called */
    const char *hook; /* the window's name for it (rd_fog_path.c selftestName), or NULL; an
                         entry without a function is named by its caller (rd__check_hook) */
    bool nested;      /* run by the check before it (the crack swap's, the lamps'): a range
                         from an outer entry leaves it to them */
} CheckEntry;

static const CheckEntry kChecks[RD_CHECK_COUNT] = {
    [RD_CHECK_BLEND] = {"blend", NULL, NULL, NULL, false},
    [RD_CHECK_VU_SKIN] = {"VU skin check", NULL, NULL, NULL, false},
    [RD_CHECK_VU_PREPASS] = {"VU pre-pass", NULL, NULL, NULL, false},
    [RD_CHECK_VU_ZERO] = {"VU zero-area cull", NULL, NULL, NULL, false},
    [RD_CHECK_NODISCARD] = {"discard-free twins", NULL, NULL, NULL, false},
    [RD_CHECK_FASTPS] = {"fast pixel build", NULL, NULL, NULL, false},
    [RD_CHECK_ONEPASS] = {"one-pass blend", NULL, NULL, NULL, false},
    [RD_CHECK_VL_TWOWAY] = {"vu lean two-way", kLean, NULL, NULL, false},
    [RD_CHECK_NATIVE] = {"native draw", NULL, NULL, NULL, false},
    [RD_CHECK_ZFIRST] = {"depth first", NULL, NULL, NULL, false},
    [RD_CHECK_VU_LEAN] = {kLean, kLean, NULL, NULL, false},
    [RD_CHECK_VU_PM] = {"vu pm", NULL, NULL, NULL, false},
    [RD_CHECK_DATE] = {"DATE", NULL, rd_date_selftest, "DATE", false},
    [RD_CHECK_FX_LOCAL] = {"effects' local read", NULL, rd__fx_local_selftest,
                           "the effects' local read", false},
    [RD_CHECK_SHADOW] = {"shadow count", NULL, rd__shadow_selftest, "the shadow count", false},
    [RD_CHECK_VOLUME_FS] = {"shadow volumes", NULL, rd__volume_fs_selftest,
                            "the volumes' stencil entry", false},
    [RD_CHECK_COMP_SPEC] = {"composites", NULL, rd__comp_spec_selftest,
                            "the shadow composites' entry", false},
    [RD_CHECK_CRACK_SWAP] = {"crack fill swap", NULL, rd__crack_swap_selftest,
                             "the crack fill's swap and the present's turn", false},
    [RD_CHECK_CRACK_STRAIGHT] = {"crack straight", NULL, rd__crack_straight_selftest, NULL, true},
    [RD_CHECK_FILL11] = {"crack fill with list 11", NULL, rd__fill11_selftest, NULL, true},
    [RD_CHECK_LAMPS_AREA] = {"lamps", NULL, rd__lamps_selftest, NULL, true},
    [RD_CHECK_BLUR_FOLD4] = {"blur fold", NULL, rd__blur_fold4_selftest, NULL, true},
    [RD_CHECK_PASTE] = {"paste", NULL, rd__paste_spec_selftest, NULL, true},
    [RD_CHECK_REDUCE] = {"reduce", NULL, rd__reduce_spec_selftest, NULL, true},
    [RD_CHECK_REDUCE_HW] = {"reduce above 1x", NULL, rd__reduce_hw_selftest, NULL, true},
    [RD_CHECK_SOFT_HW] = {"soft", NULL, rd__soft_hw_selftest, NULL, true},
    [RD_CHECK_FLAT_HW] = {"flat", NULL, rd__flat_hw_selftest, NULL, true},
    [RD_CHECK_MBLUR_SPEC] = {"mblur", NULL, rd__mblur_spec_selftest, NULL, true},
    [RD_CHECK_SOFT_FOLD] = {"soft fold", NULL, rd__soft_fold_selftest, NULL, true},
    [RD_CHECK_CONST] = {"const", NULL, rd__const_spec_selftest, NULL, true},
    [RD_CHECK_MASK] = {"mask", NULL, rd__mask_spec_selftest, NULL, true},
    [RD_CHECK_A1X_HW] = {"a1x", NULL, rd__a1x_hw_selftest, NULL, true},
    [RD_CHECK_A1X_FORM] = {"a1x forms", NULL, rd__a1x_form_selftest, NULL, true},
    [RD_CHECK_AA0_FIXED] = {"aa0 fixed", NULL, rd__aa0_fixed_selftest, NULL, true},
    [RD_CHECK_FX_PLAIN] = {"plain", NULL, rd__fx_plain_selftest, NULL, true},
    [RD_CHECK_FX_BLEND] = {"blended sprites", NULL, rd__fx_blend_selftest, NULL, true},
    [RD_CHECK_FX_BOX] = {"box", NULL, rd__fx_box_selftest, NULL, true},
    [RD_CHECK_MBLUR_FORMS] = {"mblur forms", NULL, rd__mblur_forms_selftest, NULL, true},
    [RD_CHECK_MBG] = {"mblur gather", NULL, rd__mbg_selftest, NULL, true},
    [RD_CHECK_FX_STRAIGHT] = {"fx straight", NULL, rd__fx_straight_selftest, NULL, true},
    [RD_CHECK_SPRITE_STRAIGHT] = {"sprite straight", NULL, rd__sstr_selftest, NULL, true},
    [RD_CHECK_REDUCE_FLOAT] = {"reduce float", NULL, rd__reduce_float_selftest, NULL, true},
    [RD_CHECK_GLOW_STRAIGHT] = {"glow straight", NULL, rd__glow_straight_selftest, NULL, true},
    [RD_CHECK_AA0_ROWS] = {"aa0 rows", NULL, rd__aa0_rows_selftest, NULL, true},
    [RD_CHECK_AURA_ROWS] = {"aura rows", NULL, rd__aura_rows_selftest, NULL, true},
    [RD_CHECK_MENU_LEAN] = {"menu lean", NULL, rd__mlean_selftest, NULL, true},
    [RD_CHECK_POST_LEAN] = {"post lean", NULL, rd__post_lean_selftest, NULL, true},
    [RD_CHECK_TURN_FOLD] = {"turn fold", NULL, rd__turn_fold_selftest, NULL, false},
    [RD_CHECK_TURN_ALL] = {"turn all", NULL, rd__turn_all_selftest, NULL, false},
    [RD_CHECK_FOG] = {"fog", NULL, NULL, "the fog's depth path", false},
    [RD_CHECK_LOCAL_PROBE] = {"local read timing", NULL, NULL,
                              "the local read's timing (the depth path again when it is off)",
                              false},
    [RD_CHECK_MSAA_SHADOW] = {"shadow count under MSAA", NULL, NULL, "the shadow count under MSAA",
                              false},
    [RD_CHECK_STENCIL_CUT] = {"stencil cut", NULL, rd__stencil_cut_selftest,
                              "the stencil outside the shadow window", false},
    [RD_CHECK_SHADOW_TILE] = {"shadow tiles", NULL, rd__shadow_tile_selftest, "the shadow tiles",
                              false},
    [RD_CHECK_FOG_EARLY] = {"fog early", NULL, rd__fog_early_selftest,
                            "the fog inside SCENE's pass", false},
    [RD_CHECK_MBLUR_PASS] = {"mblur pass", NULL, rd__mblur_pass_selftest,
                             "the motion blur inside SCENE's pass", false},
    [RD_CHECK_AURA_MOVE] = {"aura move", NULL, rd__aura_move_selftest,
                            "the aura at the shadow break", false},
    [RD_CHECK_MBLUR_LOCAL] = {"mblur local", NULL, rd__mblur_local_selftest,
                              "the motion blur on the local read", false},
    [RD_CHECK_AA0_PAIRS] = {"aa0 pairs", NULL, rd__aa0_pairs_selftest,
                            "the softening's AA0 by bilinear pairs", false},
    [RD_CHECK_AA0_QUADS] = {"aa0 quads", NULL, rd__aa0_quads_selftest,
                            "the softening's AA0 by bilinear quads", false},
    [RD_CHECK_FOG_FILL] = {"fog fill", NULL, rd__fog_fill_selftest,
                           "the crack fill in the fog's pass", false},
    [RD_CHECK_FOG_STRAIGHT] = {"fog straight", NULL, rd__fog_straight_selftest,
                               "the fog by its own entry", false},
    [RD_CHECK_COUNT_STRAIGHT] = {"count straight", NULL, rd__count_straight_selftest,
                                 "the shadow count by a fixed window", false},
    [RD_CHECK_DEPTH_ALONE] = {"depth alone", NULL, rd__depth_alone_selftest,
                              "the depth copied without its stencil", false},
    [RD_CHECK_MBLUR_AXIS] = {"mblur axis", NULL, rd__mblur_axis_selftest,
                             "the motion blur's inside by its table", false},
    [RD_CHECK_TAIL_DEPTH] = {"tail depth", NULL, rd__tail_depth_selftest,
                             "the last step without SCENE's dead depth", false},
    [RD_CHECK_VU_EARLY] = {"vu early", NULL, rd__vez_selftest,
                           "the premultiplied passes' depth test before their pixels", false},
    [RD_CHECK_GLOW_BAND] = {"glow band", NULL, rd__glow_band_selftest,
                            "the glow's rows over the lamps' rows alone", false},
    [RD_CHECK_SNAP_TILE] = {"snap tiles", NULL, rd__snap_tile_selftest,
                            "the shadow composites over the live tiles on the snapshot path",
                            false},
    [RD_CHECK_AURA_ALPHA] = {"aura alpha", NULL, rd__aura_alpha_selftest,
                             "the aura's AURA_WORK into WORK0 at fixed taps", false},
    [RD_CHECK_ZERO_CUT] = {"zero cut", NULL, rd__zc_selftest,
                           "lists 4-6's zero work not drawn where SCENE's alpha is dead", false},
    [RD_CHECK_SHADOW_RECTS] = {"shadow rects", NULL, rd__shadow_rects_selftest,
                               "the shadow count and composites over the volumes' rectangles",
                               false},
    [RD_CHECK_GLOW_CLEANUP] = {"glow clean-up skip", NULL, rd__glow_cleanup_selftest,
                               "the glow's clean-up skipped in a lamps picture", false},
    [RD_CHECK_ONEPASS_SCREEN] = {"one-pass screen", NULL, rd__ops_check,
                                 "the one-pass blend's screen draws' and fog's pairs", false},
    [RD_CHECK_GLOW_BOX] = {"glow box", NULL, rd__glow_box_selftest,
                           "the glow's reduction in two passes", false},
    [RD_CHECK_DATE_AREA] = {"date area", NULL, rd__date_area_selftest,
                            "the DATE snapshot's pass over its area", false},
    [RD_CHECK_AURA_LERP] = {"aura lerp", NULL, rd__aura_lerp_selftest,
                            "the aura's moved paste by its own entry", false},
    [RD_CHECK_SHEET_HALF] = {"sheet half", NULL, rd__sheet_half_selftest,
                             "lists 4-6's sheets at reduced size", false},
    [RD_CHECK_CLEAR_DUE] = {"clear due", NULL, rd__clear_due_selftest,
                            "the lazy clear pended at the first touch", false},
    [RD_CHECK_VOLUME_BOUNDS] = {"volume bounds", NULL, rd__volume_bounds_selftest,
                                "the shadow volumes' depth bounds", false},
    [RD_CHECK_VOLUME_PAIRS] = {"volume pairs", NULL, rd__volume_pairs_selftest,
                               "the shadow volumes' shared side quads", false},
    [RD_CHECK_SHEET_ADD] = {"sheet add", NULL, rd__sadd_selftest,
                            "lists 4-6's additive sheets within 2 levels left out", false},
    [RD_CHECK_FOG_ZTEST] = {"fog ztest", NULL, rd__fog_zt_selftest,
                            "the fog's Z test by the depth test", false},
    [RD_CHECK_AURA_BAND] = {"aura band", NULL, rd__aura_band_selftest,
                            "the aura's paste by its band alone", false},
    [RD_CHECK_AURA_LOCAL] = {"aura local", NULL, rd__aura_local_selftest,
                             "the aura's paste on the local read by its own entry", false},
};

/* the units' own modules by name: an entry ending in '_' a prefix, else the
 * name itself or with "_nodual"; the first match wins (the exact names
 * before the prefixes that would also take them) */
typedef struct ModOwner {
    const char *pattern;
    RdCheckId check;
} ModOwner;

static const ModOwner kModOwners[] = {
    {"sprite_a1x_ps", RD_CHECK_A1X_HW},
    {"sprite_a1x_", RD_CHECK_A1X_FORM},
    {"vu_np_lean_", RD_CHECK_VU_LEAN},
    {"vu_np_pm_", RD_CHECK_VU_PM},
    {"vu_np_pmfix_", RD_CHECK_VU_PM},
    {"vu_pm_lod_", RD_CHECK_VU_PM},
    {"vu_pmfix_lod_", RD_CHECK_VU_PM},
    {"vu_native_", RD_CHECK_NATIVE},
    {"fx_paste_ps", RD_CHECK_PASTE},
    {"sprite_comp_ps", RD_CHECK_COMP_SPEC},
    {"sprite_comp_date_ps", RD_CHECK_COMP_SPEC},
    {"fx_reduce_ps", RD_CHECK_REDUCE},
    {"sprite_reduce_ps", RD_CHECK_REDUCE_HW},
    {"fx_mblur_ps", RD_CHECK_MBLUR_SPEC},
    {"fx_const_ps", RD_CHECK_CONST},
    {"fog_crack_ps", RD_CHECK_FOG_FILL},
    {"soft_fold_ps", RD_CHECK_SOFT_FOLD},
    {"fx_local_mblur_ps", RD_CHECK_MBLUR_LOCAL},
    {"fx_local_straight_aura_ps", RD_CHECK_AURA_LOCAL},
    {"sprite_flat_ps", RD_CHECK_FLAT_HW},
    {"fx_mask_ps", RD_CHECK_MASK},
    {"fx_plain_ps", RD_CHECK_FX_PLAIN},
    {"fx_mblur_forms_ps", RD_CHECK_MBLUR_FORMS},
    {"fx_mblur_direct_ps", RD_CHECK_MBLUR_FORMS},
    {"fx_mblur_two_ps", RD_CHECK_MBLUR_FORMS},
    {"fx_mblur_one_ps", RD_CHECK_MBLUR_FORMS},
    {"fx_blend_ps", RD_CHECK_FX_BLEND},
    {"fx_mblur_gather_ps", RD_CHECK_MBG},
    {"fx_box9x13_ps", RD_CHECK_FX_BOX},
    {"fx_straight_", RD_CHECK_FX_STRAIGHT},
    {"crack_straight_", RD_CHECK_CRACK_STRAIGHT},
    {"fog_straight_zt_ps", RD_CHECK_FOG_ZTEST},
    {"fog_straight_ps", RD_CHECK_FOG_STRAIGHT},
    {"sprite_straight_", RD_CHECK_SPRITE_STRAIGHT},
    {"soft_fold_one_ps", RD_CHECK_SPRITE_STRAIGHT},
    {"soft_fold_two_ps", RD_CHECK_SPRITE_STRAIGHT},
    {"soft_fold_one_fades_ps", RD_CHECK_SPRITE_STRAIGHT},
    {"soft_fold_two_fades_ps", RD_CHECK_SPRITE_STRAIGHT},
    {"blit_copy_ps", RD_CHECK_SPRITE_STRAIGHT},
    {"blit_copy_tone_ps", RD_CHECK_SPRITE_STRAIGHT},
    {"fx_paste_straight_ps", RD_CHECK_GLOW_STRAIGHT},
    {"fx_mask_straight_ps", RD_CHECK_GLOW_STRAIGHT},
    {"fx_const_straight_ps", RD_CHECK_GLOW_STRAIGHT},
    {"aa0_", RD_CHECK_AA0_ROWS},
    {"fx_aura_rows16_ps", RD_CHECK_AURA_ROWS},
    {"fx_aura_rows24_ps", RD_CHECK_AURA_ROWS},
    {"menu_", RD_CHECK_MENU_LEAN},
    {"shadow_count_straight3_ps", RD_CHECK_COUNT_STRAIGHT},
    {"shadow_count_straight4_ps", RD_CHECK_COUNT_STRAIGHT},
    {"shadow_count_straight5_ps", RD_CHECK_COUNT_STRAIGHT},
    {"shadow_count_straight6_ps", RD_CHECK_COUNT_STRAIGHT},
    {"fx_paste_lean_ps", RD_CHECK_POST_LEAN},
    {"fx_mblur_lean_ps", RD_CHECK_POST_LEAN},
    {"fx_mblur_axis_ps", RD_CHECK_MBLUR_AXIS},
    {"vu_early_", RD_CHECK_VU_EARLY},
    {"snap_tile_", RD_CHECK_SNAP_TILE},
    {"fx_aura_alpha_ps", RD_CHECK_AURA_ALPHA},
    {"fx_aura_lerp_ps", RD_CHECK_AURA_LERP},
    {"reduce_float_", RD_CHECK_REDUCE_FLOAT},
};

/* the units' own pixel entries past the table's count, by RdFsId */
typedef struct FsOwner {
    uint8_t fs;
    RdCheckId check;
    const char *name;
} FsOwner;

static const FsOwner kFsOwners[] = {
    {RD_FS_FX_PASTE, RD_CHECK_PASTE, "fx_paste_ps"},
    {RD_FS_SPRITE_COMP, RD_CHECK_COMP_SPEC, "sprite_comp_ps"},
    {RD_FS_SPRITE_COMP_DATE, RD_CHECK_COMP_SPEC, "sprite_comp_date_ps"},
    {RD_FS_FX_REDUCE, RD_CHECK_REDUCE, "fx_reduce_ps"},
    {RD_FS_SPRITE_REDUCE, RD_CHECK_REDUCE_HW, "sprite_reduce_ps"},
    {RD_FS_FX_MBLUR, RD_CHECK_MBLUR_SPEC, "fx_mblur_ps"},
    {RD_FS_FX_CONST, RD_CHECK_CONST, "fx_const_ps"},
    {RD_FS_FOG_CRACK, RD_CHECK_FOG_FILL, "fog_crack_ps"},
    {RD_FS_SOFT_FOLD, RD_CHECK_SOFT_FOLD, "soft_fold_ps"},
    {RD_FS_FX_LOCAL_MBLUR, RD_CHECK_MBLUR_LOCAL, "fx_local_mblur_ps"},
    {RD_FS_AURA_LOCAL, RD_CHECK_AURA_LOCAL, "fx_local_straight_aura_ps"},
    {RD_FS_SPRITE_FLAT, RD_CHECK_FLAT_HW, "sprite_flat_ps"},
    {RD_FS_FX_MASK, RD_CHECK_MASK, "fx_mask_ps"},
    {RD_FS_SPRITE_A1X, RD_CHECK_A1X_HW, "sprite_a1x_ps"},
    {RD_FS_FX_PLAIN, RD_CHECK_FX_PLAIN, "fx_plain_ps"},
    {RD_FS_FX_MBLUR_FORMS, RD_CHECK_MBLUR_FORMS, "fx_mblur_forms_ps"},
    {RD_FS_FX_MB_DIRECT, RD_CHECK_MBLUR_FORMS, "fx_mblur_direct_ps"},
    {RD_FS_FX_MB_TWO, RD_CHECK_MBLUR_FORMS, "fx_mblur_two_ps"},
    {RD_FS_FX_MB_ONE, RD_CHECK_MBLUR_FORMS, "fx_mblur_one_ps"},
    {RD_FS_FX_BLEND, RD_CHECK_FX_BLEND, "fx_blend_ps"},
    {RD_FS_FX_MBLUR_GATHER, RD_CHECK_MBG, "fx_mblur_gather_ps"},
    {RD_FS_VU_LEAN_ND, RD_CHECK_VU_LEAN, "vu_np_lean_nd_ps"},
    {RD_FS_VU_LEAN_ND_FBA, RD_CHECK_VU_LEAN, "vu_np_lean_nd_fba_ps"},
    {RD_FS_VU_LEAN_S, RD_CHECK_VU_LEAN, "vu_np_lean_s_ps"},
    {RD_FS_VU_LEAN_S_FBA, RD_CHECK_VU_LEAN, "vu_np_lean_s_fba_ps"},
    {RD_FS_VU_LEAN_A, RD_CHECK_VU_LEAN, "vu_np_lean_a_ps"},
    {RD_FS_VU_LEAN_A_FBA, RD_CHECK_VU_LEAN, "vu_np_lean_a_fba_ps"},
    {RD_FS_VU_LEAN_B, RD_CHECK_VU_LEAN, "vu_np_lean_b_ps"},
    {RD_FS_VU_LEAN_B_FBA, RD_CHECK_VU_LEAN, "vu_np_lean_b_fba_ps"},
    {RD_FS_A1X_LOADS, RD_CHECK_A1X_FORM, "sprite_a1x_loads_ps"},
    {RD_FS_A1X_PAIRS, RD_CHECK_A1X_FORM, "sprite_a1x_pairs_ps"},
    {RD_FS_A1X_QUADS, RD_CHECK_A1X_FORM, "sprite_a1x_quads_ps"},
    {RD_FS_A1X_FIX240, RD_CHECK_A1X_FORM, "sprite_a1x_fixed_240x206_ps"},
    {RD_FS_A1X_FIX239, RD_CHECK_A1X_FORM, "sprite_a1x_fixed_239x180_ps"},
    {RD_FS_A1X_FIX380, RD_CHECK_A1X_FORM, "sprite_a1x_fixed_380x161_ps"},
    {RD_FS_FX_BOX, RD_CHECK_FX_BOX, "fx_box9x13_ps"},
    {RD_FS_FX_STRAIGHT_AURA, RD_CHECK_FX_STRAIGHT, "fx_straight_aura_ps"},
    {RD_FS_FX_STRAIGHT_MBLUR, RD_CHECK_FX_STRAIGHT, "fx_straight_mblur_ps"},
    {RD_FS_CRACK_STRAIGHT_22, RD_CHECK_CRACK_STRAIGHT, "crack_straight_22_ps"},
    {RD_FS_CRACK_STRAIGHT_32, RD_CHECK_CRACK_STRAIGHT, "crack_straight_32_ps"},
    {RD_FS_FOG_STRAIGHT, RD_CHECK_FOG_STRAIGHT, "fog_straight_ps"},
    {RD_FS_SSTR_TEX, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_tex_ps"},
    {RD_FS_SSTR_TEX_FIX, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_tex_fix_ps"},
    {RD_FS_SSTR_DATE_GT, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_date_gt_ps"},
    {RD_FS_SSTR_DATE_GT_ASF, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_date_gt_asf_ps"},
    {RD_FS_SSTR_FLAT, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_flat_ps"},
    {RD_FS_SSTR_FLAT_FIX, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_flat_fix_ps"},
    {RD_FS_SSTR_FLAT_ASF, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_flat_asf_ps"},
    {RD_FS_SSTR_FOLD_ONE, RD_CHECK_SPRITE_STRAIGHT, "soft_fold_one_ps"},
    {RD_FS_SSTR_FOLD_TWO, RD_CHECK_SPRITE_STRAIGHT, "soft_fold_two_ps"},
    {RD_FS_SSTR_FOLD_ONE_FADES, RD_CHECK_SPRITE_STRAIGHT, "soft_fold_one_fades_ps"},
    {RD_FS_SSTR_FOLD_TWO_FADES, RD_CHECK_SPRITE_STRAIGHT, "soft_fold_two_fades_ps"},
    {RD_FS_SSTR_BLIT, RD_CHECK_SPRITE_STRAIGHT, "blit_copy_ps"},
    {RD_FS_SSTR_BLIT_TONE, RD_CHECK_SPRITE_STRAIGHT, "blit_copy_tone_ps"},
    {RD_FS_SSTR_TEX_FADES, RD_CHECK_SPRITE_STRAIGHT, "sprite_straight_tex_fades_ps"},
    {RD_FS_VU_PM_FBA, RD_CHECK_VU_PM, "vu_np_pm_fba_nd_ps"},
    {RD_FS_VU_PM_FBA + 1, RD_CHECK_VU_PM, "vu_np_pm_fba_s_ps"},
    {RD_FS_VU_PM_FBA + 2, RD_CHECK_VU_PM, "vu_np_pm_fba_a_ps"},
    {RD_FS_VU_PM_FBA + 3, RD_CHECK_VU_PM, "vu_np_pm_fba_b_ps"},
    {RD_FS_GLS_PASTE, RD_CHECK_GLOW_STRAIGHT, "fx_paste_straight_ps"},
    {RD_FS_GLS_MASK, RD_CHECK_GLOW_STRAIGHT, "fx_mask_straight_ps"},
    {RD_FS_GLS_CONST, RD_CHECK_GLOW_STRAIGHT, "fx_const_straight_ps"},
    {RD_FS_AA0_ROWS9, RD_CHECK_AA0_ROWS, "aa0_rows9_ps"},
    {RD_FS_AA0_ROWS13, RD_CHECK_AA0_ROWS, "aa0_rows13_ps"},
    {RD_FS_AA0_COL8, RD_CHECK_AA0_ROWS, "aa0_col8_ps"},
    {RD_FS_AA0_COL13, RD_CHECK_AA0_ROWS, "aa0_col13_ps"},
    {RD_FS_AURA_ROWS16, RD_CHECK_AURA_ROWS, "fx_aura_rows16_ps"},
    {RD_FS_AURA_ROWS24, RD_CHECK_AURA_ROWS, "fx_aura_rows24_ps"},
    {RD_FS_VU_PM, RD_CHECK_VU_PM, "vu_np_pm_nd_ps"},
    {RD_FS_VU_PM + 1, RD_CHECK_VU_PM, "vu_np_pm_s_ps"},
    {RD_FS_VU_PM + 2, RD_CHECK_VU_PM, "vu_np_pm_a_ps"},
    {RD_FS_VU_PM + 3, RD_CHECK_VU_PM, "vu_np_pm_b_ps"},
    {RD_FS_VU_PM + 4, RD_CHECK_VU_PM, "vu_np_pm_lod_nd_ps"},
    {RD_FS_VU_PM + 5, RD_CHECK_VU_PM, "vu_np_pm_lod_s_ps"},
    {RD_FS_VU_PM + 6, RD_CHECK_VU_PM, "vu_np_pm_lod_a_ps"},
    {RD_FS_VU_PM + 7, RD_CHECK_VU_PM, "vu_np_pm_lod_b_ps"},
    {RD_FS_VU_PM + 8, RD_CHECK_VU_PM, "vu_np_pmfix_nd_ps"},
    {RD_FS_VU_PM + 9, RD_CHECK_VU_PM, "vu_np_pmfix_s_ps"},
    {RD_FS_VU_PM + 10, RD_CHECK_VU_PM, "vu_np_pmfix_a_ps"},
    {RD_FS_VU_PM + 11, RD_CHECK_VU_PM, "vu_np_pmfix_b_ps"},
    {RD_FS_VU_PM + 12, RD_CHECK_VU_PM, "vu_np_pmfix_lod_nd_ps"},
    {RD_FS_VU_PM + 13, RD_CHECK_VU_PM, "vu_np_pmfix_lod_s_ps"},
    {RD_FS_VU_PM + 14, RD_CHECK_VU_PM, "vu_np_pmfix_lod_a_ps"},
    {RD_FS_VU_PM + 15, RD_CHECK_VU_PM, "vu_np_pmfix_lod_b_ps"},
    {RD_FS_MENU_TEX, RD_CHECK_MENU_LEAN, "menu_tex_ps"},
    {RD_FS_MENU_SHEET2, RD_CHECK_MENU_LEAN, "menu_sheet2_ps"},
    {RD_FS_MENU_SHEET3, RD_CHECK_MENU_LEAN, "menu_sheet3_ps"},
    {RD_FS_MENU_SHEET4, RD_CHECK_MENU_LEAN, "menu_sheet4_ps"},
    {RD_FS_SCS3, RD_CHECK_COUNT_STRAIGHT, "shadow_count_straight3_ps"},
    {RD_FS_SCS4, RD_CHECK_COUNT_STRAIGHT, "shadow_count_straight4_ps"},
    {RD_FS_SCS5, RD_CHECK_COUNT_STRAIGHT, "shadow_count_straight5_ps"},
    {RD_FS_SCS6, RD_CHECK_COUNT_STRAIGHT, "shadow_count_straight6_ps"},
    {RD_FS_VU_PM_PLANES, RD_CHECK_VU_PM, "vu_pm_lod_s_ps"},
    {RD_FS_VU_PM_PLANES + 1, RD_CHECK_VU_PM, "vu_pm_lod_a_ps"},
    {RD_FS_VU_PM_PLANES + 2, RD_CHECK_VU_PM, "vu_pm_lod_b_ps"},
    {RD_FS_VU_PM_PLANES + 3, RD_CHECK_VU_PM, "vu_pmfix_lod_s_ps"},
    {RD_FS_VU_PM_PLANES + 4, RD_CHECK_VU_PM, "vu_pmfix_lod_a_ps"},
    {RD_FS_VU_PM_PLANES + 5, RD_CHECK_VU_PM, "vu_pmfix_lod_b_ps"},
    {RD_FS_PL_PASTE, RD_CHECK_POST_LEAN, "fx_paste_lean_ps"},
    {RD_FS_PL_MBLUR, RD_CHECK_POST_LEAN, "fx_mblur_lean_ps"},
    {RD_FS_MBLUR_AXIS, RD_CHECK_MBLUR_AXIS, "fx_mblur_axis_ps"},
    {RD_FS_VU_EARLY, RD_CHECK_VU_EARLY, "vu_early_pm_s_ps"},
    {RD_FS_VU_EARLY + 1, RD_CHECK_VU_EARLY, "vu_early_pm_a_ps"},
    {RD_FS_VU_EARLY + 2, RD_CHECK_VU_EARLY, "vu_early_pm_b_ps"},
    {RD_FS_VU_EARLY + 3, RD_CHECK_VU_EARLY, "vu_early_pm_lod_s_ps"},
    {RD_FS_VU_EARLY + 4, RD_CHECK_VU_EARLY, "vu_early_pm_lod_a_ps"},
    {RD_FS_VU_EARLY + 5, RD_CHECK_VU_EARLY, "vu_early_pm_lod_b_ps"},
    {RD_FS_VU_EARLY + 6, RD_CHECK_VU_EARLY, "vu_early_pmfix_s_ps"},
    {RD_FS_VU_EARLY + 7, RD_CHECK_VU_EARLY, "vu_early_pmfix_a_ps"},
    {RD_FS_VU_EARLY + 8, RD_CHECK_VU_EARLY, "vu_early_pmfix_b_ps"},
    {RD_FS_VU_EARLY + 9, RD_CHECK_VU_EARLY, "vu_early_pmfix_lod_s_ps"},
    {RD_FS_VU_EARLY + 10, RD_CHECK_VU_EARLY, "vu_early_pmfix_lod_a_ps"},
    {RD_FS_VU_EARLY + 11, RD_CHECK_VU_EARLY, "vu_early_pmfix_lod_b_ps"},
    {RD_FS_VU_EARLY + 12, RD_CHECK_VU_EARLY, "vu_early_planes_pm_lod_s_ps"},
    {RD_FS_VU_EARLY + 13, RD_CHECK_VU_EARLY, "vu_early_planes_pm_lod_a_ps"},
    {RD_FS_VU_EARLY + 14, RD_CHECK_VU_EARLY, "vu_early_planes_pm_lod_b_ps"},
    {RD_FS_VU_EARLY + 15, RD_CHECK_VU_EARLY, "vu_early_planes_pmfix_lod_s_ps"},
    {RD_FS_VU_EARLY + 16, RD_CHECK_VU_EARLY, "vu_early_planes_pmfix_lod_a_ps"},
    {RD_FS_VU_EARLY + 17, RD_CHECK_VU_EARLY, "vu_early_planes_pmfix_lod_b_ps"},
    {RD_FS_VU_EARLY + 18, RD_CHECK_VU_EARLY, "vu_early_lean_s_ps"},
    {RD_FS_VU_EARLY + 19, RD_CHECK_VU_EARLY, "vu_early_lean_s_fba_ps"},
    {RD_FS_VU_EARLY + 20, RD_CHECK_VU_EARLY, "vu_early_lean_a_ps"},
    {RD_FS_VU_EARLY + 21, RD_CHECK_VU_EARLY, "vu_early_lean_a_fba_ps"},
    {RD_FS_VU_EARLY + 22, RD_CHECK_VU_EARLY, "vu_early_lean_b_ps"},
    {RD_FS_VU_EARLY + 23, RD_CHECK_VU_EARLY, "vu_early_lean_b_fba_ps"},
    {RD_FS_SNAP_TILE_COMP, RD_CHECK_SNAP_TILE, "snap_tile_comp_ps"},
    {RD_FS_AURA_ALPHA, RD_CHECK_AURA_ALPHA, "fx_aura_alpha_ps"},
    {RD_FS_AURA_LERP, RD_CHECK_AURA_LERP, "fx_aura_lerp_ps"},
    {RD_FS_RFL_TEX, RD_CHECK_REDUCE_FLOAT, "reduce_float_tex_ps"},
    {RD_FS_RFL_FADES, RD_CHECK_REDUCE_FLOAT, "reduce_float_fades_ps"},
    {RD_FS_RFL_COPY, RD_CHECK_REDUCE_FLOAT, "reduce_float_copy_ps"},
    {RD_FS_FOG_ZTEST, RD_CHECK_FOG_ZTEST, "fog_straight_zt_ps"},
};

#define DEPTH_MAX 8
#define PAIRS_MAX 48 /* the violations kept, one a unit and place */
#define OUTSIDE (-1) /* a violation's place: no check ran */

typedef struct Pair {
    int unit;     /* the unit's first check */
    int where;    /* the check running, or OUTSIDE */
    bool between; /* after its first check began, before its last ended */
    uint32_t modules, pipelines, draws;
    char first[48]; /* the first module's or pixel entry's name */
} Pair;

int g_rdChecksOn;

static struct {
    char lock; /* the counters' (an atomic flag: the background set's thread too) */
    bool watch;
    bool roundOpen;
    bool firstEnded; /* the first round's end said: the watch over */
    int round;       /* rounds ended */
    int stack[DEPTH_MAX];
    int depth;
    int last;  /* the last check begun this round (-1 none) */
    int probe; /* the check drawn as a probe (rd__check_probe_begin), -1 none */
    double mark;
    bool began[RD_CHECK_COUNT], ended[RD_CHECK_COUNT];
    double ms[RD_CHECK_COUNT];
    uint32_t tw[RD_CHECK_COUNT], th[RD_CHECK_COUNT];
    uint32_t modules[RD_CHECK_COUNT], pipelines[RD_CHECK_COUNT], buffers[RD_CHECK_COUNT],
        draws[RD_CHECK_COUNT];
    uint32_t outOfOrder, during, outside;
    uint32_t roundOrder; /* this round's checks out of order */
    Pair pairs[PAIRS_MAX];
    int npairs;
    uint32_t begunAll; /* checks begun since rd__checks_init, every round's (rd__checks_begun) */
} s_c;

static int unitOf(int check)
{
    const char *u = kChecks[check].unit;
    if (u == NULL) {
        return check;
    }
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        if (kChecks[i].unit == u) {
            return i;
        }
    }
    return check;
}

static int unitLast(int unit)
{
    int last = unit;
    for (int i = unit; i < RD_CHECK_COUNT; i++) {
        if (unitOf(i) == unit) {
            last = i;
        }
    }
    return last;
}

const char *rd__check_name(RdCheckId id)
{
    return id >= 0 && id < RD_CHECK_COUNT ? kChecks[id].name : "?";
}

const char *rd__check_hook(RdCheckId id)
{
    return id >= 0 && id < RD_CHECK_COUNT && !kChecks[id].nested ? kChecks[id].hook : NULL;
}

const char *rd__checks_unit_name(int unit)
{
    if (unit < 0 || unit >= RD_CHECK_COUNT) {
        return "?";
    }
    return kChecks[unit].unit != NULL ? kChecks[unit].unit : kChecks[unit].name;
}

int rd__checks_unit_of_module(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    for (size_t i = 0; i < sizeof(kModOwners) / sizeof(kModOwners[0]); i++) {
        const char *p = kModOwners[i].pattern;
        const size_t n = strlen(p);
        const bool prefix = n > 0 && p[n - 1] == '_';
        if (prefix ? strncmp(name, p, n) == 0
                   : strcmp(name, p) == 0 ||
                         (strncmp(name, p, n) == 0 && strcmp(name + n, "_nodual") == 0)) {
            return unitOf(kModOwners[i].check);
        }
    }
    return -1;
}

int rd__checks_unit_of_key(uint8_t vs, uint8_t fs)
{
    for (size_t i = 0; i < sizeof(kFsOwners) / sizeof(kFsOwners[0]); i++) {
        if (kFsOwners[i].fs == fs) {
            return unitOf(kFsOwners[i].check);
        }
    }
    if (rd__vs_is_native(vs)) {
        return unitOf(RD_CHECK_NATIVE);
    }
    return -1;
}

static bool watchAsked(void)
{
    const char *e = getenv("ICO_RD_CHECKS_WATCH"); /* the tests only: no config key */
    if (e != NULL && e[0] != '\0') {
        return e[0] != '0';
    }
#if (defined(ICO_RC_TOOLS) && ICO_RC_TOOLS) || !defined(NDEBUG)
    return true; /* a release candidate's or a debug build */
#else
    return false;
#endif
}

/* the verdicts in force of the checks run from the table: 0 not run, 1
   failed, 2 passed */
static uint8_t s_verdict[RD_CHECK_COUNT];
static bool s_keptOne; /* the last check of runRange took a kept verdict (rd_check_kept.h) */

/* the checks that wait for a picture above 1x (kAbove1x) */
static bool s_waits[RD_CHECK_COUNT];

/* what each check took when it last ran, for the next change's estimate
   (rd_change_plan.h), and the texels it ran at; and the same of the last run
   at another size */
static struct {
    double ms, texels, wasMs, wasTexels;
} s_cost[RD_CHECK_COUNT];

/* A display change that lost the device sent no end: its last name stays for
   the next start.  A renderer made again ends it, so that the next change's
   first name is a change's first again. */
static void lateEnd(void);

/* what each open check did with its verdict, by its depth: the passes the
   second-source guard can change drawn before it (rd__check_guard_free), and
   the counts of the checks run and of the verdicts kept */
static struct {
    uint64_t dual[DEPTH_MAX];
    uint32_t ran[DEPTH_MAX], stored[DEPTH_MAX];
    uint32_t ranAll, storedAll;
    uint8_t took; /* RD_UNDER_*: the verdict taken since the last check began */
} s_under;

static int running(void);

static uint64_t dualPasses(void)
{
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    return st.dualNoDepthPasses;
}

bool rd__check_guard_free_id(int i)
{
    return i >= 0 && i <= RD_CHECK_FLAT_HW;
}

bool rd__check_guard_free(void)
{
    if (rd__check_guard_free_id(running())) {
        return true;
    }
    return s_c.depth > 0 && s_c.depth <= DEPTH_MAX && dualPasses() == s_under.dual[s_c.depth - 1];
}

void rd__check_stored(void)
{
    s_under.storedAll++;
}

static uint8_t underNow(bool any)
{
    const int level = rd__flat_hw_guard_level();
    if (any && (level > 0 || (running() >= 0 && running() <= RD_CHECK_FLAT_HW))) {
        return RD_UNDER_ANY;
    }
    return (uint8_t)(RD_UNDER_LEVEL + level); /* no guard: a guard set later is another key */
}

void rd__check_took(bool any)
{
    s_under.took = underNow(any);
}

static void underBegin(void)
{
    if (s_c.depth < DEPTH_MAX) {
        s_under.dual[s_c.depth] = dualPasses();
        s_under.ran[s_c.depth] = s_under.ranAll;
        s_under.stored[s_c.depth] = s_under.storedAll;
    }
    s_under.took = RD_UNDER_NOTHING;
}

static void underEnd(int id)
{
    const int d = s_c.depth - 1;
    if (d < 0 || d >= DEPTH_MAX) {
        return;
    }
    const uint8_t u = s_under.ranAll == s_under.ran[d]
                          ? (s_under.took ? s_under.took : RD_UNDER_IDLE)
                      : s_under.storedAll == s_under.stored[d] ? RD_UNDER_AGAIN
                                                               : underNow(rd__check_guard_free());
    rd__plan_judged(id, u);
}

void rd__checks_init(void)
{
    lateEnd();
    memset(&s_under, 0, sizeof(s_under));
    memset(s_waits, 0, sizeof(s_waits));
    memset(&s_c, 0, sizeof(s_c));
    memset(s_verdict, 0, sizeof(s_verdict)); /* a renderer made again: its checks again */
    rd__kept_forget();
    rd__ckr_forget();
    memset(s_cost, 0, sizeof(s_cost));
    rd__change_forget();
    rd__plan_forget();
    s_c.last = -1;
    s_c.probe = -1;
    rhi_checks_end(); /* none is open */
    s_c.watch = watchAsked();
    __atomic_store_n(&g_rdChecksOn, s_c.watch ? 1 : 0, __ATOMIC_RELEASE);
}

static void lock(void)
{
    while (__atomic_test_and_set(&s_c.lock, __ATOMIC_ACQUIRE)) {}
}

static void unlock(void)
{
    __atomic_clear(&s_c.lock, __ATOMIC_RELEASE);
}

static int running(void)
{
    /* past DEPTH_MAX deep (never in the table's nesting) the deepest kept */
    const int d = s_c.depth < DEPTH_MAX ? s_c.depth : DEPTH_MAX;
    return d > 0 ? s_c.stack[d - 1] : -1;
}

static void sceneSize(uint32_t *tw, uint32_t *th)
{
    *tw = *th = 0;
    if (!g_rd.inited) {
        return;
    }
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (t != NULL) {
        *tw = t->tw;
        *th = t->th;
    }
}

static void costNote(int i, double ms)
{
    uint32_t tw, th;
    sceneSize(&tw, &th);
    const double texels = (double)tw * (double)th;
    if (s_cost[i].texels > 0.0 && s_cost[i].texels != texels) {
        s_cost[i].wasMs = s_cost[i].ms;
        s_cost[i].wasTexels = s_cost[i].texels;
    }
    s_cost[i].ms = ms;
    s_cost[i].texels = texels;
}

/* rd.h rd_set_check_progress_fn: the switch's watch (the window's); kept
   across rd__checks_init (a renderer made again) */
static void (*s_progressFn)(int what, const char *name);

void rd__check_begin(RdCheckId id)
{
    if (id < 0 || id >= RD_CHECK_COUNT) {
        return;
    }
    const double now = rd__now_ms();
    underBegin();
    lock();
    if (!s_c.roundOpen) {
        /* a round: the start's, or the re-runs at a new SCENE size */
        s_c.roundOpen = true;
        s_c.last = -1;
        memset(s_c.began, 0, sizeof(s_c.began));
        memset(s_c.ms, 0, sizeof(s_c.ms));
        memset(s_c.tw, 0, sizeof(s_c.tw));
        memset(s_c.th, 0, sizeof(s_c.th));
        memset(s_c.modules, 0, sizeof(s_c.modules));
        memset(s_c.pipelines, 0, sizeof(s_c.pipelines));
        memset(s_c.buffers, 0, sizeof(s_c.buffers));
        memset(s_c.draws, 0, sizeof(s_c.draws));
        s_c.roundOrder = 0;
        if (s_c.firstEnded) {
            memset(s_c.ended, 0, sizeof(s_c.ended));
        }
        __atomic_store_n(&g_rdChecksOn, 1, __ATOMIC_RELEASE);
    }
    const int top = running();
    if (top >= 0) {
        s_c.ms[top] += now - s_c.mark; /* the outer check's own time stops here */
    }
    char said[160] = "";
    if ((int)id <= s_c.last) {
        s_c.outOfOrder++;
        s_c.roundOrder++;
        snprintf(said, sizeof(said), "%s begun after %s", kChecks[id].name, kChecks[s_c.last].name);
    }
    s_c.last = (int)id;
    s_c.began[id] = true;
    s_c.begunAll++;
    sceneSize(&s_c.tw[id], &s_c.th[id]);
    if (s_c.depth < DEPTH_MAX) {
        s_c.stack[s_c.depth] = (int)id;
    }
    if (s_c.depth++ == 0) {
        rhi_checks_begin();
    }
    s_c.mark = now;
    unlock();
    if (said[0] != '\0') {
        rd__log("start-up checks: out of order: %s (the order is rd_start_checks.h's RdCheckId)",
                said);
    }
    if (s_progressFn != NULL) {
        s_progressFn(RD_CHECK_PROGRESS_BEGIN, kChecks[id].name);
    }
}

void rd__check_end(RdCheckId id)
{
    if (id < 0 || id >= RD_CHECK_COUNT) {
        return;
    }
    const double now = rd__now_ms();
    underEnd((int)id);
    lock();
    if (s_c.depth > 0) {
        const int top = running();
        if (top >= 0) {
            s_c.ms[top] += now - s_c.mark;
        }
        if (--s_c.depth == 0) {
            rhi_checks_end();
        }
    }
    s_c.ended[id] = true;
    s_c.mark = now;
    const double startMs = s_c.firstEnded ? 0.0 : s_c.ms[id];
    unlock();
    if (startMs >= 0.05) { /* the start's: a kept result costs nothing and says nothing */
        costNote((int)id, startMs);
    }
    if (s_progressFn != NULL) {
        s_progressFn(RD_CHECK_PROGRESS_END, kChecks[id].name);
    }
}

void rd__checks_picture(void)
{
    if (s_progressFn == NULL || !__atomic_load_n(&g_rdChecksOn, __ATOMIC_ACQUIRE)) {
        return; /* play: no round open (every picture's fast path) */
    }
    lock();
    const int top = running();
    unlock();
    if (top >= 0) {
        s_progressFn(RD_CHECK_PROGRESS_PICTURE, kChecks[top].name);
    }
}

void rd_set_check_progress_fn(void (*fn)(int what, const char *name))
{
    s_progressFn = fn;
}

/* ICO_RD_CHECKS_ONLY (the tests only: no config key): a list of the table's
 * check names split by commas; a check of rd__checks_run that it does not
 * name is not run (its unit stays undecided, so off) and said.  An A/B of
 * one unit then does not pay every other unit's checks in each run; the unit
 * under test names its own.  Unset or empty: every check runs */
static bool checkNamedQuiet(int i)
{
    const char *e = getenv("ICO_RD_CHECKS_ONLY");
    if (e == NULL || e[0] == '\0') {
        return true;
    }
    const size_t n = strlen(kChecks[i].name);
    for (const char *p = e; *p != '\0';) {
        const char *q = strchr(p, ',');
        const size_t len = q != NULL ? (size_t)(q - p) : strlen(p);
        if (len == n && strncmp(p, kChecks[i].name, n) == 0) {
            return true;
        }
        if (q == NULL) {
            break;
        }
        p = q + 1;
    }
    return false;
}

static bool checkNamed(int i)
{
    if (checkNamedQuiet(i)) {
        return true;
    }
    fprintf(stderr, "rd: start-up check \"%s\" skipped (ICO_RD_CHECKS_ONLY)\n", kChecks[i].name);
    return false;
}

static bool above1xCheck(int i);

/* a check whose function runs others of the table inside it: its verdict is
   known to them at a rerun and not at the start, so it is not in theirs */
static bool runsOthers(int i)
{
    return i == RD_CHECK_CRACK_SWAP || i == RD_CHECK_LAMPS_AREA;
}

static uint64_t foldWord(uint64_t h, uint64_t v)
{
    return (h ^ (0x9E3779B97F4A7C15ull + v)) * 1099511628211ull;
}

/* From the verdicts in force, in the table's order, never from the history
 * of the checks run: a size that comes back finds the digest it had, and a
 * start at that size the digest a change to it left */
static uint64_t digest(int id, bool any)
{
    const bool inner = id < RD_CHECK_COUNT && kChecks[id].nested;
    const bool above = rd__above1x_now();
    uint64_t h = 14695981039346656037ull; /* FNV-1a 64's basis */
    for (int i = 0; i < id; i++) {
        if (s_verdict[i] == 0u || (inner && runsOthers(i)) || (!above && above1xCheck(i))) {
            continue; /* nothing said yet; or nothing it decides is drawn at 1x */
        }
        h = (h ^ (uint64_t)(i * 2 + (s_verdict[i] == 2u ? 1 : 0))) * 1099511628211ull;
    }
    /* the states the checks are judged under that no verdict of the table
       holds: the second-source guard's level (rd_flat_hw.h; the flat check
       sets it), the destination read's form, the scene's samples and, after
       the fog's own check, the depth path it chose */
    if (id > RD_CHECK_FLAT_HW && rd__flat_hw_guard_level() > 0) {
        h = foldWord(h, any ? 128u : (uint64_t)rd__flat_hw_guard_level());
    }
    if (g_rd.inited) {
        const uint32_t samples = rd_aa_samples(rd__aa_requested());
        h = foldWord(h, 256u + (uint64_t)g_rd.dstMode);
        if (samples > 1u) {
            h = foldWord(h, 512u + samples);
        }
        if (id > RD_CHECK_FOG) {
            h = foldWord(h, 1024u + (uint64_t)g_rd.fogPath * 2u + (g_rd.msaaBlocked ? 1u : 0u));
        }
    }
    return h;
}

uint64_t rd__checks_digest(void)
{
    return digest(running() >= 0 ? running() : RD_CHECK_COUNT, false);
}

uint64_t rd__checks_digest_any(void)
{
    return digest(running() >= 0 ? running() : RD_CHECK_COUNT, true);
}

uint64_t rd__checks_digest_of(int i, bool any)
{
    return digest(i, any);
}

bool rd__check_holds(int i, bool any, int level)
{
    const int now = rd__flat_hw_guard_level();
    return any ? i <= RD_CHECK_FLAT_HW || (level > 0) == (now > 0) : level == now;
}

int rd__check_verdict(int i)
{
    return s_verdict[i];
}

int rd__check_running(void)
{
    return running();
}

/* The checks of units that draw only where a frame target is above 1x: the
 * softening's SCENE into AA0 (a1x, its forms, fixed taps and two steps), its
 * composites applied in the reduction, the glow's fixed taps, the reduction in
 * float, the aura's rows.  At 1x nothing they decide is drawn, so they wait
 * (rd__checks_display_run); until then each unit is undecided, so off, and
 * its pipelines are not in the start-up set (rd__above1x_now) */
static const struct {
    RdCheckId id;
    const char *word; /* the unit's tests' word: its check runs at 1x too */
} kAbove1x[] = {
    {RD_CHECK_SOFT_FOLD, "ICO_RD_SOFT_FOLD"}, {RD_CHECK_A1X_HW, "ICO_RD_A1X_HW"},
    {RD_CHECK_A1X_FORM, "ICO_RD_A1X_FORM"},   {RD_CHECK_AA0_FIXED, "ICO_RD_AA0_FIXED"},
    {RD_CHECK_FX_BOX, "ICO_RD_FX_BOX"},       {RD_CHECK_REDUCE_FLOAT, "ICO_RD_REDUCE_FLOAT"},
    {RD_CHECK_AA0_ROWS, "ICO_RD_AA0_ROWS"},   {RD_CHECK_AURA_ROWS, "ICO_RD_AURA_ROWS"},
};

static bool above1xCheck(int i)
{
    for (size_t k = 0; k < sizeof(kAbove1x) / sizeof(kAbove1x[0]); k++) {
        if ((int)kAbove1x[k].id == i) {
            return true;
        }
    }
    return false;
}

bool rd__above1x_now(void)
{
    static const RdTargetId kT[] = {RD_TARGET_SCENE, RD_TARGET_DISPLAY, RD_TARGET_AA0,
                                    RD_TARGET_WORK0, RD_TARGET_FEED128};
    /* the tests' way to have everything at 1x too (no config key), and a test
       of one of the units (its word set) */
    for (size_t i = 0; i < sizeof(kAbove1x) / sizeof(kAbove1x[0]); i++) {
        if (getenv(kAbove1x[i].word) != NULL) {
            return true;
        }
    }
    const char *e = getenv("ICO_RD_ABOVE1X_WAIT");
    if (!g_rd.inited || (e != NULL && strcmp(e, "0") == 0)) {
        return true;
    }
    for (size_t i = 0; i < sizeof(kT) / sizeof(kT[0]); i++) {
        const RdTargetRec *t = rd__target_rec(rd_target(kT[i]).id);
        if (t != NULL && (t->sx != 1.0f || t->sy != 1.0f)) {
            return true;
        }
    }
    return false;
}

/* whether check i waits for a picture above 1x */
static bool waitsAbove1x(int i)
{
    for (size_t k = 0; k < sizeof(kAbove1x) / sizeof(kAbove1x[0]); k++) {
        if ((int)kAbove1x[k].id == i) {
            /* the fold's check is also what raises the back end's second-source
               guard (rd_flat_hw.h, judged just before it): not left where
               that is on */
            const bool guards = i == RD_CHECK_SOFT_FOLD && rd__flat_hw_guard_level() > 0;
            s_waits[i] = !guards && !rd__above1x_now();
            return s_waits[i];
        }
    }
    return false;
}

static void waitsLine(void)
{
    char names[256] = "";
    size_t at = 0;
    int n = 0;
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        if (s_waits[i]) {
            const int k =
                snprintf(names + at, sizeof(names) - at, "%s%s", n ? ", " : "", kChecks[i].name);
            at += k > 0 && (size_t)k < sizeof(names) - at ? (size_t)k : 0u;
            n++;
        }
    }
    if (n) {
        rd__log("start-up checks: %d not run at 1x, where nothing they decide is drawn (%s): they "
                "run, and their pipelines are made, when the picture first goes above 1x",
                n, names);
    }
}

uint32_t rd__checks_above1x_waiting(void)
{
    uint32_t n = 0;
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        n += s_waits[i] ? 1u : 0u;
    }
    return n > 0u && g_rd.hasDevice && rd__above1x_now() ? n : 0u;
}

/* whether a display change runs check i now: it waited for a picture above
   1x, or SCENE's new size or sample count asks for it again (rd_fog_path.c);
   not one that would only be put off at 1x or that the tests left out */
static bool dueNow(int i, bool above)
{
    if (above && s_waits[i]) {
        return checkNamedQuiet(i);
    }
    if (!rd__scene_check_due(i)) {
        return false;
    }
    return kChecks[i].fn == NULL ||
           (checkNamedQuiet(i) &&
            !(above1xCheck(i) && !rd__above1x_now() && rd__flat_hw_guard_level() == 0));
}

bool rd__check_waits(RdCheckId id)
{
    return id >= 0 && id < RD_CHECK_COUNT && s_waits[id];
}

/* rd.h rd_set_late_check_fn: the window's crash record */
static void (*s_lateFn)(const char *name);

void rd_set_late_check_fn(void (*fn)(const char *name))
{
    s_lateFn = fn;
}

/* the check of a display change about to begin, until it is known to run:
   a kept result says nothing */
static const char *s_lateName;
static bool s_lateSaid;

static void lateEnd(void)
{
    if (s_lateSaid && s_lateFn != NULL) {
        s_lateFn(NULL);
    }
    s_lateSaid = false;
}

static bool s_lateRan;      /* the check of a display change ran */
static char s_lateWhy[240]; /* and why no kept result was taken for it, "" nothing to say */

void rd__check_will_run(const char *why)
{
    s_under.ranAll++;
    if (s_lateName != NULL) {
        s_lateRan = true;
        snprintf(s_lateWhy, sizeof(s_lateWhy), "%s", why != NULL ? why : "");
        if (s_lateFn != NULL) {
            s_lateFn(s_lateName); /* a run that ends in it: named at the next start */
            s_lateSaid = true;
        }
    }
    s_lateName = NULL;
}

void rd__checks_kept_note(bool kept)
{
    s_keptOne = kept;
}

static bool dueNow(int i, bool above);

bool rd__check_display_due(int i)
{
    return dueNow(i, rd__checks_above1x_waiting() > 0u);
}

double rd__checks_expect_ms(const bool *runs)
{
    const bool above = rd__checks_above1x_waiting() > 0u;
    uint32_t tw, th, have = 0, lack = 0;
    double all = 0.0;
    sceneSize(&tw, &th);
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        if (!runs[i] || !dueNow(i, above)) {
            continue;
        }
        if (!(s_cost[i].ms > 0.0) || !(s_cost[i].texels > 0.0)) {
            lack++; /* never run here: as long as the others are on average */
            continue;
        }
        all += rd__check_cost_at((double)tw * (double)th, s_cost[i].ms, s_cost[i].texels,
                                 s_cost[i].wasMs, s_cost[i].wasTexels);
        have++;
    }
    return have ? all * (double)(have + lack) / (double)have : 0.0;
}

/* the checks a display change runs with no kept result to ask for (neither
   rd_check_kept.h nor rd_check_record.h, which say when one runs) */
static bool alwaysRuns(int i)
{
    switch (i) {
    case RD_CHECK_A1X_FORM:
    case RD_CHECK_AA0_FIXED:
    case RD_CHECK_FX_BOX:
    case RD_CHECK_AA0_ROWS:
    case RD_CHECK_AURA_ROWS:
        return true;
    default:
        return false;
    }
}

uint32_t rd__checks_display_due(void)
{
    const bool above = rd__checks_above1x_waiting() > 0u;
    uint32_t n = 0;
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        n += dueNow(i, above) ? 1u : 0u;
    }
    return n;
}

void rd__checks_display_run(uint32_t base, uint32_t pipelines, double pipelinesMs,
                            RdDisplayChecks *out)
{
    const bool above = rd__checks_above1x_waiting() > 0u;
    const uint32_t n = rd__checks_display_due();
    memset(out, 0, sizeof(*out));
    if (n == 0u) {
        (void)rd__scene_checks_end();
        return;
    }
    /* behind the display change's progress screen, whose count goes on from
       the pipelines' (base): it moves between two of them, and the watchdog
       hears of each.  In the table's order, as a start at this size runs
       them: each is judged under the verdicts a start would have by then */
    char parts[640] = "";
    size_t at = 0;
    static char ran[2600];
    size_t ranAt = 0;
    uint32_t done = 0;
    ran[0] = '\0';
    const double t0 = rd__now_ms();
    uint32_t waited = 0;
    bool stop = rd__display_progress(base, base + n) != 0;
    rd__ckr_hold(true); /* the kept results' file read and written once */
    for (int i = 0; i < RD_CHECK_COUNT && !rhi_device_lost(); i++) {
        if (!dueNow(i, above)) {
            continue;
        }
        const bool scene = rd__scene_check_due(i);
        if (stop && !scene) {
            continue; /* the game is closing: its unit stays undecided, so off */
        }
        const double t = rd__now_ms();
        const bool first = s_waits[i];
        waited += first ? 1u : 0u;
        s_waits[i] = false;
        s_lateName = kChecks[i].name;
        s_lateRan = false;
        s_lateWhy[0] = '\0';
        if (alwaysRuns(i)) {
            rd__check_will_run(first ? NULL : "again: no result of it is kept");
        }
        uint32_t took0 = 0, ran0 = 0, took1 = 0, ran1 = 0;
        rd__ckr_counts(&took0, &ran0);
        s_keptOne = false;
        if (scene) {
            rd__scene_check_run(i);
        } else {
            rd__checks_run((RdCheckId)i, (RdCheckId)i, NULL);
        }
        s_lateName = NULL;
        rd__ckr_counts(&took1, &ran1);
        const bool kept = s_keptOne || (took1 != took0 && ran1 == ran0);
        out->kept += kept ? 1u : 0u;
        out->run += !kept && s_lateRan ? 1u : 0u;
        done++; /* the rest had nothing to run: not asked for here */
        const double ms = rd__now_ms() - t;
        if (ms > out->longestMs) {
            out->longestMs = ms;
            out->longest = kChecks[i].name;
        }
        if (!kept && s_lateRan) {
            costNote(i, ms);
            const int k = snprintf(ran + ranAt, sizeof(ran) - ranAt, "%s%s %.1f ms%s%s%s",
                                   ranAt ? ", " : "", kChecks[i].name, ms, s_lateWhy[0] ? " (" : "",
                                   s_lateWhy, s_lateWhy[0] ? ")" : "");
            ranAt += k > 0 && (size_t)k < sizeof(ran) - ranAt ? (size_t)k : 0u;
        }
        if (waited) {
            const int k = snprintf(parts + at, sizeof(parts) - at, "%s%s %.1f", at ? ", " : "",
                                   kChecks[i].name, ms);
            at += k > 0 && (size_t)k < sizeof(parts) - at ? (size_t)k : 0u;
        }
        if (done < n) { /* the last step's end: the caller's (its pipelines) */
            stop = rd__display_progress(base + done, base + n) != 0 || stop;
        }
    }
    rd__ckr_hold(false);
    if (!rhi_device_lost()) {
        lateEnd();
    }
    out->ms = rd__now_ms() - t0;
    if (ran[0] != '\0') {
        rd__log("display change: the checks that ran: %s; %u taken from kept results, %u with "
                "nothing to run",
                ran, out->kept, done - out->run - out->kept);
    }
    if (waited) {
        rd__log("start-up checks: the first picture above 1x prepared in %.1f ms: %u pipelines "
                "%.1f ms, %u checks %.1f ms, %u of them waited for it (%s)",
                pipelinesMs + out->ms, pipelines, pipelinesMs, done, out->ms, waited, parts);
    }
    if (!rd__scene_checks_end()) {
        rd__checks_round_end("the first picture above 1x");
    }
}

static void runRange(RdCheckId first, RdCheckId last, void (*name)(const char *), bool pulsed)
{
    const bool outer = first >= 0 && first < RD_CHECK_COUNT && !kChecks[first].nested;
    for (int i = (int)first; i >= 0 && i <= (int)last && i < RD_CHECK_COUNT; i++) {
        if (kChecks[i].fn == NULL || (outer && kChecks[i].nested)) {
            continue;
        }
        if (!checkNamed(i) || waitsAbove1x(i)) {
            continue;
        }
        if (pulsed) {
            rd__start_pulse_nested(kChecks[i].name);
        }
        if (name != NULL && kChecks[i].hook != NULL) {
            name(kChecks[i].hook);
        }
        rd__check_begin((RdCheckId)i);
        s_verdict[i] = 0; /* nothing judged under what is being judged again */
        if (!runsOthers(i)) {
            rd__kept_begin(i);
        }
        const bool ok = kChecks[i].fn();
        s_keptOne = !runsOthers(i) && rd__kept_end(i, ok);
        rd__check_end((RdCheckId)i);
        s_verdict[i] = ok ? 2u : 1u;
    }
}

void rd__checks_run(RdCheckId first, RdCheckId last, void (*name)(const char *))
{
    runRange(first, last, name, false);
}

void rd__checks_run_pulsed(RdCheckId first, RdCheckId last)
{
    runRange(first, last, NULL, true);
}

void rd__check_probe_begin(RdCheckId id)
{
    lock();
    s_c.probe = id >= 0 && id < RD_CHECK_COUNT && s_c.depth > 0 ? (int)id : -1;
    unlock();
}

void rd__check_probe_end(void)
{
    lock();
    s_c.probe = -1;
    unlock();
}

/* a unit's own: one of its checks open (any depth; while a probe runs, the
   probe's alone: the host's unit waits too), its check drawn as a probe, or
   its last ended */
static bool ownTurn(int unit)
{
    if (s_c.ended[unitLast(unit)] || (s_c.probe >= 0 && unitOf(s_c.probe) == unit)) {
        return true;
    }
    if (s_c.probe >= 0) {
        return false;
    }
    for (int d = 0; d < s_c.depth && d < DEPTH_MAX; d++) {
        if (unitOf(s_c.stack[d]) == unit) {
            return true;
        }
    }
    return false;
}

/* 0 module, 1 pipeline made or asked for, 2 draw */
static void violation(int unit, int kind, const char *what)
{
    if (!s_c.watch || s_c.firstEnded || unit < 0 || ownTurn(unit)) {
        return;
    }
    const int where = s_c.probe >= 0 ? s_c.probe : running();
    const bool between = s_c.began[unit];
    Pair *p = NULL;
    for (int i = 0; i < s_c.npairs && !p; i++) {
        if (s_c.pairs[i].unit == unit && s_c.pairs[i].where == where) {
            p = &s_c.pairs[i];
        }
    }
    bool fresh = false;
    if (!p && s_c.npairs < PAIRS_MAX) {
        p = &s_c.pairs[s_c.npairs++];
        memset(p, 0, sizeof(*p));
        p->unit = unit;
        p->where = where;
        p->between = between;
        snprintf(p->first, sizeof(p->first), "%s", what);
        fresh = true;
    }
    if (where >= 0) {
        s_c.during++;
    } else {
        s_c.outside++;
    }
    if (p) {
        p->modules += kind == 0;
        p->pipelines += kind == 1;
        p->draws += kind == 2;
    }
    if (fresh && where >= 0) {
        /* during another unit's check: said at once (the fault rc39's
           native check would have named) */
        static const char *const kKind[3] = {"made the module", "made or asked for a pipeline of",
                                             "drew through a pipeline of"};
        char line[320];
        snprintf(line, sizeof(line),
                 "start-up checks: %s %s %s during the %s check, %s (reported once a unit and "
                 "check)",
                 rd__checks_unit_name(unit), kKind[kind], what, kChecks[where].name,
                 between ? "between its own checks" : "before its turn");
        unlock();
        rd__log("%s", line);
        lock();
    }
}

static const char *keyName(uint8_t vs, uint8_t fs, char *buf, size_t size)
{
    for (size_t i = 0; i < sizeof(kFsOwners) / sizeof(kFsOwners[0]); i++) {
        if (kFsOwners[i].fs == fs) {
            return kFsOwners[i].name;
        }
    }
    snprintf(buf, size, "the native draw's vertex shader %u (pixel entry %u)", (unsigned)vs,
             (unsigned)fs);
    return buf;
}

void rd__checks_note_module_slow(const char *name)
{
    lock();
    const int r = running();
    if (r >= 0) {
        s_c.modules[r]++;
    }
    violation(rd__checks_unit_of_module(name), 0, name != NULL ? name : "?");
    unlock();
}

void rd__checks_note_pipeline_slow(uint8_t vs, uint8_t fs, bool made)
{
    lock();
    const int r = running();
    if (r >= 0) {
        if (made) {
            s_c.pipelines[r]++;
        } else {
            s_c.draws[r]++;
        }
    }
    const int unit = rd__checks_unit_of_key(vs, fs);
    if (unit >= 0 && s_c.watch && !s_c.firstEnded && !ownTurn(unit)) {
        char buf[64];
        violation(unit, made ? 1 : 2, keyName(vs, fs, buf, sizeof(buf)));
    }
    unlock();
}

void rd__checks_note_rhi_slow(int kind)
{
    lock();
    const int r = running();
    if (r >= 0 && kind == RHI_CREATE_BUFFER) {
        s_c.buffers[r]++;
    }
    unlock();
}

void rd__checks_counts(uint32_t *during, uint32_t *outside, uint32_t *outOfOrder)
{
    lock();
    *during = s_c.during;
    *outside = s_c.outside;
    *outOfOrder = s_c.outOfOrder;
    unlock();
}

/* appends to out at *at (the line's tail cut when it is full) */
static void put(char *out, size_t size, size_t *at, const char *fmt, ...)
{
    if (*at >= size) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(out + *at, size - *at, fmt, ap);
    va_end(ap);
    *at += n > 0 ? (size_t)n : 0u;
    if (*at >= size) {
        *at = size;
    }
}

void rd__checks_round_end(const char *why)
{
    if (!s_c.firstEnded) {
        waitsLine();
        rd__ckr_line();   /* the kept results this start took (rd_check_record.h) */
        rd__plan_known(); /* the size the start checked */
    }
    lock();
    if (!s_c.roundOpen) {
        unlock();
        return;
    }
    static char sizes[1024], times[4096], made[1536];
    size_t a = 0, b = 0, c = 0;
    sizes[0] = times[0] = made[0] = '\0';
    int ran = 0;
    double total = 0.0;
    /* the sizes: each run of checks begun at one SCENE size, said once
       when every check had the same */
    int groupFirst[RD_CHECK_COUNT], groupLast[RD_CHECK_COUNT], groupN[RD_CHECK_COUNT];
    int groups = 0;
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        if (!s_c.began[i]) {
            continue;
        }
        ran++;
        total += s_c.ms[i];
        const int g = groups - 1;
        if (g >= 0 && s_c.tw[groupFirst[g]] == s_c.tw[i] && s_c.th[groupFirst[g]] == s_c.th[i]) {
            groupLast[g] = i;
            groupN[g]++;
        } else {
            groupFirst[groups] = groupLast[groups] = i;
            groupN[groups] = 1;
            groups++;
        }
    }
    for (int g = 0; g < groups; g++) {
        const int f = groupFirst[g];
        if (groups == 1) {
            put(sizes, sizeof(sizes), &a, "%ux%u texels (every one)", s_c.tw[f], s_c.th[f]);
        } else {
            put(sizes, sizeof(sizes), &a, "%s%ux%u texels (%s to %s: %d)", g ? ", " : "", s_c.tw[f],
                s_c.th[f], kChecks[f].name, kChecks[groupLast[g]].name, groupN[g]);
        }
    }
    if (groups == 0) {
        put(sizes, sizeof(sizes), &a, "none");
    }
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        if (!s_c.began[i]) {
            continue;
        }
        put(times, sizeof(times), &b, "%s%s %.1f", b ? ", " : "", kChecks[i].name, s_c.ms[i]);
        if (s_c.pipelines[i] || s_c.buffers[i] || s_c.modules[i]) {
            put(times, sizeof(times), &b, " (");
            const char *sep = "";
            if (s_c.pipelines[i]) {
                put(times, sizeof(times), &b, "%u pipelines", s_c.pipelines[i]);
                sep = ", ";
            }
            if (s_c.buffers[i]) {
                put(times, sizeof(times), &b, "%s%u buffers", sep, s_c.buffers[i]);
                sep = ", ";
            }
            if (s_c.modules[i]) {
                put(times, sizeof(times), &b, "%s%u modules", sep, s_c.modules[i]);
            }
            put(times, sizeof(times), &b, ")");
        }
    }
    const bool first = !s_c.firstEnded;
    int outsidePairs = 0;
    for (int i = 0; first && i < s_c.npairs; i++) {
        const Pair *p = &s_c.pairs[i];
        if (p->where != OUTSIDE) {
            continue;
        }
        put(made, sizeof(made), &c, "%s%s", outsidePairs ? "; " : "",
            rd__checks_unit_name(p->unit));
        const char *sep = " ";
        if (p->modules) {
            put(made, sizeof(made), &c, "%s%u module%s", sep, p->modules,
                p->modules == 1 ? "" : "s");
            sep = ", ";
        }
        if (p->pipelines) {
            put(made, sizeof(made), &c, "%s%u pipeline%s", sep, p->pipelines,
                p->pipelines == 1 ? "" : "s");
            sep = ", ";
        }
        if (p->draws) {
            put(made, sizeof(made), &c, "%s%u draw%s", sep, p->draws, p->draws == 1 ? "" : "s");
        }
        put(made, sizeof(made), &c, " (%s first%s)", p->first,
            p->between ? ", between its own checks" : "");
        outsidePairs++;
    }
    /* the start's round: a check of the table with a function of its own
       (not one an outer check runs) that no range reached (rd__checks_run's
       callers): its unit is never decided */
    static char never[512];
    size_t nv = 0;
    never[0] = '\0';
    for (int i = 0; first && i < RD_CHECK_COUNT; i++) {
        if (kChecks[i].fn != NULL && !kChecks[i].nested && !s_c.began[i]) {
            put(never, sizeof(never), &nv, "%s%s", nv ? ", " : "", kChecks[i].name);
        }
    }
    const uint32_t during = s_c.during, outside = s_c.outside, order = s_c.roundOrder;
    const bool watch = s_c.watch && first;
    s_c.roundOpen = false;
    s_c.round++;
    if (first) {
        s_c.firstEnded = true;
    }
    s_c.depth = 0;
    __atomic_store_n(&g_rdChecksOn, 0, __ATOMIC_RELEASE);
    unlock();
    char rule[256];
    if (watch) {
        snprintf(rule, sizeof(rule),
                 "%u made or drawn by a unit during another's check, %u outside every check "
                 "before the unit's turn",
                 during, outside);
    } else {
        snprintf(rule, sizeof(rule), "%s",
                 first ? "the turn rule not watched (a release build: a release candidate's or a "
                         "debug build watches it)"
                       : "the turn rule watched in the first round alone");
    }
    rd__log("start-up checks%s%s: %d of %d in the fixed order (rd_start_checks.h) at SCENE %s | "
            "%u out of order | %s",
            first ? "" : " again: ", first ? "" : (why ? why : "a re-run"), ran, RD_CHECK_COUNT,
            sizes, order, rule);
    rd__log("start-up checks%s: their times (ms of its own, the checks inside it apart; what it "
            "made): %s | %.1f ms in all",
            first ? "" : " again", times, total);
    if (nv != 0u) {
        rd__log("start-up checks: never begun in the start's round though run from the table (no "
                "rd__checks_run range reaches them, their units never decided): %s",
                never);
    }
    if (watch) {
        rd__log("start-up checks: made or drawn before the unit's turn outside every check (the "
                "renderer's start, the pipeline set): %s",
                outsidePairs ? made : "none");
    }
}

bool rd__checks_quiet(RdCheckId own)
{
    if (!__atomic_load_n(&g_rdChecksOn, __ATOMIC_ACQUIRE) || own < 0 || own >= RD_CHECK_COUNT) {
        return false; /* play: no round open (the fast path of every draw) */
    }
    lock();
    const int top = running();
    const bool quiet = top >= 0 && unitOf(top) != unitOf((int)own);
    unlock();
    return quiet;
}

bool rd__checks_idle(void)
{
    lock();
    const bool idle = s_c.depth == 0;
    unlock();
    return idle;
}

uint32_t rd__checks_begun(void)
{
    lock();
    const uint32_t n = s_c.begunAll;
    unlock();
    return n;
}

void rd_start_checks_count(uint32_t *begun, uint32_t *all)
{
    if (begun != NULL) {
        *begun = rd__checks_begun();
    }
    if (all != NULL) {
        *all = RD_CHECK_COUNT;
    }
}
