/* shaders_table_test.c: every entry of the embedded table compiled for both
 * targets: SPIR-V with its magic number, DXIL as a signed DXBC container
 * (none when the table is built with ICO_SHADERS_DXIL=OFF),
 * known stage and entry, unique names. The compile itself is the build
 * (a wrong shader fails ninja with DXC's message); this checks what was
 * embedded. */
#include "shaders_gen.h"
#include <stdio.h>
#include <string.h>

static const char *const expected[] = {
    "blend_int_ps",     "blend_int_vs",     "blit_depth_ps",    "blit_ps",
    "blit_vs",          "box_reduce_ps",    "camera_probe_ps",  "crt_bloom_ps",
    "crt_blur_ps",      "crt_ps",           "crt_vs",           "date_snap_ps",
    "fog_lut_ps",       "font_ps",          "font_sheet_ps",    "fx_rect_vs",
    "fx_sprite_ps",     "sprite_aa1_ps",    "sprite_aa1_ui_vs", "sprite_aa1_world_vs",
    "sprite_ps",        "sprite_stq_ps",    "sprite_stq_ui_vs", "sprite_stq_world_vs",
    "sprite_texa_ps",   "sprite_ui_vs",     "sprite_world_vs",  "vu_grid_lit_vs",
    "vu_grid_spec_vs",  "vu_grid_vs",       "vu_lit_spec_vs",   "vu_lit_vs",
    "vu_particle_vs",   "vu_prelit_vs",     "vu_probe_ps",      "vu_ps",
    "vu_reflect_vs",    "vu_skin_debug_vs", "vu_skin_spec_vs",  "vu_skin_vs",
    "vu_texa_ps",       "wrap_acc_ps",      "wrap_resolve_ps",  "yuv_field_ps",
    "yuv_ps",           "yuv_vs",           "shadow_count_ps", /* the shadow count in one draw (rd_shadow_one.c) */
    "depth_down_ps",    /* the lamps' WORK2 depth at the GS frame's size (rd_lamps.c) */
    "depth_down_ms_ps", /* the same per sample (rd_lamps.c RD_LAMPS_LOWRESMS) */
    "fx_glowblur_ps",   /* the glow's blur chain in two passes (rd_glow_blur.c) */
    "flick_tiles_ps",   /* a release candidate's flicker watch (rd_live_flick.c) */
};

/* the screen-prim triangles with their colour and STQ planes
 * (rd_screen_planes.c, sprite.hlsl's planes build ICO_SPRITE_PLANES): the
 * vertex entries and the pixel entries built again, with their twins */
static const char *const expectedPlanes[] = {
    "sprite_plane_ui_vs",
    "sprite_plane_world_vs",
    "sprite_stq_plane_ui_vs",
    "sprite_stq_plane_world_vs",
    "sprite_ps_planes",
    "sprite_ps_planes_nodual",
    "sprite_ps_planes_dstrov",
    "sprite_ps_planes_dstatt",
    "sprite_texa_ps_planes",
    "sprite_texa_ps_planes_nodual",
    "sprite_texa_ps_planes_dstrov",
    "sprite_texa_ps_planes_dstatt",
    "sprite_stq_ps_planes",
    "sprite_stq_ps_planes_nodual",
    "sprite_stq_ps_planes_dstrov",
    "sprite_stq_ps_planes_dstatt",
};

/* the staticBlur sprites' UINT-view twin (fx_sprite.hlsl ICO_UINT_SRC; rd_replay.c doBlurSpriteDraw) */
static const char *const expectedUint[] = {"fx_sprite_u_ps"};

/* the tiler passes (rd_replay_tiler.c): DATE's stencil bit, the fog's local read, the folded blur
 * pair and two pairs in one pass */
static const char *const expectedTiler[] = {"date_clear_ps",    "date_stencil_ps",
                                            "fog_lut_local_ps", "fog_lut_local_ps_nodual",
                                            "fx_blur2_ps",      "fx_blur4_ps"};

/* the pixel-diet builds: vu_ps and vu_texa_ps without the planes' inputs
 * (ICO_VU_NO_PLANES, with their two-pass twins, and vu_np_ps's attachment
 * read twin for GS state as shader data, port/render/rd_uber.c) and
 * fx_sprite_ps's frame-size and local-read forms (ICO_FX_FRAME,
 * ICO_FX_DST_LOCAL), fx_frame_ps for the glow's paste alone (ICO_FX_PASTE;
 * port/render/rd_paste_spec.c) and sprite_ps for the shadow composites and
 * levels alone (ICO_SPRITE_COMP; port/render/rd_comp_spec.c), with its
 * two-pass twin (ICO_NO_DUAL), its DATE form (ICO_SPRITE_COMP_DATE) with
 * its twin, and fx_sprite_ps for the reduction alone at
 * scale 1 (ICO_FX_REDUCE; port/render/rd_reduce_spec.c), and sprite_ps for
 * the reduction's hardware sprite above 1x (ICO_SPRITE_REDUCE;
 * port/render/rd_reduce_hw.c) with its two-pass twin, and fx_sprite_ps for
 * the motion blur alone (ICO_FX_MBLUR; port/render/rd_mblur_spec.c), and
 * fx_sprite_ps for the constant fold alone (ICO_FX_CONST;
 * port/render/rd_const_spec.c), and fog_lut_ps after the crack fill in the
 * fog's own pass (FOG_CRACK; port/render/rd_fog_one.c) with its two-pass
 * twin, and the motion blur's alone on the local read (ICO_FX_MBLUR with
 * ICO_FX_DST_LOCAL; port/render/rd_mblur_local.c), and sprite_ps for an
 * untextured screen draw (ICO_SPRITE_FLAT; port/render/rd_flat_hw.c) with
 * its two-pass twin, and fx_frame_ps for the glow's mask alone (ICO_FX_FRAME
 * with ICO_FX_MASK; port/render/rd_mask_spec.c), sprite_ps above 1x
 * (ICO_SPRITE_A1X; port/render/rd_a1x_hw.c) with its two-pass twin, and
 * fx_sprite_ps without the blend or the destination read (ICO_FX_PLAIN;
 * port/render/rd_fx_plain.c), and fx_mblur_ps with the motion blur's forms
 * (ICO_FX_MB_FORMS; port/render/rd_mblur_forms.c) and its three gathers'
 * entry (fx_mblur_gather.hlsl; port/render/rd_mblur_gather.c), and fx_sprite_ps with the
 * blend and the destination read held on (ICO_FX_BLEND;
 * port/render/rd_fx_blend.c), and vu_np_ps's lean builds for list 0's world
 * (ICO_VU_LEAN: one entry a form of the alpha test and FBA, each with its
 * two-pass twin, and the two-pass colour and alpha passes' entries,
 * ICO_VU_LEAN_ROLE; port/render/rd_vu_lean.c), and one entry a form of the
 * softening's SCENE into AA0 (ICO_A1X_FORM; port/render/rd_a1x_form.c) and
 * of the motion blur (ICO_FX_MB_FORM; port/render/rd_mblur_forms.c), and
 * fx_plain_ps with the area box at fixed taps (ICO_FX_BOX;
 * port/render/rd_fx_box.c), and the straight-line entries of the aura's
 * paste and the motion blur (fx_straight.hlsl; port/render/rd_fx_straight.c),
 * the fog's one case (fog_straight.hlsl; port/render/rd_fog_straight.c) and
 * its form by the depth test (port/render/rd_fog_ztest.c), and
 * the screen sprites, the fold and the present (sprite_straight.hlsl,
 * blit_straight.hlsl; port/render/rd_sprite_straight.c: the reduction with
 * the fades fold, sprite_straight_tex_fades_ps, with its two-pass twin among
 * them), and the rc bench's
 * probe draws (adreno_probe.hlsl; port/render/rd_adreno_rows.c) and reduction rows
 * (reduce_rows.hlsl; port/render/rd_reduce_rows.c), and the reduction's draw in float
 * (reduce_float.hlsl; port/render/rd_reduce_float.c), and the rc bench's vertex fetch rows
 * (vfetch_probe.hlsl; port/render/rd_vfetch_rows.c) */
