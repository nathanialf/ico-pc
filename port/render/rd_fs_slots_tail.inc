/* rd_fs_slots_tail.inc: the last slots of rd_internal.h's RdFsId, included
 * inside that enum (moved here byte for byte to make room in rd_internal.h,
 * at its file cap; new slots go at this file's end) */
/* the rc bench's probes in the motion blur's pass (rd_adreno_rows.h) */
RD_FS_ADR_MB_D1,         /* adreno_mb_d1_ps */
    RD_FS_ADR_MB_D4,     /* adreno_mb_d4_ps */
    RD_FS_ADR_MB_S1,     /* adreno_mb_s1_ps */
    RD_FS_ADR_MB_FULL,   /* adreno_mb_full_ps */
    /* snap_tile_comp_ps (rd_snap_tile.h) */
    RD_FS_SNAP_TILE_COMP, RD_FS_AURA_ALPHA, /* fx_aura_alpha_ps (rd_aura_alpha.h) */
    RD_FS_AURA_LERP,                        /* fx_aura_lerp_ps (rd_aura_lerp.h) */
    RD_FS_FRAME_NOLOAD,                     /* fx_frame_noload_ps (rd_aura_cost.h) */
    /* the rc bench's reduction rows (rd_reduce_rows.h), in RD_RDR_MOD_* order */
    RD_FS_RDR_COPY,      /* reduce_row_copy_ps */
    RD_FS_RDR_COPY_DUAL, /* reduce_row_copy_dual_ps */
    RD_FS_RDR_LOAD,      /* reduce_row_load_ps */
    RD_FS_RDR_FLOAT,     /* reduce_row_float_ps */
    RD_FS_RDR_CONST_UV,  /* reduce_row_const_uv_ps */
    RD_FS_RDR_CONST,     /* reduce_row_const_ps */
    /* the reduction's draw in float (rd_reduce_float.h) */
    RD_FS_RFL_TEX,   /* reduce_float_tex_ps */
    RD_FS_RFL_FADES, /* reduce_float_fades_ps */
    RD_FS_RFL_COPY,  /* reduce_float_copy_ps */
    /* the reduction into the window (rd_reduce_window.h), in the slot the sheet fold
       (sheet_fold_ps, retired) held */
    RD_FS_RWIN, /* reduce_window_ps */
    /* (the premultiplied FIX passes' zero-term discard's slot was here, retired) */
    /* the rc bench's list 0 price entries (rd_l0_price.h), in the slots of
       sprite_float_date_gt_ps, adreno_mb_d1s1_ps and adreno_mb_nolerp_ps
       (retired) */
    RD_FS_L0P_ND,    /* vu_np_price_nd_ps */
    RD_FS_L0P_D,     /* vu_np_price_ps */
    RD_FS_L0P_EARLY, /* vu_np_price_early_ps */
    /* the rc bench's experiment rows' fog upsample (rd_try_fog_half.c), in the
       slot the zero-term discard (vu_zk_pmfix_s_ps, retired) held */
    RD_FS_TR_FOG_UP, /* try_fog_up_ps */
    /* fog_straight_ps without its Z test's discard, the pipeline's depth test
       GEQUAL in its place (rd_fog_ztest.h) */
    RD_FS_FOG_ZTEST, /* fog_straight_zt_ps */
    /* the aura's paste on the local read by a straight-line entry (rd_aura_local.h) */
    RD_FS_AURA_LOCAL, /* fx_local_straight_aura_ps */
