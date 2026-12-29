/* Mainland Chinese retail (SCCS-40005). The game uses Simplified Chinese
   sheets and subtitles; the port menus default to Simplified Chinese too.
   Menu IDs below are after moving the extra boot warning to the end of the
   tables. Model IDs are native: the three extra title models precede the veil. */
#include "region.h"

const IcoRegionInfo ico_region_info_chn = {
    .slug = "chn",
    .disc_id = "SCCS-40005",
    .boot_elf = "SCCS_400.05",
    .pack_serial = "SCCS-40005",
    .archive_name = "ico-chn.o2r",
    .image_base = "Ico_CHN",
    .key_prefix = "chn_",
    .key_suffix = "_chn",

    .mc_save_dir = "BISCCS-40005ico",
    .mc_product_size = 0x1E8,

    .mc_preview_play = 2,
    .mc_preview_sofa = 3,

    .has_50hz_row = 0,
    .has_game_language = 0,

    .has_film_effect = 1,

    .hold_type_own = 0,
    .ui_lang_default = 8, /* UI_LANG_ZH_CN */
    .menu_sheet = 8,      /* UI_SHEET_ZH_CN: the Simplified Chinese sheets */
    .fixed_60hz = 1,
    .pad_confirm = 0x20,
    .pad_back = 0x40,

    .reduction_crops_rows = 0,

    .stage_count = 104,
    .stage_title = 1,
    .stage_credits = 58,
    .stage_end = 61,
    .stage_veil = 40,
    .gallery_first = 1,
    .gallery_last = 39,
    .last_shipped_stage = 56,

    .area_name_row_base = 105,
    .area_name_end_as = 38,
    .start_stage_max = 103,

    .layout_count = 77,
    .layout_pause = 54,
    .layout_title_continue = 9,
    .layout_title_new = 10,
    .layout_options = 55,
    .layout_key_config = 56,
    .layout_vibe = 6,
    .layout_play = 51,
    .layout_scene = 52,
    .layout_mc_files = 11,
    .layout_load_files = 16,
    .layout_load = 22,
    .layout_save_complete = 38,

    .property_count = 413,
    .row_pause_options = 271,
    .row_pause_back = 272,
    .row_pause_end = 273,
    .row_mc_picture = 23,
    .row_mc_item = 33,
    .glyph =
        {

            [ICO_GLYPH_CROSS] = {155, 224, 240, 32, 15, 30},
            [ICO_GLYPH_CIRCLE] = {321, 192, 240, 32, 15, 30},
            [ICO_GLYPH_SQUARE] = {320, 160, 240, 32, 15, 30},
            [ICO_GLYPH_TRIANGLE] = {319, 128, 240, 32, 15, 30},
            [ICO_GLYPH_L1] = {326, 0, 160, 64, 20, 40},
            [ICO_GLYPH_R1] = {323, 128, 160, 64, 20, 40},
            [ICO_GLYPH_L2] = {325, 64, 160, 64, 20, 40},
            [ICO_GLYPH_R2] = {324, 192, 160, 64, 20, 40},
            [ICO_GLYPH_LEFT] = {278, 198, 20, 20, 20, 40},
            [ICO_GLYPH_RIGHT] = {279, 230, 20, 20, 20, 40},
        },

    .row_title_continue = 20,
    .row_title_new = 21,
    .row_title_new_only = 22,
    .row_title_copyright = 18,
    .row_title_copyright2 = 19,
    .pause_first = 269,
    .pause_last = 274,

    .anim_none = 949,
    .chain_group_st10l = 731,
    .chain_group_st19a = 636,
    .veil_model = 1601,
    .veil_kind = 35,
    .reel_row = 66,
    .veil_anim_row = 75,
    .mv_motion_kinds = 1145,
    .mv_orient_rows = 2468,

    .gflag_new_game = 382,
    .gflag_queen_dead = 338,
    .gflag_beach_secret = 354,

    .ach_flags =
        {
            [ICO_AF_CAGE_FALL] = 22,     [ICO_AF_BRIDGE_INTRO] = 34,    [ICO_AF_TRUCK_BRIDGE] = 79,
            [ICO_AF_STAIRS_BOMB] = 128,  [ICO_AF_GATE_ESCAPE] = 137,    [ICO_AF_GRAVE_WAY] = 50,
            [ICO_AF_SHADOWS_IDOL] = 65,  [ICO_AF_WINDMILL_BRIDGE] = 86, [ICO_AF_PLAZA_DOOR] = 90,
            [ICO_AF_STONE_CHAIN] = 287,  [ICO_AF_RAMPART_L_IDOL] = 159, [ICO_AF_REFLECTOR_E] = 138,
            [ICO_AF_DRAWBRIDGE_1] = 47,  [ICO_AF_SLUICE_DOOR] = 107,    [ICO_AF_MACE] = 114,
            [ICO_AF_LIGHT_SWORD] = 114,  [ICO_AF_UNDERGROUND] = 123,    [ICO_AF_TOWER_BUMP] = 300,
            [ICO_AF_TOWER_IDOL] = 305,   [ICO_AF_GATE_1] = 244,         [ICO_AF_GATE_2] = 245,
            [ICO_AF_BOMB_PASSAGE] = 265, [ICO_AF_REFLECTOR_W] = 139,    [ICO_AF_DRAWBRIDGE_2] = 48,
            [ICO_AF_ROAD_FREEDOM] = 140, [ICO_AF_QUEEN_SWORD] = 329,    [ICO_AF_ALTAR_IDOL] = 10,
        },
    .gflag_ckpt_spot = 381,
    .save_music = 22,
    .menu_decide_se = 412,
    .gflag_count = 400,

    .credits_song = 47,

    .credits_roll_ms = 151050,
    .credits_entrance_exit = 216,
    .credits_boy_label = 54,
    .girl_label = 148,

    .credits_staff_packs = 1,

    .n_adpcm = 105,
    .n_sefile = 104,
    .n_sedef = 1426,
    .n_selist = 3837,
    .n_seenv = 425,
    .stream_music_last = 100,
    .stream_voice_first = 101,
    .stream_voice_last = 104,
    .gallery_title_theme = 56,
};