static const char *const expectedDiet[] = {"vu_np_ps",
                                           "vu_source_ps",
                                           "vu_source_ps_nodual",
                                           "vu_source_lean_ps",
                                           "vu_source_lean_ps_nodual",
                                           "vu_np_ps_nodual",
                                           "vu_texa_np_ps",
                                           "vu_texa_np_ps_nodual",
                                           "fx_frame_ps",
                                           "fx_local_ps",
                                           "vu_np_ps_dstatt",
                                           "fx_paste_ps",
                                           "sprite_comp_ps",
                                           "sprite_comp_ps_nodual",
                                           "sprite_comp_date_ps",
                                           "sprite_comp_date_ps_nodual",
                                           "vu_texa_np_ps_dstatt",
                                           "fx_reduce_ps",
                                           "sprite_reduce_ps",
                                           "sprite_reduce_ps_nodual",
                                           "fx_mblur_ps",
                                           "fx_const_ps",
                                           "fog_crack_ps",
                                           "fog_crack_ps_nodual",
                                           "fx_local_mblur_ps",
                                           "fx_local_straight_aura_ps",
                                           "sprite_flat_ps",
                                           "sprite_flat_ps_nodual",
                                           "fx_mask_ps",
                                           "sprite_a1x_ps",
                                           "sprite_a1x_ps_nodual",
                                           "fx_plain_ps",
                                           "fx_blend_ps",
                                           "fx_mblur_forms_ps",
                                           "fx_mblur_gather_ps",
                                           "vu_np_lean_nd_ps",
                                           "vu_np_lean_nd_ps_nodual",
                                           "vu_np_lean_nd_fba_ps",
                                           "vu_np_lean_nd_fba_ps_nodual",
                                           "vu_np_lean_s_ps",
                                           "vu_np_lean_s_ps_nodual",
                                           "vu_np_lean_s_fba_ps",
                                           "vu_np_lean_s_fba_ps_nodual",
                                           "vu_np_lean_a_ps",
                                           "vu_np_lean_a_ps_nodual",
                                           "vu_np_lean_a_fba_ps",
                                           "vu_np_lean_a_fba_ps_nodual",
                                           "vu_np_lean_b_ps",
                                           "vu_np_lean_b_ps_nodual",
                                           "vu_np_lean_b_fba_ps",
                                           "vu_np_lean_b_fba_ps_nodual",
                                           "vu_np_lean_nd_col_ps_nodual",
                                           "vu_np_lean_s_col_ps_nodual",
                                           "vu_np_lean_a_col_ps_nodual",
                                           "vu_np_lean_b_col_ps_nodual",
                                           "vu_np_lean_nd_alp_ps_nodual",
                                           "vu_np_lean_nd_fba_alp_ps_nodual",
                                           "vu_np_lean_s_alp_ps_nodual",
                                           "vu_np_lean_s_fba_alp_ps_nodual",
                                           "vu_np_lean_a_alp_ps_nodual",
                                           "vu_np_lean_a_fba_alp_ps_nodual",
                                           "vu_np_lean_b_alp_ps_nodual",
                                           "vu_np_lean_b_fba_alp_ps_nodual",
                                           "sprite_a1x_loads_ps",
                                           "sprite_a1x_loads_ps_nodual",
                                           "sprite_a1x_pairs_ps",
                                           "sprite_a1x_pairs_ps_nodual",
                                           "sprite_a1x_quads_ps",
                                           "sprite_a1x_quads_ps_nodual",
                                           "sprite_a1x_fixed_240x206_ps",
                                           "sprite_a1x_fixed_240x206_ps_nodual",
                                           "sprite_a1x_fixed_239x180_ps",
                                           "sprite_a1x_fixed_239x180_ps_nodual",
                                           "sprite_a1x_fixed_380x161_ps",
                                           "sprite_a1x_fixed_380x161_ps_nodual",
                                           "fx_mblur_direct_ps",
                                           "fx_mblur_two_ps",
                                           "fx_mblur_one_ps",
                                           "fx_box9x13_ps",
                                           "fx_straight_aura_ps",
                                           "fx_straight_mblur_ps",
                                           "fog_straight_ps",
                                           "try_fog_up_ps",
                                           "sprite_straight_tex_ps",
                                           "sprite_straight_tex_ps_nodual",
                                           "sprite_straight_tex_fix_ps",
                                           "sprite_straight_tex_fix_ps_nodual",
                                           "sprite_straight_date_gt_ps",
                                           "sprite_straight_date_gt_ps_nodual",
                                           "sprite_straight_date_gt_asf_ps_nodual",
                                           "sprite_straight_flat_ps",
                                           "sprite_straight_flat_ps_nodual",
                                           "sprite_straight_flat_fix_ps",
                                           "sprite_straight_flat_fix_ps_nodual",
                                           "sprite_straight_flat_asf_ps_nodual",
                                           "blit_copy_ps",
                                           "blit_copy_tone_ps",
                                           "soft_fold_one_ps",
                                           "soft_fold_two_ps",
                                           "fx_paste_straight_ps",
                                           "fx_mask_straight_ps",
                                           "fx_const_straight_ps",
                                           "aa0_rows9_ps",
                                           "aa0_rows13_ps",
                                           "aa0_col8_ps",
                                           "aa0_col8_ps_nodual",
                                           "aa0_col13_ps",
                                           "aa0_col13_ps_nodual",
                                           "adreno_const_ps",
                                           "adreno_point_ps",
                                           "adreno_bilinear_ps",
                                           "reduce_row_copy_ps",
                                           "reduce_row_copy_dual_ps",
                                           "reduce_row_load_ps",
                                           "reduce_row_float_ps",
                                           "reduce_row_const_uv_ps",
                                           "reduce_row_const_ps",
                                           "reduce_float_tex_ps",
                                           "reduce_float_fades_ps",
                                           "reduce_float_copy_ps",
                                           "reduce_window_ps",
                                           "fx_aura_rows16_ps",
                                           "fx_aura_rows24_ps",
                                           "soft_fold_one_fades_ps",
                                           "soft_fold_two_fades_ps",
                                           "sprite_straight_tex_fades_ps",
                                           "sprite_straight_tex_fades_ps_nodual",
                                           "vu_np_pm_fba_nd_ps",
                                           "vu_np_pm_fba_nd_ps_nodual",
                                           "vu_np_pm_fba_s_ps",
                                           "vu_np_pm_fba_s_ps_nodual",
                                           "vu_np_pm_fba_a_ps",
                                           "vu_np_pm_fba_a_ps_nodual",
                                           "vu_np_pm_fba_b_ps",
                                           "vu_np_pm_fba_b_ps_nodual",
                                           "vu_np_pm_nd_ps",
                                           "vu_np_pm_s_ps",
                                           "vu_np_pm_a_ps",
                                           "vu_np_pm_b_ps",
                                           "vu_np_pm_lod_nd_ps",
                                           "vu_np_pm_lod_s_ps",
                                           "vu_np_pm_lod_a_ps",
                                           "vu_np_pm_lod_b_ps",
                                           "vu_np_pmfix_nd_ps",
                                           "vu_np_pmfix_s_ps",
                                           "vu_np_pmfix_a_ps",
                                           "vu_np_pmfix_b_ps",
                                           "vu_np_pmfix_lod_nd_ps",
                                           "vu_np_pmfix_lod_s_ps",
                                           "vu_np_pmfix_lod_a_ps",
                                           "vu_np_pmfix_lod_b_ps",
                                           "menu_tex_ps",
                                           "menu_tex_ps_nodual",
                                           "menu_sheet2_ps",
                                           "menu_sheet2_ps_nodual",
                                           "menu_sheet3_ps",
                                           "menu_sheet3_ps_nodual",
                                           "menu_sheet4_ps",
                                           "menu_sheet4_ps_nodual",
                                           "shadow_count_straight3_ps",
                                           "shadow_count_straight4_ps",
                                           "shadow_count_straight5_ps",
                                           "shadow_count_straight6_ps",
                                           "vu_pm_lod_s_ps",
                                           "vu_pm_lod_a_ps",
                                           "vu_pm_lod_b_ps",
                                           "vu_pmfix_lod_s_ps",
                                           "vu_pmfix_lod_a_ps",
                                           "vu_pmfix_lod_b_ps",
                                           "fx_paste_lean_ps",
                                           "fx_mblur_lean_ps",
                                           "vu_np_price_nd_ps",
                                           "vu_np_price_ps",
                                           "vu_np_price_early_ps",
                                           "fx_mblur_axis_ps",
                                           "vu_early_pm_s_ps",
                                           "vu_early_pm_a_ps",
                                           "vu_early_pm_b_ps",
                                           "vu_early_pm_lod_s_ps",
                                           "vu_early_pm_lod_a_ps",
                                           "vu_early_pm_lod_b_ps",
                                           "vu_early_pmfix_s_ps",
                                           "vu_early_pmfix_a_ps",
                                           "vu_early_pmfix_b_ps",
                                           "vu_early_pmfix_lod_s_ps",
                                           "vu_early_pmfix_lod_a_ps",
                                           "vu_early_pmfix_lod_b_ps",
                                           "vu_early_planes_pm_lod_s_ps",
                                           "vu_early_planes_pm_lod_a_ps",
                                           "vu_early_planes_pm_lod_b_ps",
                                           "vu_early_planes_pmfix_lod_s_ps",
                                           "vu_early_planes_pmfix_lod_a_ps",
                                           "vu_early_planes_pmfix_lod_b_ps",
                                           "vu_early_lean_s_ps",
                                           "vu_early_lean_s_fba_ps",
                                           "vu_early_lean_a_ps",
                                           "vu_early_lean_a_fba_ps",
                                           "vu_early_lean_b_ps",
                                           "vu_early_lean_b_fba_ps",
                                           "adreno_mb_d1_ps",
                                           "adreno_mb_d4_ps",
                                           "adreno_mb_s1_ps",
                                           "adreno_mb_full_ps",
                                           "snap_tile_quad_vs",
                                           "snap_tile_comp_ps",
                                           "snap_tile_comp_ps_nodual",
                                           "fx_aura_alpha_ps",
                                           "fx_aura_lerp_ps",
                                           "fx_frame_noload_ps",
                                           "vu_np_pm_nd_ps_nodual",
                                           "vu_np_pm_s_ps_nodual",
                                           "vu_np_pm_a_ps_nodual",
                                           "vu_np_pm_b_ps_nodual",
                                           "vu_np_pm_lod_nd_ps_nodual",
                                           "vu_np_pm_lod_s_ps_nodual",
                                           "vu_np_pm_lod_a_ps_nodual",
                                           "vu_np_pm_lod_b_ps_nodual",
                                           "vu_np_pmfix_nd_ps_nodual",
                                           "vu_np_pmfix_s_ps_nodual",
                                           "vu_np_pmfix_a_ps_nodual",
                                           "vu_np_pmfix_b_ps_nodual",
                                           "vu_np_pmfix_lod_nd_ps_nodual",
                                           "vu_np_pmfix_lod_s_ps_nodual",
                                           "vu_np_pmfix_lod_a_ps_nodual",
                                           "vu_np_pmfix_lod_b_ps_nodual",
                                           "vu_pm_lod_s_ps_nodual",
                                           "vu_pm_lod_a_ps_nodual",
                                           "vu_pm_lod_b_ps_nodual",
                                           "vu_pmfix_lod_s_ps_nodual",
                                           "vu_pmfix_lod_a_ps_nodual",
                                           "vu_pmfix_lod_b_ps_nodual",
                                           "fog_straight_ps_nodual",
                                           "fog_straight_zt_ps",
                                           "fog_straight_zt_ps_nodual",
                                           "vf_attr_vs",
                                           "vf_gather_vs",
                                           "vf_btex_vs",
                                           "vf_inst_vs",
                                           "vf_dead_vs",
                                           "vf_wide_vs",
                                           "vf_ps",
                                           "vf_wide_ps"};

/* Motion blur: Smooth's accumulator (fx_sprite.hlsl; port/render/rd_blur_smooth.c) */
static const char *const expectedSmooth[] = {"fx_acc_ps", "fx_acc_resolve_ps"};

/* the crack filler above 1x (blit.hlsl; port/render/rd_crack_fill.c), and its
 * straight-line entries a reach (crack_straight.hlsl; port/render/rd_crack_straight.c) */
static const char *const expectedCrack[] = {"crack_fill_ps", "crack_count_ps", "crack_fill1_ps",
                                            "crack_straight_22_ps", "crack_straight_32_ps"};

/* the shadow count's loads-only build (blit.hlsl SHADOW_COUNT_LOAD: no gather
 * in the module, for Direct3D's stencil view; port/render/rd_shadow_one.c) */
static const char *const expectedShadowLoad[] = {"shadow_count_load_ps"};

/* the aura's feedback read in two passes (fx_sprite.hlsl; port/render/rd_aura_box.c) */
static const char *const expectedAuraBox[] = {"fx_aura_rows_ps", "fx_aura_sum_ps"};

/* the present's box blit with the colour adjustment (blit.hlsl, tone.hlsli;
 * port/render/rd_tone.h) */
static const char *const expectedTone[] = {"blit_tone_ps", "blit_depth_tone_ps"};

/* the present from SCENE (blit.hlsl; port/render/rd_present_scene.c) */
static const char *const expectedPresentScene[] = {"blit_scene_ps"};
/* the softening in the reduction (blit.hlsl; port/render/rd_soft_fold.c) */
static const char *const expectedSoftFold[] = {"soft_fold_ps"};
/* the shadow tiles' mask and mark (blit.hlsl; port/render/rd_shadow_tile.c) */
static const char *const expectedShadowTile[] = {"shadow_tile_mask_ps", "shadow_tile_mark_ps"};

/* Upscaling: FSR 1.0's two passes (fsr1.hlsl over port/third_party/fsr1;
 * port/render/rd_fsr1.c) */
static const char *const expectedFsr1[] = {"fsr1_easu_ps", "fsr1_rcas_ps"};
/* the shadow levels' step and tent above 1x (port/render/rd_shadowres.c,
 * shadowres.hlsl), the tent's empty skip's mask and tent, pixel shaders on
 * every backend */
static const char *const expectedShadowFine[] = {
    "shadowres_step_ps",       "shadowres_tent_ps",
    "shadowres_tent2_ps",      "shadowres_step_stencil_ps",
    "shadowres_mask_ps",       "shadowres_tent2_skip_ps",
    "shadowres_step_hoist_ps", "shadowres_step_stencil_hoist_ps"};

/* the mesh programs' entries' plain variants (ICO_VU_PLAIN, vu_common.hlsli:
 * the fallback's on a device of the table) */
static const char *const expectedPlain[] = {
    "vu_prelit_plain_vs",
    "vu_lit_plain_vs",
    "vu_lit_spec_plain_vs",
    "vu_reflect_plain_vs",
    "vu_skin_plain_vs",
    "vu_skin_spec_plain_vs",
    "vu_skin_debug_plain_vs",
    "vu_grid_plain_vs",
    "vu_grid_lit_plain_vs",
    "vu_grid_spec_plain_vs",
    /* the cluster entries' plain variants with the bones read through the
     * ring (ICO_VU_BONES_RING: issue 123's ladder, rd_pipeline.c
     * rd__vu_policy_init under [dev] vu_bones = ring, rd_vu_bones.c) */
    "vu_skin_ring_plain_vs",
    "vu_skin_spec_ring_plain_vs",
    "vu_skin_debug_ring_plain_vs",
};

/* the vertex and triangle pre-passes (vu_tri.hlsl, vu_particle.hlsl;
 * docs/port/PIPELINES.md "The vertex and triangle pre-passes"): each mesh
 * program's pre-pass entry, the pixel shader of the record, the triangles'
 * and sprites' record stages and the main shaders drawing from the record */
static const char *const expectedPrepass[] = {
    "vu_prelit_pre_vs",
    "vu_lit_pre_vs",
    "vu_lit_spec_pre_vs",
    "vu_reflect_pre_vs",
    "vu_skin_pre_vs",
    "vu_skin_spec_pre_vs",
    "vu_skin_debug_pre_vs",
    "vu_grid_pre_vs",
    "vu_grid_lit_pre_vs",
    "vu_grid_spec_pre_vs",
    "vu_pre_ps",
    "vu_tri_rule_pre_vs",
    "vu_tri_tick_pre_vs",
    "vu_tri_planes_pre_vs",
    "vu_particle_pre_vs",
    "vu_main_vs",
    "vu_particle_main_vs",
    /* vu_main_vs's twin with every corner computing the flat outputs
     * (ICO_VU_FLAT0=0: the tests' A/B, port/render/rd_vu_flat0.c) */
    "vu_all_main_vs",
};

/* the pre-pass's batch builds (ICO_VU_PRE_BATCH, vu_common.hlsli: the
 * entries above reading their VuCB and VuBoneCB from the ring at t5 for a
 * draw of many entries; rd_replay_vu.c vuPrepassRun, g_rd.vuPreBatch) */
static const char *const expectedBatch[] = {
    "vu_prelit_batch_pre_vs",     "vu_lit_batch_pre_vs",      "vu_lit_spec_batch_pre_vs",
    "vu_reflect_batch_pre_vs",    "vu_skin_batch_pre_vs",     "vu_skin_spec_batch_pre_vs",
    "vu_skin_debug_batch_pre_vs", "vu_grid_batch_pre_vs",     "vu_grid_lit_batch_pre_vs",
    "vu_grid_spec_batch_pre_vs",  "vu_tri_rule_batch_pre_vs", "vu_tri_tick_batch_pre_vs",
    "vu_tri_planes_batch_pre_vs", "vu_particle_batch_pre_vs",
};

/* the record's store builds (ICO_VU_REC_STORES, vu_common.hlsli: the
 * pre-pass entries storing their slots into the frame slot's record buffer
 * from the vertex shader, no render target; rd_vu_record.h), one for the
 * one-entry draw and one for the batch */
static const char *const expectedStore[] = {
    "vu_prelit_store_pre_vs",
    "vu_lit_store_pre_vs",
    "vu_lit_spec_store_pre_vs",
    "vu_reflect_store_pre_vs",
    "vu_skin_store_pre_vs",
    "vu_skin_spec_store_pre_vs",
    "vu_skin_debug_store_pre_vs",
    "vu_grid_store_pre_vs",
    "vu_grid_lit_store_pre_vs",
    "vu_grid_spec_store_pre_vs",
    "vu_tri_rule_store_pre_vs",
    "vu_tri_tick_store_pre_vs",
    "vu_tri_planes_store_pre_vs",
    "vu_particle_store_pre_vs",
    "vu_prelit_batch_store_pre_vs",
    "vu_lit_batch_store_pre_vs",
    "vu_lit_spec_batch_store_pre_vs",
    "vu_reflect_batch_store_pre_vs",
    "vu_skin_batch_store_pre_vs",
    "vu_skin_spec_batch_store_pre_vs",
    "vu_skin_debug_batch_store_pre_vs",
    "vu_grid_batch_store_pre_vs",
    "vu_grid_lit_batch_store_pre_vs",
    "vu_grid_spec_batch_store_pre_vs",
    "vu_tri_rule_batch_store_pre_vs",
    "vu_tri_tick_batch_store_pre_vs",
    "vu_tri_planes_batch_store_pre_vs",
    "vu_particle_batch_store_pre_vs",
};

/* the record's compute builds (ICO_VU_REC_COMPUTE, vu_common.hlsli
 * VU_PRE_CS: each store build's entry called by a compute entry, one
 * invocation a point; rd_vu_record.h, the record written by compute
 * dispatches where the vertex shaders cannot store): compute stage, no
 * GLSL (tools/spirv_to_glsl.py), one for the one-entry dispatch and one for
 * the batch */
static unsigned computeCount;

/* the draw merge's builds (ICO_VU_MERGE, vu_common.hlsli: the mesh and grid
 * programs' entries, both variants, and vu_main_vs reading every draw's
 * VuCB and VuBoneCB from the ring at t5 for a draw of many; rd_replay_vu.c
 * vuDraw, g_rd.vuMerge), and vu_merge_main_vs's ICO_VU_FLAT0=0 twin (the
 * tests' A/B, port/render/rd_vu_flat0.c) */
static const char *const expectedMerge[] = {
    "vu_prelit_merge_vs",         "vu_lit_merge_vs",
    "vu_lit_spec_merge_vs",       "vu_reflect_merge_vs",
    "vu_grid_merge_vs",           "vu_grid_lit_merge_vs",
    "vu_grid_spec_merge_vs",      "vu_prelit_merge_plain_vs",
    "vu_lit_merge_plain_vs",      "vu_lit_spec_merge_plain_vs",
    "vu_reflect_merge_plain_vs",  "vu_grid_merge_plain_vs",
    "vu_grid_lit_merge_plain_vs", "vu_grid_spec_merge_plain_vs",
    "vu_merge_main_vs",           "vu_merge_all_main_vs",
};

/* entries the record path retired: the triangle stage of the vertex
 * records alone (vu_tri_vs) and the fallback's own pixel shaders (the
 * programs' entries draw with vu_ps and vu_texa_ps, as the main shaders) */
static const char *const retired[] = {"vu_tri_vs", "vu_legacy_ps", "vu_legacy_texa_ps"};

/* the 1x sheet text from the texels the renderer baked on the CPU
 * (font.hlsl font_sheet_baked_ps; rd_tex.c rd__sheet_bake_rect) */
static const char *const expectedBaked[] = {"font_sheet_baked_ps"};

/* the velocity pass (vu_velocity.hlsl; rd_velocity.c makes them only while
 * the temporal upscaler's switch is on): the draw again from the record,
 * with its motion, and the motion in pixels into VELOCITY */
/* the zero-area cull's rule-stage builds (rd_vu_zero_run.c makes them only
   once the cull is tried): four vertex builds and two compute ones */
static const char *const expectedZero[] = {
    "vu_tri_rule_zero_pre_vs",
    "vu_tri_rule_zero_batch_pre_vs",
    "vu_tri_rule_zero_store_pre_vs",
    "vu_tri_rule_zero_batch_store_pre_vs",
};
static const char *const expectedZeroCompute[] = {
    "vu_tri_rule_zero_compute_pre_cs",
    "vu_tri_rule_zero_batch_compute_pre_cs",
};
static const char *const expectedVelocity[] = {"vu_velocity_main_vs", "velocity_ps"};

/* the plain path's vertex shader (plain_corner.hlsl; port/render/rd_plain_draw.c
   makes it only under the tests' ICO_RD_PLAIN_DRAW=1) */
static const char *const expectedPlainDraw[] = {"plain_corner_vs"};

/* the native draw's vertex shader (vu_native.hlsl; port/render/rd_native.c
   makes it only under the tests' ICO_RD_NATIVE_DRAW=1) */
static const char *const expectedNativeDraw[] = {
    "vu_native_prelit_vs",       "vu_native_prelit_merge_vs",
    "vu_native_prelit_marks_vs", "vu_native_prelit_marks_merge_vs",
    "vu_native_lit_vs",          "vu_native_lit_merge_vs",
    "vu_native_lit_marks_vs",    "vu_native_lit_marks_merge_vs",
    "vu_native_skin_vs",         "vu_native_skin_merge_vs",
    "vu_native_grid_vs",         "vu_native_grid_merge_vs"};

/* the anti-aliasing's (rd_present.c, rd_replay.c's MSAA epoch) */
static const char *const expectedAa[] = {"aa_reduce_ps", "depth_resolve_ps", "depth_upsample_ps",
                                         "msaa_resolve_ps"};

/* the same entries compiled with other macros: the fog reading the
 * depth's words (FOG_BUFFER, rd_fog_path.c) and the multisampled depth per
 * sample (FOG_MS, the MSAA epoch), with and without the second output */
static const char *const expectedVariants[] = {"fog_lut_buffer_ps", "fog_lut_buffer_ps_nodual",
                                               "fog_lut_ms_ps", "fog_lut_ms_ps_nodual"};

/* the gs_dual_out entries without the second output (ICO_NO_DUAL) */
static const char *const expectedNoDual[] = {
    "sprite_ps_nodual",     "sprite_texa_ps_nodual",
    "sprite_aa1_ps_nodual", "sprite_stq_ps_nodual",
    "fog_lut_ps_nodual",    "font_ps_nodual",
    "vu_ps_nodual",         "vu_texa_ps_nodual",
    "font_sheet_ps_nodual", "font_sheet_baked_ps_nodual",
};

/* the discard-free twins of the VU *_nodual entries (ICO_VU_NODISCARD;
 * port/render/rd_nodiscard.h makes them only once they are tried) */
static const char *const expectedNoDiscard[] = {"vu_ps_nodual_nd", "vu_texa_ps_nodual_nd"};

/* vu_ps_nodual's fast-set build (ICO_VU_FAST; port/render/rd_fastps.h makes
 * it only once it is tried) */
static const char *const expectedFast[] = {"vu_ps_nodual_fast", "vu_ps_nodual_fast_nd"};

/* the gs_dual_out entries computing the GS blend from the destination
 * (ICO_DST_READ: rasterizer-ordered view, attachment read) */
static const char *const expectedDst[] = {
    "sprite_ps_dstrov",
    "sprite_ps_dstatt",
    "sprite_texa_ps_dstrov",
    "sprite_texa_ps_dstatt",
    "sprite_aa1_ps_dstrov",
    "sprite_aa1_ps_dstatt",
    "sprite_stq_ps_dstrov",
    "sprite_stq_ps_dstatt",
    "fog_lut_ps_dstrov",
    "fog_lut_ps_dstatt",
    "fog_lut_buffer_ps_dstrov",
    "fog_lut_buffer_ps_dstatt",
    "font_ps_dstrov",
    "font_ps_dstatt",
    "font_sheet_ps_dstrov",
    "font_sheet_ps_dstatt",
    "font_sheet_baked_ps_dstrov",
    "font_sheet_baked_ps_dstatt",
    "vu_ps_dstrov",
    "vu_ps_dstatt",
    "vu_texa_ps_dstrov",
    "vu_texa_ps_dstatt",
};

/* the entries GLSL cannot express (tools/spirv_to_glsl.py: an input
 * attachment, SPIR-V Dim SubpassData): the _dstatt builds, the local fog-LUT
 * and fx passes and the date stencil. With GLSL on, exactly these have none. */
#ifndef ICO_SHADERS_NO_GLSL
static const char *const expectedNoGlsl[] = {
    "date_stencil_ps",
    "fog_lut_buffer_ps_dstatt",
    "fog_lut_local_ps",
    "fog_lut_local_ps_nodual",
    "fog_lut_ps_dstatt",
    "font_ps_dstatt",
    "font_sheet_baked_ps_dstatt",
    "font_sheet_ps_dstatt",
    "fx_local_ps",
    "fx_local_mblur_ps",
    "fx_local_straight_aura_ps",
    "sprite_aa1_ps_dstatt",
    "sprite_ps_dstatt",
    "sprite_ps_planes_dstatt",
    "sprite_stq_ps_dstatt",
    "sprite_stq_ps_planes_dstatt",
    "sprite_texa_ps_dstatt",
    "sprite_texa_ps_planes_dstatt",
    "vu_ps_dstatt",
    "vu_texa_ps_dstatt",
    "vu_np_ps_dstatt",
    "vu_texa_np_ps_dstatt",
};
#endif

int main(void)
{
    int failures = 0;
    unsigned glslCount = 0;
    (void)glslCount;
    for (unsigned i = 0; i < g_icoShaderCount; i++) {
        const IcoShaderBlob *b = &g_icoShaders[i];
        const uint8_t *s = b->spirv, *d = b->dxil;
        unsigned magic =
            (unsigned)s[0] | (unsigned)s[1] << 8 | (unsigned)s[2] << 16 | (unsigned)s[3] << 24;
        if (b->spirv_len < 32 || b->spirv_len % 4 || magic != 0x07230203u) {
            printf("FAIL %s: SPIR-V\n", b->name);
            failures++;
        }
#ifdef ICO_SHADERS_NO_DXIL
        /* built without DXIL (ICO_SHADERS_DXIL=OFF) */
        if (d || b->dxil_len) {
            printf("FAIL %s: DXIL in a table built without\n", b->name);
            failures++;
        }
#else
        int hashed = 0;
        for (int k = 4; k < 20; k++) {
            hashed |= d[k];
        }
        if (b->dxil_len < 64 || memcmp(d, "DXBC", 4) != 0 || !hashed) {
            printf("FAIL %s: DXIL missing or unsigned\n", b->name);
            failures++;
        }
#endif
#ifdef ICO_SHADERS_NO_GLSL
        /* built without GLSL (ICO_SHADERS_GLSL=OFF) */
        if (b->glsl || b->glsl_len || b->glsl_text_len) {
            printf("FAIL %s: GLSL in a table built without\n", b->name);
            failures++;
        }
#else
        /* an entry GLSL cannot express has none; the rest are deflated text
         * (the translation step's own test compiles them) */
        if (b->glsl && (b->glsl_len < 8 || b->glsl_text_len < 16 || b->glsl[0] != 0x78)) {
            printf("FAIL %s: GLSL is not a zlib stream\n", b->name);
            failures++;
        }
        glslCount += b->glsl != NULL;
        {
            /* the listed entries, and every compute build */
            int expectNone = b->stage == ICO_SHADER_STAGE_COMPUTE;
            for (size_t k = 0; k < sizeof expectedNoGlsl / sizeof expectedNoGlsl[0]; k++) {
                expectNone |= strcmp(expectedNoGlsl[k], b->name) == 0;
            }
            if (expectNone != (b->glsl == NULL)) {
                printf("FAIL %s: %s GLSL\n", b->name, expectNone ? "has" : "lacks");
                failures++;
            }
            if (b->glsl == NULL && (b->glsl_len || b->glsl_text_len)) {
                printf("FAIL %s: GLSL length without GLSL\n", b->name);
                failures++;
            }
        }
#endif
        /* the Direct3D 11 columns: the HLSL file (always named; a source
         * of the embedded set when the sources are embedded) and the macros */
        if (!b->hlslFile || !b->hlslFile[0] || !b->defines || strlen(b->hlslFile) < 6 ||
            strcmp(b->hlslFile + strlen(b->hlslFile) - 5, ".hlsl") != 0) {
            printf("FAIL %s: hlslFile or defines\n", b->name);
            failures++;
        }
#ifndef ICO_SHADERS_NO_HLSL_SOURCE
        {
            int found = 0;
            for (unsigned k = 0; k < g_icoShaderSourceCount; k++) {
                found |= strcmp(g_icoShaderSources[k].name, b->hlslFile) == 0;
            }
            if (!found) {
                printf("FAIL %s: %s is not among the embedded sources\n", b->name, b->hlslFile);
                failures++;
            }
        }
#endif
        if (b->stage != ICO_SHADER_STAGE_VERTEX && b->stage != ICO_SHADER_STAGE_FRAGMENT &&
            b->stage != ICO_SHADER_STAGE_COMPUTE) {
            printf("FAIL %s: stage\n", b->name);
            failures++;
        }
        computeCount += b->stage == ICO_SHADER_STAGE_COMPUTE;
        if (!b->entry || !b->entry[0] || ico_find_shader(b->name) != b) {
            printf("FAIL %s: entry or lookup\n", b->name);
            failures++;
        }
        size_t n = strlen(b->name);
        int suffixVs = n > 3 && strcmp(b->name + n - 3, "_vs") == 0;
        int suffixCs = n > 3 && strcmp(b->name + n - 3, "_cs") == 0;
        if (suffixVs != (b->stage == ICO_SHADER_STAGE_VERTEX) ||
            suffixCs != (b->stage == ICO_SHADER_STAGE_COMPUTE)) {
            printf("FAIL %s: stage does not match the name\n", b->name);
            failures++;
        }
        printf("  %-16s %-8s spirv %6zu B  dxil %6zu B  glsl %6zu B (%6zu B text)  %s %s\n",
               b->name,
               b->stage == ICO_SHADER_STAGE_VERTEX    ? "vertex"
               : b->stage == ICO_SHADER_STAGE_COMPUTE ? "compute"
                                                      : "fragment",
               b->spirv_len, b->dxil_len, b->glsl_len, b->glsl_text_len, b->hlslFile, b->defines);
    }
#ifndef ICO_SHADERS_NO_GLSL
    if (glslCount == 0) {
        printf("FAIL: a table built with GLSL has no GLSL\n");
        failures++;
    }
    printf("GLSL: %u entries with, %u without (expected without: %zu and %u compute builds)\n",
           glslCount, g_icoShaderCount - glslCount,
           sizeof expectedNoGlsl / sizeof expectedNoGlsl[0], computeCount);
    if (g_icoShaderCount - glslCount !=
        sizeof expectedNoGlsl / sizeof expectedNoGlsl[0] + computeCount) {
        printf("FAIL: the entries without GLSL are not the expected set\n");
        failures++;
    }
#endif
#ifdef ICO_SHADERS_NO_HLSL_SOURCE
    if (g_icoShaderSourceCount != 0) {
        printf("FAIL: sources in a table built without\n");
        failures++;
    }
#else
    if (g_icoShaderSourceCount == 0) {
        printf("FAIL: a table built with the HLSL sources has none\n");
        failures++;
    }
    for (unsigned k = 0; k < g_icoShaderSourceCount; k++) {
        const IcoShaderSource *s = &g_icoShaderSources[k];
        if (!s->name || !s->text || s->len == 0 || strlen(s->text) != s->len) {
            printf("FAIL source %u: name, text or length\n", k);
            failures++;
        }
    }
    printf("  %u HLSL sources embedded\n", g_icoShaderSourceCount);
#endif
    for (unsigned i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        if (!ico_find_shader(expected[i])) {
            printf("FAIL %s: not in the table\n", expected[i]);
            failures++;
        }
    }
    const size_t nBaked = sizeof(expectedBaked) / sizeof(expectedBaked[0]);
    for (size_t i = 0; i < nBaked; i++) {
        if (!ico_find_shader(expectedBaked[i])) {
            printf("FAIL %s: not in the table\n", expectedBaked[i]);
            failures++;
        }
    }
    for (size_t i = 0; i < sizeof(expectedVelocity) / sizeof(expectedVelocity[0]); i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedVelocity[i]);
        if (!b || b->stage != (i == 0 ? ICO_SHADER_STAGE_VERTEX : ICO_SHADER_STAGE_FRAGMENT)) {
            printf("FAIL %s: not in the table or of another stage\n", expectedVelocity[i]);
            failures++;
        }
    }
    const size_t nAa = sizeof(expectedAa) / sizeof(expectedAa[0]);
    for (size_t i = 0; i < nAa; i++) {
        if (!ico_find_shader(expectedAa[i])) {
            printf("FAIL %s: not in the table\n", expectedAa[i]);
            failures++;
        }
    }
    const size_t nNoDual = sizeof(expectedNoDual) / sizeof(expectedNoDual[0]);
    for (size_t i = 0; i < nNoDual; i++) {
        if (!ico_find_shader(expectedNoDual[i])) {
            printf("FAIL %s: not in the table\n", expectedNoDual[i]);
            failures++;
        }
    }
    const size_t nNoDiscard = sizeof(expectedNoDiscard) / sizeof(expectedNoDiscard[0]);
    for (size_t i = 0; i < nNoDiscard; i++) {
        const IcoShaderBlob *d = ico_find_shader(expectedNoDiscard[i]);
        if (!d || d->stage != ICO_SHADER_STAGE_FRAGMENT || !d->defines ||
            !strstr(d->defines, "ICO_VU_NODISCARD=1")) {
            printf("FAIL %s: not in the table, not a fragment build or without ICO_VU_NODISCARD\n",
                   expectedNoDiscard[i]);
            failures++;
        }
    }
    const size_t nFast = sizeof(expectedFast) / sizeof(expectedFast[0]);
    for (size_t i = 0; i < nFast; i++) {
        const IcoShaderBlob *d = ico_find_shader(expectedFast[i]);
        if (!d || d->stage != ICO_SHADER_STAGE_FRAGMENT || !d->defines ||
            !strstr(d->defines, "ICO_VU_FAST=1") || !strstr(d->defines, "ICO_NO_DUAL=1")) {
            printf("FAIL %s: not in the table, not a fragment build or without ICO_VU_FAST\n",
                   expectedFast[i]);
            failures++;
        }
    }
    const size_t nVariants = sizeof(expectedVariants) / sizeof(expectedVariants[0]);
    for (size_t i = 0; i < nVariants; i++) {
        if (!ico_find_shader(expectedVariants[i])) {
            printf("FAIL %s: not in the table\n", expectedVariants[i]);
            failures++;
        }
    }
    const size_t nPlanes = sizeof(expectedPlanes) / sizeof(expectedPlanes[0]);
    for (size_t i = 0; i < nPlanes; i++) {
        if (!ico_find_shader(expectedPlanes[i])) {
            printf("FAIL %s: not in the table\n", expectedPlanes[i]);
            failures++;
        }
    }
    const size_t nUint = sizeof(expectedUint) / sizeof(expectedUint[0]);
    for (size_t i = 0; i < nUint; i++) {
        if (!ico_find_shader(expectedUint[i])) {
            printf("FAIL %s: not in the table\n", expectedUint[i]);
            failures++;
        }
    }
    const size_t nTiler = sizeof(expectedTiler) / sizeof(expectedTiler[0]);
    for (size_t i = 0; i < nTiler; i++) {
        if (!ico_find_shader(expectedTiler[i])) {
            printf("FAIL %s: not in the table\n", expectedTiler[i]);
            failures++;
        }
    }
    const size_t nDiet = sizeof(expectedDiet) / sizeof(expectedDiet[0]);
    for (size_t i = 0; i < nDiet; i++) {
        if (!ico_find_shader(expectedDiet[i])) {
            printf("FAIL %s: not in the table\n", expectedDiet[i]);
            failures++;
        }
    }
    const size_t nSmooth = sizeof(expectedSmooth) / sizeof(expectedSmooth[0]);
    for (size_t i = 0; i < nSmooth; i++) {
        if (!ico_find_shader(expectedSmooth[i])) {
            printf("FAIL %s: not in the table\n", expectedSmooth[i]);
            failures++;
        }
    }
    const size_t nCrack = sizeof(expectedCrack) / sizeof(expectedCrack[0]);
    for (size_t i = 0; i < nCrack; i++) {
        if (!ico_find_shader(expectedCrack[i])) {
            printf("FAIL %s: not in the table\n", expectedCrack[i]);
            failures++;
        }
    }
    const size_t nShadowLoad = sizeof(expectedShadowLoad) / sizeof(expectedShadowLoad[0]);
    for (size_t i = 0; i < nShadowLoad; i++) {
        if (!ico_find_shader(expectedShadowLoad[i])) {
            printf("FAIL %s: not in the table\n", expectedShadowLoad[i]);
            failures++;
        }
    }
    const size_t nAuraBox = sizeof(expectedAuraBox) / sizeof(expectedAuraBox[0]);
    for (size_t i = 0; i < nAuraBox; i++) {
        if (!ico_find_shader(expectedAuraBox[i])) {
            printf("FAIL %s: not in the table\n", expectedAuraBox[i]);
            failures++;
        }
    }
    const size_t nTone = sizeof(expectedTone) / sizeof(expectedTone[0]);
    for (size_t i = 0; i < nTone; i++) {
        if (!ico_find_shader(expectedTone[i])) {
            printf("FAIL %s: not in the table\n", expectedTone[i]);
            failures++;
        }
    }
    const size_t nPresentScene = sizeof(expectedPresentScene) / sizeof(expectedPresentScene[0]);
    for (size_t i = 0; i < nPresentScene; i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedPresentScene[i]);
        if (!b || b->stage != ICO_SHADER_STAGE_FRAGMENT) {
            printf("FAIL %s: not in the table as a fragment shader\n", expectedPresentScene[i]);
            failures++;
        }
    }
    const size_t nSoftFold = sizeof(expectedSoftFold) / sizeof(expectedSoftFold[0]);
    for (size_t i = 0; i < nSoftFold; i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedSoftFold[i]);
        if (!b || b->stage != ICO_SHADER_STAGE_FRAGMENT) {
            printf("FAIL %s: not in the table as a fragment shader\n", expectedSoftFold[i]);
            failures++;
        }
    }
    const size_t nShadowTile = sizeof(expectedShadowTile) / sizeof(expectedShadowTile[0]);
    for (size_t i = 0; i < nShadowTile; i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedShadowTile[i]);
        if (!b || b->stage != ICO_SHADER_STAGE_FRAGMENT) {
            printf("FAIL %s: not in the table as a fragment shader\n", expectedShadowTile[i]);
            failures++;
        }
    }
    const size_t nVelocity = sizeof(expectedVelocity) / sizeof(expectedVelocity[0]);
    for (size_t i = 0; i < nVelocity; i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedVelocity[i]);
        if (!b) {
            printf("FAIL %s: not in the table\n", expectedVelocity[i]);
            failures++;
        } else if (b->stage != (i == 0 ? ICO_SHADER_STAGE_VERTEX : ICO_SHADER_STAGE_FRAGMENT)) {
            printf("FAIL %s: the wrong stage\n", expectedVelocity[i]);
            failures++;
        }
    }
    const size_t nPlainDraw = sizeof(expectedPlainDraw) / sizeof(expectedPlainDraw[0]);
    for (size_t i = 0; i < nPlainDraw; i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedPlainDraw[i]);
        if (!b || b->stage != ICO_SHADER_STAGE_VERTEX) {
            printf("FAIL %s: not in the table as a vertex shader\n", expectedPlainDraw[i]);
            failures++;
        }
    }
    for (size_t i = 0; i < sizeof(expectedNativeDraw) / sizeof(expectedNativeDraw[0]); i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedNativeDraw[i]);
        if (!b || b->stage != ICO_SHADER_STAGE_VERTEX) {
            printf("FAIL %s: not in the table as a vertex shader\n", expectedNativeDraw[i]);
            failures++;
        }
    }
    for (size_t i = 0; i < sizeof(expectedShadowFine) / sizeof(expectedShadowFine[0]); i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedShadowFine[i]);
        if (!b || b->stage != ICO_SHADER_STAGE_FRAGMENT) {
            printf("FAIL %s: not in the table as a fragment shader\n", expectedShadowFine[i]);
            failures++;
        }
    }
    const size_t nFsr1 = sizeof(expectedFsr1) / sizeof(expectedFsr1[0]);
    for (size_t i = 0; i < nFsr1; i++) {
        const IcoShaderBlob *b = ico_find_shader(expectedFsr1[i]);
        if (!b) {
            printf("FAIL %s: not in the table\n", expectedFsr1[i]);
            failures++;
        } else if (b->stage != ICO_SHADER_STAGE_FRAGMENT) {
            printf("FAIL %s: not a pixel shader\n", expectedFsr1[i]);
            failures++;
        }
    }
#ifndef ICO_SHADERS_NO_HLSL_SOURCE
    /* the vendored headers fsr1.hlsl includes, embedded by base name for
     * the Direct3D 11 compile (cmake/IcoShaders.cmake ICO_SHADER_THIRD_PARTY_DIRS) */
    static const char *const fsr1Headers[] = {"ffx_a.h", "ffx_fsr1.h"};
    for (size_t i = 0; i < 2; i++) {
        int found = 0;
        for (unsigned k = 0; k < g_icoShaderSourceCount; k++) {
            found |= strcmp(g_icoShaderSources[k].name, fsr1Headers[i]) == 0;
        }
        if (!found) {
            printf("FAIL %s: not among the embedded sources\n", fsr1Headers[i]);
            failures++;
        }
    }
#endif
    const size_t nPlain = sizeof(expectedPlain) / sizeof(expectedPlain[0]);
    for (size_t i = 0; i < nPlain; i++) {
        if (!ico_find_shader(expectedPlain[i])) {
            printf("FAIL %s: not in the table\n", expectedPlain[i]);
            failures++;
        }
    }
    const size_t nPrepass = sizeof(expectedPrepass) / sizeof(expectedPrepass[0]);
    for (size_t i = 0; i < nPrepass; i++) {
        if (!ico_find_shader(expectedPrepass[i])) {
            printf("FAIL %s: not in the table\n", expectedPrepass[i]);
            failures++;
        }
    }
    const size_t nBatch = sizeof(expectedBatch) / sizeof(expectedBatch[0]);
    for (size_t i = 0; i < nBatch; i++) {
        if (!ico_find_shader(expectedBatch[i])) {
            printf("FAIL %s: not in the table\n", expectedBatch[i]);
            failures++;
        }
    }
    /* the record's store builds (ICO_VU_REC_STORES, vu_common.hlsli
     * vu_rec_store; port/render/rd_vu_record.c): each batch build's name
     * vu_X_batch_pre_vs gives vu_X_store_pre_vs and vu_X_batch_store_pre_vs */
    for (size_t i = 0; i < nBatch; i++) {
        const char *b = expectedBatch[i];
        const size_t n = strlen(b) - strlen("_batch_pre_vs");
        char one[64], batch[64];
        snprintf(one, sizeof(one), "%.*s_store_pre_vs", (int)n, b);
        snprintf(batch, sizeof(batch), "%.*s_batch_store_pre_vs", (int)n, b);
        if (!ico_find_shader(one) || !ico_find_shader(batch)) {
            printf("FAIL %s or %s: not in the table\n", one, batch);
            failures++;
        }
        /* and the compute builds: vu_X_compute_pre_cs, vu_X_batch_compute_pre_cs
           (compute stage, entry vu_X_pre_cs) */
        char cOne[64], cBatch[64], cEntry[64];
        snprintf(cOne, sizeof(cOne), "%.*s_compute_pre_cs", (int)n, b);
        snprintf(cBatch, sizeof(cBatch), "%.*s_batch_compute_pre_cs", (int)n, b);
        snprintf(cEntry, sizeof(cEntry), "%.*s_pre_cs", (int)n, b);
        const IcoShaderBlob *c1 = ico_find_shader(cOne), *c2 = ico_find_shader(cBatch);
        if (!c1 || !c2 || c1->stage != ICO_SHADER_STAGE_COMPUTE ||
            c2->stage != ICO_SHADER_STAGE_COMPUTE || strcmp(c1->entry, cEntry) != 0 ||
            strcmp(c2->entry, cEntry) != 0) {
            printf("FAIL %s or %s: not in the table, not compute or not entry %s\n", cOne, cBatch,
                   cEntry);
            failures++;
        }
    }
    /* the index compaction's keep stage (vu_tri.hlsl vu_tri_keep_cs,
       port/render/rd_vu_compact.c): compute, entry vu_tri_keep_cs */
    {
        const IcoShaderBlob *k = ico_find_shader("vu_tri_keep_compute_cs");
        if (!k || k->stage != ICO_SHADER_STAGE_COMPUTE || strcmp(k->entry, "vu_tri_keep_cs") != 0) {
            printf("FAIL vu_tri_keep_compute_cs: not in the table, not compute or not entry "
                   "vu_tri_keep_cs\n");
            failures++;
        }
    }
    const size_t nMerge = sizeof(expectedMerge) / sizeof(expectedMerge[0]);
    for (size_t i = 0; i < nMerge; i++) {
        if (!ico_find_shader(expectedMerge[i])) {
            printf("FAIL %s: not in the table\n", expectedMerge[i]);
            failures++;
        }
    }
    for (size_t i = 0; i < sizeof(retired) / sizeof(retired[0]); i++) {
        if (ico_find_shader(retired[i])) {
            printf("FAIL %s: still in the table\n", retired[i]);
            failures++;
        }
    }
    const size_t nStore = sizeof(expectedStore) / sizeof(expectedStore[0]);
    for (size_t i = 0; i < nStore; i++) {
        if (!ico_find_shader(expectedStore[i])) {
            printf("FAIL %s: not in the table\n", expectedStore[i]);
            failures++;
        }
    }
    /* the record's compute builds: two for each batch build's entry (checked
       by name above), the index compaction's keep stage and the zero-area
       cull's two: the only compute-stage entries of the table */
    const size_t nZero = sizeof(expectedZero) / sizeof(expectedZero[0]);
    const size_t nZeroCompute = sizeof(expectedZeroCompute) / sizeof(expectedZeroCompute[0]);
    for (size_t i = 0; i < nZero + nZeroCompute; i++) {
        const char *name = i < nZero ? expectedZero[i] : expectedZeroCompute[i - nZero];
        const IcoShaderBlob *z = ico_find_shader(name);
        const int want = i < nZero ? ICO_SHADER_STAGE_VERTEX : ICO_SHADER_STAGE_COMPUTE;
        if (!z || (int)z->stage != want) {
            printf("FAIL %s: not in the table or not its stage\n", name);
            failures++;
        }
    }
    const size_t nCompute = 2 * nBatch + 1 + nZeroCompute;
    if (computeCount != nCompute) {
        printf("FAIL %u compute-stage entries, expected %zu\n", computeCount, nCompute);
        failures++;
    }
    const size_t nDst = sizeof(expectedDst) / sizeof(expectedDst[0]);
    for (size_t i = 0; i < nDst; i++) {
        if (!ico_find_shader(expectedDst[i])) {
            printf("FAIL %s: not in the table\n", expectedDst[i]);
            failures++;
        }
    }
    const size_t nAll = sizeof(expected) / sizeof(expected[0]) + nAa + nNoDual + nNoDiscard +
                        nFast + nVariants + nDst + nUint + nTiler + nDiet + nPlanes + nPlain +
                        nPrepass + nBatch + nMerge + nSmooth + nCrack + nShadowLoad + nAuraBox +
                        nBaked + nTone + nFsr1 + nVelocity + nPlainDraw + nStore + nCompute +
                        nZero + nPresentScene + nSoftFold + nShadowTile +
                        sizeof(expectedShadowFine) / sizeof(expectedShadowFine[0]) +
                        sizeof(expectedNativeDraw) / sizeof(expectedNativeDraw[0]);
    if (g_icoShaderCount != nAll) {
        printf("FAIL table has %u entries, expected %zu\n", g_icoShaderCount, nAll);
        failures++;
    }
    printf("shaders_table_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
