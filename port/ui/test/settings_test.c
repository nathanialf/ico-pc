/* settings_test.c: the Settings menu.  CPU only.
 *
 *   - the menu builds over fake game tables shaped like the PAL ones: the
 *     pages and their rows, in order, with the expected labels;
 *   - the navigation repoint: the pause menu's Options (294) opens the
 *     menu, the title's 50/51 lead to the entry rows, the link
 *     chains, idempotence;
 *   - the entry rows' places from the table data: the title's evenly
 *     spaced between New Game and the copyright line, masked by default as
 *     New Game; the pause menu's Photo mode row under Options;
 *   - through the real layout_texture.c: the cursor in layout 57 moves onto
 *     Options, Cross opens the menu, a right press on Language changes the
 *     language, Triangle goes back to 57 with the cursor on Options;
 *   - the game's Options screen's settings on the pages: their game
 *     variables, the pause-only and cleared-only rows, Button
 *     configuration's way to the game's screen and back;
 *   - value cycling: each option's setter and its text;
 *   - the save: config.toml holds what changed;
 *   - the remap capture: a key, a gamepad source, the duplicate taken off
 *     the other target, the timeout, and the screen's Cross / capture /
 *     write path;
 *   - the boot skip's mapping over synthetic configs (language codes,
 *     video_mode, the card override).
 *
 * The Extras page and the Characters page are settings_extras_test.c's;
 * the screens drawn on a Vulkan device are settings_photo_test.c's
 * (settings_render).
 */
#include "settings_fixture.h"
#include "pointer.h"
#include "ui_mouse.h"
#include "ico_rows.h"
#include "popup.h"
#include "ui_lang.h"             /* ui_settings_text_language */
#include "settings_difficulty.h" /* the New Game draft */
#include "pad_glyphs.h"          /* Controls > Button pictures */
#include "pad_kind.h"            /* ico_pad_kind_reset */
#include "settings_pads.h"
#include "settings_remap.h" /* the remap items */

static void testBuild(void)
{
    static const int mainOpts[] = {
        UI_OPT_LINK,     UI_OPT_LINK,           UI_OPT_LINK, UI_OPT_LINK,
        UI_OPT_LINK,     UI_OPT_LINK,           UI_OPT_LINK, UI_OPT_LINK,
        UI_OPT_LANGUAGE, UI_OPT_MENU_LANGUAGE,  UI_OPT_DISC, UI_OPT_LINK,
        UI_OPT_LINK,     UI_OPT_REPORT_PICTURE, UI_OPT_LINK, UI_OPT_BACK};
    static const int apiOpts[] = {UI_OPT_GRAPHICS_API,    UI_OPT_GRAPHICS_ADAPTER,
                                  UI_OPT_GRAPHICS_APPLY,  UI_OPT_GRAPHICS_KEEP,
                                  UI_OPT_GRAPHICS_REVERT, UI_OPT_BACK};
    static const int apiStrs[] = {UI_STR_OPT_GRAPHICS_API, UI_STR_OPT_GRAPHICS_ADAPTER,
                                  UI_STR_GRAPHICS_APPLY,   UI_STR_GRAPHICS_KEEP,
                                  UI_STR_GRAPHICS_REVERT,  UI_STR_BACK};
    static const int fxOpts[] = {
        UI_OPT_EFFECT_GLOW,      UI_OPT_EFFECT_GLOW_SMOOTH,    UI_OPT_EFFECT_DEPTH_OF_FIELD,
        UI_OPT_EFFECT_SOFTENING, UI_OPT_EFFECT_MOTION_BLUR,    UI_OPT_EFFECT_MOTION_BLUR_STRENGTH,
        UI_OPT_EFFECT_FOG,       UI_OPT_EFFECT_CINEMATIC_BARS, UI_OPT_BACK};
    static const int fxStrs[] = {UI_STR_OPT_EFFECT_GLOW,
                                 UI_STR_OPT_EFFECT_GLOW_SMOOTH,
                                 UI_STR_OPT_EFFECT_DEPTH_OF_FIELD,
                                 UI_STR_OPT_EFFECT_SOFTENING,
                                 UI_STR_OPT_EFFECT_MOTION_BLUR,
                                 UI_STR_OPT_EFFECT_MOTION_BLUR_STRENGTH,
                                 UI_STR_OPT_EFFECT_FOG,
                                 UI_STR_OPT_EFFECT_CINEMATIC_BARS,
                                 UI_STR_BACK};
    static const int picOpts[] = {UI_OPT_ANTI_ALIAS,
                                  UI_OPT_DOWNSAMPLE,
                                  UI_OPT_UPSCALE,
                                  UI_OPT_UPSCALE_QUALITY,
                                  UI_OPT_UPSCALE_SHARPNESS,
                                  UI_OPT_FULL_HEIGHT,
                                  UI_OPT_FILTER,
                                  UI_OPT_FULL_PIXEL,
                                  UI_OPT_BRIGHTNESS,
                                  UI_OPT_CRT,
                                  UI_OPT_CRT_STRENGTH,
                                  UI_OPT_TONE_GAMMA,
                                  UI_OPT_TONE_BRIGHTNESS,
                                  UI_OPT_TONE_CONTRAST,
                                  UI_OPT_TONE_SATURATION,
                                  UI_OPT_TEXTURE_PACK,
                                  UI_OPT_MODEL_PACK,
                                  UI_OPT_BACK};
    static const int picStrs[] = {UI_STR_OPT_AA,
                                  UI_STR_OPT_DOWNSAMPLE,
                                  UI_STR_OPT_UPSCALE,
                                  UI_STR_OPT_UPSCALE_QUALITY,
                                  UI_STR_OPT_UPSCALE_SHARPNESS,
                                  UI_STR_OPT_FULL_HEIGHT,
                                  UI_STR_OPT_FILTERING,
                                  UI_STR_OPT_FULL_PIXEL,
                                  UI_STR_OPT_BRIGHTNESS,
                                  UI_STR_OPT_CRT,
                                  UI_STR_OPT_CRT_STRENGTH,
                                  UI_STR_OPT_TONE_GAMMA,
                                  UI_STR_OPT_TONE_BRIGHTNESS,
                                  UI_STR_OPT_TONE_CONTRAST,
                                  UI_STR_OPT_TONE_SATURATION,
                                  UI_STR_OPT_TEXTURE_PACK,
                                  UI_STR_OPT_MODEL_PACK,
                                  UI_STR_BACK};
    static const int devOpts[] = {UI_OPT_DEVELOPER,      UI_OPT_DUMP_TEXTURES, UI_OPT_DUMP_MODELS,
                                  UI_OPT_VAR_DEBUG_MENU, UI_OPT_FREE_MOVEMENT, UI_OPT_BACK};
    static const int devStrs[] = {UI_STR_OPT_DEVELOPER_MODE, UI_STR_OPT_DUMP_TEXTURES,
                                  UI_STR_OPT_DUMP_MODELS,    UI_STR_OPT_VAR_DEBUG_MENU,
                                  UI_STR_OPT_FREE_MOVEMENT,  UI_STR_BACK};
    static const int mainStrs[] = {UI_STR_SECTION_DISPLAY,
                                   UI_STR_SECTION_PICTURE,
                                   UI_STR_SECTION_EFFECTS,
                                   UI_STR_SECTION_GRAPHICS,
                                   UI_STR_SECTION_GPU_DRIVER,
                                   UI_STR_SECTION_AUDIO,
                                   UI_STR_SECTION_CONTROLS,
                                   UI_STR_SECTION_GAMEPLAY,
                                   UI_STR_SECTION_LANGUAGE,
                                   UI_STR_OPT_MENU_LANGUAGE,
                                   UI_STR_OPT_DISC,
                                   UI_STR_SECTION_ACHIEVEMENTS,
                                   UI_STR_EXTRAS,
                                   UI_STR_OPT_REPORT_PICTURE,
                                   UI_STR_SECTION_DEVELOPER,
                                   UI_STR_BACK};
    static const int dispOpts[] = {UI_OPT_PRESET,      UI_OPT_RESOLUTION, UI_OPT_ASPECT,
                                   UI_OPT_WINDOW_MODE, UI_OPT_VSYNC,      UI_OPT_FRAMERATE,
                                   UI_OPT_SHOW_FPS,    UI_OPT_VIDEO_MODE, UI_OPT_BACK};
    static const int dispStrs[] = {
        UI_STR_OPT_PRESET,      UI_STR_OPT_RESOLUTION, UI_STR_OPT_ASPECT,
        UI_STR_OPT_WINDOW_MODE, UI_STR_OPT_VSYNC,      UI_STR_OPT_FRAMERATE,
        UI_STR_OPT_SHOW_FPS,    UI_STR_OPT_VIDEO_MODE, UI_STR_BACK};
    static const int audioOpts[] = {UI_OPT_VOLUME, UI_OPT_MUSIC,  UI_OPT_EFFECTS,     UI_OPT_VOICE,
                                    UI_OPT_OUTPUT, UI_OPT_DEVICE, UI_OPT_START_MUSIC, UI_OPT_BACK};
    static const int audioStrs[] = {
        UI_STR_OPT_VOLUME, UI_STR_OPT_MUSIC_VOL, UI_STR_OPT_EFFECTS_VOL, UI_STR_OPT_VOICE_VOL,
        UI_STR_OPT_OUTPUT, UI_STR_OPT_DEVICE,    UI_STR_OPT_START_MUSIC, UI_STR_BACK};
    static const int ctlOpts[] = {UI_OPT_LINK,
                                  UI_OPT_BUTTON_CONFIG,
                                  UI_OPT_VIBRATION,
                                  UI_OPT_LIGHT_BAR,
                                  UI_OPT_BUTTON_PICTURES,
                                  UI_OPT_TRIGGER_STAGES,
                                  UI_OPT_HOLD_TYPE,
                                  UI_OPT_ZOOM_TYPE,
                                  UI_OPT_CAMERA_RESET,
                                  UI_OPT_YORDA_LOOK,
                                  UI_OPT_STICK_FIX,
                                  UI_OPT_CAMERA_INVERT_X,
                                  UI_OPT_CAMERA_INVERT_Y,
                                  UI_OPT_MOUSE_CAMERA,
                                  UI_OPT_MOUSE_SENS,
                                  UI_OPT_MOUSE_SPEED,
                                  UI_OPT_MOUSE_RANGE,
                                  UI_OPT_MOUSE_RETURN,
                                  UI_OPT_CIRCLE_BACK,
                                  UI_OPT_KEYBOARD_P2,
                                  UI_OPT_LINK,
                                  UI_OPT_BACK};
    /* clang-format off */
    static const int ctlStrs[] = {
        UI_STR_OPT_REMAP,           UI_STR_OPT_BUTTON_CONFIG, UI_STR_OPT_VIBRATION,
        UI_STR_OPT_LIGHT_BAR,
        UI_STR_OPT_BUTTON_PICTURES, UI_STR_OPT_TRIGGER_STAGES,
        UI_STR_OPT_HOLD_TYPE,       UI_STR_OPT_ZOOM_TYPE,
        UI_STR_OPT_CAMERA_RESET,    UI_STR_OPT_YORDA_LOOK,    UI_STR_OPT_STICK_FIX,
        UI_STR_OPT_CAMERA_INVERT_X, UI_STR_OPT_CAMERA_INVERT_Y,
        UI_STR_OPT_MOUSE_CAMERA,    UI_STR_OPT_MOUSE_SENS,
        UI_STR_OPT_MOUSE_SPEED,     UI_STR_OPT_MOUSE_RANGE,   UI_STR_OPT_MOUSE_RETURN,
        UI_STR_OPT_CIRCLE_BACK,     UI_STR_OPT_KEYBOARD_P2,   UI_STR_SECTION_TOUCH,
        UI_STR_BACK};
    /* clang-format on */
    static const int touchOpts[] = {
        UI_OPT_TOUCH_MODE,  UI_OPT_TOUCH_SIZE,      UI_OPT_TOUCH_OPACITY,
        UI_OPT_TOUCH_EDIT,  UI_OPT_TOUCH_SNAP,      UI_OPT_TOUCH_GRID,
        UI_OPT_TOUCH_RESET, UI_OPT_TOUCH_RESET_ALL, UI_OPT_BACK};
    static const int touchStrs[] = {
        UI_STR_OPT_TOUCH_MODE, UI_STR_OPT_TOUCH_SIZE,  UI_STR_OPT_TOUCH_OPACITY,
        UI_STR_OPT_TOUCH_EDIT, UI_STR_OPT_TOUCH_SNAP,  UI_STR_OPT_TOUCH_GRID,
        UI_STR_TOUCH_RESET,    UI_STR_TOUCH_RESET_ALL, UI_STR_BACK};
    /* Gameplay: its own seven rows, the two pages' links, the pause menu's
       Difficulty link, Back */
    static const int gameOpts[] = {UI_OPT_STICK_FIX,   UI_OPT_DOOR_FIX, UI_OPT_SECOND_CARD,
                                   UI_OPT_FILM_EFFECT, UI_OPT_PLAYERS,  UI_OPT_VAR_SWORD_COLOUR,
                                   UI_OPT_VAR_WEAPON,  UI_OPT_LINK,     UI_OPT_LINK,
                                   UI_OPT_LINK,        UI_OPT_BACK};
    static const int gameStrs[] = {UI_STR_OPT_STICK_FIX,
                                   UI_STR_OPT_DOOR_FIX,
                                   UI_STR_OPT_SECOND_CARD,
                                   UI_STR_OPT_FILM_EFFECT,
                                   UI_STR_OPT_PLAYERS,
                                   UI_STR_OPT_VAR_SWORD_COLOUR,
                                   UI_STR_OPT_VAR_WEAPON,
                                   UI_STR_SECTION_CHAINS,
                                   UI_STR_SECTION_CUTSCENES,
                                   UI_STR_DIFF_LINK,
                                   UI_STR_BACK};
    static const int chainOpts[] = {UI_OPT_NATURAL_CHAINS, UI_OPT_VAR_CHAIN_SPEED,
                                    UI_OPT_VAR_CHAIN_DAMPING, UI_OPT_BACK};
    static const int chainStrs[] = {UI_STR_OPT_NATURAL_CHAINS, UI_STR_OPT_VAR_CHAIN_SPEED,
                                    UI_STR_OPT_VAR_CHAIN_DAMPING, UI_STR_BACK};
    /* the New Game's Customize (its three pages, Mirror mode and New Game+)
       and the three pages: every row of the draft */
    static const int custOpts[] = {UI_OPT_LINK,           UI_OPT_LINK,         UI_OPT_LINK,
                                   UI_OPT_NEWGAME_MIRROR, UI_OPT_NEWGAME_PLUS, UI_OPT_BACK};
    static const int custStrs[] = {UI_STR_SECTION_SHADOWS,  UI_STR_SECTION_COMBAT,
                                   UI_STR_DIFF_RULES,       UI_STR_OPT_MIRROR,
                                   UI_STR_OPT_NEWGAME_PLUS, UI_STR_BACK};
    static const int shadowOpts[] = {
        UI_OPT_SHADOW_SPEED, UI_OPT_VAR_TOUGHNESS,    UI_OPT_VAR_AGGRESSION,  UI_OPT_VAR_PEACEFUL,
        UI_OPT_YORDA,        UI_OPT_SHADOWS_TOGETHER, UI_OPT_DIFF_NO_SHADOWS, UI_OPT_BACK};
    static const int shadowStrs[] = {UI_STR_OPT_SHADOW_SPEED,   UI_STR_OPT_VAR_TOUGHNESS,
                                     UI_STR_OPT_VAR_AGGRESSION, UI_STR_OPT_VAR_PEACEFUL,
                                     UI_STR_OPT_YORDA,          UI_STR_OPT_SHADOWS_TOGETHER,
                                     UI_STR_DIFF_NO_SHADOWS,    UI_STR_BACK};
    static const int combatOpts[] = {UI_OPT_VAR_AUTO_GUARD,
                                     UI_OPT_VAR_ATTACK_TURN,
                                     UI_OPT_VAR_SHADOWS_WAIT_DOWN,
                                     UI_OPT_VAR_ONE_HIT,
                                     UI_OPT_VAR_NEVER_DODGE,
                                     UI_OPT_VAR_BARRIER,
                                     UI_OPT_BACK};
    static const int combatStrs[] = {UI_STR_OPT_VAR_AUTO_GUARD,
                                     UI_STR_OPT_VAR_ATTACK_TURN,
                                     UI_STR_OPT_VAR_SHADOWS_WAIT_DOWN,
                                     UI_STR_OPT_VAR_ONE_HIT,
                                     UI_STR_OPT_VAR_NEVER_DODGE,
                                     UI_STR_OPT_VAR_BARRIER,
                                     UI_STR_BACK};
    static const int rulesOpts[] = {UI_OPT_PIT_TIME,
                                    UI_OPT_YORDA_TRIPS,
                                    UI_OPT_VAR_NO_HINTS,
                                    UI_OPT_DIFF_KNOCK_LIMIT,
                                    UI_OPT_DIFF_KNOCK_SCOPE,
                                    UI_OPT_DIFF_PERMADEATH,
                                    UI_OPT_BACK};
    static const int rulesStrs[] = {UI_STR_OPT_PIT_TIME,
                                    UI_STR_OPT_YORDA_TRIPS,
                                    UI_STR_OPT_VAR_NO_HINTS,
                                    UI_STR_DIFF_KNOCK_LIMIT,
                                    UI_STR_DIFF_KNOCK_SCOPE,
                                    UI_STR_DIFF_PERMADEATH,
                                    UI_STR_BACK};
    static const int cutOpts[] = {UI_OPT_SKIP_OPENING, UI_OPT_VAR_NO_LOOK, UI_OPT_ZOOM_KEEP,
                                  UI_OPT_VAR_IGNORE_CAMS, UI_OPT_BACK};
    static const int cutStrs[] = {UI_STR_OPT_SKIP_OPENING, UI_STR_OPT_VAR_NO_LOOK,
                                  UI_STR_OPT_ZOOM_KEEP, UI_STR_OPT_VAR_IGNORE_CAMS, UI_STR_BACK};
    static const int listOpts[8] = {UI_OPT_LIST, UI_OPT_LIST, UI_OPT_LIST, UI_OPT_LIST,
                                    UI_OPT_LIST, UI_OPT_LIST, UI_OPT_LIST, UI_OPT_LIST};
    static const int listStrs[8] = {-1, -1, -1, -1, -1, -1, -1, -1};

    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    CHECK(labelsAre(UI_PAGE_MAIN, mainOpts, mainStrs, 16), "main page rows");
    CHECK(labelsAre(UI_PAGE_GRAPHICS, apiOpts, apiStrs, 6), "Graphics page rows");
    CHECK(labelsAre(UI_PAGE_EFFECTS, fxOpts, fxStrs, 9), "effects rows");
    CHECK(labelsAre(UI_PAGE_PICTURE, picOpts, picStrs, 18), "picture rows");
    CHECK(labelsAre(UI_PAGE_DEVELOPER, devOpts, devStrs, 6), "developer rows");
    {
        /* the Characters and Unused content links, then Add to Steam,
           Export textures, Back up your data and Restore from a backup
           (hidden without a host) before the pop-ups and Back */
        static const int extrasOpts[] = {UI_OPT_EXTRAS_MUSIC,   UI_OPT_EXTRAS_MODELS,
                                         UI_OPT_EXTRAS_CREDITS, UI_OPT_LINK,
                                         UI_OPT_LINK,           UI_OPT_EXTRAS_STEAM,
                                         UI_OPT_EXTRAS_DESKTOP, UI_OPT_EXTRAS_EXPORT_TEXTURES,
                                         UI_OPT_EXTRAS_BACKUP,  UI_OPT_EXTRAS_RESTORE,
                                         UI_OPT_ACH_POPUPS,     UI_OPT_BACK};
        static const int extrasStrs[] = {
            UI_STR_EXTRAS_MUSIC,       UI_STR_EXTRAS_MODELS,          UI_STR_EXTRAS_CREDITS,
            UI_STR_SECTION_CHARACTERS, UI_STR_SECTION_UNUSED,         UI_STR_EXTRAS_STEAM,
            UI_STR_EXTRAS_DESKTOP,     UI_STR_EXTRAS_EXPORT_TEXTURES, UI_STR_EXTRAS_BACKUP,
            UI_STR_EXTRAS_RESTORE,     UI_STR_OPT_ACH_POPUPS,         UI_STR_BACK};
        CHECK(labelsAre(UI_PAGE_EXTRAS, extrasOpts, extrasStrs, 12), "Extras page rows");
        /* Extras > Unused content: the two test rooms, the movie, the art,
           Back (each shown by the host: settings_extras_test testUnused) */
        static const int unusedOpts[] = {UI_OPT_UNUSED_ARENA, UI_OPT_UNUSED_CLIMB,
                                         UI_OPT_UNUSED_MOVIE, UI_OPT_UNUSED_ART, UI_OPT_BACK};
        static const int unusedStrs[] = {UI_STR_UNUSED_ARENA, UI_STR_UNUSED_CLIMB,
                                         UI_STR_UNUSED_MOVIE, UI_STR_UNUSED_ART, UI_STR_BACK};
        CHECK(labelsAre(UI_PAGE_UNUSED, unusedOpts, unusedStrs, 5), "Unused content page rows");
    }
    CHECK(labelsAre(UI_PAGE_DISPLAY, dispOpts, dispStrs, 9),
          "display rows (Frame rate without a framerate key)");
    CHECK(labelsAre(UI_PAGE_AUDIO, audioOpts, audioStrs, 8), "audio rows");
    CHECK(labelsAre(UI_PAGE_CONTROLS, ctlOpts, ctlStrs, 22),
          "controls rows (Light bar and Trigger stages among them, hidden without such a pad)");
    CHECK(labelsAre(UI_PAGE_TOUCH, touchOpts, touchStrs, 9), "touch screen rows");
    CHECK(ui_settings_page_rows(UI_PAGE_TOUCH_LAYOUT, NULL, NULL, NULL, 16) == 0,
          "the Edit layout page has no rows");
    {
        /* Touch screen opens its page, Edit layout the editor's */
        int cl[24], co[24];
        const int cn = ui_settings_page_rows(UI_PAGE_CONTROLS, cl, co, NULL, 24);
        CHECK(cn == 22 && co[20] == UI_OPT_LINK &&
                  lt_ext_prop(cl[20])->right == ui_settings_page_layout(UI_PAGE_TOUCH),
              "Touch screen opens its page");
    }
    CHECK(labelsAre(UI_PAGE_GAMEPLAY, gameOpts, gameStrs, 11), "gameplay rows");
    CHECK(labelsAre(UI_PAGE_CHAINS, chainOpts, chainStrs, 4), "Gameplay > Chains rows");
    CHECK(labelsAre(UI_PAGE_CUTSCENES, cutOpts, cutStrs, 5), "Gameplay > Cutscenes rows");
    CHECK(labelsAre(UI_PAGE_CUSTOMIZE, custOpts, custStrs, 6), "Customize rows");
    CHECK(labelsAre(UI_PAGE_SHADOWS, shadowOpts, shadowStrs, 8), "Customize > Shadows rows");
    CHECK(labelsAre(UI_PAGE_COMBAT, combatOpts, combatStrs, 7), "Customize > Combat rows");
    CHECK(labelsAre(UI_PAGE_RULES, rulesOpts, rulesStrs, 7), "Customize > Rules rows");
    {
        /* Chains and Cutscenes open their pages, right before Back (settings_extra's
           testNaturalChains and testSkipOpening walk them and back); Customize's
           three links its pages, which no Settings page leads to */
        static const UiSettingsPage kSub[2] = {UI_PAGE_CHAINS, UI_PAGE_CUTSCENES};
        static const UiSettingsPage kCust[3] = {UI_PAGE_SHADOWS, UI_PAGE_COMBAT, UI_PAGE_RULES};
        int gl[16], go[16];
        const int gn = ui_settings_page_rows(UI_PAGE_GAMEPLAY, gl, go, NULL, 16);
        CHECK(gn == 11, "Gameplay: eleven rows (%d)", gn);
        for (int k = 0; k < 2 && gn == 11; k++) {
            CHECK(go[7 + k] == UI_OPT_LINK &&
                      lt_ext_prop(gl[7 + k])->right == ui_settings_page_layout(kSub[k]),
                  "Gameplay row %d opens page %d", 7 + k, kSub[k]);
        }
        /* the Difficulty link opens Customize (read-only), from Gameplay only */
        CHECK(gn == 11 && go[9] == UI_OPT_LINK &&
                  lt_ext_prop(gl[9])->right == ui_settings_page_layout(UI_PAGE_CUSTOMIZE),
              "Gameplay's Difficulty link opens Customize");
        const int cn = ui_settings_page_rows(UI_PAGE_CUSTOMIZE, gl, go, NULL, 16);
        CHECK(cn == 6, "Customize: six rows (%d)", cn);
        for (int k = 0; k < 3 && cn == 6; k++) {
            CHECK(go[k] == UI_OPT_LINK &&
                      lt_ext_prop(gl[k])->right == ui_settings_page_layout(kCust[k]),
                  "Customize row %d opens page %d", k, kCust[k]);
        }
        for (int p = 0; p < UI_PAGE_COUNT; p++) {
            int pl[24];
            const int pn = ui_settings_page_rows((UiSettingsPage)p, pl, NULL, NULL, 24);
            for (int k = 0; k < pn && p != UI_PAGE_CUSTOMIZE; k++) {
                for (int c = 0; c < 3; c++) {
                    CHECK(lt_ext_prop(pl[k])->right != ui_settings_page_layout(kCust[c]),
                          "page %d row %d does not open Customize's page %d", p, k, kCust[c]);
                }
                CHECK(p == UI_PAGE_GAMEPLAY ||
                          lt_ext_prop(pl[k])->right != ui_settings_page_layout(UI_PAGE_CUSTOMIZE),
                      "page %d row %d does not open Customize", p, k);
            }
        }
    }
    /* the pop-ups switch is an item of the list (first, before the achievements), not a row of its own */
    CHECK(labelsAre(UI_PAGE_ACHIEVEMENTS, listOpts, listStrs, 8), "achievement slots");
    CHECK(labelsAre(UI_PAGE_REMAP, listOpts, listStrs, 8), "remap slots");

    /* sections open their pages; the rows loop like the Options rows */
    int main = ui_settings_row_of(UI_PAGE_MAIN, UI_OPT_LINK);
    CHECK(lt_ext_prop(main)->right == ui_settings_page_layout(UI_PAGE_DISPLAY), "Display opens");
    int labels[20], n = ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 20);
    CHECK(lt_ext_prop(labels[n - 1])->downItem == labels[0] &&
              lt_ext_prop(labels[0])->upItem == labels[n - 1],
          "main rows wrap");
    /* each page is a contiguous range of port rows, its own layout */
    for (int p = 0; p < UI_PAGE_COUNT; p++) {
        LtProp *l = lt_ext_layout(ui_settings_page_layout((UiSettingsPage)p));
        CHECK(ui_settings_page_layout((UiSettingsPage)p) >= LT_GAME_LAYOUT_COUNT &&
                  l->first >= LT_GAME_PROPERTY_COUNT && l->last > l->first && l->proc != NULL,
              "page %d layout", p);
    }
    /* Shadows never take Yorda on Customize > Shadows, on neither Gameplay nor its Chains page */
    int yorda = ui_settings_row_of(UI_PAGE_SHADOWS, UI_OPT_YORDA);
    CHECK(yorda >= 0 && ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_YORDA) < 0 &&
              ui_settings_row_of(UI_PAGE_CHAINS, UI_OPT_YORDA) < 0,
          "the Yorda row");
    /* the Gameplay page holds the stick fix */
    CHECK(ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_STICK_FIX) >= 0, "the stick fix row");
    CHECK(ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_STICK_FIX) >= 0, "also on Controls");
    /* no Menu text or Font row (one behaviour: the game's
       words are the table's text, the port's own Arimo) */
    {
        int rows[16];
        const int n = ui_settings_page_rows(UI_PAGE_DISPLAY, rows, NULL, NULL, 16);
        for (int k = 0; k < n; k++) {
            CHECK(strcmp(lt_ext_row_text(rows[k]), "Menu text") != 0 &&
                      strcmp(lt_ext_row_text(rows[k]), "Font") != 0,
                  "Display row %d: \"%s\"", k, lt_ext_row_text(rows[k]));
        }
    }
    /* the New Game screen */
    int ml = ui_new_game_screen_layout();
    CHECK(ml >= LT_GAME_LAYOUT_COUNT && lt_ext_layout(ml)->proc != NULL, "New Game screen layout");
    {
        /* Difficulty (its value and two arrows after it, owned by it),
           Customize at pitch 24 from y 46, the Start row centred under them
           at 100; no Mirror mode or New Game+ row (they are Customize's) */
        const int d = ui_new_game_screen_difficulty(), c = ui_new_game_screen_customize();
        const int st = ui_new_game_screen_start();
        CHECK(d >= 0 && strcmp(lt_ext_row_text(d), "Difficulty") == 0 &&
                  lt_ext_prop(d)->selectable && lt_ext_prop(d + 1)->ownerItem == d &&
                  lt_ext_prop(d + 2)->ownerItem == d && lt_ext_prop(d + 3)->ownerItem == d &&
                  lt_ext_pointer_role(d + 1) == LT_POINTER_STEP &&
                  lt_ext_pointer_role(d + 2) == LT_POINTER_LEFT &&
                  lt_ext_pointer_role(d + 3) == LT_POINTER_RIGHT,
              "the Difficulty row, its value and arrows (%d)", d);
        CHECK(c >= 0 && strcmp(lt_ext_row_text(c), "Customize") == 0, "the Customize row (%d)", c);
        CHECK(lt_ext_prop(d)->dispY == 46 && lt_ext_prop(c)->dispY == 70 &&
                  lt_ext_prop(st)->dispY == 100,
              "the rows at 46, 70, Start at 100 (%d %d %d)", lt_ext_prop(d)->dispY,
              lt_ext_prop(c)->dispY, lt_ext_prop(st)->dispY);
        {
            /* the screen's rows: Difficulty's four, Customize, Start, the
               note (at 182); none reads Mirror mode, New Game+, Off or On */
            const LtProp *nl = lt_ext_layout(ml);
            int selectable = 0;
            for (int k = nl->first; k < nl->last; k++) {
                const char *t = lt_ext_row_text(k);
                selectable += lt_ext_prop(k)->selectable && lt_ext_prop(k)->ownerItem < 0;
                CHECK(strcmp(t, "Mirror mode") != 0 && strcmp(t, "New Game+") != 0 &&
                          strcmp(t, "Off") != 0 && strcmp(t, "On") != 0,
                      "New Game screen row %d is no Mirror mode / New Game+ row (\"%s\")", k, t);
            }
            CHECK(nl->last - nl->first == 7 && selectable == 3 &&
                      lt_ext_prop(nl->last - 1)->dispY == 182,
                  "seven rows (%d), three items (%d), the note at 182 (%d)", nl->last - nl->first,
                  selectable, lt_ext_prop(nl->last - 1)->dispY);
        }
        CHECK(st >= 0 && strcmp(lt_ext_row_text(st), "Start") == 0, "the Start row (%d)", st);
        gFlagGameClear = 0;
        const int m0 = ui_new_game_screen_enter();
        CHECK(m0 == ml && lt_ext_layout(ml)->curItem == d &&
                  strcmp(lt_ext_row_text(d + 1), "Normal") == 0,
              "entered: the cursor on Difficulty, Normal (\"%s\")", lt_ext_row_text(d + 1));
        CHECK(lt_ext_prop(d)->upItem == st && lt_ext_prop(d)->downItem == c &&
                  lt_ext_prop(c)->upItem == d && lt_ext_prop(c)->downItem == st &&
                  lt_ext_prop(st)->upItem == c && lt_ext_prop(st)->downItem == d,
              "up/down: Difficulty, Customize, Start, round");
    }
    {
        /* every row of the screen inside the layout, the note's bottom
           at 212 at most */
        const LtProp *l = lt_ext_layout(ml);
        for (int k = l->first; k < l->last; k++) {
            CHECK(lt_ext_prop(k)->dispY >= 40 &&
                      lt_ext_prop(k)->dispY + lt_ext_prop(k)->dispH <= 212,
                  "New Game screen row %d in 40..212 (%d+%d)", k, lt_ext_prop(k)->dispY,
                  lt_ext_prop(k)->dispH);
        }
    }

    /* the Frame rate row in either preset, its value from the file */
    useConfig("[video]\npreset = \"enhanced\"\nframerate = \"144\"\n");
    lt_ext_reset();
    ui_settings_reset();
    ui_settings_install();
    CHECK(labelsAre(UI_PAGE_DISPLAY, dispOpts, dispStrs, 9), "display rows (Enhanced)");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_FRAMERATE), "144 fps") == 0, "framerate 144 (%s)",
          ui_settings_value_text(UI_OPT_FRAMERATE));
}

/* Review finding 1: Settings (its Music page and the photo, quit and
   New Game screens included) and the model viewer's two screens built
   together stay inside the layout extension, with room to spare, and no
   row or layout came back -1.  The viewer's rows are built as
   port/game/model_viewer.c build() builds them (a heading, a list of 8
   slots with a right column, its hint; a list of 8 slots, two hints, three
   rows; two layouts). */
static int budgetCount(void *user)
{
    (void)user;
    return 3;
}

static void budgetFill(void *user, int d, UiListSlot *out)
{
    (void)user;
    (void)d;
    out->label = "model";
}

static void testBudget(void)
{
    enum { MARGIN = 64 };

    static const UiListDef def = {budgetCount, budgetFill, NULL, NULL, NULL};
    static UiList list, anim;
    static UiHint listHint, sticks, keys;
    UiListStyle st;

    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_set_version("v0.7.1-rc1"); /* the Main page's version row counts */
    ui_settings_install();
    ui_settings_set_version(NULL);
    const int settingsRows = lt_ext_prop_count(), settingsLayouts = lt_ext_layout_count();
    for (int p = 0; p < UI_PAGE_COUNT; p++) {
        int rows[64];
        const int n = ui_settings_page_rows((UiSettingsPage)p, rows, NULL, NULL, 64);
        CHECK(ui_settings_page_layout((UiSettingsPage)p) >= LT_GAME_LAYOUT_COUNT,
              "page %d has its layout", p);
        for (int k = 0; k < n && k < 64; k++) {
            CHECK(rows[k] >= LT_GAME_PROPERTY_COUNT, "page %d row %d: index %d", p, k, rows[k]);
        }
    }
    /* the model viewer's screens, after Settings as in the game */
    const int first = LT_GAME_PROPERTY_COUNT + lt_ext_prop_count();
    const int header = ui_settings_add_row(20, 12, 600, 40, 0, -1, UI_STR_EXTRAS_MODELS, NULL,
                                           30.0f, UI_ALIGN_CENTER);
    memset(&st, 0, sizeof(st));
    st.y0 = 40;
    st.pitch = 18;
    st.label = (UiListCol){40, 400, 24.0f, UI_ALIGN_LEFT};
    st.colA = (UiListCol){440, 160, 21.0f, UI_ALIGN_RIGHT};
    st.statusY = 196;
    ui_list_build(&list, &def, NULL, &st);
    ui_hint_build(&listHint, 196, 19.0f, ui_hint_mv_list, UI_HINT_MV_LIST_COUNT);
    const int l1 = lt_ext_add_layout(&(LtProp){
        .first = first, .last = LT_GAME_PROPERTY_COUNT + lt_ext_prop_count(), .link = -1});
    const int first2 = LT_GAME_PROPERTY_COUNT + lt_ext_prop_count();
    memset(&st, 0, sizeof(st));
    st.y0 = 30;
    st.pitch = 15;
    st.label = (UiListCol){404, 216, 18.0f, UI_ALIGN_LEFT};
    st.colA = (UiListCol){620, 4, 18.0f, UI_ALIGN_RIGHT};
    st.statusY = 196;
    ui_list_build(&anim, &def, NULL, &st);
    ui_hint_build(&sticks, 180, 19.0f, ui_hint_mv_sticks, UI_HINT_MV_STICKS_COUNT);
    ui_hint_build(&keys, 196, 19.0f, ui_hint_mv_keys, UI_HINT_MV_KEYS_COUNT);
    int last = -1;
    for (int k = 0; k < 3; k++) {
        last = ui_settings_add_row(24, 10 + 14 * k, 360, 30, 0, -1, 0, " ", 19.0f, UI_ALIGN_LEFT);
        CHECK(last >= LT_GAME_PROPERTY_COUNT, "viewer row %d: index %d", k, last);
    }
    const int l2 = lt_ext_add_layout(&(LtProp){
        .first = first2, .last = LT_GAME_PROPERTY_COUNT + lt_ext_prop_count(), .link = -1});
    CHECK(header >= 0 && l1 >= 0 && l2 >= 0, "the viewer's heading and layouts (%d, %d, %d)",
          header, l1, l2);
    for (int i = 0; i < UI_LIST_SLOTS; i++) {
        CHECK(list.label[i] >= 0 && list.colA[i] >= 0 && anim.label[i] >= 0 && anim.colA[i] >= 0,
              "viewer list slot %d", i);
    }
    CHECK(list.status >= 0 && anim.status >= 0, "the viewer lists' status rows");
    const int rows = lt_ext_prop_count(), layouts = lt_ext_layout_count();
    printf("settings_test: layout extension: Settings %d rows, %d layouts; with the model viewer "
           "%d of %d rows, %d of %d layouts\n",
           settingsRows, settingsLayouts, rows, LT_EXT_MAX_PROPERTIES, layouts, LT_EXT_MAX_LAYOUTS);
    CHECK(rows + MARGIN <= LT_EXT_MAX_PROPERTIES, "%d rows leave %d of %d spare (at least %d)",
          rows, LT_EXT_MAX_PROPERTIES - rows, LT_EXT_MAX_PROPERTIES, MARGIN);
    CHECK(layouts + 4 <= LT_EXT_MAX_LAYOUTS, "%d layouts leave %d of %d spare (at least 4)",
          layouts, LT_EXT_MAX_LAYOUTS - layouts, LT_EXT_MAX_LAYOUTS);
    /* a bad index reads and writes a scratch row, never memory outside the
       tables */
    LtProperty *bad = lt_ext_prop(-1);
    CHECK(bad != NULL && lt_ext_prop_index(bad) == -1, "lt_ext_prop(-1) is a scratch row");
    bad->downItem = 5;
    CHECK(lt_ext_prop(LT_GAME_PROPERTY_COUNT + rows)->downItem == 0,
          "past the last row: a fresh scratch row");
    CHECK(lt_ext_prop_index(lt_ext_prop(LT_GAME_PROPERTY_COUNT - 1)) == LT_GAME_PROPERTY_COUNT - 1,
          "the game's last row is the game's");
}

/* the Frame rate row steps original, uncapped, 60, 120, 144, 240 */
static void testFramerate(void)
{
    static const int want[] = {ICO_FRAMERATE_UNCAPPED, 60, 120, 144, 240, ICO_FRAMERATE_ORIGINAL};
    static const char *const text[] = {"Uncapped", "60 fps",  "120 fps",
                                       "144 fps",  "240 fps", "Original"};
    char p[1100];
    IcoVideoOptions o;

    useConfig("[video]\nframerate = \"original\"\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    CHECK(ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_FRAMERATE) >= 0, "the row (Original preset)");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_FRAMERATE), "Original") == 0, "framerate Original");
    for (int i = 0; i < 6; i++) {
        ui_settings_step(UI_OPT_FRAMERATE, 1);
        ico_video_get(&o);
        CHECK(o.framerate == want[i] &&
                  strcmp(ui_settings_value_text(UI_OPT_FRAMERATE), text[i]) == 0,
              "Right %d: %d \"%s\"", i + 1, o.framerate, ui_settings_value_text(UI_OPT_FRAMERATE));
    }
    ui_settings_step(UI_OPT_FRAMERATE, -1);
    ico_video_get(&o);
    CHECK(o.framerate == 240, "Left from original wraps to 240");
    /* the preset is not changed by the row; the rate is in force in the
       Original preset too */
    CHECK(ico_video_preset(&o) == ICO_VIDEO_ORIGINAL && ico_video_framerate() == 240,
          "Original preset: the row's rate in force");

    /* a cap the list does not hold steps to its neighbours */
    useConfig("[video]\nframerate = \"100\"\n");
    ui_settings_step(UI_OPT_FRAMERATE, 1);
    ico_video_get(&o);
    CHECK(o.framerate == 120, "100 Right: 120 (%d)", o.framerate);
    useConfig("[video]\nframerate = \"100\"\n");
    ui_settings_step(UI_OPT_FRAMERATE, -1);
    ico_video_get(&o);
    CHECK(o.framerate == 60, "100 Left: 60 (%d)", o.framerate);
    useConfig("[video]\nframerate = \"30\"\n");
    ui_settings_step(UI_OPT_FRAMERATE, -1);
    ico_video_get(&o);
    CHECK(o.framerate == ICO_FRAMERATE_UNCAPPED, "30 Left: uncapped (%d)", o.framerate);
    useConfig("[video]\nframerate = \"500\"\n");
    ui_settings_step(UI_OPT_FRAMERATE, 1);
    ico_video_get(&o);
    CHECK(o.framerate == ICO_FRAMERATE_ORIGINAL, "500 Right: original (%d)", o.framerate);
    useConfig("[video]\nframerate = \"500\"\n");
    ui_settings_step(UI_OPT_FRAMERATE, -1);
    ico_video_get(&o);
    CHECK(o.framerate == 240, "500 Left: 240 (%d)", o.framerate);

    /* persisted as [video] framerate, the string ico_video_parse_framerate reads */
    ui_settings_step(UI_OPT_FRAMERATE, -1); /* 240 -> 144 */
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "video.framerate") != NULL &&
              strcmp(ico_toml_get(t, "video.framerate"), "144") == 0,
          "[video] framerate = \"144\"");
    ico_toml_free(t);
    ui_settings_step(UI_OPT_FRAMERATE, -1); /* 120 */
    ui_settings_step(UI_OPT_FRAMERATE, -1); /* 60 */
    ui_settings_step(UI_OPT_FRAMERATE, -1); /* uncapped */
    CHECK(ui_settings_save() == 0, "save");
    t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "video.framerate") != NULL &&
              strcmp(ico_toml_get(t, "video.framerate"), "uncapped") == 0,
          "[video] framerate = \"uncapped\"");
    ico_toml_free(t);
}

/* the Frame rate counter row: Off by default, Right and Left both switch it,
   the preset is not changed, [video] show_fps is saved, a file's true is
   read, and the row is on the Display page with its table text */
static void testShowFps(void)
{
    char p[1100];
    IcoVideoOptions o;

    useConfig("[video]\npreset = \"enhanced\"\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    CHECK(ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_SHOW_FPS) >= 0, "the row on Display");
    CHECK(strcmp(ui_str(UI_STR_OPT_SHOW_FPS), "Frame rate counter") == 0, "its label");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_SHOW_FPS), "Off") == 0, "Off by default (%s)",
          ui_settings_value_text(UI_OPT_SHOW_FPS));
    ico_video_get(&o);
    const int presetBefore = ico_video_preset(&o); /* a lone preset key sets nothing: Original */
    ui_settings_step(UI_OPT_SHOW_FPS, 1);
    ico_video_get(&o);
    CHECK(o.showFps == 1 && ico_video_show_fps() == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_SHOW_FPS), "On") == 0,
          "Right: On (%d \"%s\")", o.showFps, ui_settings_value_text(UI_OPT_SHOW_FPS));
    CHECK(ico_video_preset(&o) == presetBefore, "the preset is not changed");
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "video.show_fps") != NULL &&
              strcmp(ico_toml_get(t, "video.show_fps"), "true") == 0,
          "[video] show_fps = true");
    ico_toml_free(t);
    ui_settings_step(UI_OPT_SHOW_FPS, -1);
    ico_video_get(&o);
    CHECK(o.showFps == 0 && strcmp(ui_settings_value_text(UI_OPT_SHOW_FPS), "Off") == 0,
          "Left: Off again");
    useConfig("[video]\nshow_fps = true\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_SHOW_FPS), "On") == 0, "a file's true: On");
}

/* the Preset row reads Original, Enhanced or Custom, and its step is the
   shortcut; the CRT note under Resolution; the Window mode row's query */
static int s_fsAnswer, s_fsAsked;

static int fakeWindowMode(void)
{
    s_fsAsked++;
    return s_fsAnswer;
}

static int rowWithPrefix(UiSettingsPage page, const char *prefix)
{
    LtProp *l = lt_ext_layout(ui_settings_page_layout(page));
    for (int j = l->first; j < l->last; j++) {
        if (strncmp(lt_ext_row_text(j), prefix, strlen(prefix)) == 0) {
            return j;
        }
    }
    return -1;
}

/* every page's note, in every language, as its row draws it: at most two
   lines (the note row starts at y 196 of 226, so a third line is cut off),
   and whole (setNote's 256-byte buffer drops the tail of a longer text) */
static void stripBlanks(const char *in, char *out)
{
    for (; *in; in++) {
        if (*in != ' ' && *in != '\n') {
            *out++ = *in;
        }
    }
    *out = '\0';
}

static void testNotesFit(void)
{
    /* the eight tables and the community translations (an id one leaves
       untranslated is the English note) */
    static const char *const kLang[UI_LANG_TABLES] = {
        "en", "fr", "de", "it", "es", "ja", "ko", "zh", "ru-bobttz", "ru-cobra838", "pt-br"};
    int checked = 0;
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        ui_set_language((UiLang)lang);
        for (int pg = 0; pg < UI_PAGE_COUNT; pg++) {
            for (int i = 0; i < 40; i++) {
                const int str = ui_settings_page_note_str((UiSettingsPage)pg, i);
                char buf[256], a[512], b[512];
                const char *nl;
                if (str < 0) {
                    continue;
                }
                const unsigned srcLen = ui_settings_wrap_note(str, buf, sizeof(buf));
                nl = strchr(buf, '\n');
                checked++;
                CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL,
                      "%s page %d note %d: at most two lines (%s)", kLang[lang], pg, str, buf);
                CHECK(srcLen < sizeof(buf) - 1, "%s page %d note %d: %u bytes, under the buffer",
                      kLang[lang], pg, str, srcLen);
                stripBlanks(buf, a);
                stripBlanks(ui_str((UiStrId)str), b);
                CHECK(ui_str_takes_serial((UiStrId)str) ||
                          strstr(ui_str((UiStrId)str), "%s") != NULL || strcmp(a, b) == 0,
                      "%s page %d note %d: the wrap kept the whole text", kLang[lang], pg, str);
            }
        }
    }
    ui_set_language(UI_LANG_EN);
    CHECK(checked >= UI_LANG_COUNT * 10, "the notes were found (%d)", checked);
}

/* the Downsampling row (issue 149): on Picture right after Anti-aliasing,
   Off by default, Right and Left both switch it, the preset is not changed,
   [video] downsample is saved as "box", a file's "box" is read, and its note
   is on the page */
static void testDownsample(void)
{
    char p[1100];
    IcoVideoOptions o;
    int l[16], op[16];

    useConfig("[video]\npreset = \"enhanced\"\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    const int n = ui_settings_page_rows(UI_PAGE_PICTURE, l, op, NULL, 16);
    CHECK(n > 2 && op[0] == UI_OPT_ANTI_ALIAS && op[1] == UI_OPT_DOWNSAMPLE,
          "the row is on Picture right after Anti-aliasing");
    CHECK(ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_DOWNSAMPLE) < 0, "not on Display");
    CHECK(strcmp(ui_str(UI_STR_OPT_DOWNSAMPLE), "Downsampling") == 0, "its label");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DOWNSAMPLE), "Off") == 0, "Off by default (%s)",
          ui_settings_value_text(UI_OPT_DOWNSAMPLE));
    CHECK(rowWithPrefix(UI_PAGE_PICTURE, "Draws at the Resolution above") >= 0,
          "its note is on the page");
    ico_video_get(&o);
    const int presetBefore = ico_video_preset(&o);
    ui_settings_step(UI_OPT_DOWNSAMPLE, 1);
    ico_video_get(&o);
    CHECK(o.downsample == ICO_DOWNSAMPLE_BOX && ico_video_downsample() == ICO_DOWNSAMPLE_BOX &&
              strcmp(ui_settings_value_text(UI_OPT_DOWNSAMPLE), "To original size") == 0,
          "Right: To original size (%d \"%s\")", o.downsample,
          ui_settings_value_text(UI_OPT_DOWNSAMPLE));
    CHECK(ico_video_preset(&o) == presetBefore, "the preset is not changed");
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "video.downsample") != NULL &&
              strcmp(ico_toml_get(t, "video.downsample"), "box") == 0,
          "[video] downsample = \"box\"");
    ico_toml_free(t);
    ui_settings_step(UI_OPT_DOWNSAMPLE, -1);
    ico_video_get(&o);
    CHECK(o.downsample == ICO_DOWNSAMPLE_OFF &&
              strcmp(ui_settings_value_text(UI_OPT_DOWNSAMPLE), "Off") == 0,
          "Left: Off again");
    useConfig("[video]\ndownsample = \"box\"\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DOWNSAMPLE), "To original size") == 0,
          "a file's box: To original size");
}

/* the Upscaling row (issue 99): on Picture right after Downsampling with
   Sharpness under it (shown only while Upscaling is on), Off by default,
   Right and Left both switch it, Sharpness 80 by default stepping by 10 and
   held at 0 and 100, the preset is not changed, [video] upscaling = "fsr1"
   and upscaling_sharpness are saved, a file's are read, and the note is on
   the page */
static void testUpscale(void)
{
    char p[1100];
    IcoVideoOptions o;
    int l[18], op[18];

    useConfig("[video]\npreset = \"enhanced\"\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    const int n = ui_settings_page_rows(UI_PAGE_PICTURE, l, op, NULL, 18);
    CHECK(n > 5 && op[1] == UI_OPT_DOWNSAMPLE && op[2] == UI_OPT_UPSCALE &&
              op[3] == UI_OPT_UPSCALE_QUALITY && op[4] == UI_OPT_UPSCALE_SHARPNESS,
          "the rows are on Picture right after Downsampling");
    CHECK(ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_UPSCALE) < 0, "not on Display");
    CHECK(strcmp(ui_str(UI_STR_OPT_UPSCALE), "Upscaling") == 0 &&
              strcmp(ui_str(UI_STR_OPT_UPSCALE_SHARPNESS), "Sharpness") == 0,
          "their labels");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE), "Off") == 0, "Off by default (%s)",
          ui_settings_value_text(UI_OPT_UPSCALE));
    CHECK(!ui_settings_opt_shown(UI_OPT_UPSCALE_SHARPNESS), "Sharpness hidden while Off");
    CHECK(rowWithPrefix(UI_PAGE_PICTURE, "FSR (AMD) sharpens a picture") >= 0,
          "its note is on the page");
    ico_video_get(&o);
    const int presetBefore = ico_video_preset(&o);
    ui_settings_step(UI_OPT_UPSCALE, 1);
    ico_video_get(&o);
    CHECK(o.upscale == ICO_UPSCALE_FSR1 && ico_video_upscale() == ICO_UPSCALE_FSR1 &&
              strcmp(ui_settings_value_text(UI_OPT_UPSCALE), "FSR 1.0") == 0,
          "Right: FSR 1.0 (%d \"%s\")", o.upscale, ui_settings_value_text(UI_OPT_UPSCALE));
    CHECK(ui_settings_opt_shown(UI_OPT_UPSCALE_SHARPNESS), "Sharpness shown while on");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE_SHARPNESS), "80 (Default)") == 0,
          "Sharpness 80 by default (%s)", ui_settings_value_text(UI_OPT_UPSCALE_SHARPNESS));
    ui_settings_step(UI_OPT_UPSCALE_SHARPNESS, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE_SHARPNESS), "90") == 0, "Right: 90 (%s)",
          ui_settings_value_text(UI_OPT_UPSCALE_SHARPNESS));
    ui_settings_step(UI_OPT_UPSCALE_SHARPNESS, 1);
    ui_settings_step(UI_OPT_UPSCALE_SHARPNESS, 1);
    CHECK(ico_video_upscale_sharpness() == 100, "held at 100 (%d)", ico_video_upscale_sharpness());
    for (int i = 0; i < 12; i++) {
        ui_settings_step(UI_OPT_UPSCALE_SHARPNESS, -1);
    }
    CHECK(ico_video_upscale_sharpness() == 0, "held at 0 (%d)", ico_video_upscale_sharpness());
    for (int i = 0; i < 7; i++) {
        ui_settings_step(UI_OPT_UPSCALE_SHARPNESS, 1);
    }
    ico_video_get(&o);
    CHECK(ico_video_preset(&o) == presetBefore, "the preset is not changed");
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "video.upscaling") != NULL &&
              strcmp(ico_toml_get(t, "video.upscaling"), "fsr1") == 0 &&
              ico_toml_get(t, "video.upscaling_sharpness") != NULL &&
              strcmp(ico_toml_get(t, "video.upscaling_sharpness"), "70") == 0,
          "[video] upscaling = \"fsr1\", upscaling_sharpness = 70");
    ico_toml_free(t);
    ui_settings_step(UI_OPT_UPSCALE, -1);
    ico_video_get(&o);
    CHECK(o.upscale == ICO_UPSCALE_OFF &&
              strcmp(ui_settings_value_text(UI_OPT_UPSCALE), "Off") == 0,
          "Left: Off again");
    useConfig("[video]\nupscaling = \"fsr1\"\nupscaling_sharpness = 40\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE), "FSR 1.0") == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_UPSCALE_SHARPNESS), "40") == 0,
          "a file's fsr1 and 40");
}

static int s_temporalOk;

static int fakeTemporal(void)
{
    return s_temporalOk;
}

/* the FSR 3.1 value and the Upscaling quality row (issue 99): the stepper
   skips FSR 3.1 where the device cannot run it, a saved "fsr3" then reads
   "FSR 3.1 (off: not available)" with no quality or Sharpness row and is never
   rewritten, and where it runs the quality row steps Native AA / Quality /
   Balanced / Performance (config upscaling_quality) and the Anti-aliasing row
   says "(off: FSR 3.1)" */
static void testUpscaleFsr3(void)
{
    char p[1100];
    IcoVideoOptions o;

    useConfig("[video]\npreset = \"enhanced\"\nupscaling = \"fsr3\"\nanti_aliasing = \"ssaa2\"\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    s_temporalOk = 0;
    ui_settings_set_temporal_query(fakeTemporal);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE), "FSR 3.1 (off: not available)") == 0,
          "a saved fsr3 the device cannot run (%s)", ui_settings_value_text(UI_OPT_UPSCALE));
    CHECK(!ui_settings_opt_shown(UI_OPT_UPSCALE_QUALITY) &&
              !ui_settings_opt_shown(UI_OPT_UPSCALE_SHARPNESS),
          "quality and Sharpness hidden while FSR 3.1 is not available");
    CHECK(strstr(ui_settings_value_text(UI_OPT_ANTI_ALIAS), "FSR 3.1") == NULL,
          "Anti-aliasing is not blamed on FSR 3.1 (%s)", ui_settings_value_text(UI_OPT_ANTI_ALIAS));
    CHECK(ico_video_upscale() == ICO_UPSCALE_FSR3, "the saved word is kept");
    CHECK(strcmp(ui_str(UI_STR_VAL_UPSCALE_FSR3), "FSR 3.1") == 0 &&
              strcmp(ui_str(UI_STR_OPT_UPSCALE_QUALITY), "Upscaling quality") == 0,
          "their labels");
    /* Right from the unavailable FSR 3.1 goes round to Off; Right from FSR 1.0 skips it */
    ui_settings_step(UI_OPT_UPSCALE, 1);
    CHECK(ico_video_upscale() == ICO_UPSCALE_OFF, "Right: Off (%d)", ico_video_upscale());
    ui_settings_step(UI_OPT_UPSCALE, 1);
    ui_settings_step(UI_OPT_UPSCALE, 1);
    CHECK(ico_video_upscale() == ICO_UPSCALE_OFF, "FSR 1.0 then Off: FSR 3.1 skipped (%d)",
          ico_video_upscale());
    ui_settings_step(UI_OPT_UPSCALE, -1);
    CHECK(ico_video_upscale() == ICO_UPSCALE_FSR1, "Left from Off: FSR 1.0 (%d)",
          ico_video_upscale());
    /* supported: all three values, the quality row, the Anti-aliasing words */
    s_temporalOk = 1;
    ui_settings_step(UI_OPT_UPSCALE, 1);
    ico_video_get(&o);
    CHECK(o.upscale == ICO_UPSCALE_FSR3 &&
              strcmp(ui_settings_value_text(UI_OPT_UPSCALE), "FSR 3.1") == 0,
          "FSR 3.1 offered where it runs (%s)", ui_settings_value_text(UI_OPT_UPSCALE));
    CHECK(ui_settings_opt_shown(UI_OPT_UPSCALE_QUALITY) &&
              ui_settings_opt_shown(UI_OPT_UPSCALE_SHARPNESS),
          "quality and Sharpness shown");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE_QUALITY), "Native AA") == 0,
          "Native AA by default (%s)", ui_settings_value_text(UI_OPT_UPSCALE_QUALITY));
    ui_settings_step(UI_OPT_UPSCALE_QUALITY, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE_QUALITY), "Quality") == 0, "Quality (%s)",
          ui_settings_value_text(UI_OPT_UPSCALE_QUALITY));
    ui_settings_step(UI_OPT_UPSCALE_QUALITY, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE_QUALITY), "Balanced") == 0, "Balanced");
    ui_settings_step(UI_OPT_UPSCALE_QUALITY, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_UPSCALE_QUALITY), "Performance") == 0,
          "Performance");
    ui_settings_step(UI_OPT_UPSCALE_QUALITY, 1);
    CHECK(ico_video_upscale_quality() == ICO_UPSCALE_Q_NATIVE, "around to Native AA (%d)",
          ico_video_upscale_quality());
    ui_settings_step(UI_OPT_UPSCALE_QUALITY, -1);
    CHECK(ico_video_upscale_quality() == ICO_UPSCALE_Q_PERFORMANCE, "Left: Performance");
    CHECK(strstr(ui_settings_value_text(UI_OPT_ANTI_ALIAS), "(off: FSR 3.1)") != NULL,
          "Anti-aliasing says (off: FSR 3.1) (%s)", ui_settings_value_text(UI_OPT_ANTI_ALIAS));
    ui_settings_step(UI_OPT_UPSCALE, 1);
    CHECK(ico_video_upscale() == ICO_UPSCALE_OFF, "Right: Off again (%d)", ico_video_upscale());
    CHECK(!ui_settings_opt_shown(UI_OPT_UPSCALE_QUALITY), "quality hidden while Off");
    ui_settings_step(UI_OPT_UPSCALE, -1);
    CHECK(ico_video_upscale() == ICO_UPSCALE_FSR3, "Left from Off: FSR 3.1 (%d)",
          ico_video_upscale());
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "video.upscaling") != NULL &&
              strcmp(ico_toml_get(t, "video.upscaling"), "fsr3") == 0 &&
              ico_toml_get(t, "video.upscaling_quality") != NULL &&
              strcmp(ico_toml_get(t, "video.upscaling_quality"), "performance") == 0,
          "[video] upscaling = \"fsr3\", upscaling_quality = \"performance\"");
    ico_toml_free(t);
    CHECK(rowWithPrefix(UI_PAGE_PICTURE, "FSR (AMD) sharpens a picture") >= 0,
          "the note is on the page");
    ui_settings_set_temporal_query(NULL);
}

static void checkSavedPreset(const char *want)
{
    char p[1100];
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    const char *v = t ? ico_toml_get(t, "video.preset") : NULL;
    CHECK(v != NULL && strcmp(v, want) == 0, "[video] preset = \"%s\" (%s)", want, v ? v : "none");
    ico_toml_free(t);
}

static void testPreset(void)
{
    IcoVideoOptions o;

    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    ico_video_get(&o);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Original") == 0 && o.resScale == 1 &&
              o.resW == 0 && o.aspect == ICO_ASPECT_4_3 && o.filter == ICO_FILTER_ORIGINAL &&
              !o.fullHeight,
          "fresh: Original, 1x, 4:3, original filter, half height");
    ui_settings_step(UI_OPT_PRESET, 1);
    ico_video_get(&o);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Enhanced") == 0 && o.resScale == 0 &&
              o.aspect == ICO_ASPECT_AUTO && o.filter == ICO_FILTER_ANISOTROPIC && o.fullHeight,
          "Right: Enhanced, window, auto, anisotropic, full height");
    checkSavedPreset("enhanced");
    ui_settings_step(UI_OPT_ASPECT, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Custom") == 0, "an edited row: Custom");
    checkSavedPreset("enhanced"); /* Custom is stored as the four rows */
    ui_settings_step(UI_OPT_PRESET, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Enhanced") == 0,
          "Custom, Right: Enhanced");
    ui_settings_step(UI_OPT_PRESET, -1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Original") == 0,
          "Enhanced, Left: Original");
    checkSavedPreset("original");
    ui_settings_step(UI_OPT_ASPECT, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Custom") == 0, "Custom again");
    ui_settings_step(UI_OPT_PRESET, -1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PRESET), "Original") == 0, "Custom, Left: Original");

    /* the shortcut writes the four rows while the CRT filter locks Resolution */
    ui_settings_step(UI_OPT_CRT, 1);
    ui_settings_step(UI_OPT_PRESET, 1);
    ico_video_get(&o);
    CHECK(o.resScale == 0 && o.crt == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_RESOLUTION), "1x (CRT)") == 0,
          "Preset under the CRT filter: resolution kept for later, row still 1x (CRT)");
    ui_settings_step(UI_OPT_CRT, -1);
    ico_video_get(&o);
    CHECK(o.crt == 0, "crt off again (%d)", o.crt);

    /* the Window mode row follows the query when one is installed */
    ico_video_get(&o);
    o.windowMode = ICO_WINDOW_FULLSCREEN;
    ico_video_set(&o);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_WINDOW_MODE), "Fullscreen") == 0,
          "no query: option");
    s_fsAnswer = ICO_WINDOW_WINDOWED;
    ui_settings_set_window_mode_query(fakeWindowMode);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_WINDOW_MODE), "Windowed") == 0,
          "the query: Windowed");
    s_fsAsked = 0;
    ui_settings_step(UI_OPT_WINDOW_MODE, 1);
    ico_video_get(&o);
    CHECK(s_fsAsked > 0 && o.windowMode == ICO_WINDOW_BORDERLESS, "step from the query (%d)",
          o.windowMode);
    ui_settings_set_window_mode_query(NULL);

    /* the note: the CRT one under Resolution, only while locked (one line,
       clear of the Back row below) */
    for (int title = 1; title >= 0; title--) {
        int mainL = enterMain(title);
        int dispL = openPage(mainL, 0, UI_PAGE_DISPLAY);
        int rows[16], n = ui_settings_page_rows(UI_PAGE_DISPLAY, rows, NULL, NULL, 16);
        int preset = n > 0 ? rows[0] : -1, res = n > 1 ? rows[1] : -1;
        int cn = rowWithPrefix(UI_PAGE_DISPLAY, "CRT filter:");
        CHECK(cn >= 0, "title %d: the CRT note exists", title);
        CHECK(cn >= 0 && strchr(lt_ext_row_text(cn), '\n') == NULL,
              "title %d: the note is one line", title);
        lt_ext_layout(dispL)->curItem = preset;
        frame(0);
        CHECK(cn >= 0 && lt_ext_prop(cn)->masked == 1, "title %d: the cursor on Preset: no note",
              title);
        lt_ext_layout(dispL)->curItem = res;
        frame(0);
        CHECK(cn >= 0 && lt_ext_prop(cn)->masked == 1,
              "title %d: CRT off, the cursor on Resolution: no note", title);
        ico_video_get(&o);
        o.crt = 1;
        o.crtStrength = 1.0f;
        ico_video_set(&o);
        frame(0);
        CHECK(cn >= 0 && lt_ext_prop(cn)->masked == 0, "title %d: CRT on, on Resolution: the note",
              title);
        lt_ext_layout(dispL)->curItem = preset;
        frame(0);
        CHECK(cn >= 0 && lt_ext_prop(cn)->masked == 1, "title %d: CRT on, cursor elsewhere", title);
        o.crt = 0;
        ico_video_set(&o);
    }
}

static void testRepoint(void)
{
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    stage_no = 0; /* no stage: no Photo mode row */
    ui_settings_install();
    int s57 = ui_settings_entry_row(57), s12 = ui_settings_entry_row(12),
        s13 = ui_settings_entry_row(13);
    int ph = ui_settings_photo_row(), mainL = ui_settings_page_layout(UI_PAGE_MAIN);
    CHECK(s57 == 294 && ph >= LT_GAME_PROPERTY_COUNT && s12 > ph && s13 > s12, "entry rows");
    CHECK(ui_settings_entry_row(58) == -1 && ui_settings_entry_layout(58) == -1,
          "nothing on the Options screen");
    /* the pause menu's Options opens the menu, not the Options screen */
    CHECK(texProperty[294].right == mainL, "294: Cross opens the menu (%d)",
          texProperty[294].right);
    CHECK(texLayout[57].link == ui_settings_entry_layout(57) &&
              lt_ext_layout(ui_settings_entry_layout(57))->link == -1 &&
              lt_ext_layout(ui_settings_entry_layout(57))->first == ph,
          "57 -> the Photo mode row's layout");
    /* no stage: Photo mode masked, Achievements alone under Options at the
       game's pitch, Back one pitch lower */
    const int ach = ui_settings_achievements_row();
    CHECK(ach > ph && texProperty[294].downItem == ach && lt_ext_prop(ach)->upItem == 294 &&
              lt_ext_prop(ach)->downItem == 295 && texProperty[295].upItem == ach &&
              lt_ext_prop(ach)->dispY == 70 && texProperty[295].dispY == 90 &&
              lt_ext_prop(ph)->defaultMask,
          "no stage: the row masked, Options -> Achievements (%d) -> Back (%d)",
          lt_ext_prop(ach)->dispY, texProperty[295].dispY);
    CHECK(texLayout[58].link == -1, "the Options screen's chain untouched");
    CHECK(texProperty[50].downItem == s12 && lt_ext_prop(s12)->upItem == 50, "title 12");
    CHECK(texProperty[51].downItem == s13 && lt_ext_prop(s13)->upItem == 51, "title 13");
    CHECK(texLayout[12].link == ui_settings_entry_layout(12) &&
              lt_ext_layout(ui_settings_entry_layout(12))->link == 11 &&
              texLayout[13].link == ui_settings_entry_layout(13) &&
              lt_ext_layout(ui_settings_entry_layout(13))->link == 11,
          "12 and 13 -> entry -> 11");
    CHECK(ui_settings_entry_item(s12) && !ui_settings_entry_item(294) &&
              !ui_settings_entry_item(ph) && !ui_settings_entry_item(50),
          "entry items: the title's port rows");
    int count = lt_ext_prop_count();
    ui_settings_install();
    CHECK(lt_ext_prop_count() == count && texLayout[57].link == ui_settings_entry_layout(57) &&
              lt_ext_layout(ui_settings_entry_layout(57))->link == -1 &&
              lt_ext_layout(ui_settings_entry_layout(12))->link == 11,
          "a second install changes nothing");
    /* tables that are not the PAL ones are left alone */
    texLayout[57].first = 0;
    texProperty[294].right = 58;
    ui_settings_install();
    CHECK(texProperty[294].right == 58, "unexpected tables: no repoint");
}

/* The copyright line's capitals (row 48, a texture): 25 output pixels at
   960 x 720 on a window run's title, in y units (720 / 448 pixels each) */
#define COPYRIGHT_CAPS 15.5f

/* The entry rows on the game's grid: the title laid out by the port, Continue (49), New
   Game (50, and 51 at the same y), Settings and "Quit to desktop" one pitch
   apart, the same space between their capitals, and between Quit's and
   the copyright line's (48; its capitals 15.5 y units, measured; the
   others' through ui_font_metrics) to within a field line, the copyright
   line at most 5 field lines below the PAL one (the room measured below
   it); the port rows in New Game's box height, at the game rows'
   size, centred, masked by default as 49..51; a reinstall over reloaded
   PAL rows places them again; in Options the row continues the labels'
   pitch (323 -> 324 -> 325) and ends where their letters end (the menu
   text table's right anchor). */
static void testPlacement(void)
{
    useConfig("version = 1\n");
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 0) {
            fakeTables();
            lt_ext_reset();
            ui_settings_reset();
        } else {
            /* the tables reloaded from the disc: the PAL rows again */
            texProperty[49].dispY = 135;
            texProperty[50].dispY = texProperty[51].dispY = 165;
            texProperty[48].dispY = 195;
        }
        ui_settings_install();
        if (pass == 1) {
            CHECK(texProperty[50].dispY != 165, "a reinstall places the title again");
            ui_settings_install();
        }
    }
    const int copyright = texProperty[48].dispY;
    CHECK(copyright > 195 - 20 && copyright <= 195 + 5,
          "the copyright line at %d: inside the picture (at most 5 below 195)", copyright);
    CHECK(texProperty[51].dispY == texProperty[50].dispY,
          "New Game at the same y on both title layouts");
    for (int g = 12; g <= 13; g++) {
        const LtProperty *ng = &texProperty[g == 12 ? 50 : 51];
        const int si = ui_settings_entry_row(g), qi = ui_settings_quit_row(g);
        const LtProperty *s = lt_ext_prop(si);
        const LtProperty *q = lt_ext_prop(qi);
        const LtProperty *rows[5] = {&texProperty[49], ng, s, q, &texProperty[48]};
        /* capitals' middles (2 y units a field line; the game's and the
           port's rows share the anchor, layout_ext.c) and heights */
        float a, d, capGame, capS, capQ;
        ui_font_metrics(UI_MENU_TEXT_SIZE, &a, &d, &capGame);
        ui_font_metrics(lt_ext_row_size(si), &a, &d, &capS);
        ui_font_metrics(lt_ext_row_size(qi), &a, &d, &capQ);
        const float cap[5] = {capGame, capGame, capS, capQ, COPYRIGHT_CAPS};
        const int pitch = ng->dispY - rows[0]->dispY;
        float gaps[4];
        int even = pitch > 0;
        for (int i = 0; i < 4; i++) {
            even = even && (i == 3 || rows[i + 1]->dispY - rows[i]->dispY == pitch);
            gaps[i] = (2.0f * (float)rows[i + 1]->dispY - cap[i + 1] * 0.5f) -
                      (2.0f * (float)rows[i]->dispY + cap[i] * 0.5f);
        }
        CHECK(even && rows[4]->dispY > q->dispY,
              "title %d: Continue %d, New Game %d, Settings %d, Quit %d one pitch apart, the "
              "copyright %d below",
              g, rows[0]->dispY, ng->dispY, s->dispY, q->dispY, rows[4]->dispY);
        CHECK(gaps[0] > 0.0f && gaps[0] == gaps[1] && gaps[1] == gaps[2] &&
                  gaps[3] - gaps[2] < 2.0f && gaps[2] - gaps[3] < 2.0f,
              "title %d: the space between the capitals %.2f, %.2f, %.2f, to the copyright %.2f "
              "y units",
              g, gaps[0], gaps[1], gaps[2], gaps[3]);
        CHECK(lt_ext_row_size(si) == UI_MENU_TEXT_SIZE && lt_ext_row_size(qi) == UI_MENU_TEXT_SIZE,
              "title %d: the port rows at the game rows' size", g);
        CHECK(s->dispH == ng->dispH && q->dispH == ng->dispH && s->centerX == ng->centerX &&
                  q->centerX == ng->centerX,
              "title %d: New Game's box height and centring", g);
        CHECK(ng->defaultMask && s->defaultMask && q->defaultMask,
              "title %d: masked by default as New Game", g);
    }
    /* the pause menu's Photo mode row under Options while a stage runs,
       Achievements under it at the pitch of two rows (16), Back under it,
       End Game where it was; its letters
       start where Options' do (display_texture's box: x from dispX + 1/4;
       the game row's letters at dispX - 1/4 + the item's left anchor) */
    stage_no = 11;
    ui_settings_install();
    const LtProperty *r294 = &texProperty[294];
    const LtProperty *ph = lt_ext_prop(ui_settings_photo_row());
    CHECK(ph->dispY == r294->dispY + 16 &&
              lt_ext_prop(ui_settings_achievements_row())->dispY == r294->dispY + 32 &&
              texProperty[295].dispY == r294->dispY + 48 && texProperty[296].dispY == 120 &&
              ph->dispH == r294->dispH && !ph->defaultMask,
          "pause: Options %d, Photo mode %d, Achievements %d, Back %d, End Game %d", r294->dispY,
          ph->dispY, lt_ext_prop(ui_settings_achievements_row())->dispY, texProperty[295].dispY,
          texProperty[296].dispY);
    CHECK(lt_ext_row_size(ui_settings_photo_row()) == UI_MENU_TEXT_SIZE,
          "pause: the row at the game rows' size");
    const UiMenuTextItem *it = NULL;
    for (int i = 0; i < ui_menu_text_row_count; i++) {
        if (ui_menu_text_rows[i].row == 294) {
            it = &ui_menu_text_items[ui_menu_text_rows[i].item];
        }
    }
    CHECK(it && it->align == UI_ALIGN_LEFT, "Options (294) in the menu text table");
    if (it) {
        const float portStart = (float)ph->dispX + 0.25f;
        const float gameStart = (float)r294->dispX + it->x[UI_LANG_EN] - 0.25f;
        CHECK(portStart - gameStart <= 0.5f && gameStart - portStart <= 0.5f,
              "pause: the row starts at x %.2f, the rows' letters at %.2f", portStart, gameStart);
    }
    stage_no = 0;
    ui_settings_install();
    CHECK(texProperty[295].dispY == r294->dispY + 40 &&
              lt_ext_prop(ui_settings_photo_row())->masked,
          "no stage: Back under Achievements (%d)", texProperty[295].dispY);
}

static void testNavigation(void)
{
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    gFlagGameClear = 0;
    stage_no = 0;
    init_layout_texture(2); /* installs; layout 54 */
    CHECK(ui_settings_entry_layout(57) >= 0, "installed by init_layout_texture");
    settle(54, 4);
    /* the pause menu opens on Back (295); Up is Options, whose Cross
       opens the Settings menu */
    lt_switch_layout(57);
    CHECK(settle(57, 40), "the pause menu");
    CHECK(texLayout[57].curItem == 295, "on Back (%d)", texLayout[57].curItem);
    press(0x1000);
    CHECK(texLayout[57].curItem == ui_settings_achievements_row(), "up: Achievements (%d)",
          texLayout[57].curItem);
    press(0x1000);
    CHECK(texLayout[57].curItem == 294, "up: Options (%d)", texLayout[57].curItem);
    press(0x40); /* Cross */
    int mainL = ui_settings_page_layout(UI_PAGE_MAIN);
    CHECK(settle(mainL, 60), "Cross opens the Settings menu (%d)", current_layout_id);
    /* down to Language (past Picture, Effects, Audio, Controls, Gameplay; the
       Graphics links are hidden here), right: French */
    for (int i = 0; i < 6; i++) {
        press(0x4000);
    }
    CHECK(lt_ext_layout(mainL)->curItem == ui_settings_row_of(UI_PAGE_MAIN, UI_OPT_LANGUAGE),
          "on Language");
    int cur0 = s_sounds[0];
    press(0x2000);
    CHECK(NonLinearCameraMove == 3 && ui_get_language() == UI_LANG_FR, "right: French (%d)",
          NonLinearCameraMove);
    CHECK(s_sounds[0] > cur0, "the cursor sound");
    int labels[20], opts[20], values[20];
    const int mn = ui_settings_page_rows(UI_PAGE_MAIN, labels, opts, values, 20);
    int lang = 0; /* Language's row (7: after the Graphics link) */
    while (lang < mn - 1 && opts[lang] != UI_OPT_LANGUAGE) {
        lang++;
    }
    CHECK(strstr(lt_ext_row_text(values[lang]), "Français") != NULL, "the value row: %s",
          lt_ext_row_text(values[lang]));
    CHECK(strcmp(lt_ext_row_text(labels[0]), "Affichage") == 0, "labels follow the language");
    CHECK(strcmp(ico_config_get_string("game.language", ""), "fr") == 0, "[game] language");
    press(0x8000); /* left: English again */
    CHECK(NonLinearCameraMove == 2, "left: English");
    /* Triangle: back to the pause menu, the cursor on Options; its own
       default (Back) again for the next pause */
    press(0x10);
    CHECK(settle(57, 60), "Triangle: the pause menu again (%d)", current_layout_id);
    CHECK(texLayout[57].curItem == 294, "the cursor on Options (%d)", texLayout[57].curItem);
    frame(0);
    CHECK(texLayout[57].defaultItem == 295, "the pause menu's own default again (%d)",
          texLayout[57].defaultItem);

    /* into Controls -> Remap, capture a key on the first row (Cross) */
    press(0x40);
    CHECK(settle(mainL, 60), "the menu again");
    CHECK(lt_ext_layout(mainL)->curItem == labels[0], "opens on its first row");
    press(0x4000);
    press(0x4000);
    press(0x4000);
    press(0x4000); /* Picture, Effects, Audio, Controls */
    press(0x40);   /* Controls */
    int ctlL = ui_settings_page_layout(UI_PAGE_CONTROLS);
    CHECK(settle(ctlL, 60), "Controls");
    press(0x40); /* Remap controls */
    int remapL = ui_settings_page_layout(UI_PAGE_REMAP);
    CHECK(settle(remapL, 60), "the remap screen");
    ui_settings_page_rows(UI_PAGE_REMAP, labels, NULL, values, 16);
    CHECK(strcmp(lt_ext_row_text(labels[0]), "Cross") == 0 &&
              strstr(lt_ext_row_text(values[0]), "Space") != NULL,
          "row 1: Cross, Space (%s, %s)", lt_ext_row_text(labels[0]), lt_ext_row_text(values[0]));
    press(0x40); /* capture */
    frame(0);
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_K);
    frame(0);
    IcoBindings *b = ico_input_live_bindings();
    CHECK(b->kb[ICO_T_CROSS][0] == ICO_KEY_K && b->kb[ICO_T_CROSS][1] == 0, "Cross is K");
    CHECK(b->kb[ICO_T_RSTICK_DOWN][0] == ICO_KEY_SPACE && b->kb[ICO_T_RSTICK_DOWN][1] == 0,
          "K and Space swap: the right stick takes Space");
    frame(0);
    frame(0);
    frame(0);
    CHECK(strstr(lt_ext_row_text(values[0]), "K") != NULL, "the row shows K: %s",
          lt_ext_row_text(values[0]));
    /* scrolling: down past the eighth row */
    for (int i = 0; i < 9; i++) {
        press(0x4000);
    }
    CHECK(strcmp(lt_ext_row_text(labels[0]), "Circle") == 0 ||
              strcmp(lt_ext_row_text(labels[0]), "Square") == 0,
          "the list scrolled (%s)", lt_ext_row_text(labels[0]));
    press(0x10); /* back to Controls: the bindings are written */
    CHECK(settle(ctlL, 60), "Triangle: Controls");
    CHECK(strcmp(ico_config_get_string("input.kb.cross", ""), "K") == 0, "input.kb.cross = K");
    CHECK(strcmp(ico_config_get_string("input.kb.rstick_down", ""), "Space") == 0,
          "input.kb.rstick_down = Space");
    CHECK(ico_config_get_string("input.kb.circle", NULL) == NULL, "unchanged rows not written");
    ico_input_reload_bindings(b);
    CHECK(b->kb[ICO_T_CROSS][0] == ICO_KEY_K, "reloaded from the config");
}

/* Photo mode (in the pause menu): the "Photo mode" row exists only
 * while a stage runs (masked and stepped over on stage 0 or 1, the
 * title's); with one, it sits under Options, Cross opens the photo layout
 * (no dimming, the row masked), whose proc turns the left stick into an
 * orbit, Cross into a capture, Square into the HUD's toggle, and Triangle
 * back to the pause menu with the cursor on the row. */
static void testPhoto(void)
{
    useConfig("version = 1\n[photo]\nstick_speed = 2.0\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ico_photo_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    gFlagGameClear = 0;
    stage_no = 1; /* the title's stage */
    init_layout_texture(2);
    const int ph = ui_settings_photo_row(), pl = ui_photo_layout();
    CHECK(ph >= LT_GAME_PROPERTY_COUNT && pl >= LT_GAME_LAYOUT_COUNT &&
              lt_ext_prop(ph)->right == pl,
          "the row (%d) opens the photo layout (%d)", ph, pl);
    CHECK(strcmp(lt_ext_row_text(ph), ui_str(UI_STR_PHOTO_MODE)) == 0, "labelled \"%s\"",
          lt_ext_row_text(ph));
    CHECK(lt_ext_prop(ph)->left == -1, "Triangle on the row: the pause menu's own (it resumes)");
    settle(54, 4);
    lt_switch_layout(57);
    CHECK(settle(57, 40), "the pause menu");
    const int ach = ui_settings_achievements_row();
    CHECK(lt_ext_prop(ph)->masked && texProperty[294].downItem == ach &&
              texProperty[295].upItem == ach,
          "no stage: masked and stepped over");
    texLayout[57].curItem = 294;
    press(0x4000);
    CHECK(texLayout[57].curItem == ach, "no stage: down from Options is Achievements (%d)",
          texLayout[57].curItem);
    stage_no = 11; /* st04a: a stage runs */
    frame(0);
    CHECK(!lt_ext_prop(ph)->masked && texProperty[294].downItem == ph &&
              lt_ext_prop(ph)->upItem == 294 && lt_ext_prop(ph)->downItem == ach &&
              lt_ext_prop(ach)->downItem == 295 && texProperty[295].upItem == ach,
          "a stage: shown under Options, Achievements under it");
    CHECK(lt_ext_prop(ph)->dispY == texProperty[294].dispY + 16 &&
              texProperty[295].dispY == texProperty[294].dispY + 48,
          "two rows at 16: the row %d, Back %d", lt_ext_prop(ph)->dispY, texProperty[295].dispY);
    texLayout[57].curItem = 294;
    press(0x4000);
    CHECK(texLayout[57].curItem == ph, "down from Options: the row (%d)", texLayout[57].curItem);
    press(0x4000);
    CHECK(texLayout[57].curItem == ach, "down from the row: Achievements (%d)",
          texLayout[57].curItem);
    press(0x1000);
    CHECK(texLayout[57].curItem == ph, "up from Achievements: the row (%d)", texLayout[57].curItem);
    press(0x40);
    CHECK(settle(pl, 60) && ico_photo_active(), "Cross: photo mode (%d)", current_layout_id);
    CHECK(lt_ext_layout(pl)->colA == 0.0f && lt_ext_prop(lt_ext_layout(pl)->first)->masked,
          "no dimming, nothing drawn");
    CHECK(ico_photo_mode() == ICO_PHOTO_CAM_FREE, "the free camera first");
    pad[0].ana[0] = 255; /* the right stick right: the free camera looks right */
    for (int i = 0; i < 25; i++) {
        frame(0);
    }
    pad[0].ana[0] = 128;
    IcoPhotoState st;
    ico_photo_get(&st);
    /* a second at full deflection past the dead zone: 90 x 2 degrees */
    CHECK(st.fyaw > 3.0f && st.fyaw < 3.3f && st.fpitch == 0.0f && st.yaw == 0.0f,
          "free: yaw %.3f, pitch %.3f", (double)st.fyaw, (double)st.fpitch);
    press(0x40);
    CHECK(ico_photo_take_capture() == 1 && ico_photo_take_capture() == 0 && current_layout_id == pl,
          "Cross: one capture, the mode stays");
    CHECK(ico_photo_hud(), "the HUD shown");
    press(0x80);
    CHECK(!ico_photo_hud() && ico_photo_active(), "Square: the HUD hidden");
    CHECK(ico_config_get_bool("photo.hide_ui", 0) == 1, "Square: hide_ui saved");
    /* Right: the Film effect, off, 1 .. 4, Deja vu, its popup saying which
       (photo_ui.c ui__photo_film_word) */
    ui_popup_reset();
    for (int i = 0; i < ICO_PHOTO_FILM_DEJA; i++) {
        press(0x2000);
    }
    CHECK(ico_photo_film() == ICO_PHOTO_FILM_DEJA && ico_photo_deja(),
          "Right five times: Deja vu (%d)", ico_photo_film());
    CHECK(strcmp(ui_popup_title(), ui_str(UI_STR_OPT_FILM_EFFECT)) == 0,
          "Right: the Film effect popup (\"%s\")", ui_popup_title());
    {
        char val[16];
        CHECK(strcmp(ui__photo_film_word(ICO_PHOTO_FILM_DEJA, val, sizeof(val)), "Deja vu") == 0 &&
                  strcmp(ui__photo_film_word(3, val, sizeof(val)), "3") == 0 &&
                  strcmp(ui__photo_film_word(0, val, sizeof(val)), ui_str(UI_STR_OFF)) == 0,
              "the popup's words: Deja vu, 3, Off");
        ui_set_language(UI_LANG_FR);
        CHECK(strcmp(ui__photo_film_word(ICO_PHOTO_FILM_DEJA, val, sizeof(val)),
                     "D\xc3\xa9j\xc3\xa0 vu") == 0,
              "the popup's word in French: %s",
              ui__photo_film_word(ICO_PHOTO_FILM_DEJA, val, sizeof(val)));
        ui_set_language(UI_LANG_EN);
    }
    press(0x2000);
    CHECK(ico_photo_film() == 0 && !ico_photo_deja(), "Right again: off (%d)", ico_photo_film());
    ui_popup_reset();
    press(0x10);
    CHECK(settle(57, 60) && !ico_photo_active(), "Triangle: the pause menu again (%d)",
          current_layout_id);
    CHECK(texLayout[57].curItem == ph, "the cursor on the row (%d)", texLayout[57].curItem);
    frame(0);
    CHECK(texLayout[57].defaultItem == 295, "the pause menu's own default again (%d)",
          texLayout[57].defaultItem);
    stage_no = 0;
}

/* the journey's lines on the pause menu's right.  The game state comes
 * through the view's sampler (ico_gamestate.h) as the program's comes from
 * the game: twelve minutes 34 s of play, three game overs, a capture, five
 * enemies defeated and a save in this run.  Shown while a stage runs, the
 * labels from x 300 and every line between the black bars (field lines 38
 * to 198), the values the port's figures; hidden on the title's stage and
 * in photo mode; the area only where
 * the save screen names one; the game's rows where they were. */
/* the pause entry layout's label row with this text (shown or not), -1 */
static int statLabel(const char *text)
{
    const LtProp *l = lt_ext_layout(ui_settings_entry_layout(57));
    for (int r = l->first; r < l->last; r++) {
        const char *t = lt_ext_row_text(r);
        if (r != ui_settings_photo_row() && r != ui_settings_achievements_row() && t &&
            strcmp(t, text) == 0) {
            return r;
        }
    }
    return -1;
}

/* the value beside a shown label (its row follows the label's), NULL when
   the line is hidden */
static const char *statValue(int strId)
{
    const int r = statLabel(ui_str((UiStrId)strId));
    if (r < 0 || lt_ext_prop(r)->masked || lt_ext_prop(r + 1)->masked) {
        return NULL;
    }
    return lt_ext_row_text(r + 1);
}

/* the shown stats rows (labels and values), and whether every one sits in
   the panel's place */
static int statsShown(int *placed)
{
    const LtProp *l = lt_ext_layout(ui_settings_entry_layout(57));
    int n = 0;
    *placed = 1;
    for (int r = ui_settings_photo_row() + 1; r < l->last; r++) {
        const LtProperty *e = lt_ext_prop(r);
        if (e->masked || r == ui_settings_achievements_row()) {
            continue;
        }
        n++;
        /* y units are half field lines */
        if (e->dispX < 290 || e->dispX + e->dispW > 620 || e->dispY < 38 ||
            e->dispY + e->dispH / 2 > 198) {
            printf("  stats row %d at x %d w %d, y %d h %d\n", r, e->dispX, e->dispW, e->dispY,
                   e->dispH);
            *placed = 0;
        }
    }
    return n;
}

static void testPauseStats(void)
{
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ico_photo_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    gFlagGameClear = 0;
    NonLinearCameraMove = 2;
    ico_gs_reset();
    ico_gs_set_sampler(gsSampler);
    memset(&s_gs, 0, sizeof(s_gs));
    s_gs.valid = 1;
    s_gs.stage_no = 11;
    s_gs.system_status[0] = 1; /* PAL: 50 frames a second of play time */
    s_gs.system_status[1] = 2;
    s_gs.layout = 54;
    s_gs.mc_preview[2] = (12 * 60 + 34) * 50 + 49;
    ico_gs_tick();
    for (int i = 0; i < 3; i++) {
        ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    }
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 0);
    for (int i = 0; i < 5; i++) {
        ico_gs_signal(ICO_GS_EV_ENEMY_KILLED, i);
    }
    ico_gs_tick();
    s_gs.layout = 41; /* "File saved." */
    ico_gs_tick();
    s_gs.layout = 57;
    ico_gs_tick();
    CHECK(ico_gs_run_game_overs() == 3 && ico_gs_run_captures() == 1 && ico_gs_run_enemies() == 5 &&
              ico_gs_run_saves() == 1,
          "the run: %u game overs, %u captures, %u enemies, %u saves", ico_gs_run_game_overs(),
          ico_gs_run_captures(), ico_gs_run_enemies(), ico_gs_run_saves());

    stage_no = 1; /* the title's stage */
    init_layout_texture(2);
    const int ph = ui_settings_photo_row();
    const LtProp *el = lt_ext_layout(ui_settings_entry_layout(57));
    /* (Achievements, the pause menu's row, is the layout's last) */
    CHECK(el->first == ph && el->last > ph + 2 * 7, "the lines after Photo mode (%d .. %d)",
          el->first, el->last);
    for (int r = ph + 1; r < el->last && r != ui_settings_achievements_row(); r++) {
        CHECK(lt_ext_prop(r)->defaultMask && !lt_ext_prop(r)->selectable,
              "row %d hidden by default, not selectable", r);
    }
    settle(54, 4);
    lt_switch_layout(57);
    CHECK(settle(57, 40), "the pause menu");
    int placed;
    CHECK(statsShown(&placed) == 0, "the title's stage: no line shown");
    CHECK(statValue(UI_STR_STATS_DEATHS) == NULL, "the title's stage: Deaths hidden");

    stage_no = 11; /* st04a: a stage runs (Main Gate on the save screen) */
    frame(0);
    const int shown = statsShown(&placed);
    CHECK(shown > 0 && placed, "a stage: %d rows shown, all in the panel's place", shown);
    const char *v;
    v = statValue(UI_STR_STATS_PLAY_TIME);
    CHECK(v && strcmp(v, "00:12:34") == 0, "Play time \"%s\"", v ? v : "(hidden)");
    v = statValue(UI_STR_STATS_DEATHS);
    CHECK(v && strcmp(v, "3") == 0, "Deaths \"%s\"", v ? v : "(hidden)");
    v = statValue(UI_STR_STATS_CAPTURES);
    CHECK(v && strcmp(v, "1") == 0, "Yorda captured \"%s\"", v ? v : "(hidden)");
    v = statValue(UI_STR_STATS_SAVES);
    CHECK(v && strcmp(v, "1") == 0, "Saves \"%s\"", v ? v : "(hidden)");
    v = statValue(UI_STR_STATS_ENEMIES);
    CHECK(v && strcmp(v, "5") == 0, "Enemies \"%s\"", v ? v : "(hidden)");
    v = statValue(UI_STR_DIFF_LINE);
    CHECK(v && strcmp(v, ui_str(UI_STR_DIFF_NORMAL)) == 0, "Difficulty \"%s\"", v ? v : "(hidden)");
    v = statValue(UI_STR_STATS_AREA);
    CHECK(v && strcmp(v, ui_str(UI_STR_MT_LOC_MAIN_GATE)) == 0, "Area \"%s\"", v ? v : "(hidden)");
    /* the journey's other facts are not lines here (the Customize view and
       the Achievements page show them) */
    CHECK(statLabel(ui_str(UI_STR_OPT_NEWGAME_PLUS)) < 0 &&
              statLabel(ui_str(UI_STR_OPT_MIRROR)) < 0 &&
              statLabel(ui_str(UI_STR_SECTION_ACHIEVEMENTS)) < 0,
          "no New Game+, Mirror mode or Achievements line");
    CHECK(shown == 2 * 7, "seven lines, nothing behind them (%d rows)", shown);
    /* the menus' own lettering (the port rows' outline), labels dim and
       values bright; one block: one left edge (x 300 or more), the values'
       boxes to x 594 (the menu's left margin mirrored), every label clear
       of its value; the first line centred on Options' word (row 50: 55),
       then the area and the difficulty a pitch apart, a wider step and the
       counts */
    const int pt = statLabel(ui_str(UI_STR_STATS_PLAY_TIME));
    {
        static const int kLines[7] = {
            UI_STR_STATS_PLAY_TIME, UI_STR_STATS_AREA,  UI_STR_DIFF_LINE,    UI_STR_STATS_DEATHS,
            UI_STR_STATS_CAPTURES,  UI_STR_STATS_SAVES, UI_STR_STATS_ENEMIES};
        const int x0 = lt_ext_prop(pt)->dispX;
        int look = 1, edges = 1, order = 1, apart = 1, pitch = 0, prevY = 0;
        for (int i = 0; i < 7; i++) {
            const int r = statLabel(ui_str((UiStrId)kLines[i]));
            const LtProperty *l = lt_ext_prop(r), *v = lt_ext_prop(r + 1);
            look &= r >= 0 && lt_ext_row_rim(r) == UI_RIM_FULL &&
                    lt_ext_row_rim(r + 1) == UI_RIM_FULL && lt_ext_row_dim(r) == 1 &&
                    lt_ext_row_dim(r + 1) == 0;
            edges &= l->dispX == x0 && v->dispX == x0 && v->dispX + v->dispW == 594;
            apart &= (float)(l->dispX + l->dispW) + 13.0f <=
                     594.0f - ui_measure_menu_text(lt_ext_row_size(r + 1), lt_ext_row_text(r + 1));
            const int step = l->dispY - prevY;
            pitch = i == 1 ? step : pitch;
            order &= i < 2 || (i == 3 ? step > pitch && step < 2 * pitch : step == pitch);
            prevY = l->dispY;
        }
        CHECK(look, "the lines' outline and tones");
        CHECK(edges && x0 >= 300 && x0 < 494, "one left edge (x %d), the values to x 594", x0);
        CHECK(order && pitch >= 10 && pitch <= 14, "the lines' order (pitch %d)", pitch);
        CHECK(apart, "every label's box ends 13 or more before its value");
        CHECK(lt_ext_prop(pt)->dispY + pitch / 2 == texProperty[294].dispY + 5,
              "the first line centred on Options (line %d)", lt_ext_prop(pt)->dispY);
        const int ach = ui_settings_achievements_row();
        CHECK(lt_ext_set_rim(ach, UI_RIM_FULL + 1) < 0 && lt_ext_set_rim(0, UI_RIM_NONE) < 0,
              "lt_ext_set_rim refuses a rim out of range and a game row");
    }
    /* the Photo mode row's box ends before the lines; the game's rows
       where they were */
    CHECK(lt_ext_prop(ph)->dispX + lt_ext_prop(ph)->dispW < 300, "Photo mode's box ends at x %d",
          lt_ext_prop(ph)->dispX + lt_ext_prop(ph)->dispW);
    CHECK(texProperty[294].dispX == 40 && texProperty[294].dispY == 50 &&
              texProperty[295].dispY == 98 && texProperty[296].dispY == 120,
          "the pause rows at 50, 98, 120 (%d, %d, %d)", texProperty[294].dispY,
          texProperty[295].dispY, texProperty[296].dispY);

    /* the game moves on: the values follow each frame */
    s_gs.mc_preview[2] = 100 * 3600 * 50;
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    ico_gs_tick();
    gFlagGameClear = 1;
    ico_opt_set_mirror(1);
    frame(0);
    v = statValue(UI_STR_STATS_PLAY_TIME);
    CHECK(v && strcmp(v, "99:59:59") == 0, "Play time clamped as the save screen's: \"%s\"",
          v ? v : "(hidden)");
    v = statValue(UI_STR_STATS_DEATHS);
    CHECK(v && strcmp(v, "4") == 0, "Deaths \"%s\"", v ? v : "(hidden)");

    /* the journey's line: the mode, the knock-down count by the scope, Permadeath */
    {
        IcoDifficulty hard;
        char line[96];

        ico_difficulty_preset(ICO_DIFF_HARD, &hard);
        ico_difficulty_begin(&hard);
        frame(0);
        snprintf(line, sizeof(line), "%s", ui_str(UI_STR_DIFF_HARD));
        snprintf(line + strlen(line), sizeof(line) - strlen(line), " 0 / 3");
        v = statValue(UI_STR_DIFF_LINE);
        CHECK(v && strcmp(v, line) == 0, "Hard with its limit: \"%s\" (want \"%s\")",
              v ? v : "(hidden)", line);
        CHECK(ico_difficulty_knockdown(1, 0, 0) == 0, "the first knock-down is counted");
        frame(0);
        snprintf(line, sizeof(line), "%s 1 / 3", ui_str(UI_STR_DIFF_HARD));
        v = statValue(UI_STR_DIFF_LINE);
        CHECK(v && strcmp(v, line) == 0, "one knock-down in the room: \"%s\"", v ? v : "(hidden)");
        ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
        ico_difficulty_set_row(ICO_DIFF_KNOCK_SCOPE, ICO_DIFF_SCOPE_JOURNEY);
        frame(0);
        snprintf(line, sizeof(line), "%s 1 / 3, %s", ui_str(UI_STR_DIFF_CUSTOM),
                 ui_str(UI_STR_DIFF_WORD_PERMADEATH));
        v = statValue(UI_STR_DIFF_LINE);
        CHECK(v && strcmp(v, line) == 0, "the journey's count and Permadeath: \"%s\"",
              v ? v : "(hidden)");
        /* no limit: no count */
        ico_difficulty_set_row(ICO_DIFF_KNOCK_LIMIT, 0);
        ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 0);
        frame(0);
        v = statValue(UI_STR_DIFF_LINE);
        CHECK(v && strchr(v, '/') == NULL && strchr(v, ',') == NULL, "no limit, no count: \"%s\"",
              v ? v : "(hidden)");
        ico_difficulty_reset();
        ui_popup_reset(); /* the knock-down's toast */
        frame(0);
    }

    /* the assists are not lines here: nothing is added with them on */
    ico_opt_set_developer_mode(1);
    ico_opt_set_stick_fix(1);
    frame(0);
    CHECK(statsShown(&placed) == 2 * 7 && placed &&
              statLabel(ui_str(UI_STR_OPT_DEVELOPER_MODE)) < 0 &&
              statLabel(ui_str(UI_STR_OPT_STICK_FIX)) < 0,
          "both assists on: the same seven lines, between the bars");
    /* each language: a label and its value never overlap once the label is
       set to fit its box (layout_ext.c: down to 60 %) */
    for (int g = 2; g <= 6; g++) {
        NonLinearCameraMove = g;
        frame(0);
        for (int r = ph + 1; r + 1 < el->last; r += 2) {
            const LtProperty *lab = lt_ext_prop(r), *val = lt_ext_prop(r + 1);
            if (lab->masked) {
                continue;
            }
            const float lw = ui_measure_text(lt_ext_row_size(r), lt_ext_row_text(r));
            const float vw = ui_measure_text(lt_ext_row_size(r + 1), lt_ext_row_text(r + 1));
            /* each as drawn: its natural width, or its box's when set to fit */
            const int blank = strcmp(lt_ext_row_text(r), " ") == 0;
            const float lDrawn = blank ? 0.0f : lw < (float)lab->dispW ? lw : (float)lab->dispW;
            const float vDrawn = vw < (float)val->dispW ? vw : (float)val->dispW;
            CHECK((blank || lw * 0.6f <= (float)lab->dispW) && vw * 0.6f <= (float)val->dispW &&
                      lDrawn + vDrawn <= (float)val->dispW,
                  "language %d: \"%s\" (%.0f in %d) and \"%s\" (%.0f in %d)", g, lt_ext_row_text(r),
                  (double)lw, lab->dispW, lt_ext_row_text(r + 1), (double)vw, val->dispW);
        }
    }
    NonLinearCameraMove = 2;
    ico_opt_set_developer_mode(0);
    ico_opt_set_stick_fix(0);
    ico_opt_set_mirror(0);
    gFlagGameClear = 0;
    frame(0);

    /* a stage the save screen has no name for: no Area line */
    stage_no = 39;
    frame(0);
    CHECK(statValue(UI_STR_STATS_AREA) == NULL && statValue(UI_STR_STATS_DEATHS) != NULL,
          "no name for the beach: the Area line left out");
    stage_no = 11;
    /* a run from a save made before v0.4.0: Saves and Enemies hidden (their
       counts would start at the load), the other lines stay */
    {
        IcoGsRun r;
        ico_gs_run_get(&r);
        r.partial = 1;
        ico_gs_run_set(&r);
        frame(0);
        CHECK(statValue(UI_STR_STATS_SAVES) == NULL && statValue(UI_STR_STATS_ENEMIES) == NULL &&
                  statValue(UI_STR_STATS_DEATHS) != NULL &&
                  statValue(UI_STR_STATS_CAPTURES) != NULL,
              "a partial run: Saves and Enemies hidden, Deaths and Yorda captured shown");
        r.partial = 0;
        ico_gs_run_set(&r);
        frame(0);
        CHECK(statValue(UI_STR_STATS_SAVES) != NULL && statValue(UI_STR_STATS_ENEMIES) != NULL,
              "a whole run: both shown again");
    }
    /* photo mode: hidden */
    ico_photo_enter();
    frame(0);
    CHECK(statsShown(&placed) == 0, "photo mode: hidden");
    ico_photo_exit();
    frame(0);
    CHECK(statsShown(&placed) > 0, "back from photo mode: shown");
    /* back on the title's stage: hidden again */
    stage_no = 1;
    frame(0);
    CHECK(statsShown(&placed) == 0, "the title's stage again: hidden");
    stage_no = 0;
    ico_gs_set_sampler(NULL);
    ico_gs_reset();
}

/* Customize's row for opt (its label; its value row in *value): Mirror
   mode and New Game+, -1 for none */
static int custRow(int opt, int *value)
{
    int lb[16], op[16], lv[16];
    const int n = ui_settings_page_rows(UI_PAGE_CUSTOMIZE, lb, op, lv, 16);
    for (int i = 0; i < n; i++) {
        if (op[i] == opt) {
            if (value) {
                *value = lv[i];
            }
            return lb[i];
        }
    }
    return -1;
}

/* Customize opened from the screen's Customize row (Cross), its layout */
static int ngCustomize(int ml)
{
    lt_ext_layout(ml)->curItem = ui_new_game_screen_customize();
    frame(0);
    press(0x40);
    const int cl = ui_settings_page_layout(UI_PAGE_CUSTOMIZE);
    CHECK(settle(cl, 60), "Customize from the New Game screen (%d)", current_layout_id);
    return cl;
}

/* the New Game screen, run by the real layout code: Difficulty, Customize
 * and Start, the cursor's note under them.  The cursor starts on Difficulty
 * (Normal); up and down loop the three rows.  Mirror mode and New Game+ are
 * Customize's rows (Off / On, their own notes): a step there toggles the
 * choice and leaves the draft's mode; stepping Difficulty leaves both
 * choices; Back returns to the screen on Customize.  New Game+ starts On
 * when the game was finished (gFlagGameClear set: a finished save's new
 * game), Off otherwise, Mirror mode Off; Cross on Start or START writes both
 * choices (the run's mirror mode, gFlagGameClear), hands the draft to the
 * journey (ico_difficulty_begin) and starts the game once; Triangle goes
 * back to the vibration screen (layout 9).  The Difficulty row's own steps
 * and Customize's draft rows are settings_difficulty_test.c's. */
static void testNewGameScreen(void)
{
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    gFlagGameClear = 0;
    init_layout_texture(2);
    settle(54, 4);
    int ml = ui_new_game_screen_enter();
    const int diff = ui_new_game_screen_difficulty(), cust = ui_new_game_screen_customize();
    const int start = ui_new_game_screen_start();
    const int note = lt_ext_layout(ml)->last - 1;
    int mv = -1, nv = -1;
    const int mRow = custRow(UI_OPT_NEWGAME_MIRROR, &mv), nRow = custRow(UI_OPT_NEWGAME_PLUS, &nv);
    CHECK(ml >= 0, "the screen is there once installed");
    CHECK(mRow >= 0 && nRow >= 0 && mv >= 0 && nv >= 0 &&
              strcmp(lt_ext_row_text(mRow), "Mirror mode") == 0 &&
              strcmp(lt_ext_row_text(nRow), "New Game+") == 0,
          "Customize's Mirror mode and New Game+ rows (%d %d)", mRow, nRow);
    lt_switch_layout(ml);
    CHECK(settle(ml, 60), "the New Game screen (%d)", current_layout_id);
    LtProp *l = lt_ext_layout(ml);
    CHECK(l->curItem == diff && strcmp(lt_ext_row_text(diff + 1), "Normal") == 0,
          "the cursor on Difficulty, Normal");
    CHECK(strncmp(lt_ext_row_text(note), "The game as it shipped", 22) == 0,
          "the note says what Normal is (%s)", lt_ext_row_text(note));
    press(0x4000); /* down */
    CHECK(l->curItem == cust && strncmp(lt_ext_row_text(note), "Change each rule", 16) == 0,
          "down: Customize, its note (%s)", lt_ext_row_text(note));
    press(0x4000);
    CHECK(l->curItem == start && strncmp(lt_ext_row_text(note), "Begins", 6) == 0,
          "down: Start, its note (%s)", lt_ext_row_text(note));
    press(0x2000);
    CHECK(l->curItem == start, "no left/right on Start");
    press(0x4000); /* the rows in a loop */
    CHECK(l->curItem == diff, "down from Start: Difficulty");
    press(0x1000); /* up */
    CHECK(l->curItem == start, "up from Difficulty: Start");
    press(0x1000);
    CHECK(l->curItem == cust, "up from Start: Customize");
    press(0x1000);
    CHECK(l->curItem == diff, "up from Customize: Difficulty");

    /* Customize: both Off (a plain New Game), each its own note; Right and
       Left toggle; the draft stays Normal; nothing applied before Start */
    int games = s_newGames;
    ico_opt_set_mirror(0);
    ico_difficulty_reset();
    int cl = ngCustomize(ml);
    LtProp *c = lt_ext_layout(cl);
    CHECK(strcmp(lt_ext_row_text(mv), "Off") == 0 && strcmp(lt_ext_row_text(nv), "Off") == 0,
          "a plain New Game: Mirror mode Off, New Game+ Off (%s, %s)", lt_ext_row_text(mv),
          lt_ext_row_text(nv));
    checkPageFits(UI_PAGE_CUSTOMIZE, "Customize");
    c->curItem = mRow;
    frame(0);
    int nn = noteStarting(UI_PAGE_CUSTOMIZE, "Plays the game flipped");
    CHECK(nn >= 0 && !lt_ext_prop(nn)->masked, "Mirror mode's note on the cursor");
    press(0x2000); /* right */
    CHECK(strcmp(lt_ext_row_text(mv), "On") == 0 && ico_opt_mirror() == 0 &&
              ui__diff_draft_mode() == ICO_DIFF_NORMAL,
          "Right: Mirror mode On, not applied yet, the draft Normal (%s)", lt_ext_row_text(mv));
    c->curItem = nRow;
    frame(0);
    nn = noteStarting(UI_PAGE_CUSTOMIZE, "New Game+ plays");
    CHECK(nn >= 0 && !lt_ext_prop(nn)->masked, "New Game+'s note on the cursor");
    press(0x8000); /* left */
    CHECK(strcmp(lt_ext_row_text(nv), "On") == 0 && gFlagGameClear == 0 &&
              ui__diff_draft_mode() == ICO_DIFF_NORMAL && !ui__diff_has_custom(),
          "Left: New Game+ On, the flag untouched, the draft Normal (%s)", lt_ext_row_text(nv));
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60) && l->curItem == cust && strcmp(lt_ext_row_text(diff + 1), "Normal") == 0,
          "Back: the screen on Customize, Difficulty still Normal (%s)", lt_ext_row_text(diff + 1));

    /* Difficulty stepped to Hard: both choices kept */
    l->curItem = diff;
    frame(0);
    press(0x2000);
    CHECK(strcmp(lt_ext_row_text(diff + 1), "Hard") == 0, "Right: Hard");
    cl = ngCustomize(ml);
    CHECK(strcmp(lt_ext_row_text(mv), "On") == 0 && strcmp(lt_ext_row_text(nv), "On") == 0,
          "Hard: Mirror mode and New Game+ still On (%s, %s)", lt_ext_row_text(mv),
          lt_ext_row_text(nv));
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60), "Back again");
    l->curItem = diff;
    frame(0);
    press(0x8000);
    CHECK(strcmp(lt_ext_row_text(diff + 1), "Normal") == 0, "Left: Normal again");

    /* Cross on Start: both applied, the game starts once */
    press(0x1000);
    CHECK(l->curItem == start && s_newGames == games, "up: Start, nothing started yet");
    press(0x40); /* Cross on Start */
    CHECK(ico_opt_mirror() == 1, "Cross on Start: the run is mirrored");
    CHECK(gFlagGameClear == 1, "Cross: New Game+ On sets the cleared flag");
    CHECK(s_newGames == games + 1, "the game starts (gflagOn(382))");
    CHECK(s_lastStartFlag == 382, "the European disc's own start flag (%d)", s_lastStartFlag);
    CHECK(ico_difficulty_active()->mode == ICO_DIFF_NORMAL && ico_difficulty_has_journey() &&
              ico_difficulty_active()->origin == ICO_DIFF_ORIGIN_NEW,
          "the journey begins at Normal, a New Game's");
    press(0x40);
    press(0x800);
    CHECK(s_newGames == games + 1, "once");

    /* from a finished save (gFlagGameClear set): Mirror mode Off again, New
       Game+ On; Off chosen there clears the flag; START confirms */
    lt_switch_layout(54);
    settle(54, 60);
    gFlagGameClear = 1;
    ml = ui_new_game_screen_enter();
    lt_switch_layout(ml);
    CHECK(settle(ml, 60), "the New Game screen again");
    CHECK(l->curItem == diff && ico_opt_mirror() == 0,
          "the cursor on Difficulty again, the run's mirror value reset");
    cl = ngCustomize(ml);
    CHECK(strcmp(lt_ext_row_text(mv), "Off") == 0 && strcmp(lt_ext_row_text(nv), "On") == 0,
          "a finished save: Mirror mode Off, New Game+ On (%s, %s)", lt_ext_row_text(mv),
          lt_ext_row_text(nv));
    lt_ext_layout(cl)->curItem = nRow;
    frame(0);
    press(0x2000);
    CHECK(strcmp(lt_ext_row_text(nv), "Off") == 0 && gFlagGameClear == 1,
          "Right: New Game+ Off, the flag untouched until the start");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60), "Back: the screen");
    press(0x800); /* START */
    CHECK(ico_opt_mirror() == 0 && s_newGames == games + 2, "START: not mirrored, the game starts");
    CHECK(gFlagGameClear == 0, "New Game+ Off: the first journey even after finishing");

    /* Triangle: the vibration screen, the flag as it was */
    lt_switch_layout(54);
    settle(54, 60);
    gFlagGameClear = 1;
    ml = ui_new_game_screen_enter();
    lt_switch_layout(ml);
    CHECK(settle(ml, 60), "the New Game screen a third time");
    cl = ngCustomize(ml);
    lt_ext_layout(cl)->curItem = nRow;
    frame(0);
    press(0x2000); /* New Game+ Off, not started */
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60), "Back: the screen");
    press(0x10);
    CHECK(settle(9, 60), "Triangle: the vibration screen (%d)", current_layout_id);
    CHECK(s_newGames == games + 2, "no game started");
    CHECK(gFlagGameClear == 1, "Triangle: the cleared flag untouched");
    gFlagGameClear = 0;
    ico_opt_set_mirror(0);
    ico_difficulty_reset();

    /* not built: -1 (la_vibe_select then starts the game itself) */
    ui_settings_reset();
    CHECK(ui_new_game_screen_enter() == -1 && ui_new_game_screen_layout() == -1, "not built: -1");
}

/* the pointer on the middle of item j (a 640 x 480 view) */
static void ngPointAt(int j)
{
    const LtProperty *e = lt_ext_prop(j);
    const int w = e->dispW ? e->dispW : e->texW;
    const int h = e->dispH ? e->dispH : e->texH;
    const float gx = e->centerX ? 320.0f : (float)e->dispX + (float)w * 0.5f;
    const float gy = 2.0f * (float)e->dispY + (float)h * 0.5f;
    ico_pointer_move(gx / 640.0f, (gy - 2.0f) / 448.0f);
}

/* one Main tick as main.c runs it: the pointer's tick, then the layouts */
static void ngMouseFrame(int click)
{
    if (click) {
        ico_pointer_button(1);
        ico_pointer_button(0);
    }
    pad[0].flags = pad[0].now = 0;
    ui_mouse_tick();
    frame(pad[0].flags);
}

/* The New Game screen and the mouse: only a click moves the cursor there
 * (a hover over Customize or Start moves nothing); a click on Difficulty's
 * arrows or value steps it, a click on Customize opens Customize, where a
 * click on Mirror mode's value turns it On; a click on Start begins with
 * the clicked values. */
static void testNewGameMouse(void)
{
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    gFlagGameClear = 0;
    ico_opt_set_mirror(0);
    init_layout_texture(2);
    settle(54, 4);
    ui_mouse_reset();
    ui_mouse_set_view(640, 480, 0, 0, 640, 480);
    const int ml = ui_new_game_screen_enter();
    const int start = ui_new_game_screen_start();
    const int diff = ui_new_game_screen_difficulty(), cust = ui_new_game_screen_customize();
    int mv = -1;
    (void)custRow(UI_OPT_NEWGAME_MIRROR, &mv);
    lt_switch_layout(ml);
    CHECK(settle(ml, 60), "mouse: the New Game screen (%d)", current_layout_id);
    LtProp *l = lt_ext_layout(ml);
    ngMouseFrame(0);
    ngMouseFrame(0);
    CHECK(ui_mouse_menu_active(), "mouse: the screen is a menu");
    ngPointAt(cust);
    ngMouseFrame(0);
    CHECK(l->curItem == diff, "hover over Customize: nothing moves (%d)", l->curItem);
    ngPointAt(start);
    ngMouseFrame(0);
    CHECK(l->curItem == diff, "hover over Start: the cursor stays (%d)", l->curItem);
    const int games = s_newGames;
    /* Difficulty's arrows and value: a click steps (Right on the value) */
    ngPointAt(diff + 3);
    ngMouseFrame(0);
    CHECK(l->curItem == diff, "hover over Difficulty's right arrow: the cursor stays (%d)",
          l->curItem);
    ngMouseFrame(1);
    CHECK(l->curItem == diff && strcmp(lt_ext_row_text(diff + 1), "Hard") == 0,
          "click on the right arrow: the cursor on Difficulty, Hard (\"%s\")",
          lt_ext_row_text(diff + 1));
    ngPointAt(diff + 2);
    ngMouseFrame(1);
    CHECK(strcmp(lt_ext_row_text(diff + 1), "Normal") == 0, "click on the left arrow: Normal");
    ngPointAt(diff + 1);
    ngMouseFrame(1);
    CHECK(strcmp(lt_ext_row_text(diff + 1), "Hard") == 0, "click on the value: Right, Hard");
    /* Customize by a click; Mirror mode's value clicked On there */
    const int cl = ui_settings_page_layout(UI_PAGE_CUSTOMIZE);
    ngPointAt(cust);
    ngMouseFrame(1);
    CHECK(settle(cl, 60) && s_newGames == games, "click on Customize: its page (%d)",
          current_layout_id);
    ngMouseFrame(0);
    ngMouseFrame(0); /* the page faded in */
    ngPointAt(mv);
    ngMouseFrame(1);
    CHECK(mv >= 0 && strcmp(lt_ext_row_text(mv), "On") == 0 && ico_opt_mirror() == 0,
          "click on Mirror mode's value: On, not applied yet (\"%s\")",
          mv >= 0 ? lt_ext_row_text(mv) : "");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(ml, 60) && strcmp(lt_ext_row_text(diff + 1), "Hard") == 0,
          "Back: the screen, still Hard (%d)", current_layout_id);
    ngMouseFrame(0);
    ngMouseFrame(0); /* the screen faded in again */
    ngPointAt(start);
    ngMouseFrame(0);
    CHECK(l->curItem == cust, "hover over Start after Back: the cursor stays on Customize (%d)",
          l->curItem);
    ngMouseFrame(1);
    CHECK(s_newGames == games + 1 && gFlagGameClear == 0 && ico_opt_mirror() == 1 &&
              ico_difficulty_active()->mode == ICO_DIFF_HARD,
          "click on Start: mirrored, no New Game+, Hard (%d %d %d)", s_newGames - games,
          gFlagGameClear, ico_opt_mirror());
    ico_difficulty_reset();
    gFlagGameClear = 0;
    ico_opt_set_mirror(0);
    ui_mouse_reset();
    ico_pointer_reset();
}

/* the title's "Quit to desktop" row under Settings (layouts 12 and 13,
 * in the entry layout), its confirmation screen run by the real layout
 * code: the cursor starts on No; Cross on No, Triangle and Circle return
 * to the title with the cursor on the row and the title's own default
 * restored after; Cross on Yes saves what is pending and calls the quit
 * handler once. */
static int s_quits;

static void countQuit(void)
{
    s_quits++;
}

static void testQuit(void)
{
    char p[1100];
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    s_quits = 0;
    ui_settings_set_quit_handler(countQuit);
    init_layout_texture(2);
    settle(54, 4);
    int s12 = ui_settings_entry_row(12), s13 = ui_settings_entry_row(13);
    int q12 = ui_settings_quit_row(12), q13 = ui_settings_quit_row(13);
    int ql = ui_quit_screen_layout(), yes = ui_quit_screen_row(1), no = ui_quit_screen_row(0);
    CHECK(q12 == s12 + 1 && q13 == s13 + 1, "the quit rows follow the Settings rows (%d %d)", q12,
          q13);
    CHECK(ui_settings_quit_row(57) == -1, "no quit row in the pause menu");
    CHECK(lt_ext_prop(s13)->downItem == q13 && lt_ext_prop(q13)->upItem == s13 &&
              lt_ext_prop(q13)->downItem == -1 && lt_ext_prop(q13)->left == -1,
          "Settings <-> Quit");
    CHECK(lt_ext_prop(q13)->dispY > lt_ext_prop(s13)->dispY &&
              lt_ext_prop(s13)->dispY > texProperty[51].dispY,
          "below Settings, which is below New Game");
    CHECK(ql >= LT_GAME_LAYOUT_COUNT && lt_ext_prop(q13)->right == ql &&
              lt_ext_prop(q12)->right == ql,
          "Cross: the confirmation");
    CHECK(ui_settings_entry_item(q12) && ui_settings_entry_item(q13),
          "entry items (no game start)");
    LtProp *el = lt_ext_layout(ui_settings_entry_layout(13));
    CHECK(el->first == s13 && el->last == q13 + 1, "one entry layout, two rows");
    CHECK(strcmp(lt_ext_row_text(q13), "Quit to desktop") == 0, "the label: %s",
          lt_ext_row_text(q13));
    static const char *const kQuit[5] = {"Quit to desktop?", "Quitter vers le bureau ?",
                                         "Zum Desktop beenden?", "Uscire al desktop?",
                                         "\xC2\xBFSalir al escritorio?"};
    static const UiLang kLangs[5] = {UI_LANG_EN, UI_LANG_FR, UI_LANG_DE, UI_LANG_IT, UI_LANG_ES};
    for (int i = 0; i < 5; i++) {
        CHECK(strcmp(ui_str_in(kLangs[i], UI_STR_QUIT_CONFIRM), kQuit[i]) == 0 &&
                  ui_str_in(kLangs[i], UI_STR_QUIT_DESKTOP)[0] != '\0',
              "the question in language %d: %s", i, ui_str_in(kLangs[i], UI_STR_QUIT_CONFIRM));
    }
    ui_settings_title_mask(1);
    CHECK(lt_ext_prop(q12)->masked && lt_ext_prop(q13)->masked && lt_ext_prop(s13)->masked,
          "masked with the title's rows");
    ui_settings_title_mask(0);

    lt_switch_layout(13);
    CHECK(settle(13, 60), "the title");
    CHECK(texLayout[13].curItem == 51, "on New Game");
    press(0x4000);
    CHECK(texLayout[13].curItem == s13, "down: Settings");
    press(0x4000);
    CHECK(texLayout[13].curItem == q13, "down: Quit to desktop");
    press(0x40);
    CHECK(settle(ql, 60), "Cross: the confirmation (%d)", current_layout_id);
    CHECK(lt_ext_layout(ql)->curItem == no, "the cursor on No");
    press(0x40); /* Cross on No */
    CHECK(settle(13, 60), "No: the title");
    CHECK(texLayout[13].curItem == q13, "the cursor on the quit row");
    frame(0);
    CHECK(texLayout[13].defaultItem == 51, "the title's own default again (%d)",
          texLayout[13].defaultItem);
    static const int kBack[2] = {0x10, 0x20};
    for (int i = 0; i < 2; i++) {
        press(0x40);
        CHECK(settle(ql, 60), "the confirmation again");
        int neg = s_sounds[2];
        press(kBack[i]);
        CHECK(settle(13, 60), "%s: the title", i ? "Circle" : "Triangle");
        CHECK(texLayout[13].curItem == q13 && s_sounds[2] > neg, "on the row, the cancel sound");
    }
    CHECK(s_quits == 0, "no quit yet");
    /* Yes: a pending change is written, the handler runs once */
    press(0x40);
    CHECK(settle(ql, 60), "the confirmation a fourth time");
    CHECK(lt_ext_layout(ql)->curItem == no, "on No again");
    press(0x8000);
    CHECK(lt_ext_layout(ql)->curItem == yes, "left: Yes");
    ui_settings_step(UI_OPT_STICK_FIX, 1);
    press(0x40);
    CHECK(s_quits == 1, "Cross on Yes: the quit handler");
    press(0x40);
    press(0x20);
    CHECK(s_quits == 1 && current_layout_id == ql, "once, and the screen stays");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get_bool(t, "gameplay.stick_fix", 0) == 1,
          "the pending change written before the quit");
    if (t) {
        ico_toml_free(t);
    }
    ico_opt_set_stick_fix(0);
    ui_settings_set_quit_handler(NULL);
}

/* Circle leaves every port screen as Triangle does, even with the game
 * menus' alias off ([game] circle_back = false): the Settings pages, the
 * two lists, the menu itself (to the pause menu) and the New Game screen
 * (the quit screen: testQuit). */
static void testCirclePortScreens(void)
{
    useConfig("version = 1\n[game]\ncircle_back = false\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    NonLinearCameraMove = 2;
    gFlagGameClear = 0;
    init_layout_texture(2);
    settle(54, 4);
    CHECK(lt_ext_back_buttons() == 0x10, "the game menus' alias off");
    int mainL = ui_settings_page_layout(UI_PAGE_MAIN);
    pauseToMain();

    /* each page from the main page's row that opens it (mainLink) */
    static const UiSettingsPage kPages[] = {UI_PAGE_DISPLAY,  UI_PAGE_EFFECTS,
                                            UI_PAGE_AUDIO,    UI_PAGE_CONTROLS,
                                            UI_PAGE_GAMEPLAY, UI_PAGE_ACHIEVEMENTS};

    for (unsigned i = 0; i < sizeof(kPages) / sizeof(kPages[0]); i++) {
        const int link = mainLink(kPages[i]);
        lt_ext_layout(mainL)->curItem = link;
        press(0x40);
        CHECK(settle(ui_settings_page_layout(kPages[i]), 60), "page %d opens", kPages[i]);
        int leaves = s_leaves;
        press(0x20);
        CHECK(settle(mainL, 60) && s_leaves == leaves + 1, "Circle: page %d back to the menu",
              kPages[i]);
        CHECK(lt_ext_layout(mainL)->curItem == link, "on its row");
    }
    /* Controls -> Remap -> Circle -> Controls */
    lt_ext_layout(mainL)->curItem = mainLink(UI_PAGE_CONTROLS);
    press(0x40);
    int ctlL = ui_settings_page_layout(UI_PAGE_CONTROLS);
    CHECK(settle(ctlL, 60), "Controls");
    press(0x40);
    CHECK(settle(ui_settings_page_layout(UI_PAGE_REMAP), 60), "Remap");
    press(0x20);
    CHECK(settle(ctlL, 60), "Circle: Remap back to Controls");
    press(0x20);
    CHECK(settle(mainL, 60), "Circle: Controls back to the menu");
    press(0x20);
    CHECK(settle(57, 60), "Circle: the menu back to the pause menu");
    CHECK(texLayout[57].curItem == 294, "on Options");
    /* the New Game screen: Circle is Triangle there (the vibration screen) */
    lt_switch_layout(54);
    settle(54, 60);
    int ml = ui_new_game_screen_enter(), games = s_newGames;
    lt_switch_layout(ml);
    CHECK(settle(ml, 60), "the New Game screen");
    press(0x20);
    CHECK(settle(9, 60), "Circle: the vibration screen (%d)", current_layout_id);
    CHECK(s_newGames == games, "no game started");
}

/* the game's own menus through the real layout_texture.c: the Options
 * screen's rows (not reached from the pause menu, its links the PAL
 * data's) go back
 * to the pause menu (57) through their left link, which
 * default_item_select follows on Triangle, and on Circle while [game]
 * circle_back is on (the default); off, Circle does nothing there and
 * Triangle still goes back. */
static void testCircleGameMenu(void)
{
    for (int on = 1; on >= 0; on--) {
        useConfig(on ? "version = 1\n" : "version = 1\n[game]\ncircle_back = false\n");
        fakeTables();
        lt_ext_reset();
        ui_settings_reset();
        memset(pad, 0, sizeof(pad));
        pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
        gFlagGameClear = 0;
        init_layout_texture(2);
        settle(54, 4);
        CHECK(lt_ext_back_buttons() == (on ? 0x30 : 0x10), "circle_back %d: the bits", on);
        static const int kRows[2] = {308, 323}; /* two game rows */
        for (int r = 0; r < 2; r++) {
            int row = kRows[r];
            lt_switch_layout(58);
            CHECK(settle(58, 60), "Options");
            texLayout[58].curItem = row;
            press(0x20);
            if (on) {
                CHECK(settle(57, 60), "circle_back on: Circle on %d goes back to the pause menu",
                      row);
            } else {
                for (int i = 0; i < 30; i++) {
                    frame(0);
                }
                CHECK(current_layout_id == 58 && texLayout[58].curItem == row,
                      "circle_back off: Circle on %d does nothing (%d)", row, current_layout_id);
                press(0x10);
                CHECK(settle(57, 60), "circle_back off: Triangle on %d still goes back", row);
            }
        }
    }
}

static void testValues(void)
{
    char p[1100];
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    IcoVideoOptions o;

    ui_settings_step(UI_OPT_PRESET, 1);
    ico_video_get(&o);
    CHECK(ico_video_preset(&o) == ICO_VIDEO_ENHANCED &&
              strstr(ui_settings_value_text(UI_OPT_PRESET), "Enhanced"),
          "preset: Enhanced");
    CHECK(strstr(ui_settings_value_text(UI_OPT_RESOLUTION), "Window") != NULL,
          "resolution: Window");
    ui_settings_step(UI_OPT_RESOLUTION, 1);
    ui_settings_step(UI_OPT_RESOLUTION, 1);
    ico_video_get(&o);
    CHECK(o.resScale == 2 && strstr(ui_settings_value_text(UI_OPT_RESOLUTION), "2x"),
          "resolution: 2x (%s)", ui_settings_value_text(UI_OPT_RESOLUTION));
    ui_settings_step(UI_OPT_RESOLUTION, -1);
    ui_settings_step(UI_OPT_RESOLUTION, -1);
    ui_settings_step(UI_OPT_RESOLUTION, -1);
    ico_video_get(&o);
    /* Auto, past the last scale (Left from Window wraps to it) */
    CHECK(o.resScale == ICO_RES_AUTO &&
              strcmp(ui_settings_value_text(UI_OPT_RESOLUTION), "Auto") == 0,
          "resolution wraps to Auto (%s)", ui_settings_value_text(UI_OPT_RESOLUTION));
    ico_video_set_auto_scale(2);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_RESOLUTION), "Auto (2x)") == 0,
          "resolution: Auto lowered to 2x (%s)", ui_settings_value_text(UI_OPT_RESOLUTION));
    ico_video_set_auto_scale(0);
    ui_settings_step(UI_OPT_RESOLUTION, -1);
    ico_video_get(&o);
    CHECK(o.resScale == 16, "resolution: Left from Auto is 16x");
    /* 12x, 8x, 6x, 4x: the CRT block below expects 4x */
    for (int i = 0; i < 4; i++) {
        ui_settings_step(UI_OPT_RESOLUTION, -1);
    }
    ico_video_get(&o);
    CHECK(o.resScale == 4, "resolution: four Lefts reach 4x (%d)", o.resScale);
    /* Enhanced's aspect is Auto: Right wraps to 4:3, then 16:10, 16:9, 21:9, 32:9, 48:9 */
    ui_settings_step(UI_OPT_ASPECT, 1);
    ui_settings_step(UI_OPT_ASPECT, 1);
    ui_settings_step(UI_OPT_ASPECT, 1);
    ico_video_get(&o);
    CHECK(o.aspect == ICO_ASPECT_16_9 && strstr(ui_settings_value_text(UI_OPT_ASPECT), "16:9"),
          "aspect 16:9");
    ui_settings_step(UI_OPT_ASPECT, 1);
    ico_video_get(&o);
    CHECK(o.aspect == ICO_ASPECT_21_9 && strstr(ui_settings_value_text(UI_OPT_ASPECT), "21:9"),
          "aspect 21:9");
    ui_settings_step(UI_OPT_ASPECT, 1);
    ico_video_get(&o);
    CHECK(o.aspect == ICO_ASPECT_32_9 && strstr(ui_settings_value_text(UI_OPT_ASPECT), "32:9"),
          "aspect 32:9");
    ui_settings_step(UI_OPT_ASPECT, 1);
    ico_video_get(&o);
    CHECK(o.aspect == ICO_ASPECT_48_9 && strstr(ui_settings_value_text(UI_OPT_ASPECT), "48:9"),
          "aspect 48:9");
    ui_settings_step(UI_OPT_ASPECT, 1);
    CHECK(strstr(ui_settings_value_text(UI_OPT_ASPECT), "Auto") != NULL, "aspect Auto");
    /* Enhanced's filter is anisotropic, its height full */
    ui_settings_step(UI_OPT_FILTER, -1);
    ico_video_get(&o);
    CHECK(o.filter == ICO_FILTER_TRILINEAR, "filter steps back to trilinear");
    ui_settings_step(UI_OPT_FILTER, -1);
    ui_settings_step(UI_OPT_FILTER, -1);
    ico_video_get(&o);
    CHECK(o.filter == ICO_FILTER_ANISOTROPIC, "filter wraps to anisotropic");
    ui_settings_step(UI_OPT_WINDOW_MODE, 1);
    ui_settings_step(UI_OPT_WINDOW_MODE, 1);
    ui_settings_step(UI_OPT_VSYNC, 1);
    ui_settings_step(UI_OPT_FULL_HEIGHT, 1);
    ico_video_get(&o);
    CHECK(o.windowMode == ICO_WINDOW_FULLSCREEN && o.vsync == 0 && o.fullHeight == 0,
          "the toggles");
    CHECK(strstr(ui_settings_value_text(UI_OPT_VSYNC), "Off") != NULL, "vsync Off");

    /* the CRT filter row cycles Off, Scanlines, Consumer TV,
       Trinitron, PVM, Shadow mask and around, setting [video] crt and
       crt_mode together; the strength steps in tens, clamped at 0 and 100 % */
    {
        static const char *const names[7] = {"Off", "Scanlines",   "Consumer TV", "Trinitron",
                                             "PVM", "Shadow mask", "Off"};
        static const int modes[7] = {
            -1, ICO_CRT_SCANLINES, ICO_CRT_CONSUMER, ICO_CRT_TRINITRON, ICO_CRT_PVM, ICO_CRT_SHADOW,
            -1};
        for (int i = 0; i < 7; i++) {
            ico_video_get(&o);
            CHECK(strcmp(ui_settings_value_text(UI_OPT_CRT), names[i]) == 0 &&
                      o.crt == (modes[i] >= 0) && (modes[i] < 0 || o.crtMode == modes[i]),
                  "crt row %d: \"%s\" (crt %d mode %d)", i, ui_settings_value_text(UI_OPT_CRT),
                  o.crt, o.crtMode);
            ui_settings_step(UI_OPT_CRT, 1);
        }
        ui_settings_step(UI_OPT_CRT, -1); /* back from Scanlines to Off */
        ui_settings_step(UI_OPT_CRT, -1); /* around to Shadow mask */
        ico_video_get(&o);
        CHECK(o.crt == 1 && o.crtMode == ICO_CRT_SHADOW &&
                  strcmp(ui_settings_value_text(UI_OPT_CRT), "Shadow mask") == 0,
              "crt row: Left wraps to Shadow mask");
        ui_settings_step(UI_OPT_CRT, -1); /* to PVM */
        ico_video_get(&o);
        CHECK(o.crt == 1 && o.crtMode == ICO_CRT_PVM &&
                  strcmp(ui_settings_value_text(UI_OPT_CRT), "PVM") == 0,
              "crt row: Left again to PVM");
        CHECK(strcmp(ui_settings_value_text(UI_OPT_CRT_STRENGTH), "100 %") == 0,
              "crt strength 100 %% (%s)", ui_settings_value_text(UI_OPT_CRT_STRENGTH));
        ui_settings_step(UI_OPT_CRT_STRENGTH, 1);
        ui_settings_step(UI_OPT_CRT_STRENGTH, -1);
        ui_settings_step(UI_OPT_CRT_STRENGTH, -1);
        ico_video_get(&o);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_CRT_STRENGTH), "80 %") == 0 &&
                  o.crtStrength > 0.79f && o.crtStrength < 0.81f,
              "crt strength clamps at 100 %%, steps to 80 %% (%s)",
              ui_settings_value_text(UI_OPT_CRT_STRENGTH));
        for (int i = 0; i < 12; i++) {
            ui_settings_step(UI_OPT_CRT_STRENGTH, -1);
        }
        CHECK(strcmp(ui_settings_value_text(UI_OPT_CRT_STRENGTH), "0 %") == 0,
              "crt strength clamps at 0 %%");
        for (int i = 0; i < 7; i++) {
            ui_settings_step(UI_OPT_CRT_STRENGTH, 1);
        }

        /* under the filter the Resolution row reads "1x (CRT)"
           and does not step; the file's 4x is kept and back with it off */
        CHECK(strcmp(ui_settings_value_text(UI_OPT_RESOLUTION), "1x (CRT)") == 0,
              "resolution under the CRT filter: \"%s\"", ui_settings_value_text(UI_OPT_RESOLUTION));
        ui_settings_step(UI_OPT_RESOLUTION, 1);
        ui_settings_step(UI_OPT_RESOLUTION, -1);
        ui_settings_step(UI_OPT_RESOLUTION, -1);
        ico_video_get(&o);
        CHECK(o.resScale == 4 && o.resW == 0, "resolution locked under the CRT filter (%d)",
              o.resScale);
        ui_settings_step(UI_OPT_CRT, 1); /* Shadow mask */
        ui_settings_step(UI_OPT_CRT, 1); /* Off */
        ico_video_get(&o);
        CHECK(o.crt == 0 && strstr(ui_settings_value_text(UI_OPT_RESOLUTION), "4x") != NULL,
              "resolution back to 4x with the filter off (\"%s\")",
              ui_settings_value_text(UI_OPT_RESOLUTION));
        ui_settings_step(UI_OPT_RESOLUTION, 1);
        ico_video_get(&o);
        CHECK(o.resScale == 6, "resolution steps again with the filter off (%d)", o.resScale);
        ui_settings_step(UI_OPT_RESOLUTION, -1);
        ui_settings_step(UI_OPT_CRT, -1); /* Shadow mask */
        ui_settings_step(UI_OPT_CRT, -1); /* PVM */
        ico_video_get(&o);
        CHECK(o.crt == 1 && o.crtMode == ICO_CRT_PVM && o.resScale == 4,
              "crt back on, PVM; resolution 4x kept");
    }

    systemStatus[0] = 1;
    int resets = s_resets;
    CHECK(strstr(ui_settings_value_text(UI_OPT_VIDEO_MODE), "PAL 50 Hz") != NULL, "PAL 50 Hz");
    ui_settings_step(UI_OPT_VIDEO_MODE, 1);
    CHECK(systemStatus[0] == 0 && s_resets == resets + 1 &&
              strstr(ui_settings_value_text(UI_OPT_VIDEO_MODE), "60 Hz") != NULL,
          "60 Hz with the boot screen's reset");
    CHECK(strcmp(ico_config_get_string("video.video_mode", ""), "60hz") == 0, "video_mode 60hz");
    ui_settings_step(UI_OPT_VIDEO_MODE, 1);
    CHECK(systemStatus[0] == 1, "back to 50 Hz");

    ui_settings_step(UI_OPT_VOLUME, -1);
    CHECK(strstr(ui_settings_value_text(UI_OPT_VOLUME), "90 %") != NULL, "volume 90 %%");
    ui_settings_step(UI_OPT_STICK_FIX, 1);
    CHECK(ico_opt_stick_fix() == 1 && strstr(ui_settings_value_text(UI_OPT_STICK_FIX), "On"),
          "stick fix on");
    /* the New Game draft's rows (Customize's pages): a step edits the
       draft, never the journey in force nor the config */
    ico_difficulty_reset();
    ui__diff_draft_start(NULL);
    ui_settings_step(UI_OPT_YORDA, 1);
    CHECK(ui__diff_draft()->row[ICO_DIFF_YORDA_SAFE] == 1 && ico_opt_yorda_safe() == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_YORDA), "On") == 0 &&
              ico_config_get_string("gameplay.yorda_safe", NULL) == NULL,
          "Shadows never take Yorda: the draft's, no key");
    /* Time to rescue Yorda: whole seconds a step from the 15 s Original shows, held at 4
       and 30, the base Original again */
    {
        char want[32];
        int k;

        CHECK(ui_settings_row_of(UI_PAGE_RULES, UI_OPT_PIT_TIME) >= 0 &&
                  ui_settings_row_of(UI_PAGE_RULES, UI_OPT_PIT_TIME) <
                      ui_settings_row_of(UI_PAGE_RULES, UI_OPT_YORDA_TRIPS),
              "the Time to rescue Yorda row sits before Yorda trips on Rules");
        CHECK(strcmp(ui_settings_value_text(UI_OPT_PIT_TIME), "15 s (Original)") == 0,
              "pit time default (%s)", ui_settings_value_text(UI_OPT_PIT_TIME));
        for (k = 14; k >= 2; k--) {
            const int v = k < ICO_PIT_MIN_SECONDS ? ICO_PIT_MIN_SECONDS : k;

            ui_settings_step(UI_OPT_PIT_TIME, -1);
            snprintf(want, sizeof(want), "%d s", v);
            CHECK(ui__diff_draft()->row[ICO_DIFF_PIT_TIME] == v &&
                      strcmp(ui_settings_value_text(UI_OPT_PIT_TIME), want) == 0,
                  "pit time step down to %d (%s)", v, ui_settings_value_text(UI_OPT_PIT_TIME));
        }
        /* back up past the base: 14 is seconds, 15 Original, 16 seconds */
        for (k = 5; k <= 16; k++) {
            ui_settings_step(UI_OPT_PIT_TIME, 1);
        }
        CHECK(ui__diff_draft()->row[ICO_DIFF_PIT_TIME] == 16, "pit time 16");
        ui_settings_step(UI_OPT_PIT_TIME, -1);
        CHECK(ui__diff_draft()->row[ICO_DIFF_PIT_TIME] == ICO_PIT_ORIGINAL &&
                  ico_opt_pit_time() == ICO_PIT_ORIGINAL &&
                  ico_config_get_string("gameplay.pit_time", NULL) == NULL,
              "pit time back to Original, the journey's and the config untouched");
        for (k = 16; k <= 40; k++) {
            ui_settings_step(UI_OPT_PIT_TIME, 1);
        }
        CHECK(strcmp(ui_settings_value_text(UI_OPT_PIT_TIME), "30 s") == 0,
              "pit time held at 30 s");
    }
    /* Shadow speed: first on Customize > Shadows, Shadows attack together sixth there;
       Original, Faster, Fastest, Slower, Original */
    {
        static const char *const kText[4] = {"Slower", "Original", "Faster", "Fastest"};
        int rl[16], ro[16], k, together = -1, speed = -1;
        const int rn = ui_settings_page_rows(UI_PAGE_SHADOWS, rl, ro, NULL, 16);

        for (k = 0; k < rn; k++) {
            speed = ro[k] == UI_OPT_SHADOW_SPEED ? k : speed;
            together = ro[k] == UI_OPT_SHADOWS_TOGETHER ? k : together;
        }
        CHECK(speed == 0 && together == 5,
              "Shadow speed first, Shadows attack together sixth on Shadows (%d, %d)", speed,
              together);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_SHADOW_SPEED), "Original") == 0,
              "shadow speed default");
        for (k = 2; k < 7; k++) {
            ui_settings_step(UI_OPT_SHADOW_SPEED, 1);
            CHECK(ui__diff_draft()->row[ICO_DIFF_SHADOW_SPEED] == k % 4 &&
                      ico_opt_shadow_speed() == ICO_SPEED_ORIGINAL &&
                      strcmp(ui_settings_value_text(UI_OPT_SHADOW_SPEED), kText[k % 4]) == 0,
                  "shadow speed step %d", k);
        }
        CHECK(ico_config_get_string("gameplay.shadow_speed", NULL) == NULL, "shadow speed: no key");
        ui__diff_draft_start(NULL);
    }
    /* Chain swing speed and slowdown (Gameplay > Chains, after Natural chains): the
       game's own 4 reads "4 (original)", the others are their numbers, 1 to 10 around
       both ways, each step writes the key as the number; neither switches achievements off */
    {
        static const struct {
            int opt;
            IcoVariantId id;
            const char *key;
        } chain[2] = {
            {UI_OPT_VAR_CHAIN_SPEED, ICO_VARIANT_CHAIN_SWING_SPEED, "variants.chain_swing_speed"},
            {UI_OPT_VAR_CHAIN_DAMPING, ICO_VARIANT_CHAIN_SWING_DAMPING,
             "variants.chain_swing_damping"}};

        for (int r = 0; r < 2; r++) {
            char want[16];

            CHECK(strcmp(ui_settings_value_text(chain[r].opt), "4 (original)") == 0 &&
                      ico_variant_get(chain[r].id) == 3,
                  "chain row %d: the game's 4 by default (%s)", r,
                  ui_settings_value_text(chain[r].opt));
            for (int k = 5; k <= 14; k++) {
                const int v = (k - 1) % 10 + 1; /* 5..10, 1..4 */

                ui_settings_step(chain[r].opt, 1);
                snprintf(want, sizeof(want), v == 4 ? "4 (original)" : "%d", v);
                CHECK(strcmp(ui_settings_value_text(chain[r].opt), want) == 0 &&
                          ico_variant_get(chain[r].id) == v - 1 &&
                          ico_config_get_int(chain[r].key, 0) == v &&
                          !ico_variants_suspend_achievements(),
                      "chain row %d step to %d (%s)", r, v, ui_settings_value_text(chain[r].opt));
            }
            ui_settings_step(chain[r].opt, -1);
            CHECK(ico_variant_get(chain[r].id) == 2 && ico_config_get_int(chain[r].key, 0) == 3,
                  "chain row %d: Left from 4 is 3", r);
            ui_settings_step(chain[r].opt, 1);
        }
    }
    /* their notes, on the Chains page, after Natural chains' */
    CHECK(noteStarting(UI_PAGE_CHAINS, "How fast a chain") >= 0 &&
              noteStarting(UI_PAGE_CHAINS, "How quickly a swing") >
                  noteStarting(UI_PAGE_CHAINS, "How fast a chain") &&
              noteStarting(UI_PAGE_CHAINS, "How fast a chain") >
                  noteStarting(UI_PAGE_CHAINS, "A chain that comes down"),
          "the chain rows' notes follow Natural chains'");
    ui_settings_step(UI_OPT_DEVELOPER, 1);
    CHECK(ico_opt_developer_mode() == 1, "developer mode on");
    ui_settings_step(UI_OPT_MOUSE_SENS, 1);
    CHECK(ico_input_live_bindings()->mouse_sens == 1.25f, "mouse sensitivity 1.25");
    /* Circle goes back, on by default; the step turns the game menus'
       alias off at once and sets the key */
    CHECK(ico_opt_circle_back() == 1 && lt_ext_circle_back() == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_CIRCLE_BACK), "On") == 0 &&
              lt_ext_back_buttons() == 0x30,
          "circle_back: on by default");
    ui_settings_step(UI_OPT_CIRCLE_BACK, 1);
    CHECK(ico_opt_circle_back() == 0 && lt_ext_back_buttons() == 0x10 &&
              strcmp(ui_settings_value_text(UI_OPT_CIRCLE_BACK), "Off") == 0 &&
              ico_config_get_bool("game.circle_back", 1) == 0,
          "circle_back: off (Triangle alone)");
    ui_settings_step(UI_OPT_CIRCLE_BACK, -1);
    CHECK(ico_opt_circle_back() == 1 && lt_ext_back_buttons() == 0x30, "circle_back: on again");
    /* Spanish, then the community translations (the English game under
       Russian (bob-ttz), Russian (cobra838), then Brazilian Portuguese:
       [game] text_language), then English again: eight entries */
    NonLinearCameraMove = 6;
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    CHECK(NonLinearCameraMove == 2 && ico_opt_text_language() == UI_LANG_RU_BOBTTZ &&
              ui_settings_text_language() == UI_LANG_RU_BOBTTZ &&
              strcmp(ico_config_get_string("game.text_language", ""), "ru-bobttz") == 0 &&
              strcmp(ico_config_get_string("game.language", ""), "en") == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_LANGUAGE), "Русский (bob-ttz)") == 0,
          "language ES -> Russian (bob-ttz) over the English game (%d, %s)", NonLinearCameraMove,
          ui_settings_value_text(UI_OPT_LANGUAGE));
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    CHECK(NonLinearCameraMove == 2 && ico_opt_text_language() == UI_LANG_RU_COBRA838 &&
              ui_settings_text_language() == UI_LANG_RU_COBRA838 &&
              strcmp(ico_config_get_string("game.text_language", ""), "ru-cobra838") == 0 &&
              strcmp(ico_config_get_string("game.language", ""), "en") == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_LANGUAGE), "Русский (cobra838)") == 0 &&
              ui_settings_resolve_language() == UI_LANG_RU_COBRA838,
          "language Russian (bob-ttz) -> Russian (cobra838) over the English game (%d, %s)",
          NonLinearCameraMove, ui_settings_value_text(UI_OPT_LANGUAGE));
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    CHECK(NonLinearCameraMove == 2 && ico_opt_text_language() == UI_LANG_PT_BR &&
              ui_settings_text_language() == UI_LANG_PT_BR &&
              strcmp(ico_config_get_string("game.text_language", ""), "pt-br") == 0 &&
              strcmp(ico_config_get_string("game.language", ""), "en") == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_LANGUAGE), "Português (Brasil) (ichagas7)") ==
                  0 &&
              ui_settings_resolve_language() == UI_LANG_PT_BR,
          "language Russian (cobra838) -> Brazilian Portuguese over the English game (%d, %s)",
          NonLinearCameraMove, ui_settings_value_text(UI_OPT_LANGUAGE));
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    CHECK(NonLinearCameraMove == 2 && ico_opt_text_language() == -1 &&
              strcmp(ico_config_get_string("game.text_language", "?"), "") == 0,
          "language wraps Brazilian Portuguese -> EN");
    ui_settings_step(UI_OPT_LANGUAGE, -1);
    CHECK(ico_opt_text_language() == UI_LANG_PT_BR, "left: Brazilian Portuguese");
    ui_settings_step(UI_OPT_LANGUAGE, -1);
    CHECK(ico_opt_text_language() == UI_LANG_RU_COBRA838, "left: Russian (cobra838)");
    ui_settings_step(UI_OPT_LANGUAGE, -1);
    ui_settings_step(UI_OPT_LANGUAGE, -1);
    CHECK(NonLinearCameraMove == 6 && ico_opt_text_language() == -1,
          "left four times: back to Spanish (%d)", NonLinearCameraMove);
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    ui_settings_step(UI_OPT_LANGUAGE, 1);
    CHECK(NonLinearCameraMove == 2 && ico_opt_text_language() == -1, "and on to English");

    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL, "the file");
    if (t) {
        /* the rows were stepped off Enhanced: Custom, saved as "enhanced" */
        CHECK(strcmp(ico_toml_get(t, "video.preset") ? ico_toml_get(t, "video.preset") : "",
                     "enhanced") == 0,
              "[video] preset");
        CHECK(ico_toml_get_bool(t, "video.fullscreen", 0) == 1, "[video] fullscreen");
        CHECK(ico_toml_get_bool(t, "gameplay.stick_fix", 0) == 1 &&
                  !ico_toml_has(t, "gameplay.yorda_safe") &&
                  ico_toml_get_bool(t, "gameplay.developer_mode", 0) == 1,
              "[gameplay] (no journey row: the draft's)");
        CHECK(ico_toml_get_float(t, "audio.volume", 0) > 0.89 &&
                  ico_toml_get_float(t, "audio.volume", 0) < 0.91,
              "[audio] volume");
        CHECK(ico_toml_get_float(t, "input.mouse_sensitivity", 0) == 1.25,
              "[input] mouse_sensitivity");
        CHECK(strcmp(ico_toml_get(t, "game.language") ? ico_toml_get(t, "game.language") : "",
                     "en") == 0,
              "[game] language");
        CHECK(strcmp(ico_toml_get(t, "video.video_mode") ? ico_toml_get(t, "video.video_mode") : "",
                     "pal50") == 0,
              "[video] video_mode");
        CHECK(ico_toml_get_bool(t, "video.crt", 0) == 1 &&
                  strcmp(ico_toml_get(t, "video.crt_mode") ? ico_toml_get(t, "video.crt_mode") : "",
                         "pvm") == 0 &&
                  ico_toml_get_float(t, "video.crt_strength", 0) > 0.69 &&
                  ico_toml_get_float(t, "video.crt_strength", 0) < 0.71,
              "[video] crt, crt_mode, crt_strength");
        ico_toml_free(t);
    }
}

/* Settings > Audio: the music and effects gains, the output mode against
   the game's own (the card's, the Options row's), the device list */
/* config.toml's [audio] output as the file holds it ("-" without one) */
static void outputOnDisk(char *out, size_t n)
{
    char p[1024];
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    const char *v = t ? ico_toml_get(t, "audio.output") : NULL;
    snprintf(out, n, "%s", v ? v : "-");
    ico_toml_free(t);
}

/* Music while the game prepares ([audio] start_music, port/audio/start_music.h):
   a value box, On with no key and none written until stepped, Off and On
   again, the key on disk, a file's false read back as Off */
static void testStartMusicRow(void)
{
    int row = ui_settings_row_of(UI_PAGE_AUDIO, UI_OPT_START_MUSIC);
    int labels[16], values[16], has = 0;
    int n = ui_settings_page_rows(UI_PAGE_AUDIO, labels, NULL, values, 16);
    char p[1024];
    IcoToml *t;

    for (int i = 0; i < n; i++) {
        has |= labels[i] == row && values[i] >= 0;
    }
    CHECK(row >= 0 && has, "Music while the game prepares has a value box");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_START_MUSIC), "On") == 0 &&
              ico_config_get_string("audio.start_music", NULL) == NULL,
          "start music: On with no key, none written (%s)",
          ui_settings_value_text(UI_OPT_START_MUSIC));
    ui_settings_step(UI_OPT_START_MUSIC, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_START_MUSIC), "Off") == 0 &&
              ico_config_get_bool("audio.start_music", 1) == 0,
          "start music: stepped Off");
    ico_config_save();
    path(p, sizeof(p), "settings_test.toml");
    t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get(t, "audio.start_music") != NULL &&
              strcmp(ico_toml_get(t, "audio.start_music"), "false") == 0,
          "start music: false on disk");
    ico_toml_free(t);
    ui_settings_step(UI_OPT_START_MUSIC, -1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_START_MUSIC), "On") == 0 &&
              ico_config_get_bool("audio.start_music", 0) == 1,
          "start music: stepped On again");
    useConfig("version = 1\n[audio]\nstart_music = false\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_START_MUSIC), "Off") == 0,
          "start music: a file's false is Off");
    useConfig("version = 1\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_START_MUSIC), "On") == 0, "start music: On again");
}

static void testAudio(void)
{
    char p[1100];
    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ico_audio_gain_reset();
    s_outputMode = 0;
    s_outputSets = 0;
    ui_settings_install();
    CHECK(s_outputSets == 0, "auto: install leaves the game's mode alone");
    /* every audio row steps (the steppable range) */
    for (int o = UI_OPT_VOLUME; o <= UI_OPT_DEVICE; o++) {
        int row = ui_settings_row_of(UI_PAGE_AUDIO, (UiSettingsOpt)o);
        int labels[16], values[16];
        int n = ui_settings_page_rows(UI_PAGE_AUDIO, labels, NULL, values, 16);
        int has = 0;
        for (int i = 0; i < n; i++) {
            has |= labels[i] == row && values[i] >= 0;
        }
        CHECK(row >= 0 && has, "audio opt %d has a value box", o);
    }
    testStartMusicRow();

    /* music and effects: 0 % to 100 % in tens, live */
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MUSIC), "100 %") == 0, "music 100 %% (%s)",
          ui_settings_value_text(UI_OPT_MUSIC));
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECTS), "100 %") == 0, "effects 100 %%");
    ui_settings_step(UI_OPT_MUSIC, -1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MUSIC), "90 %") == 0, "music 90 %%");
    CHECK(ico_audio_gain_q12(ICO_AUDIO_CAT_MUSIC) == 3686, "music gain 0.9 live (%d)",
          ico_audio_gain_q12(ICO_AUDIO_CAT_MUSIC));
    CHECK(ico_audio_gain_q12(ICO_AUDIO_CAT_EFFECTS) == 4096, "effects untouched");
    ui_settings_step(UI_OPT_MUSIC, 1);
    ui_settings_step(UI_OPT_MUSIC, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MUSIC), "100 %") == 0 &&
              ico_audio_gain_q12(ICO_AUDIO_CAT_MUSIC) == 4096,
          "music clamps at 100 %%");
    for (int i = 0; i < 12; i++) {
        ui_settings_step(UI_OPT_EFFECTS, -1);
    }
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECTS), "0 %") == 0 &&
              ico_audio_gain_q12(ICO_AUDIO_CAT_EFFECTS) == 0,
          "effects clamps at 0 %%");
    ui_settings_step(UI_OPT_EFFECTS, 1);
    ui_settings_step(UI_OPT_EFFECTS, 1);
    ui_settings_step(UI_OPT_EFFECTS, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECTS), "30 %") == 0, "effects 30 %% (%s)",
          ui_settings_value_text(UI_OPT_EFFECTS));
    /* voice with no key (a config from before the row): Effects volume's
       value, shown and live, and an Effects step moves it; no key written */
    CHECK(ico_config_get_string("audio.voice", NULL) == NULL, "no voice key yet");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_VOICE), "30 %") == 0,
          "voice shows effects' 30 %% with no key (%s)", ui_settings_value_text(UI_OPT_VOICE));
    CHECK(ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE) == 1229,
          "voice gain followed the effects steps live (%d)",
          ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE));
    CHECK(ico_config_get_string("audio.voice", NULL) == NULL, "effects steps write no voice key");
    /* stepped: from that value, 0 % to 100 % in tens, live, the voice gain
       alone, and Effects no longer moves it */
    ui_settings_step(UI_OPT_VOICE, -1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_VOICE), "20 %") == 0, "voice 20 %% (%s)",
          ui_settings_value_text(UI_OPT_VOICE));
    CHECK(ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE) == 819, "voice gain 0.2 live (%d)",
          ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE));
    CHECK(ico_audio_gain_q12(ICO_AUDIO_CAT_EFFECTS) == 1229 &&
              ico_audio_gain_q12(ICO_AUDIO_CAT_MUSIC) == 4096,
          "effects (30 %%) and music untouched by voice");
    ui_settings_step(UI_OPT_EFFECTS, 1);
    CHECK(ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE) == 819 &&
              strcmp(ui_settings_value_text(UI_OPT_VOICE), "20 %") == 0,
          "with a voice key, an effects step leaves voice alone");
    ui_settings_step(UI_OPT_EFFECTS, -1);
    for (int i = 0; i < 12; i++) {
        ui_settings_step(UI_OPT_VOICE, -1);
    }
    CHECK(strcmp(ui_settings_value_text(UI_OPT_VOICE), "0 %") == 0 &&
              ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE) == 0,
          "voice clamps at 0 %%");
    for (int i = 0; i < 12; i++) {
        ui_settings_step(UI_OPT_VOICE, 1);
    }
    CHECK(strcmp(ui_settings_value_text(UI_OPT_VOICE), "100 %") == 0 &&
              ico_audio_gain_q12(ICO_AUDIO_CAT_VOICE) == 4096,
          "voice clamps at 100 %%");
    CHECK(ico_config_get_float("audio.voice", 0.0) == 1.0, "voice key written once stepped");

    /* output: Auto shows the game's own mode (the Options screen's, the
       card's); Stereo and Mono are overrides that leave it alone */
    CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Auto (Stereo)") == 0, "output Auto (%s)",
          ui_settings_value_text(UI_OPT_OUTPUT));
    s_outputMode = 1; /* the game's Options row: Mono */
    ico_opt_output_toggled(1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Auto (Mono)") == 0, "Auto (Mono)");
    CHECK(strcmp(ico_config_get_string("audio.output", "auto"), "auto") == 0,
          "auto: the Options row leaves the key");
    char outFile0[32], outFile[32];
    outputOnDisk(outFile0, sizeof(outFile0));
    ui_settings_step(UI_OPT_OUTPUT, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Stereo") == 0 && s_outputMode == 0 &&
              strcmp(ico_config_get_string("audio.output", ""), "stereo") == 0,
          "output Stereo, the game's mode set");
    ui_settings_step(UI_OPT_OUTPUT, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Mono") == 0 && s_outputMode == 1,
          "output Mono");
    outputOnDisk(outFile, sizeof(outFile));
    CHECK(strcmp(outFile, outFile0) == 0,
          "Stereo and Mono steps leave config.toml to the save on leaving (%s, was %s)", outFile,
          outFile0);
    ui_settings_step(UI_OPT_OUTPUT, -1);
    ui_settings_step(UI_OPT_OUTPUT, -1);
    CHECK(ico_opt_output_mode() == ICO_OUTPUT_AUTO && s_outputMode == 1 &&
              strcmp(ico_config_get_string("audio.output", ""), "auto") == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Auto (Mono)") == 0,
          "Auto again: the game's own mode (Mono, set on its Options row), not the last override "
          "(%s)",
          ui_settings_value_text(UI_OPT_OUTPUT));
    /* both directions from Auto read Auto (x), then the same two values, with the same x */
    {
        char a0[32], a1[32], a2[32];
        snprintf(a0, sizeof(a0), "%s", ui_settings_value_text(UI_OPT_OUTPUT));
        ui_settings_step(UI_OPT_OUTPUT, 1);
        ui_settings_step(UI_OPT_OUTPUT, 1);
        ui_settings_step(UI_OPT_OUTPUT, 1);
        snprintf(a1, sizeof(a1), "%s", ui_settings_value_text(UI_OPT_OUTPUT));
        ui_settings_step(UI_OPT_OUTPUT, -1);
        ui_settings_step(UI_OPT_OUTPUT, -1);
        ui_settings_step(UI_OPT_OUTPUT, -1);
        snprintf(a2, sizeof(a2), "%s", ui_settings_value_text(UI_OPT_OUTPUT));
        CHECK(strcmp(a0, "Auto (Mono)") == 0 && strcmp(a1, a0) == 0 && strcmp(a2, a0) == 0,
              "right x3 and left x3 return to the same Auto (x) (%s, %s, %s)", a0, a1, a2);
        ui_settings_step(UI_OPT_OUTPUT, 1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Stereo") == 0, "right: Stereo");
        ui_settings_step(UI_OPT_OUTPUT, 1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Mono") == 0, "right: Mono");
        ui_settings_step(UI_OPT_OUTPUT, 1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), a0) == 0, "right: Auto (x) again");
        ui_settings_step(UI_OPT_OUTPUT, -1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Mono") == 0, "left: Mono");
        ui_settings_step(UI_OPT_OUTPUT, -1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Stereo") == 0, "left: Stereo");
        ui_settings_step(UI_OPT_OUTPUT, -1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), a0) == 0, "left: Auto (x) again");
        /* a Stereo override with the game's own Mono: the card saves Mono, the game plays Stereo */
        ui_settings_step(UI_OPT_OUTPUT, 1);
        CHECK(s_outputMode == 0 && ico_opt_output_game(soundOutputModeGet()) == 1,
              "Stereo override: the card saves the game's own Mono (live %d, saved %d)",
              s_outputMode, ico_opt_output_game(soundOutputModeGet()));
        /* a card load (mcard.c: set the card's value, then the hook) re-applies the override */
        s_outputMode = ico_opt_output_game(soundOutputModeGet());
        soundOutputModeSet(ico_opt_output_card(soundOutputModeGet()));
        CHECK(s_outputMode == 0 && ico_opt_output_game(soundOutputModeGet()) == 1,
              "card load: the override is back, the game's own is the card's (%d)", s_outputMode);
        ui_settings_step(UI_OPT_OUTPUT, -1);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), a0) == 0 && s_outputMode == 1,
              "Auto again after the load: the game's own Mono (%s)",
              ui_settings_value_text(UI_OPT_OUTPUT));
    }
    ui_settings_step(UI_OPT_OUTPUT, -1);
    CHECK(ico_opt_output_mode() == ICO_OUTPUT_MONO, "Left from Auto wraps to Mono");
    /* explicit: the card's mode does not win, the Options row's change is
       written back */
    s_outputMode = 0; /* the card's system file: Stereo */
    soundOutputModeSet(ico_opt_output_card(soundOutputModeGet()));
    CHECK(s_outputMode == 1, "mono wins over the card's stereo");
    s_outputMode = 0; /* the Options row: Stereo */
    ico_opt_output_toggled(0);
    CHECK(ico_opt_output_mode() == ICO_OUTPUT_STEREO &&
              strcmp(ico_config_get_string("audio.output", ""), "stereo") == 0,
          "the Options row's Stereo written back");
    path(p, sizeof(p), "settings_test.toml");
    {
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get(t, "audio.output") != NULL &&
                  strcmp(ico_toml_get(t, "audio.output"), "stereo") == 0,
              "and saved at once");
        ico_toml_free(t);
    }
    /* auto: the card's value is the game's */
    ui_settings_step(UI_OPT_OUTPUT, -1);
    CHECK(ico_opt_output_mode() == ICO_OUTPUT_AUTO, "auto");
    s_outputMode = 1;
    soundOutputModeSet(ico_opt_output_card(soundOutputModeGet()));
    CHECK(s_outputMode == 1, "auto: the card's mono kept");
    /* an explicit key is the game's from install on */
    useConfig("[audio]\noutput = \"mono\"\n");
    s_outputMode = 0;
    ui_settings_install();
    CHECK(s_outputMode == 1, "output = mono at install");

    /* the device: Default, then each device; a long name cut to fit */
    useConfig("version = 1\n");
    s_devCount = 2;
    s_devNames[0] = "Speakers (Realtek High Definition Audio)";
    s_devNames[1] = "A very long name for a USB audio interface with eight outputs and more";
    s_reopens = 0;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DEVICE), "Default") == 0, "device Default (%s)",
          ui_settings_value_text(UI_OPT_DEVICE));
    ui_settings_step(UI_OPT_DEVICE, 1);
    CHECK(s_reopens == 1 && strcmp(s_reopened, s_devNames[0]) == 0 &&
              strcmp(ico_config_get_string("audio.device", ""), s_devNames[0]) == 0,
          "device: the first, reopened");
    {
        const char *v = ui_settings_value_text(UI_OPT_DEVICE);
        CHECK(ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, v) <= 176.0f, "the name fits (%s)", v);
    }
    ui_settings_step(UI_OPT_DEVICE, 1);
    {
        const char *v = ui_settings_value_text(UI_OPT_DEVICE);
        size_t n = strlen(v);
        CHECK(n > 3 && strcmp(v + n - 3, "\xE2\x80\xA6") == 0 &&
                  strncmp(v, s_devNames[1], 10) == 0 &&
                  ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, v) <= 176.0f,
              "the long name cut with an ellipsis (%s)", v);
    }
    ui_settings_step(UI_OPT_DEVICE, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DEVICE), "Default") == 0 && s_reopened[0] == '\0' &&
              s_reopens == 3,
          "device wraps to Default");
    ui_settings_step(UI_OPT_DEVICE, -1);
    CHECK(strcmp(s_reopened, s_devNames[1]) == 0, "Left from Default: the last device");
    /* a device no longer there counts as Default */
    useConfig("[audio]\ndevice = \"Gone\"\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DEVICE), "Gone") == 0, "the name as set");
    ui_settings_step(UI_OPT_DEVICE, 1);
    CHECK(strcmp(s_reopened, s_devNames[0]) == 0, "unknown steps from Default");
    /* no devices (headless): Default only, nothing reopened */
    s_devCount = 0;
    useConfig("version = 1\n");
    s_reopens = 0;
    ui_settings_step(UI_OPT_DEVICE, 1);
    CHECK(s_reopens == 0 && strcmp(ui_settings_value_text(UI_OPT_DEVICE), "Default") == 0,
          "no devices: Default");
    /* other languages */
    s_outputMode = 0;
    ui_set_language(UI_LANG_DE);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DEVICE), "Standard") == 0, "Standard");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_OUTPUT), "Automatisch (Stereo)") == 0,
          "Automatisch (Stereo) (%s)", ui_settings_value_text(UI_OPT_OUTPUT));
    ui_set_language(UI_LANG_EN);

    /* the save */
    useConfig("version = 1\n");
    ui_settings_step(UI_OPT_MUSIC, -1);
    ui_settings_step(UI_OPT_OUTPUT, 1);
    CHECK(ui_settings_save() == 0, "save");
    {
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get_float(t, "audio.music", 0) > 0.89 &&
                  ico_toml_get_float(t, "audio.music", 0) < 0.91 &&
                  strcmp(ico_toml_get(t, "audio.output") ? ico_toml_get(t, "audio.output") : "",
                         "stereo") == 0 &&
                  ico_toml_get_float(t, "audio.effects", 0) == 1.0,
              "[audio] music, output, effects in the file");
        /* Voice volume not stepped: no voice key written */
        CHECK(t != NULL && ico_toml_get(t, "audio.voice") == NULL, "no voice key in the file");
        ico_toml_free(t);
    }
    /* stepped: written, and read back by a fresh menu at its value */
    ui_settings_step(UI_OPT_VOICE, -1);
    ui_settings_step(UI_OPT_VOICE, -1);
    CHECK(ui_settings_save() == 0, "save the voice row");
    {
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get_float(t, "audio.voice", 0) > 0.79 &&
                  ico_toml_get_float(t, "audio.voice", 0) < 0.81,
              "[audio] voice 0.8 in the file");
        ico_toml_free(t);
    }
    CHECK(strcmp(ui_settings_value_text(UI_OPT_VOICE), "80 %") == 0, "voice 80 %% (%s)",
          ui_settings_value_text(UI_OPT_VOICE));
    ico_audio_gain_reset();
    s_outputMode = 0;
}

static void testCapture(void)
{
    IcoBindings b;
    UiRemapCapture c;
    ico_bindings_defaults(&b);
    ui_remap_capture_start(&c, ICO_T_TRIANGLE);
    CHECK(ui_remap_capture_step(&c, &b) == UI_CAPTURE_WAITING, "waiting");
    ico_input_note_press(ICO_SRC_PAD, ICO_GP_SOUTH);
    CHECK(ui_remap_capture_step(&c, &b) == UI_CAPTURE_BOUND && !c.active, "bound");
    CHECK(b.gp[ICO_T_TRIANGLE][0] == ICO_GP_SOUTH && b.gp[ICO_T_CROSS][0] == ICO_GP_NORTH,
          "south moves from Cross to Triangle");
    CHECK(b.kb[ICO_T_TRIANGLE][0] == ICO_KEY_R, "the keyboard row is kept");
    CHECK(c.cooldown == UI_REMAP_COOLDOWN_TICKS, "cooldown");
    CHECK(ui_remap_capture_step(&c, &b) == UI_CAPTURE_IDLE, "idle afterwards");
    /* a press before the capture started is not taken */
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_Q);
    ui_remap_capture_start(&c, ICO_T_L1);
    for (int i = 0; i < UI_REMAP_TIMEOUT_TICKS - 1; i++) {
        CHECK(ui_remap_capture_step(&c, &b) == UI_CAPTURE_WAITING, "still waiting");
        if (!c.active) {
            break;
        }
    }
    CHECK(ui_remap_capture_step(&c, &b) == UI_CAPTURE_TIMEOUT, "times out");
    CHECK(b.kb[ICO_T_L1][0] == ICO_KEY_TAB, "the timeout leaves the binding");
    /* a mouse button */
    ui_remap_capture_start(&c, ICO_T_R2);
    ico_input_note_press(ICO_SRC_MOUSE, 4);
    CHECK(ui_remap_capture_step(&c, &b) == UI_CAPTURE_BOUND && b.mouse[ICO_T_R2][0] == 4 &&
              b.kb[ICO_T_R2][0] == ICO_KEY_X,
          "mouse x1 onto R2, the key kept");
    /* clear and the config text */
    ico_bindings_clear(&b, ICO_T_R2);
    char buf[64];
    CHECK(strcmp(ico_bindings_row_text(&b, ICO_SRC_KEY, ICO_T_R2, buf, sizeof(buf)), "none") == 0,
          "cleared: none");
    CHECK(strcmp(ico_bindings_row_text(&b, ICO_SRC_KEY, ICO_T_L1, buf, sizeof(buf)),
                 "Tab, Backquote") == 0,
          "two keys: %s", buf);
    IcoBindings c2;
    ico_bindings_defaults(&c2);
    CHECK(ico_bindings_set(&c2, "kb.l1", "Tab, Backquote") == 0 && c2.kb[ICO_T_L1][1] != 0,
          "the written text reads back");
}

static void testBootSkip(void)
{
    static const int scf[6] = {0, 1, 2, 3, 4, 5};
    static const int game[6] = {2, 2, 3, 6, 4, 5};
    for (int i = 0; i < 6; i++) {
        CHECK(ico_scf_to_game_language(scf[i]) == game[i], "scf %d -> %d", scf[i], game[i]);
    }
    for (int g = 2; g <= 6; g++) {
        CHECK(ico_scf_to_game_language(ico_game_to_scf_language(g)) == g, "round trip %d", g);
    }
    useConfig("[game]\nlanguage = \"de\"\n[video]\nvideo_mode = \"60hz\"\n");
    CHECK(ico_boot_language() == 4, "language de -> 4");
    CHECK(ico_boot_video_mode() == 0, "video_mode 60hz -> 0");
    useConfig("[game]\nlanguage = \"it\"\n[video]\nvideo_mode = \"pal50\"\n");
    CHECK(ico_boot_language() == 5 && ico_boot_video_mode() == 1, "it, pal50");
    /* the Japanese disc: no language word (NonLinearCameraMove stays 0) and
       60 Hz whatever the config says */
    CHECK(ico_region_select("jpn") == 0, "the Japanese region");
    CHECK(ico_boot_language() == 0 && ico_boot_video_mode() == 0, "jpn: language 0, 60 Hz");
    /* the height the window makes the renderer at before the boot is the
       height the boot's mode gives the game's first frame (gsb_Init: 512
       lines in mode 1, 448 in mode 0), on every disc and under every
       setting; with no disc named yet, the setting alone */
    {
        static const char *const modes[3] = {"[video]\nvideo_mode = \"pal50\"\n",
                                             "[video]\nvideo_mode = \"60hz\"\n", ""};
        int tall = 0;
        for (int m = 0; m < 3; m++) {
            useConfig(modes[m]);
            for (int r = 0; r < ICO_REGION_COUNT; r++) {
                CHECK(ico_region_select(ico_region_info[r]->slug) == 0, "region %d", r);
                const int h = ico_start_frame_height(ico_region_cur());
                CHECK(h == (ico_boot_video_mode() ? 512 : 448),
                      "%s, setting %d: the start's height %d, the boot's mode %d",
                      ico_region_info[r]->slug, m, h, ico_boot_video_mode());
                tall += h == 512;
            }
            CHECK(ico_start_frame_height(NULL) == (m == 0 ? 512 : 448),
                  "no disc named, setting %d: %d", m, ico_start_frame_height(NULL));
        }
        CHECK(tall == 1, "512 lines on the European disc at 50 Hz alone (%d cases)", tall);
        useConfig("[game]\nlanguage = \"it\"\n[video]\nvideo_mode = \"pal50\"\n");
    }
    CHECK(ico_region_select("pal") == 0, "the European region");
    CHECK(ico_boot_language() == 5, "pal again: it -> 5");
    useConfig("[game]\nlanguage = \"auto\"\n");
    setEnv("LC_ALL", "es_ES.UTF-8");
    /* the host's locale (SDL's preferred locales in the window build, the
       environment headless) */
    CHECK(ico_boot_language() == ico_scf_to_game_language(ico_sysconf_host_language()),
          "auto: the host's locale");
    CHECK(ico_scf_to_game_language(ico_scf_language_from_locale("es_ES.UTF-8")) == 6, "es_ES -> 6");
    CHECK(ico_boot_video_mode() == 0, "no video_mode: 60 Hz");
    setEnv("LC_ALL", "ja_JP.UTF-8");
    ico_sysconf_reset();
    CHECK(ico_scf_to_game_language(ico_scf_language_from_locale("ja_JP.UTF-8")) == 2,
          "a language the game lacks: English (2)");
    setEnv("LC_ALL", NULL);
    useConfig("[video]\nvideo_mode = \"pal\"\n");
    CHECK(ico_boot_video_mode() == 0, "an invalid value: ignored (60 Hz)");
    ico_sysconf_set_language(ICO_SCF_LANGUAGE_FRENCH);
    CHECK(sceScfGetLanguage() == ICO_SCF_LANGUAGE_FRENCH &&
              strcmp(ico_config_get_string("game.language", ""), "fr") == 0,
          "the setter");
}

static int rowShown(UiSettingsPage page, UiSettingsOpt opt);

/* the Video mode row changes only when Settings was opened from the
   title; from the pause menu Left and Right leave it. Pad names and the
   frame-rate words are translated. */
static void testVideoGate(void)
{
    for (int title = 0; title < 2; title++) {
        useConfig("version = 1\n");
        fakeTables();
        lt_ext_reset();
        ui_settings_reset();
        memset(pad, 0, sizeof(pad));
        pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
        NonLinearCameraMove = 2;
        init_layout_texture(2);
        settle(54, 4);
        if (title) {
            int s13 = ui_settings_entry_row(13);
            lt_switch_layout(13);
            CHECK(settle(13, 60), "the title");
            press(0x4000);
            CHECK(texLayout[13].curItem == s13, "on Settings");
            press(0x40);
        } else {
            pauseToMain();
        }
        int mainL = ui_settings_page_layout(UI_PAGE_MAIN);
        CHECK(settle(mainL, 60), "the menu (title %d)", title);
        press(0x40); /* Display */
        int dispL = ui_settings_page_layout(UI_PAGE_DISPLAY);
        CHECK(settle(dispL, 60), "Display");
        int labels[16], opts[16];
        int n = ui_settings_page_rows(UI_PAGE_DISPLAY, labels, opts, NULL, 16);
        int vm = 0, downs = 0;
        if (!title) {
            /* from the pause menu the row is not shown (it cannot
               step there, and the page has no room once Texture pack is
               in); its value still says why */
            CHECK(!rowShown(UI_PAGE_DISPLAY, UI_OPT_VIDEO_MODE), "pause: no Video mode row");
            systemStatus[0] = 1;
            CHECK(strstr(ui_settings_value_text(UI_OPT_VIDEO_MODE), "(title only)") != NULL,
                  "pause: the value reads \"%s\"", ui_settings_value_text(UI_OPT_VIDEO_MODE));
            continue;
        }
        while (vm < n && opts[vm] != UI_OPT_VIDEO_MODE) {
            downs += ui_settings_row_shown(labels[vm]); /* in view or scrolled out */
            vm++;
        }
        CHECK(downs == vm, "title %d: every row above Video mode is shown", title);
        for (int i = 0; i < downs; i++) {
            press(0x4000);
        }
        CHECK(lt_ext_layout(dispL)->curItem == labels[vm], "on Video mode (%d of %d)", vm, n);
        systemStatus[0] = 1;
        CHECK((strstr(ui_settings_value_text(UI_OPT_VIDEO_MODE), "(title only)") != NULL) == !title,
              "title %d: the value reads \"%s\"", title, ui_settings_value_text(UI_OPT_VIDEO_MODE));
        press(0x2000);
        CHECK(systemStatus[0] == (title ? 0 : 1), "title %d: Right on Video mode: %d", title,
              systemStatus[0]);
        systemStatus[0] = 1;
        press(0x8000);
        CHECK(systemStatus[0] == (title ? 0 : 1), "title %d: Left on Video mode: %d", title,
              systemStatus[0]);
        systemStatus[0] = 1;
    }
    static const UiLang kLangs[5] = {UI_LANG_EN, UI_LANG_FR, UI_LANG_DE, UI_LANG_IT, UI_LANG_ES};
    static const char *const kUncapped[5] = {"Uncapped", "Illimit\xC3\xA9", "Unbegrenzt",
                                             "Illimitato", "Sin l\xC3\xADmite"};
    for (int i = 0; i < 5; i++) {
        CHECK(strcmp(ui_str_in(kLangs[i], UI_STR_VAL_UNCAPPED), kUncapped[i]) == 0,
              "Uncapped in language %d", i);
        CHECK(strcmp(ui_str_in(kLangs[i], UI_STR_FPS_UNIT), "fps") == 0, "fps in language %d", i);
        CHECK(ui_str_in(kLangs[i], UI_STR_VIDEO_MODE_TITLE_ONLY)[0] != '\0', "note %d", i);
        for (int id = UI_STR_PAD_SOUTH; id <= UI_STR_PAD_RSTICK_DOWN; id++) {
            CHECK(ui_str_in(kLangs[i], (UiStrId)id)[0] != '\0', "pad name %d in language %d", id,
                  i);
        }
    }
    CHECK(strcmp(ui_str_in(UI_LANG_FR, UI_STR_PAD_DPAD_UP), "Croix haut") == 0 &&
              strcmp(ui_str_in(UI_LANG_DE, UI_STR_PAD_DPAD_UP), "Kreuz oben") == 0 &&
              strcmp(ui_str_in(UI_LANG_EN, UI_STR_PAD_L1), "L1") == 0,
          "pad names");
}

/* --------------------------------------------- Extras and the shared lists */

/* The shared list pages (ui_list.h) on a list of its own: 20 items, three
   headings (item 0, items 5 and 6 together, item 19) the cursor skips. */
static int s_fills;

static int tlCount(void *u)
{
    return *(int *)u;
}

static int tlHeading(void *u, int k)
{
    (void)u;
    return k == 0 || k == 5 || k == 6 || k == 19;
}

static void tlFill(void *u, int k, UiListSlot *out)
{
    static char text[8][16];
    (void)u;
    s_fills++;
    char *t = text[k % 8];
    snprintf(t, 16, "item %d", k);
    out->label = t;
    out->colAStr = UI_STR_ON;
}

/* one tick: the proc, then the layout's move (default_item_select) */
static int s_hdrDecorated;

static void tlDecorate(void *u, int cur)
{
    (void)u;
    s_hdrDecorated = cur;
}

static int s_moveSounds; /* default_item_select's cursor sounds */

/* the engine's order in exec_layout_texture: the layout's proc, then
   default_item_select unless the proc set lt_item_select_disable (reset at
   the end of the frame) */
static void listStep(UiList *l, LtProp *lay, int flags)
{
    ui_list_proc(l, lay, flags);
    int before = lay->curItem;
    if (!(flags & 0x50) && lt_item_select_disable == 0) {
        const LtProperty *e = lt_ext_prop(lay->curItem);
        if ((flags & 0x1000) && e->upItem >= 0) {
            lay->curItem = e->upItem;
        } else if ((flags & 0x4000) && e->downItem >= 0) {
            lay->curItem = e->downItem;
        }
    }
    if (lay->curItem != before) {
        s_moveSounds++;
    }
    lt_item_select_disable = 0;
    ui_list_refresh(l, lay->curItem);
}

/* ----------------------------------------------------------- the gallery
 * Settings > Extras > Music (gallery.h) over a fake engine: a few streams
 * in each group, the heading skip, Cross / Square / Left / Right and leaving.
 * The list from the PAL tables is gallery_test's. */

/* the port row of a page with that text right after a glyph row */
static int glyphBefore(UiSettingsPage page, const char *word)
{
    int t = rowWithText(page, word);
    return t > 0 && lt_ext_is_glyph_row(lt_ext_prop(t - 1)) ? t - 1 : -1;
}

static int fillRow(UiSettingsPage page)
{
    LtProp *l = lt_ext_layout(ui_settings_page_layout(page));
    int last = -1;
    /* the third rect of the page: the rim, the track, the fill */
    int n = 0;
    for (int j = l->first; j < l->last; j++) {
        LtProperty *p = lt_ext_prop(j);
        if (p->texFileNo >= 0x7000 && !lt_ext_is_glyph_row(p) && ++n == 3) {
            last = j;
        }
    }
    return last;
}

/* every glyph's source row and texel rectangle, as the PAL texProperty
   table holds them (the boot ELF's rows: 182/344/343/184 the face buttons on
   buttons.tm2, 349/346/348/347 L1 R1 L2 R2 on menu_PAL_02 at v 240, 301/302
   the arrows on menu_PAL_01), and the box each draws beside a 27-unit label */
static void testGlyphSources(void)
{
    static const struct {
        int glyph, row, u, v, w, h, boxW, boxH;
    } k[] = {
        {LT_GLYPH_CROSS, 182, 32, 30, 32, 30, 32, 30},
        {LT_GLYPH_CIRCLE, 344, 0, 30, 32, 30, 32, 30},
        {LT_GLYPH_SQUARE, 343, 32, 0, 32, 30, 32, 30},
        {LT_GLYPH_TRIANGLE, 184, 0, 0, 32, 30, 32, 30},
        {LT_GLYPH_L1, 349, 420, 240, 40, 15, 40, 30},
        {LT_GLYPH_R1, 346, 340, 240, 40, 15, 40, 30},
        {LT_GLYPH_L2, 348, 460, 240, 40, 15, 40, 30},
        {LT_GLYPH_R2, 347, 380, 240, 40, 15, 40, 30},
        {LT_GLYPH_LEFT, 301, 490, 130, 20, 20, 20, 40},
        {LT_GLYPH_RIGHT, 302, 490, 150, 20, 20, 20, 40},
    };

    CHECK(sizeof(k) / sizeof(k[0]) == LT_GLYPH_COUNT, "a source listed for every glyph");
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        int uvwh[4], bw = 0, bh = 0;
        int row = lt_ext_glyph_source(k[i].glyph, uvwh);
        lt_ext_glyph_box(k[i].glyph, UI_MENU_TEXT_SIZE, &bw, &bh);
        CHECK(row == k[i].row && uvwh[0] == k[i].u && uvwh[1] == k[i].v && uvwh[2] == k[i].w &&
                  uvwh[3] == k[i].h,
              "glyph %d: row %d (%d,%d %dx%d)", k[i].glyph, row, uvwh[0], uvwh[1], uvwh[2],
              uvwh[3]);
        CHECK(bw == k[i].boxW && bh == k[i].boxH, "glyph %d: box %dx%d", k[i].glyph, bw, bh);
    }
}

/* The title's Options rows: a text row in the menus'
   look with the sheets' own word (UI_STR_MT_OPTIONS, each language's),
   centred in a game row's box height as Continue and New Game are; no
   glyph row, no texture */
static void testTitleOptionsWord(void)
{
    const int mainL = enterMain(1);
    (void)mainL;
    for (int g = 12; g <= 13; g++) {
        const int row = ui_settings_entry_row(g);
        const LtProperty *e = lt_ext_prop(row);
        CHECK(row >= 0 && lt_ext_is_port_prop(e) && !lt_ext_is_glyph_row(e) &&
                  lt_ext_is_text_row(e),
              "title %d: Options is a text row (%d)", g, row);
        CHECK(e->centerX && e->dispH == texProperty[50].dispH && e->selectable,
              "title %d: a game row's height, centred (%d x %d)", g, e->dispW, e->dispH);
        CHECK(strcmp(lt_ext_row_text(row), ui_str_in(UI_LANG_EN, UI_STR_MT_OPTIONS)) == 0 &&
                  strcmp(lt_ext_row_text(row), "Options") == 0,
              "title %d: its label the sheets' Options (%s)", g, lt_ext_row_text(row));
    }
    /* the label follows the language: German's word */
    const int row = ui_settings_entry_row(13);
    ui_set_language(UI_LANG_DE);
    NonLinearCameraMove = 4; /* German */
    lt_switch_layout(13);
    settle(13, 60);
    CHECK(strcmp(lt_ext_row_text(row), "Optionen") == 0, "German: the label %s (Optionen)",
          lt_ext_row_text(row));
    NonLinearCameraMove = 2;
    ui_set_language(UI_LANG_EN);
    settle(13, 60);
    frame(0);
    /* every language's word: the main page's heading and the label */
    static const char *const kWord[5] = {"Options", "Options", "Optionen", "Opzioni", "Opción"};
    static const UiLang kLangs[5] = {UI_LANG_EN, UI_LANG_FR, UI_LANG_DE, UI_LANG_IT, UI_LANG_ES};
    for (int i = 0; i < 5; i++) {
        CHECK(strcmp(ui_str_in(kLangs[i], UI_STR_SETTINGS), kWord[i]) == 0 &&
                  strcmp(ui_str_in(kLangs[i], UI_STR_MT_OPTIONS), kWord[i]) == 0,
              "language %d: the menu is the game's word %s (%s)", i, kWord[i],
              ui_str_in(kLangs[i], UI_STR_SETTINGS));
    }
}

static void testGallery(void)
{
    gallery_set_engine(&kFakeEngine);
    int mainL = enterMain(1);
    lt_ext_layout(mainL)->curItem = mainLink(UI_PAGE_EXTRAS);
    press(0x40);
    int exL = ui_settings_page_layout(UI_PAGE_EXTRAS);
    CHECK(settle(exL, 60), "gallery: Extras");
    lt_ext_layout(exL)->curItem = ui_settings_row_of(UI_PAGE_EXTRAS, UI_OPT_EXTRAS_MUSIC);
    frame(0);
    press(0x40);
    int galL = ui_settings_page_layout(UI_PAGE_MUSIC);
    CHECK(settle(galL, 60), "gallery: the page");
    frame(0);
    int lab[16], opts[16];
    ui_settings_page_rows(UI_PAGE_MUSIC, lab, opts, NULL, 16);
    /* Soundtrack, battle, event/01, Scene sounds, event2/54, event2/55,
       Ambience, Voice: the assets' names, no column */
    CHECK(strcmp(lt_ext_row_text(lab[0]), "Soundtrack") == 0 &&
              strcmp(lt_ext_row_text(lab[1]), "battle") == 0 &&
              strcmp(lt_ext_row_text(lab[2]), "event/01") == 0 &&
              strcmp(lt_ext_row_text(lab[3]), "Scene sounds") == 0 &&
              strcmp(lt_ext_row_text(lab[4]), "event2/54") == 0,
          "gallery rows: \"%s\" \"%s\" \"%s\" \"%s\" \"%s\"", lt_ext_row_text(lab[0]),
          lt_ext_row_text(lab[1]), lt_ext_row_text(lab[2]), lt_ext_row_text(lab[3]),
          lt_ext_row_text(lab[4]));
    CHECK(strcmp(lt_ext_row_text(lab[1] + 1), "") == 0, "no column for a stream (\"%s\")",
          lt_ext_row_text(lab[1] + 1));
    CHECK(lt_ext_prop(lab[0])->dispX < lt_ext_prop(lab[1])->dispX, "headings stand out");
    /* the transport: each word after its glyph (a texture row: the fake
       tables hold the glyphs' rectangles), on one line */
    static const char *const kWords[] = {"Previous", "Play", "Stop", "Next", "Section", "Back"};
    int lastX = -1;
    for (unsigned w = 0; w < sizeof(kWords) / sizeof(kWords[0]); w++) {
        int g = glyphBefore(UI_PAGE_MUSIC, kWords[w]);
        int t = rowWithText(UI_PAGE_MUSIC, kWords[w]);
        CHECK(g >= 0, "the transport's \"%s\" after a glyph", kWords[w]);
        if (g < 0) {
            continue;
        }
        LtProperty *gp = lt_ext_prop(g), *tp = lt_ext_prop(t);
        CHECK(!lt_ext_is_text_row(gp) && lt_ext_glyph_tex_no(gp) > 0, "\"%s\": a texture glyph",
              kWords[w]);
        CHECK(gp->dispX + gp->dispW <= tp->dispX && gp->dispX > lastX,
              "\"%s\": glyph then word, left to right", kWords[w]);
        /* the glyph's middle on the word's capitals (6.5 field lines into
           its box), within a field line */
        float mid = (float)gp->dispY + (float)gp->dispH * 0.25f;
        CHECK(mid > (float)tp->dispY + 5.4f && mid < (float)tp->dispY + 7.6f,
              "\"%s\": glyph centred on the word (%.1f, box %d)", kWords[w], mid, tp->dispY);
        lastX = tp->dispX;
    }
    int fill = fillRow(UI_PAGE_MUSIC);
    CHECK(fill >= 0 && lt_ext_row_fill(fill) == 0.0f, "the bar empty while nothing plays");
    CHECK(rowWithText(UI_PAGE_MUSIC, "0:00") >= 0, "0:00 while nothing plays");
    LtProp *l = lt_ext_layout(galL);
    CHECK(l->curItem == lab[1], "the cursor skips the heading onto battle");
    press(0x40);
    CHECK(s_galPlays == 1 && s_galLastKey == 1, "Cross plays stream 1");
    frame(0);
    CHECK(rowWithText(UI_PAGE_MUSIC, "Soundtrack  \xC2\xB7  battle.int  \xC2\xB7  Playing") >= 0,
          "the status: group, file, Playing");
    CHECK(fill >= 0 && lt_ext_row_fill(fill) > 0.15f && lt_ext_row_fill(fill) < 0.17f,
          "the bar at 42.4 of 265.6 s (%.3f)", fill >= 0 ? lt_ext_row_fill(fill) : -1.0f);
    CHECK(rowWithText(UI_PAGE_MUSIC, "0:42") >= 0 && rowWithText(UI_PAGE_MUSIC, "4:25") >= 0,
          "the times 0:42 and 4:25");
    CHECK(glyphBefore(UI_PAGE_MUSIC, "Pause") >= 0, "Cross's word is Pause while it plays");
    press(0x40);
    CHECK(s_galPaused == 1 && s_galPlays == 1, "Cross again pauses it");
    frame(0);
    CHECK(rowWithText(UI_PAGE_MUSIC, "Soundtrack  \xC2\xB7  battle.int  \xC2\xB7  Paused") >= 0,
          "the status: Paused");
    CHECK(rowWithText(UI_PAGE_MUSIC, "0:42") >= 0, "the bar kept while paused");
    press(0x40);
    CHECK(s_galPaused == 0 && s_galPlays == 1, "Cross again resumes it");
    press(0x0008);
    CHECK(s_galPlays == 2 && s_galLastKey == 6 &&
              strcmp(lt_ext_row_text(l->curItem), "event/01") == 0,
          "R1: the next entry, under the cursor (%d)", s_galLastKey);
    press(0x0008);
    CHECK(s_galLastKey == 60 && strcmp(lt_ext_row_text(l->curItem), "event2/54") == 0,
          "R1 over the Scene sounds heading");
    press(0x0004);
    CHECK(s_galLastKey == 6, "L1: the previous entry");
    press(0x0004);
    press(0x80);
    CHECK(s_galStops == 1, "Square stops");
    frame(0);
    CHECK(fill >= 0 && lt_ext_row_fill(fill) == 0.0f, "the bar empty once stopped");
    press(0x4000);
    press(0x4000);
    CHECK(strcmp(lt_ext_row_text(l->curItem), "event2/54") == 0,
          "Down skips the Scene sounds heading");
    press(0x8000);
    CHECK(strcmp(lt_ext_row_text(l->curItem), "battle") == 0,
          "Left: back to the soundtrack's first entry");
    press(0x2000);
    CHECK(strcmp(lt_ext_row_text(l->curItem), "event2/54") == 0,
          "Right: the scene sounds' first entry (\"%s\")", lt_ext_row_text(l->curItem));
    press(0x2000);
    CHECK(strcmp(lt_ext_row_text(l->curItem), "event2/hint1_1") == 0,
          "Right: over the empty Ambience to the voices (\"%s\")", lt_ext_row_text(l->curItem));
    press(0x10);
    CHECK(settle(exL, 60) && s_galLeaves == 1, "Triangle leaves the gallery");
    gallery_set_engine(NULL);
}

static int tlPlain(void *u, int k)
{
    (void)u;
    (void)k;
    return 0;
}

/* a wrap through the engine's order (proc, then default_item_select) lands
   on the end row, with one cursor sound and no extra move */
static void testListWrap(int count)
{
    UiListDef def = {tlCount, tlFill, tlPlain, NULL, tlDecorate};
    UiListStyle st;
    UiList l;
    LtProp lay;
    memset(&st, 0, sizeof(st));
    st.y0 = 40;
    st.pitch = 18;
    st.label = (UiListCol){40, 400, 24.0f, UI_ALIGN_LEFT};
    st.colA = (UiListCol){440, 160, 21.0f, UI_ALIGN_RIGHT};
    st.statusY = 196;
    lt_ext_reset();
    ui_settings_reset();
    ui_list_build(&l, &def, &count, &st);
    memset(&lay, 0, sizeof(lay));
    ui_list_reset(&l);
    ui_list_refresh(&l, -1);
    int shown = ui_list_shown(&l);
    /* Up from the first item wraps to the last */
    lay.curItem = l.label[0];
    ui_list_refresh(&l, lay.curItem);
    int snd = s_sounds[0] + s_moveSounds;
    listStep(&l, &lay, 0x1000);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == count - 1 && l.offset == count - shown,
          "%d items: Up from the first wraps to the last (item %d, offset %d)", count,
          ui_list_item_of_row(&l, lay.curItem), l.offset);
    CHECK(s_sounds[0] + s_moveSounds == snd + 1, "%d items: one cursor sound on the Up wrap (%d)",
          count, s_sounds[0] + s_moveSounds - snd);
    listStep(&l, &lay, 0);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == count - 1, "%d items: the next frame stays",
          count);
    /* Down from the last item wraps to the first */
    snd = s_sounds[0] + s_moveSounds;
    listStep(&l, &lay, 0x4000);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 0 && l.offset == 0,
          "%d items: Down from the last wraps to the first (item %d, offset %d)", count,
          ui_list_item_of_row(&l, lay.curItem), l.offset);
    CHECK(s_sounds[0] + s_moveSounds == snd + 1, "%d items: one cursor sound on the Down wrap (%d)",
          count, s_sounds[0] + s_moveSounds - snd);
}

/* ---------------------------------------------- the game's settings */

/* whether opt's row shows on page by the page's rule (in the window or
   scrolled out of it) */
static int rowShown(UiSettingsPage page, UiSettingsOpt opt)
{
    const int row = ui_settings_row_of(page, opt);
    return row >= 0 && ui_settings_row_shown(row);
}

/* the rows the page shows by its rule (in the window or scrolled out) */
static int winShownCount(UiSettingsPage page)
{
    int labels[24], k = 0;
    const int n = ui_settings_page_rows(page, labels, NULL, NULL, 24);
    for (int i = 0; i < n; i++) {
        k += ui_settings_row_shown(labels[i]);
    }
    return k;
}

/* the game's Options screen's settings on the pages.  Brightness
 * (Display), Button configuration, Vibration and Hold type (Controls) show
 * from the pause menu only, Film effect and Players (Gameplay) only there
 * once the game is cleared; the hidden rows are stepped over and the pages
 * still fit.  Their values are the game's variables; Film effect goes
 * through la_host_film_effect (the stage animations); Button configuration
 * opens the game's layout 59, whose OK comes back to Controls on the row. */
static void testGameOptions(void)
{
    for (int title = 1; title >= 0; title--) {
        gFlagGameClear = 0;
        stage_no = title ? 1 : 11;
        int mainL = enterMain(title);
        openPage(mainL, 0, UI_PAGE_DISPLAY);
        CHECK(ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_BRIGHTNESS) < 0 &&
                  ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_FILTER) < 0 &&
                  ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_FULL_HEIGHT) < 0,
              "title %d: Brightness, Texture filtering and Full-height are not on Display", title);
        checkPageFits(UI_PAGE_DISPLAY, title ? "Display (title)" : "Display (pause)");
        press(0x10);
        CHECK(settle(mainL, 60), "Display: back");
        openPage(mainL, 1, UI_PAGE_PICTURE);
        CHECK(rowShown(UI_PAGE_PICTURE, UI_OPT_BRIGHTNESS) == !title, "title %d: Brightness %s",
              title, title ? "hidden" : "shown");
        CHECK(rowShown(UI_PAGE_PICTURE, UI_OPT_FILTER) &&
                  rowShown(UI_PAGE_PICTURE, UI_OPT_FULL_HEIGHT),
              "title %d: Texture filtering and Full-height are on Picture", title);
        {
            /* Anti-aliasing, Downsampling, Upscaling, Sharpness, Full-height
               and Texture filtering first, Full pixel before Brightness and
               the CRT rows */
            int fl[18], fo[18];
            const int fn = ui_settings_page_rows(UI_PAGE_PICTURE, fl, fo, NULL, 18);
            CHECK(fn > 9 && fo[0] == UI_OPT_ANTI_ALIAS && fo[1] == UI_OPT_DOWNSAMPLE &&
                      fo[2] == UI_OPT_UPSCALE && fo[3] == UI_OPT_UPSCALE_QUALITY &&
                      fo[4] == UI_OPT_UPSCALE_SHARPNESS && fo[5] == UI_OPT_FULL_HEIGHT &&
                      fo[6] == UI_OPT_FILTER && fo[7] == UI_OPT_FULL_PIXEL &&
                      fo[8] == UI_OPT_BRIGHTNESS && fo[9] == UI_OPT_CRT,
                  "title %d: Picture starts Anti-aliasing, Downsampling, Upscaling, Sharpness, "
                  "Full-height, Texture filtering, Full pixel, Brightness, CRT",
                  title);
        }
        CHECK(rowShown(UI_PAGE_PICTURE, UI_OPT_CRT) &&
                  rowShown(UI_PAGE_PICTURE, UI_OPT_CRT_STRENGTH) &&
                  !rowShown(UI_PAGE_DISPLAY, UI_OPT_CRT) &&
                  ui_settings_row_of(UI_PAGE_DISPLAY, UI_OPT_CRT_STRENGTH) < 0 &&
                  ui_settings_row_of(UI_PAGE_EFFECTS, UI_OPT_CRT) < 0,
              "title %d: the CRT rows are on Picture, not Display or Effects", title);
        checkPageFits(UI_PAGE_PICTURE, title ? "Picture (title)" : "Picture (pause)");
        press(0x10);
        CHECK(settle(mainL, 60), "Picture: back");
        openPage(mainL, 2, UI_PAGE_EFFECTS);
        checkPageFits(UI_PAGE_EFFECTS, title ? "Effects (title)" : "Effects (pause)");
        press(0x10);
        CHECK(settle(mainL, 60), "Effects: back");
        const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
        CHECK(rowShown(UI_PAGE_CONTROLS, UI_OPT_BUTTON_CONFIG) == !title &&
                  rowShown(UI_PAGE_CONTROLS, UI_OPT_VIBRATION) == !title &&
                  rowShown(UI_PAGE_CONTROLS, UI_OPT_HOLD_TYPE) &&
                  rowShown(UI_PAGE_CONTROLS, UI_OPT_ZOOM_TYPE) &&
                  rowShown(UI_PAGE_CONTROLS, UI_OPT_CAMERA_RESET) &&
                  rowShown(UI_PAGE_CONTROLS, UI_OPT_YORDA_LOOK) &&
                  rowShown(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES),
              "title %d: the game's controls %s; Button pictures, Hold type and Zoom type always "
              "shown",
              title, title ? "hidden" : "shown");
        checkPageFits(UI_PAGE_CONTROLS, title ? "Controls (title)" : "Controls (pause)");
        press(0x4000);
        CHECK(lt_ext_layout(ctlL)->curItem ==
                  ui_settings_row_of(UI_PAGE_CONTROLS,
                                     title ? UI_OPT_BUTTON_PICTURES : UI_OPT_BUTTON_CONFIG),
              "title %d: down from Remap", title);
        press(0x10);
        CHECK(settle(mainL, 60), "Controls: back");
        openPage(mainL, 5, UI_PAGE_GAMEPLAY);
        CHECK(!rowShown(UI_PAGE_GAMEPLAY, UI_OPT_FILM_EFFECT) &&
                  !rowShown(UI_PAGE_GAMEPLAY, UI_OPT_PLAYERS),
              "title %d, not cleared: no Film effect or Players", title);
        checkPageFits(UI_PAGE_GAMEPLAY, "Gameplay (not cleared)");
        press(0x10);
        CHECK(settle(mainL, 60), "Gameplay: back");
    }

    /* cleared, from the pause menu */
    gFlagGameClear = 1;
    stage_no = 11;
    int mainL = enterMain(0);
    const int gameL = openPage(mainL, 5, UI_PAGE_GAMEPLAY);
    const int film = ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_FILM_EFFECT);
    const int players = ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_PLAYERS);
    CHECK(rowShown(UI_PAGE_GAMEPLAY, UI_OPT_FILM_EFFECT) &&
              rowShown(UI_PAGE_GAMEPLAY, UI_OPT_PLAYERS),
          "cleared: Film effect and Players");
    checkPageFits(UI_PAGE_GAMEPLAY, "Gameplay (cleared)");
    for (int k = 0; k < 3; k++) {
        press(0x4000);
    }
    CHECK(lt_ext_layout(gameL)->curItem == film,
          "down three times from the stick fix (past the door fix and Second memory card): "
          "Film effect");
    optionScreenMode = 0;
    s_filmCalls = 0;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_FILM_EFFECT), "Off") == 0, "film effect Off (%s)",
          ui_settings_value_text(UI_OPT_FILM_EFFECT));
    press(0x2000);
    CHECK(s_filmCalls == 1 && s_filmLast == 1 && optionScreenMode == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_FILM_EFFECT), "1") == 0,
          "Right: film effect 1 through la_host_film_effect (%d calls, %d)", s_filmCalls,
          s_filmLast);
    press(0x8000);
    press(0x8000);
    CHECK(s_filmCalls == 3 && s_filmLast == 4 && optionScreenMode == 4,
          "Left twice: Off, then around to 4 (%d)", optionScreenMode);
    la_host_film_effect(0);
    press(0x4000);
    CHECK(lt_ext_layout(gameL)->curItem == players, "down: Players");
    girlControlMode = 0;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_PLAYERS), "1") == 0, "Players 1");
    press(0x2000);
    CHECK(girlControlMode == 1 && strcmp(ui_settings_value_text(UI_OPT_PLAYERS), "2") == 0,
          "Right: Players 2 (girlControlMode %d)", girlControlMode);
    const int pnote = noteStarting(UI_PAGE_GAMEPLAY, "2: a second");
    CHECK(pnote >= 0 && !lt_ext_prop(pnote)->masked, "the Players note on the cursor");
    press(0x8000);
    CHECK(girlControlMode == 0, "Left: Players 1");
    press(0x10);
    CHECK(settle(mainL, 60), "Gameplay: back");

    /* Controls: Vibration and Hold type, Button configuration to 59 and back */
    const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
    const int bc = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_CONFIG);
    CHECK(bc >= 0 && lt_ext_prop(bc)->right == 59, "Button configuration opens 59");
    press(0x4000);
    press(0x4000);
    CHECK(lt_ext_layout(ctlL)->curItem == ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_VIBRATION),
          "on Vibration");
    iosPadActRequestEnable = 1;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_VIBRATION), "On") == 0, "vibration On");
    press(0x2000);
    CHECK(iosPadActRequestEnable == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_VIBRATION), "Off") == 0,
          "Right: vibration off (%d)", iosPadActRequestEnable);
    press(0x8000);
    CHECK(iosPadActRequestEnable == 1, "Left: on again");
    press(0x4000);
    CHECK(lt_ext_layout(ctlL)->curItem ==
              ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES),
          "Down: Button pictures after Vibration");
    press(0x4000);
    ico_opt_set_hold_type(0);
    optionControlType = 0;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_HOLD_TYPE), "A (hold)") == 0, "hold type A (%s)",
          ui_settings_value_text(UI_OPT_HOLD_TYPE));
    press(0x2000);
    CHECK(ico_opt_hold_type() == 1 && optionControlType == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_HOLD_TYPE), "B (toggle)") == 0 &&
              strcmp(ico_config_get_string("gameplay.hold_type", ""), "toggle") == 0,
          "Right: hold type B, kept as [gameplay] hold_type (%d)", optionControlType);
    const int hnote = noteStarting(UI_PAGE_CONTROLS, "A: keep R1");
    CHECK(hnote >= 0 && !lt_ext_prop(hnote)->masked, "the Hold type note on the cursor");
    /* Right again: the disc's own (A on the European, Japanese, Korean and
       Asian discs, B on the 2001 discs: region.h hold_type_own), then A */
    press(0x2000);
    {
        const int own = ico_region_cur()->hold_type_own;
        CHECK(ico_opt_hold_choice() == ICO_HOLD_DISC && ico_opt_hold_type() == own &&
                  optionControlType == own &&
                  strcmp(ui_settings_value_text(UI_OPT_HOLD_TYPE),
                         own ? "Disc’s own (B)" : "Disc’s own (A)") == 0 &&
                  strcmp(ico_config_get_string("gameplay.hold_type", ""), "disc") == 0,
              "Right again: the disc's own (%d, %s)", optionControlType,
              ui_settings_value_text(UI_OPT_HOLD_TYPE));
    }
    press(0x2000);
    CHECK(ico_opt_hold_type() == 0 && optionControlType == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_HOLD_TYPE), "A (hold)") == 0 &&
              strcmp(ico_config_get_string("gameplay.hold_type", ""), "hold") == 0 &&
              ico_config_get_bool("gameplay.hold_type_chosen", 0) == 1,
          "Right a third time: A, kept as hold with hold_type_chosen");
    press(0x8000);
    CHECK(ico_opt_hold_choice() == ICO_HOLD_DISC, "Left: the disc's own again");
    press(0x2000);
    CHECK(ico_opt_hold_choice() == ICO_HOLD_HOLD, "Right: A again");
    press(0x1000);
    press(0x1000);
    press(0x1000);
    CHECK(lt_ext_layout(ctlL)->curItem == bc, "up three times: Button configuration");
    press(0x40);
    CHECK(settle(59, 60), "Cross: the game's button configuration (%d)", current_layout_id);
    /* la_key_config's OK returns what ui_settings_key_config_back gives */
    const int to = ui_settings_key_config_back();
    CHECK(to == ctlL && lt_ext_layout(ctlL)->defaultItem == bc,
          "its OK: Controls with the cursor on the row (%d)", to);
    lt_switch_layout(to);
    CHECK(settle(ctlL, 60) && lt_ext_layout(ctlL)->curItem == bc, "back on Button configuration");
    press(0x10);
    CHECK(settle(mainL, 60), "Controls: back");
    press(0x10);
    CHECK(settle(57, 60) && texLayout[57].curItem == 294, "the menu: back to Options");

    /* End Game, then the title's Settings > Controls: the cursor on Remap,
       not on the Button configuration row the OK above left as Controls'
       default (hidden from the title; its Cross would open 59) */
    stage_no = 1;
    lt_switch_layout(13);
    CHECK(settle(13, 60), "End Game: the title");
    texLayout[13].curItem = ui_settings_entry_row(13);
    press(0x40);
    CHECK(settle(mainL, 60), "the title's Settings");
    openPage(mainL, 4, UI_PAGE_CONTROLS);
    const int remap = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_LINK);
    CHECK(lt_ext_layout(ctlL)->curItem == remap, "title: Controls opens on Remap (%d, not %d)",
          lt_ext_layout(ctlL)->curItem, bc);
    press(0x40);
    CHECK(settle(ui_settings_page_layout(UI_PAGE_REMAP), 60) && current_layout_id != 59,
          "title: Cross opens Remap, not 59 (%d)", current_layout_id);
    press(0x10);
    CHECK(settle(ctlL, 60), "Remap: back");
    /* a hidden row the cursor lands on anyway (a default set behind the
       entry's back) moves to the first shown row; its links skip the
       hidden rows */
    press(0x10);
    CHECK(settle(mainL, 60), "Controls: back");
    lt_ext_layout(ctlL)->defaultItem = bc;
    openPage(mainL, 4, UI_PAGE_CONTROLS);
    frame(0);
    CHECK(lt_ext_layout(ctlL)->curItem == remap && lt_ext_layout(ctlL)->defaultItem == remap,
          "title: off the hidden row (%d)", lt_ext_layout(ctlL)->curItem);
    CHECK(lt_ext_prop(bc)->upItem == remap &&
              lt_ext_prop(bc)->downItem ==
                  ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES),
          "title: the hidden row's links lead to shown rows (%d, %d)", lt_ext_prop(bc)->upItem,
          lt_ext_prop(bc)->downItem);
    for (int i = 0; i < 12; i++) {
        press(0x4000);
        CHECK(rowShown(UI_PAGE_CONTROLS, UI_OPT_LINK) &&
                  !lt_ext_prop(lt_ext_layout(ctlL)->curItem)->defaultMask,
              "title: Down %d on a shown row (%d)", i, lt_ext_layout(ctlL)->curItem);
    }
    press(0x10);
    CHECK(settle(mainL, 60), "Controls: back");
    stage_no = 11;
    lt_switch_layout(57);
    CHECK(settle(57, 40), "the pause menu again");

    /* Brightness: 0..14 a step at a time, no wrap (la_adjust_screen) */
    systemStatus[11] = 7;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_BRIGHTNESS), "7 (Default)") == 0,
          "brightness 7, the default (%s)", ui_settings_value_text(UI_OPT_BRIGHTNESS));
    ui_settings_step(UI_OPT_BRIGHTNESS, 1);
    CHECK(systemStatus[11] == 8 && strcmp(ui_settings_value_text(UI_OPT_BRIGHTNESS), "8") == 0,
          "brightness 8 (%s)", ui_settings_value_text(UI_OPT_BRIGHTNESS));
    for (int i = 0; i < 10; i++) {
        ui_settings_step(UI_OPT_BRIGHTNESS, 1);
    }
    CHECK(systemStatus[11] == 14, "brightness stops at 14 (%d)", systemStatus[11]);
    for (int i = 0; i < 20; i++) {
        ui_settings_step(UI_OPT_BRIGHTNESS, -1);
    }
    CHECK(systemStatus[11] == 0 && strcmp(ui_settings_value_text(UI_OPT_BRIGHTNESS), "0") == 0,
          "brightness stops at 0 (%d)", systemStatus[11]);
    /* Square on the row: the default again (the adjust screen's Default) */
    {
        const int mainB = enterMain(0);
        const int dispL = openPage(mainB, 1, UI_PAGE_PICTURE);
        lt_ext_layout(dispL)->curItem = ui_settings_row_of(UI_PAGE_PICTURE, UI_OPT_BRIGHTNESS);
        frame(0);
        press(0x0080);
        CHECK(systemStatus[11] == 7 && settle(dispL, 4), "Square: brightness 7 again (%d)",
              systemStatus[11]);
        systemStatus[11] = 3;
        lt_ext_layout(dispL)->curItem = ui_settings_row_of(UI_PAGE_PICTURE, UI_OPT_CRT);
        press(0x0080);
        CHECK(systemStatus[11] == 3, "Square on another row: no reset (%d)", systemStatus[11]);
        press(0x10);
        CHECK(settle(mainB, 60), "Picture: back");
    }
    systemStatus[11] = 0;

    /* the game's variables, never the port config */
    CHECK(ico_config_get_int("video.brightness", 50) == 50 &&
              ico_config_get_string("input.vibration", NULL) == NULL,
          "no port keys for the game's settings (video.brightness is the Picture page's, 50)");
    /* the strings in every language */
    static const UiLang kLangs[5] = {UI_LANG_EN, UI_LANG_FR, UI_LANG_DE, UI_LANG_IT, UI_LANG_ES};
    static const int kIds[] = {
        UI_STR_OPT_BRIGHTNESS,    UI_STR_OPT_VIBRATION,      UI_STR_OPT_HOLD_TYPE,
        UI_STR_OPT_BUTTON_CONFIG, UI_STR_OPT_FILM_EFFECT,    UI_STR_OPT_PLAYERS,
        UI_STR_VAL_HOLD_A,        UI_STR_VAL_HOLD_B,         UI_STR_HOLD_TYPE_NOTE,
        UI_STR_PLAYERS_NOTE,      UI_STR_BUTTON_CONFIG_NOTE, UI_STR_VAL_HOLD_DISC_A,
        UI_STR_VAL_HOLD_DISC_B};
    for (int i = 0; i < 5; i++) {
        for (unsigned k = 0; k < sizeof(kIds) / sizeof(kIds[0]); k++) {
            CHECK(ui_str_in(kLangs[i], (UiStrId)kIds[k])[0] != '\0', "string %d in language %d",
                  kIds[k], i);
        }
    }
    gFlagGameClear = 0;
    stage_no = 0;
}

static void testList(void)
{
    testListWrap(20);
    testListWrap(5);

    int count = 20;
    UiListDef def = {tlCount, tlFill, tlHeading, NULL, tlDecorate};
    UiListStyle st;
    UiList l;
    LtProp lay;
    memset(&st, 0, sizeof(st));
    st.y0 = 40;
    st.pitch = 18;
    st.label = (UiListCol){40, 400, 24.0f, UI_ALIGN_LEFT};
    st.colA = (UiListCol){440, 160, 21.0f, UI_ALIGN_RIGHT};
    st.statusY = 196;
    lt_ext_reset();
    ui_settings_reset();
    ui_list_build(&l, &def, &count, &st);
    CHECK(lt_ext_prop_count() == UI_LIST_SLOTS * 2 + 1 && l.colB[0] == -1,
          "the list adds two rows a slot and the status line (%d)", lt_ext_prop_count());
    memset(&lay, 0, sizeof(lay));

    /* refresh counts: every slot filled from its item, empty past the end */
    s_fills = 0;
    ui_list_refresh(&l, -1);
    CHECK(s_fills == UI_LIST_SLOTS && strcmp(lt_ext_row_text(l.label[0]), "item 0") == 0 &&
              strcmp(lt_ext_row_text(l.label[7]), "item 7") == 0 &&
              strcmp(lt_ext_row_text(l.colA[2]), "On") == 0 && s_hdrDecorated == -1,
          "refresh fills %d slots (%d)", UI_LIST_SLOTS, s_fills);
    count = 5;
    s_fills = 0;
    ui_list_refresh(&l, l.label[3]);
    CHECK(s_fills == 5 && ui_list_shown(&l) == 5 &&
              strcmp(lt_ext_row_text(l.label[4]), "item 4") == 0 &&
              lt_ext_row_text(l.label[5])[0] == '\0' && lt_ext_row_text(l.colA[7])[0] == '\0' &&
              s_hdrDecorated == 3 && ui_list_item_at(&l, 6) == -1,
          "5 items: 5 fills, the rest empty (%d)", s_fills);
    count = 0;
    s_fills = 0;
    ui_list_refresh(&l, -1);
    CHECK(s_fills == 0 && ui_list_shown(&l) == 0 && lt_ext_row_text(l.label[0])[0] == '\0',
          "no items: no fills");
    count = 20;

    /* the cursor starts on item 1 (item 0 is a heading); Down to item 4 */
    ui_list_reset(&l);
    ui_list_refresh(&l, -1);
    lay.curItem = l.label[1];
    for (int i = 0; i < 3; i++) {
        listStep(&l, &lay, 0x4000);
    }
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 4, "item 4 (%d)",
          ui_list_item_of_row(&l, lay.curItem));
    /* Down onto the headings 5 and 6: the next tick goes on to 7 */
    listStep(&l, &lay, 0x4000);
    listStep(&l, &lay, 0);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 7 && l.offset == 0,
          "Down skips the headings 5 and 6 (%d)", ui_list_item_of_row(&l, lay.curItem));
    /* Up from there: 6 and 5 are headings, back to 4 */
    listStep(&l, &lay, 0x1000);
    listStep(&l, &lay, 0);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 4, "Up skips them (%d)",
          ui_list_item_of_row(&l, lay.curItem));
    /* the last slot scrolls the window */
    lay.curItem = l.label[7];
    listStep(&l, &lay, 0);
    int beforeScroll = l.offset;
    listStep(&l, &lay, 0x4000);
    CHECK(l.offset == beforeScroll + 1 && ui_list_item_of_row(&l, lay.curItem) == 8,
          "Down at the last slot scrolls by one (offset %d, item %d)", l.offset,
          ui_list_item_of_row(&l, lay.curItem));
    CHECK(strcmp(lt_ext_row_text(l.label[0]), "item 1") == 0, "the window shows item 1 first");
    /* the end: 18, then the heading 19, wrapping to 1 (0 is a heading) */
    lay.curItem = l.label[6];
    l.offset = 12; /* items 12..19 */
    ui_list_refresh(&l, lay.curItem);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 18, "item 18");
    listStep(&l, &lay, 0x4000);
    listStep(&l, &lay, 0);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 1 && l.offset == 0,
          "Down past the last heading wraps to item 1 (item %d, offset %d)",
          ui_list_item_of_row(&l, lay.curItem), l.offset);
    /* Up from item 1: the heading 0, then the wrap to 18 under the heading 19 */
    listStep(&l, &lay, 0x1000);
    listStep(&l, &lay, 0);
    CHECK(ui_list_item_of_row(&l, lay.curItem) == 18 && l.offset == 12,
          "Up past the first heading wraps to item 18 (item %d, offset %d)",
          ui_list_item_of_row(&l, lay.curItem), l.offset);
    CHECK(strcmp(lt_ext_row_text(l.label[7]), "item 19") == 0,
          "the last window ends on the heading");
    /* Cross and Triangle do not move or scroll the list */
    int off = l.offset, cur = lay.curItem;
    listStep(&l, &lay, 0x40 | 0x4000);
    CHECK(l.offset == off && lay.curItem == cur, "Cross does not scroll");
}

/* Display > Texture pack ("None installed" without a pack, the
   step then doing nothing; On/Off with one), its note, Dump textures on
   the main page in developer mode only, and the [video] keys' round trip
   through the config. */
/* the texture pack note sits on the Picture page, whose notes must stay one
   line to keep clear of Back: checked in the European disc's five
   languages (the game's language picks the port's) */
static void testTexturePackNoteLines(void)
{
    int mainL = enterMain(1);
    int tn;
    s_packCount = 883;
    ui_settings_set_texture_pack_count(fakePackCount);
    openPage(mainL, 1, UI_PAGE_PICTURE);
    tn = rowWithPrefix(UI_PAGE_PICTURE, "PCSX2 packs:");
    CHECK(tn >= 0, "the texture pack note on the Picture page");
    for (int lang = 0; lang < UI_LANG_PAL_COUNT && tn >= 0; lang++) {
        const char *want = ui_str_in((UiLang)lang, UI_STR_TEXTURE_PACK_NOTE);
        NonLinearCameraMove = 2 + lang; /* the game's language: 2 EN .. 6 ES */
        frame(0);
        CHECK(strncmp(lt_ext_row_text(tn), want, 8) == 0, "lang %d: the note is %s (%s)", lang,
              want, lt_ext_row_text(tn));
        CHECK(strchr(lt_ext_row_text(tn), '\n') == NULL, "lang %d: the note is one line: %s", lang,
              lt_ext_row_text(tn));
    }
    NonLinearCameraMove = 2;
    ui_set_language(UI_LANG_EN);
    ui_settings_set_texture_pack_count(NULL);
}

static void testTexturePack(void)
{
    IcoVideoOptions o;

    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    CHECK(strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "None installed") == 0,
          "no hook: None installed (%s)", ui_settings_value_text(UI_OPT_TEXTURE_PACK));
    ui_settings_set_texture_pack_count(fakePackCount);
    s_packCount = 0;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "None installed") == 0,
          "none found: None installed");
    ui_settings_step(UI_OPT_TEXTURE_PACK, 1);
    ico_video_get(&o);
    CHECK(o.texturePack == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "None installed") == 0,
          "none installed: the step does nothing");
    s_packCount = 883;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "On") == 0, "a pack: On");
    ui_settings_step(UI_OPT_TEXTURE_PACK, 1);
    ico_video_get(&o);
    CHECK(o.texturePack == 0 && strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "Off") == 0,
          "Right: Off");
    ui_settings_step(UI_OPT_TEXTURE_PACK, -1);
    ico_video_get(&o);
    CHECK(o.texturePack == 1 && strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "On") == 0,
          "Left: On");
    {
        /* the Picture page's notes are one line, clear of Back (as the CRT
           note); the Developer page's dump note at most two */
        int tn = rowWithPrefix(UI_PAGE_PICTURE, "PCSX2 packs:");
        int dn = rowWithPrefix(UI_PAGE_DEVELOPER, "For pack makers:");
        const char *nl;
        CHECK(tn >= 0, "the Picture note");
        CHECK(tn >= 0 && strchr(lt_ext_row_text(tn), '\n') == NULL,
              "the Picture note is one line: %s", tn >= 0 ? lt_ext_row_text(tn) : "");
        CHECK(dn >= 0, "the dump row's note");
        nl = dn >= 0 ? strchr(lt_ext_row_text(dn), '\n') : NULL;
        CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL, "the dump note is at most two lines");
    }
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DUMP_TEXTURES), "Off") == 0, "dump: Off");
    ui_settings_step(UI_OPT_DUMP_TEXTURES, 1);
    ico_video_get(&o);
    CHECK(o.dumpTextures == 1 && strcmp(ui_settings_value_text(UI_OPT_DUMP_TEXTURES), "On") == 0,
          "dump: On");

    /* the round trip: both keys saved, the config-only ones absent at
       their defaults */
    char p[1100];
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t && ico_toml_get_bool(t, "video.texture_pack", 0) == 1 &&
              ico_toml_get_bool(t, "video.dump_textures", 0) == 1 &&
              !ico_toml_has(t, "video.texture_pack_budget_mb") &&
              !ico_toml_has(t, "video.texture_pack_precache"),
          "saved: texture_pack, dump_textures; no budget or precache key");
    ico_toml_free(t);
    useConfig("version = 1\n[video]\ntexture_pack = false\ndump_textures = false\n"
              "texture_pack_budget_mb = 512\ntexture_pack_precache = false\n");
    ico_video_get(&o);
    CHECK(!o.texturePack && !o.dumpTextures && o.texturePackBudgetMb == 512 &&
              !o.texturePackPrecache,
          "read back: off, off, 512 MB, no precache");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_TEXTURE_PACK), "Off") == 0, "the row: Off");
    o.texturePackBudgetMb = 4096;
    ico_video_set(&o);
    CHECK(ico_video_save() == 0, "save the budget");
    t = ico_toml_load(p);
    CHECK(t && ico_toml_get_bool(t, "video.texture_pack", 1) == 0 &&
              ico_toml_get_int(t, "video.texture_pack_budget_mb", 0) == 4096 &&
              ico_toml_get_bool(t, "video.texture_pack_precache", 1) == 0,
          "saved: off, 4096 MB, no precache");
    ico_toml_free(t);
    useConfig("version = 1\n[video]\ntexture_pack_budget_mb = 5\n");
    ico_video_get(&o);
    CHECK(o.texturePack && o.texturePackPrecache && o.texturePackBudgetMb == ICO_TEXPACK_BUDGET_MIN,
          "defaults on, a budget under the minimum clamped (%d)", o.texturePackBudgetMb);
    CHECK(o.texturePackCacheMb == 0, "the RAM cache's limit automatic by default (%d)",
          o.texturePackCacheMb);
    /* the RAM cache's limit, its own key: 0 or 128..65536, saved when set */
    useConfig("version = 1\n[video]\ntexture_pack_cache_mb = 5\n");
    ico_video_get(&o);
    CHECK(o.texturePackCacheMb == ICO_TEXPACK_CACHE_MIN && o.texturePackBudgetMb == 2048,
          "a cache limit under the minimum clamped (%d), the budget its own (%d)",
          o.texturePackCacheMb, o.texturePackBudgetMb);
    useConfig("version = 1\n[video]\ntexture_pack_cache_mb = 3000\n");
    ico_video_get(&o);
    CHECK(o.texturePackCacheMb == 3000, "cache limit 3000 MB read (%d)", o.texturePackCacheMb);
    o.texturePackCacheMb = 6000;
    ico_video_set(&o);
    CHECK(ico_video_save() == 0, "save the cache limit");
    t = ico_toml_load(p);
    CHECK(t && ico_toml_get_int(t, "video.texture_pack_cache_mb", 0) == 6000 &&
              !ico_toml_has(t, "video.texture_pack_budget_mb"),
          "saved: 6000 MB of cache, no budget key");
    ico_toml_free(t);

    /* Developer mode off switches Dump textures off with it: its row hides,
       and the dumps must not go on being written with no row to stop them */
    useConfig("version = 1\n[video]\ndump_textures = true\n");
    ico_opt_set_developer_mode(1);
    ico_video_get(&o);
    CHECK(o.dumpTextures == 1, "dump on from the file");
    ui_settings_step(UI_OPT_DEVELOPER, 1);
    ico_video_get(&o);
    CHECK(!ico_opt_developer_mode() && o.dumpTextures == 0, "Developer off: the dump off too");
    ui_settings_step(UI_OPT_DEVELOPER, 1);
    ico_video_get(&o);
    CHECK(ico_opt_developer_mode() && o.dumpTextures == 0,
          "Developer on again: the dump stays off until chosen");
    ico_opt_set_developer_mode(0);

    /* Dump textures is shown in developer mode only */
    int mainL = enterMain(1);
    CHECK(!rowShown(UI_PAGE_DEVELOPER, UI_OPT_DUMP_TEXTURES), "dump row hidden");
    ico_opt_set_developer_mode(1);
    for (int k = 0; k < 4; k++) {
        frame(0); /* the page refreshes */
    }
    CHECK(rowShown(UI_PAGE_DEVELOPER, UI_OPT_DUMP_TEXTURES), "dump row shown in developer mode");
    {
        int labels[20];
        const int n = ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 20);
        const LtProperty *back = lt_ext_prop(labels[n - 1]);
        CHECK(back->dispY == winBackY(12), "twelve rows: Back in the window's last slot (%d)",
              back->dispY);
        CHECK(back->dispY + back->dispH <= 226, "Back's box ends at %d", back->dispY + back->dispH);
        checkPageFits(UI_PAGE_MAIN, "Main (title, developer mode)");
        /* the Developer page: its five rows and Back (no Debug menu on
           the June 2001 demo) */
        openPage(mainL, -1, UI_PAGE_DEVELOPER);
        CHECK(winShownCount(UI_PAGE_DEVELOPER) == (ICO_JUN26 ? 5 : 6),
              "Developer: Developer mode, the two dumps, the Debug menu, Free movement, Back (%d)",
              winShownCount(UI_PAGE_DEVELOPER));
        CHECK(rowShown(UI_PAGE_DEVELOPER, UI_OPT_FREE_MOVEMENT),
              "Developer: the Free movement row in developer mode, on every disc");
        CHECK(rowShown(UI_PAGE_DEVELOPER, UI_OPT_VAR_DEBUG_MENU) == !ICO_JUN26,
              "Developer: the Debug menu row in developer mode");
        checkPageFits(UI_PAGE_DEVELOPER, "Developer (title, developer mode)");
        press(0x10);
        CHECK(settle(mainL, 60), "Developer: back");
    }
    ico_opt_set_developer_mode(0);
    for (int k = 0; k < 4; k++) {
        frame(0); /* the page refreshes */
    }
    CHECK(!rowShown(UI_PAGE_DEVELOPER, UI_OPT_DUMP_TEXTURES) &&
              !rowShown(UI_PAGE_DEVELOPER, UI_OPT_FREE_MOVEMENT),
          "hidden again");
    openPage(mainL, -1, UI_PAGE_DEVELOPER);
    CHECK(winShownCount(UI_PAGE_DEVELOPER) == 2 &&
              !rowShown(UI_PAGE_DEVELOPER, UI_OPT_VAR_DEBUG_MENU),
          "developer mode off: Developer mode and Back");
    checkPageFits(UI_PAGE_DEVELOPER, "Developer (title)");
    press(0x10);
    CHECK(settle(mainL, 60), "Developer: back");
    /* the Picture page with the row, from the title */
    openPage(mainL, -1, UI_PAGE_PICTURE);
    CHECK(rowShown(UI_PAGE_PICTURE, UI_OPT_TEXTURE_PACK), "the Texture pack row");
    checkPageFits(UI_PAGE_PICTURE, "Picture with Texture pack (title)");
    ui_settings_set_texture_pack_count(NULL);
    useConfig("version = 1\n");
}

/* Picture > Model pack (title only; "None installed" without the
   hook or with a count of 0, the step then doing nothing; On/Off with
   one), its note, Dump models on the Developer page in developer mode only
   (switched off with it), and the [video] keys' round trip. */
static void testModelPack(void)
{
    IcoVideoOptions o;

    useConfig("version = 1\n");
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ui_set_language(UI_LANG_EN);
    ui_settings_install();
    ui_settings_set_model_pack_count(NULL);
    ico_opt_set_developer_mode(0);
    ico_video_get(&o);
    CHECK(o.modelPack == 1 && o.dumpModels == 0, "defaults: model pack on, dump off");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MODEL_PACK), "None installed") == 0,
          "no hook: None installed (%s)", ui_settings_value_text(UI_OPT_MODEL_PACK));
    ui_settings_set_model_pack_count(fakePackCount);
    s_packCount = 0;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MODEL_PACK), "None installed") == 0,
          "a count of 0: None installed");
    ui_settings_step(UI_OPT_MODEL_PACK, 1);
    ico_video_get(&o);
    CHECK(o.modelPack == 1, "none installed: the step does nothing");
    s_packCount = 12;
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MODEL_PACK), "On") == 0, "a pack: On");
    ui_settings_step(UI_OPT_MODEL_PACK, 1);
    ico_video_get(&o);
    CHECK(o.modelPack == 0 && strcmp(ui_settings_value_text(UI_OPT_MODEL_PACK), "Off") == 0,
          "Right: Off");
    ui_settings_step(UI_OPT_MODEL_PACK, -1);
    ico_video_get(&o);
    CHECK(o.modelPack == 1 && strcmp(ui_settings_value_text(UI_OPT_MODEL_PACK), "On") == 0,
          "Left: On");
    CHECK(o.texturePack == 1, "the texture pack row untouched");

    /* shown from the title only; both entries fit */
    int mainL = enterMain(1);
    openPage(mainL, -1, UI_PAGE_PICTURE);
    CHECK(rowShown(UI_PAGE_PICTURE, UI_OPT_MODEL_PACK), "title: the Model pack row");
    checkPageFits(UI_PAGE_PICTURE, "Picture with Model pack (title)");
    {
        int tn = rowWithPrefix(UI_PAGE_PICTURE, "Model packs:");
        CHECK(tn >= 0 && strchr(lt_ext_row_text(tn), '\n') == NULL,
              "the Model pack note: one line");
    }
    mainL = enterMain(0);
    openPage(mainL, -1, UI_PAGE_PICTURE);
    CHECK(!rowShown(UI_PAGE_PICTURE, UI_OPT_MODEL_PACK), "pause menu: the Model pack row hidden");
    checkPageFits(UI_PAGE_PICTURE, "Picture (pause)");

    /* Dump models: developer mode only, switched off with it */
    mainL = enterMain(1);
    CHECK(!rowShown(UI_PAGE_DEVELOPER, UI_OPT_DUMP_MODELS), "dump models row hidden");
    ui_settings_step(UI_OPT_DEVELOPER, 1);
    CHECK(ico_opt_developer_mode(), "Developer on");
    for (int k = 0; k < 4; k++) {
        frame(0); /* the page refreshes */
    }
    CHECK(rowShown(UI_PAGE_DEVELOPER, UI_OPT_DUMP_MODELS),
          "dump models row shown in developer mode");
    checkPageFits(UI_PAGE_MAIN, "Main (title, developer mode, Dump models)");
    openPage(mainL, -1, UI_PAGE_DEVELOPER);
    checkPageFits(UI_PAGE_DEVELOPER, "Developer (title, developer mode, Dump models)");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_DUMP_MODELS), "Off") == 0, "dump models: Off");
    ui_settings_step(UI_OPT_DUMP_MODELS, 1);
    ico_video_get(&o);
    CHECK(o.dumpModels == 1 && strcmp(ui_settings_value_text(UI_OPT_DUMP_MODELS), "On") == 0,
          "dump models: On");
    {
        int dn = rowWithPrefix(UI_PAGE_DEVELOPER, "For pack makers: saves each model");
        const char *nl = dn >= 0 ? strchr(lt_ext_row_text(dn), '\n') : NULL;
        CHECK(dn >= 0, "the dump models note");
        CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL,
              "the dump models note: at most two lines");
    }
    char p[1100];
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t && ico_toml_get_bool(t, "video.model_pack", 0) == 1 &&
              ico_toml_get_bool(t, "video.dump_models", 0) == 1,
          "saved: model_pack, dump_models");
    ico_toml_free(t);
    ui_settings_step(UI_OPT_DEVELOPER, 1);
    ico_video_get(&o);
    CHECK(!ico_opt_developer_mode() && o.dumpModels == 0, "Developer off: dump models off too");
    useConfig("version = 1\n[video]\nmodel_pack = false\n");
    ico_video_get(&o);
    CHECK(!o.modelPack, "model_pack = false read back");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_MODEL_PACK), "Off") == 0, "the row: Off");
    ui_settings_set_model_pack_count(NULL);
    useConfig("version = 1\n");
}

/* Options > Effects > Glow between frames: Original by default, a step makes
   it Smooth and ui_settings_save writes [video] effect_glow_mode; greyed (no
   step) with Glow off and at Frame rate Original; the Enhanced preset sets
   Smooth and Original sets Original, and the rows read back as Enhanced; a
   file without the key under the Enhanced rows reads Smooth */
static void testGlowSmooth(void)
{
    IcoVideoOptions o;
    char p[1100];
    IcoToml *t;
    const char *got;

    useConfig("version = 1\n[video]\nframerate = \"uncapped\"\n");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECT_GLOW_SMOOTH), "Original") == 0,
          "glow between frames: Original by default");
    CHECK(ico_video_effect_glow_smooth() == 0, "glow between frames: the getter 0");
    ui_settings_step(UI_OPT_EFFECT_GLOW_SMOOTH, 1);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECT_GLOW_SMOOTH), "Smooth") == 0,
          "glow between frames: a step makes it Smooth");
    CHECK(ico_video_effect_glow_smooth() == 1, "glow between frames: the getter 1");
    CHECK(ui_settings_save() == 0, "glow between frames: save");
    path(p, sizeof(p), "settings_test.toml");
    t = ico_toml_load(p);
    got = t ? ico_toml_get(t, "video.effect_glow_mode") : NULL;
    CHECK(got != NULL && strcmp(got, "smooth") == 0, "glow between frames: the file says smooth");
    ico_toml_free(t);
    ico_video_get(&o);
    CHECK(ico_video_preset(&o) == ICO_VIDEO_CUSTOM,
          "glow between frames: Smooth beside the Original rows is Custom");
    CHECK(ico_video_preset_rows(&o) == ICO_VIDEO_ORIGINAL,
          "glow between frames: the Display rows alone are still Original");
    /* Glow off: the row does not step and the getter is 0 */
    ui_settings_step(UI_OPT_EFFECT_GLOW, 1);
    ui_settings_step(UI_OPT_EFFECT_GLOW_SMOOTH, 1);
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 1 && ico_video_effect_glow_smooth() == 0,
          "glow between frames: locked with Glow off (kept, not in force)");
    ui_settings_step(UI_OPT_EFFECT_GLOW, 1);
    /* Frame rate Original: no step */
    ico_video_get(&o);
    o.framerate = ICO_FRAMERATE_ORIGINAL;
    ico_video_set(&o);
    ui_settings_step(UI_OPT_EFFECT_GLOW_SMOOTH, 1);
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 1, "glow between frames: locked at Frame rate Original");
    o.framerate = ICO_FRAMERATE_UNCAPPED;
    ico_video_set(&o);
    /* the preset */
    ui_settings_step(UI_OPT_EFFECT_GLOW_SMOOTH, 1);
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 0, "glow between frames: Original again");
    ui_settings_step(UI_OPT_PRESET, 1);
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 1 && ico_video_preset(&o) == ICO_VIDEO_ENHANCED,
          "glow between frames: the Enhanced preset sets Smooth and reads back as Enhanced");
    ui_settings_step(UI_OPT_PRESET, 1);
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 0 && ico_video_preset(&o) == ICO_VIDEO_ORIGINAL,
          "glow between frames: the Original preset sets Original");
    /* a file without the key under the Enhanced rows */
    useConfig("version = 1\n[video]\npreset = \"enhanced\"\nresolution = \"window\"\n"
              "aspect = \"auto\"\ntexture_filter = \"anisotropic\"\nfull_height = true\n");
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 1 && ico_video_preset(&o) == ICO_VIDEO_ENHANCED &&
              strcmp(ui_settings_value_text(UI_OPT_EFFECT_GLOW_SMOOTH), "Smooth") == 0,
          "glow between frames: no key under the Enhanced rows reads Smooth");
    useConfig("version = 1\n[video]\npreset = \"enhanced\"\nresolution = \"window\"\n"
              "aspect = \"auto\"\ntexture_filter = \"anisotropic\"\nfull_height = true\n"
              "effect_glow_mode = \"original\"\n");
    ico_video_get(&o);
    CHECK(o.effectGlowSmooth == 0 && ico_video_preset(&o) == ICO_VIDEO_CUSTOM,
          "glow between frames: an explicit key wins");
    useConfig("version = 1\n");
}

/* the label of the Effects page's row for opt, -1 */
static int effectsRow(int opt)
{
    int labels[24], opts[24];
    const int n = ui_settings_page_rows(UI_PAGE_EFFECTS, labels, opts, NULL, 24);
    for (int i = 0; i < n; i++) {
        if (opts[i] == opt) {
            return labels[i];
        }
    }
    return -1;
}

/* the [video] effect_motion_blur_strength the file holds after a save, -1 without
   the key */
static long long savedStrength(void)
{
    char p[1100];
    CHECK(ui_settings_save() == 0, "motion blur strength: save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    const long long v = t ? ico_toml_get_int(t, "video.effect_motion_blur_strength", -1) : -1;
    ico_toml_free(t);
    return v;
}

/* Effects > Motion blur strength (issue 181): right under Motion blur,
   100 % by default (the PS2's), 10 % to 100 % in tens held at both ends,
   each step the getter at once and the file's [video]
   effect_motion_blur_strength when saved; the row hidden (masked, the
   cursor's links past it) while Motion blur is Off and shown again with
   Original or Smooth, its value kept; its note on the page */
static void testMotionBlurStrength(void)
{
    IcoVideoOptions o;
    useConfig("version = 1\n");
    const int fxL = openPage(enterMain(0), 1, UI_PAGE_EFFECTS);
    CHECK(fxL == ui_settings_page_layout(UI_PAGE_EFFECTS), "strength: the Effects page");
    const int row = effectsRow(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH);
    const int blurRow = effectsRow(UI_OPT_EFFECT_MOTION_BLUR);
    CHECK(row >= 0 && blurRow >= 0, "strength: the row (%d) and Motion blur's (%d)", row, blurRow);
    CHECK(row >= 0 && strcmp(lt_ext_row_text(row), "Motion blur strength") == 0,
          "strength: the label \"%s\"", row >= 0 ? lt_ext_row_text(row) : "");
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH), "100 %") == 0 &&
              ico_video_effect_motion_blur_strength() == 100,
          "strength: 100 %% by default (%s)",
          ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH));
    CHECK(ui_settings_opt_shown(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH) &&
              (row < 0 || ui_settings_row_shown(row)),
          "strength: shown with Motion blur Original");
    CHECK(noteStarting(UI_PAGE_EFFECTS, "Lower values make the trail fade faster") >= 0,
          "strength: the note");
    checkPageFits(UI_PAGE_EFFECTS, "Effects with Motion blur strength (pause)");
    /* nothing changed yet: ui_settings_save writes [video] only once a video
       row was stepped (s_dirtyVideo), so the file keeps no key, which reads
       as 100 */
    CHECK(savedStrength() == -1 && ico_video_effect_motion_blur_strength() == 100,
          "strength: no change, no key in the file (read as 100)");

    /* Right at 100 % stays; Left down to 10 % in tens, held there */
    ui_settings_step(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH, 1);
    CHECK(ico_video_effect_motion_blur_strength() == 100, "strength: held at 100 %%");
    for (int want = 90; want >= 0; want -= 10) {
        ui_settings_step(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH, -1);
        const int w = want < 10 ? 10 : want;
        char text[16];
        snprintf(text, sizeof(text), "%d %%", w);
        CHECK(ico_video_effect_motion_blur_strength() == w &&
                  strcmp(ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH), text) == 0,
              "strength: Left to %s (%d, \"%s\")", text, ico_video_effect_motion_blur_strength(),
              ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH));
    }
    CHECK(savedStrength() == 10, "strength: the file has 10");
    for (int k = 0; k < 4; k++) {
        ui_settings_step(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH, 1);
    }
    CHECK(ico_video_effect_motion_blur_strength() == 50 && savedStrength() == 50,
          "strength: Right four times to 50 %%, saved as 50");
    ico_video_get(&o);
    CHECK(o.effectMotionBlur == 1 && o.effectMotionBlurSmooth == 0 && o.effectFog == 1,
          "strength: Motion blur and Fog untouched");

    /* Motion blur Off: the row goes (masked, not the cursor's), the value
       kept; Smooth (Left from Off): the row again at 50 % */
    lt_ext_layout(fxL)->curItem = blurRow;
    ui_settings_step(UI_OPT_EFFECT_MOTION_BLUR, -1); /* Original -> Off */
    frame(0);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR), "Off") == 0 &&
              !ui_settings_opt_shown(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH) &&
              (row < 0 || (!ui_settings_row_shown(row) && lt_ext_prop(row)->defaultMask)),
          "strength: hidden with Motion blur Off");
    CHECK(blurRow < 0 || row < 0 || lt_ext_prop(blurRow)->downItem != row,
          "strength: Down from Motion blur skips the hidden row");
    checkPageFits(UI_PAGE_EFFECTS, "Effects with Motion blur Off (pause)");
    CHECK(savedStrength() == 50, "strength: kept in the file with Motion blur Off");
    ui_settings_step(UI_OPT_EFFECT_MOTION_BLUR, -1); /* Off -> Smooth (around) */
    frame(0);
    CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR), "Smooth") == 0 &&
              ui_settings_opt_shown(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH) &&
              (row < 0 || ui_settings_row_shown(row)) &&
              ico_video_effect_motion_blur_strength() == 50,
          "strength: shown again with Smooth, at 50 %% (%s)",
          ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR_STRENGTH));
    checkPageFits(UI_PAGE_EFFECTS, "Effects with Motion blur Smooth (pause)");
    press(0x10);
    useConfig("version = 1\n");
    CHECK(ico_video_effect_motion_blur_strength() == 100, "strength: a file without the key: 100");
}

/* Options > Effects.  The link sits under Display on the main page,
   the six rows read On by default, a step flips one and ui_settings_save
   writes [video] effect_*; the Main page fits in all four entries */
static void testEffects(void)
{
    static const struct {
        UiSettingsOpt opt;
        const char *key;
    } kFx[] = {{UI_OPT_EFFECT_GLOW, "video.effect_glow"},
               {UI_OPT_EFFECT_DEPTH_OF_FIELD, "video.effect_depth_of_field"},
               {UI_OPT_EFFECT_SOFTENING, "video.effect_softening"},
               {UI_OPT_EFFECT_FOG, "video.effect_fog"},
               {UI_OPT_EFFECT_CINEMATIC_BARS, "video.effect_cinematic_bars"}};

    const int nFx = (int)(sizeof(kFx) / sizeof(kFx[0]));

    useConfig("version = 1\n");
    int mainL = enterMain(1);
    int fxL = openPage(mainL, 1, UI_PAGE_EFFECTS);
    CHECK(fxL == ui_settings_page_layout(UI_PAGE_EFFECTS), "the Effects link opens the page");
    CHECK(rowWithPrefix(UI_PAGE_EFFECTS, "Effects") >= 0, "the page is called Effects");
    checkPageFits(UI_PAGE_EFFECTS, "Effects");
    CHECK(rowWithPrefix(UI_PAGE_EFFECTS, "The game") >= 0, "the Effects note");
    press(0x10);
    CHECK(settle(mainL, 60), "Effects: back");

    for (int i = 0; i < nFx; i++) {
        CHECK(strcmp(ui_settings_value_text(kFx[i].opt), "On") == 0, "effect %d: On by default", i);
        ui_settings_step(kFx[i].opt, 1);
        CHECK(strcmp(ui_settings_value_text(kFx[i].opt), "Off") == 0, "effect %d: Off", i);
        CHECK(ui_settings_save() == 0, "save %d", i);
        char p[1100];
        path(p, sizeof(p), "settings_test.toml");
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL, "config %d", i);
        for (int j = 0; t && j < nFx; j++) {
            CHECK(ico_toml_get_bool(t, kFx[j].key, 1) == (j > i), "%s after step %d", kFx[j].key,
                  i);
        }
        ico_toml_free(t);
    }
    for (int i = 0; i < nFx; i++) {
        ui_settings_step(kFx[i].opt, -1);
        CHECK(strcmp(ui_settings_value_text(kFx[i].opt), "On") == 0, "effect %d: On again", i);
    }

    /* Motion blur: Off, Original (the default), Smooth, around; each step
       written as the switch and the way ([video] effect_motion_blur,
       effect_motion_blur_mode), the getter at once, the other effects
       untouched */
    static const struct {
        int dir;
        const char *text;
        int on, smooth;
    } kBlur[] = {{0, "Original", 1, 0}, {1, "Smooth", 1, 1}, {1, "Off", 0, 1},
                 {1, "Original", 1, 0}, {-1, "Off", 0, 0},   {-1, "Smooth", 1, 1},
                 {-1, "Original", 1, 0}};

    for (size_t i = 0; i < sizeof(kBlur) / sizeof(kBlur[0]); i++) {
        if (kBlur[i].dir) {
            ui_settings_step(UI_OPT_EFFECT_MOTION_BLUR, kBlur[i].dir);
        }
        CHECK(strcmp(ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR), kBlur[i].text) == 0,
              "motion blur step %zu: %s (%s)", i, kBlur[i].text,
              ui_settings_value_text(UI_OPT_EFFECT_MOTION_BLUR));
        CHECK(ico_video_effect_motion_blur() == kBlur[i].on &&
                  ico_video_effect_motion_blur_smooth() == (kBlur[i].on && kBlur[i].smooth),
              "motion blur step %zu: the getters", i);
        CHECK(ui_settings_save() == 0, "motion blur save %zu", i);
        char p[1100];
        path(p, sizeof(p), "settings_test.toml");
        IcoToml *t = ico_toml_load(p);
        /* Off keeps the way chosen last: Right from Smooth to Off writes
           "smooth" still, so Left from there comes back to Smooth */
        const char *got = ico_toml_get(t, "video.effect_motion_blur_mode");
        const char *mode = got ? got : "?";
        CHECK(t != NULL && ico_toml_get_bool(t, "video.effect_motion_blur", 2) == kBlur[i].on &&
                  strcmp(mode, kBlur[i].smooth ? "smooth" : "original") == 0,
              "motion blur step %zu: the file has %d and \"%s\"", i,
              t ? ico_toml_get_bool(t, "video.effect_motion_blur", 2) : -1, mode);
        for (int j = 0; t && j < nFx; j++) {
            CHECK(ico_toml_get_bool(t, kFx[j].key, 0) == 1, "%s on beside the motion blur",
                  kFx[j].key);
        }
        ico_toml_free(t);
    }
    testMotionBlurStrength();
    /* the note under the row, and the page with it from both menus */
    {
        int fl = openPage(enterMain(1), 1, UI_PAGE_EFFECTS);
        CHECK(fl == ui_settings_page_layout(UI_PAGE_EFFECTS), "Effects again (title)");
        CHECK(noteStarting(UI_PAGE_EFFECTS, "Original moves the trail") >= 0,
              "the Motion blur note");
        checkPageFits(UI_PAGE_EFFECTS, "Effects with the Motion blur note (title)");
        press(0x10);
        fl = openPage(enterMain(0), 1, UI_PAGE_EFFECTS);
        checkPageFits(UI_PAGE_EFFECTS, "Effects with the Motion blur note (pause)");
        press(0x10);
    }

    for (int title = 1; title >= 0; title--) {
        for (int dev = 0; dev <= 1; dev++) {
            ico_opt_set_developer_mode(dev);
            enterMain(title);
            for (int k = 0; k < 4; k++) {
                frame(0);
            }
            checkPageFits(UI_PAGE_MAIN, title ? (dev ? "Main (title, developer)" : "Main (title)")
                                              : (dev ? "Main (pause, developer)" : "Main (pause)"));
        }
    }
    ico_opt_set_developer_mode(0);
    useConfig("version = 1\n");
}

/* Settings > Controls' Touch screen row (the link to the touch overlay's
   page).  Hidden without a touch screen (no query, or one that says none),
   shown with one on both entries, the page still fitting; the page's rows
   and their save are settings_extra_test.c's (testTouchPage). */
static int s_touchAnswer;

static int fakeTouch(void)
{
    return s_touchAnswer;
}

/* Controls' row that opens the Touch screen page, -1 */
static int touchLink(void)
{
    int labels[24];
    const int n = ui_settings_page_rows(UI_PAGE_CONTROLS, labels, NULL, NULL, 24);
    for (int i = 0; i < n; i++) {
        if (lt_ext_prop(labels[i])->right == ui_settings_page_layout(UI_PAGE_TOUCH)) {
            return labels[i];
        }
    }
    return -1;
}

static void testTouch(void)
{
    for (int title = 1; title >= 0; title--) {
        ui_settings_set_touch_query(NULL);
        int mainL = enterMain(title);
        openPage(mainL, 4, UI_PAGE_CONTROLS);
        const int link = touchLink();
        CHECK(link >= 0 && !ui_settings_row_shown(link), "title %d: Touch screen hidden (no query)",
              title);
        s_touchAnswer = 0;
        ui_settings_set_touch_query(fakeTouch);
        for (int k = 0; k < 4; k++) {
            frame(0); /* the page refreshes */
        }
        CHECK(link >= 0 && !ui_settings_row_shown(link),
              "title %d: Touch screen hidden (no touch screen)", title);
        s_touchAnswer = 1;
        for (int k = 0; k < 4; k++) {
            frame(0);
        }
        CHECK(link >= 0 && ui_settings_row_shown(link) &&
                  strcmp(lt_ext_row_text(link), "Touch screen") == 0,
              "title %d: Touch screen shown with a touch screen", title);
        CHECK(lt_ext_prop(link)->downItem == ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BACK),
              "title %d: Back after Touch screen", title);
        checkPageFits(UI_PAGE_CONTROLS,
                      title ? "Controls with touch (title)" : "Controls with touch (pause)");
        CHECK(rowWithPrefix(UI_PAGE_CONTROLS, "On-screen buttons.") < 0,
              "the touch note is the Touch screen page's");
    }
    ui_settings_set_touch_query(NULL);
    s_touchAnswer = 0;
    useConfig("version = 1\n");
}

/* the value text of Button pictures is want */
static int padsText(const char *want)
{
    const char *v = ui_settings_value_text(UI_OPT_BUTTON_PICTURES);
    if (strcmp(v, want) != 0) {
        printf("  Button pictures reads \"%s\", want \"%s\"\n", v, want);
        return 0;
    }
    return 1;
}

/* Controls > Button pictures (settings_pads.c): Auto's set from the
   controller pressed last (ico_input_note_pad_kind, the device layer's
   report: GameCube and a single Joy-Con their sets too), the change
   counted once, Wii Classic Controller (and Pro) only by hand; the row on
   the title and from the pause menu, its thirteen values around with
   the key written, the choice saved on leaving the page; a set that is not
   complete (pad_glyphs_test_source refuses a piece) skipped by the row and
   read as Auto from the file; an unknown word read as Auto */
static void testButtonPictures(void)
{
    enum { NV = ICO_BUTTON_PICTURES_COUNT + 1 }; /* the styles, then Auto */

    static const char *const kText[NV] = {"PlayStation",
                                          "Xbox",
                                          "Nintendo",
                                          "Wii Classic Controller",
                                          "GameCube",
                                          "Sideways Joy-Con",
                                          "Ouya",
                                          "Dreamcast",
                                          "First Xbox",
                                          "PSP/Vita",
                                          "Wii Remote + Nunchuk",
                                          "Wii Classic Controller Pro",
                                          "Auto (PlayStation)"};
    static const char *const kKey[NV] = {
        "playstation", "xbox",       "nintendo", "wii_classic", "gamecube",        "joycon", "ouya",
        "dreamcast",   "first_xbox", "psp_vita", "wii_remote",  "wii_classic_pro", "auto"};
    static const int kStyle[NV] = {
        ICO_PAD_GLYPHS_PLAYSTATION, ICO_PAD_GLYPHS_XBOX,       ICO_PAD_GLYPHS_NINTENDO,
        ICO_PAD_GLYPHS_WII_CLASSIC, ICO_PAD_GLYPHS_GAMECUBE,   ICO_PAD_GLYPHS_JOYCON,
        ICO_PAD_GLYPHS_OUYA,        ICO_PAD_GLYPHS_DREAMCAST,  ICO_PAD_GLYPHS_FIRST_XBOX,
        ICO_PAD_GLYPHS_PSP_VITA,    ICO_PAD_GLYPHS_WII_REMOTE, ICO_PAD_GLYPHS_WII_CLASSIC_PRO,
        ICO_PAD_GLYPHS_PLAYSTATION};

    static const struct {
        int kind, style;
        const char *text;
    } kAuto[6] = {{ICO_PAD_KIND_XBOX, ICO_PAD_GLYPHS_XBOX, "Auto (Xbox)"},
                  {ICO_PAD_KIND_NINTENDO, ICO_PAD_GLYPHS_NINTENDO, "Auto (Nintendo)"},
                  {ICO_PAD_KIND_GAMECUBE, ICO_PAD_GLYPHS_GAMECUBE, "Auto (GameCube)"},
                  {ICO_PAD_KIND_JOYCON, ICO_PAD_GLYPHS_JOYCON, "Auto (Sideways Joy-Con)"},
                  {ICO_PAD_KIND_XBOX, ICO_PAD_GLYPHS_XBOX, "Auto (Xbox)"},
                  {ICO_PAD_KIND_PLAYSTATION, ICO_PAD_GLYPHS_PLAYSTATION, "Auto (PlayStation)"}};

    char p[1100];

    useConfig("version = 1\n");
    ico_pad_kind_reset();
    ui__pads_reset();
    CHECK(ico_opt_button_pictures() == ICO_BUTTON_PICTURES_AUTO, "Auto without the key");
    for (int s = 0; s < ICO_PAD_GLYPHS_COUNT; s++) {
        CHECK(pad_glyphs_set_complete(s), "set %d is complete", s);
    }
    /* every value's text, and the longest Auto reads, fits the value
       column (STEP_W, 176, the width the device row's check above uses)
       at the smallest size the shrink to fit gives, 60 % (the longest
       name is "Wii Classic Controller Pro") */
    for (int i = 0; i < NV; i++) {
        CHECK(ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, kText[i]) <= 176.0f,
              "the value \"%s\" fits the value column (%.1f)", kText[i],
              (double)ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, kText[i]));
    }
    for (int i = 0; i < 6; i++) {
        CHECK(ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, kAuto[i].text) <= 176.0f,
              "the value \"%s\" fits the value column", kAuto[i].text);
    }
    /* Auto: the last controller's kind, one change counted a change */
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION && ui__pads_changes() == 1 &&
              padsText("Auto (PlayStation)"),
          "Auto before any press: PlayStation, the first resolve counted (%u)", ui__pads_changes());
    for (int i = 0; i < 6; i++) {
        ico_input_note_pad_kind(kAuto[i].kind, "test");
        CHECK(ui_settings_pads_frame() == kAuto[i].style && pad_glyphs_style() == kAuto[i].style &&
                  ui__pads_changes() == (unsigned)(i + 2) && padsText(kAuto[i].text),
              "Auto, last pad kind %d: style %d (%d, %u changes)", kAuto[i].kind, kAuto[i].style,
              pad_glyphs_style(), ui__pads_changes());
        CHECK(ui_settings_pads_frame() == kAuto[i].style && ui__pads_changes() == (unsigned)(i + 2),
              "pad kind %d, the next frame: the same style, no change counted", kAuto[i].kind);
    }
    /* Auto with a single Joy-Con whose mapping has no shoulder buttons
       (Android's SDL: SL and SR on paddles): the Sideways Joy-Con set
       without its SL and SR pictures on L1 and R1 (no button presses
       those), its faces kept; one change counted, and one back */
    {
        ico_input_note_pad_kind(ICO_PAD_KIND_JOYCON, "test");
        ui_settings_pads_frame();
        const unsigned c0 = ui__pads_changes();
        CHECK(pad_glyphs_has(PAD_GLYPHS_L1) && pad_glyphs_has(PAD_GLYPHS_R1) &&
                  pad_glyphs_absent() == 0u,
              "a Joy-Con with shoulders: SL and SR shown on L1 and R1");
        ico_input_note_pad_kind(ICO_PAD_KIND_JOYCON_NO_SHOULDERS, "test");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && ui__pads_changes() == c0 + 1 &&
                  padsText("Auto (Sideways Joy-Con)"),
              "a Joy-Con without shoulders: the Sideways Joy-Con set, a change (%u)",
              ui__pads_changes());
        CHECK(!pad_glyphs_has(PAD_GLYPHS_L1) && !pad_glyphs_has(PAD_GLYPHS_R1) &&
                  !pad_glyphs_draws(PAD_GLYPHS_L1) && pad_glyphs_has(0) && pad_glyphs_has(3) &&
                  pad_glyphs_has(PAD_GLYPHS_L3),
              "a Joy-Con without shoulders: no L1 or R1 picture, the faces and the stick kept");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && ui__pads_changes() == c0 + 1,
              "the next frame: no change counted");
        ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_JOYCON);
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && pad_glyphs_has(PAD_GLYPHS_L1) &&
                  pad_glyphs_has(PAD_GLYPHS_R1),
              "chosen in Options: every file of the set shown");
        ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_AUTO);
        ico_input_note_pad_kind(ICO_PAD_KIND_JOYCON, "test");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && pad_glyphs_has(PAD_GLYPHS_L1) &&
                  pad_glyphs_absent() == 0u,
              "a Joy-Con with shoulders again: SL and SR shown");
    }
    /* by hand: Wii Classic Controller and PlayStation, whatever the last pad */
    ico_input_note_pad_kind(ICO_PAD_KIND_XBOX, "test");
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_WII_CLASSIC);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_WII_CLASSIC &&
              pad_glyphs_style() == ICO_PAD_GLYPHS_WII_CLASSIC &&
              padsText("Wii Classic Controller"),
          "chosen: Wii Classic Controller with an Xbox pad last (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_WII_CLASSIC_PRO);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_WII_CLASSIC_PRO &&
              pad_glyphs_style() == ICO_PAD_GLYPHS_WII_CLASSIC_PRO &&
              padsText("Wii Classic Controller Pro") && pad_glyphs_has(PAD_GLYPHS_L1) &&
              !pad_glyphs_has(PAD_GLYPHS_L3) && !pad_glyphs_has(PAD_GLYPHS_SELECT),
          "chosen: Wii Classic Controller Pro with an Xbox pad last (%d)", pad_glyphs_style());
    /* Dreamcast: D on Select, the only set with a Select picture */
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_DREAMCAST);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_DREAMCAST &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_draws(PAD_GLYPHS_SELECT) &&
              pad_glyphs_has(PAD_GLYPHS_L1) && !pad_glyphs_has(PAD_GLYPHS_L3),
          "chosen: Dreamcast, D on Select, C on L1, no stick buttons");
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_PLAYSTATION);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION && padsText("PlayStation") &&
              !pad_glyphs_draws(PAD_GLYPHS_SELECT),
          "chosen: PlayStation with an Xbox pad last");
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_AUTO);
    ico_pad_kind_reset();
    ui_settings_pads_frame();

    /* the row, from the title and from the pause menu */
    for (int title = 1; title >= 0; title--) {
        stage_no = title ? 1 : 11;
        useConfig("version = 1\n");
        const int mainL = enterMain(title);
        const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
        const int row = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES);
        CHECK(row >= 0 && ui_settings_row_shown(row) &&
                  strcmp(lt_ext_row_text(row), "Button pictures") == 0 &&
                  padsText("Auto (PlayStation)"),
              "title %d: the Button pictures row, Auto", title);
        CHECK(noteStarting(UI_PAGE_CONTROLS, "The buttons shown in menus") >= 0,
              "title %d: its note", title);
        lt_ext_layout(ctlL)->curItem = row;
        for (int i = 0; i < NV; i++) {
            press(LT_PAD_RIGHT);
            CHECK(padsText(kText[i]) &&
                      strcmp(ico_config_get_string("input.button_pictures", ""), kKey[i]) == 0 &&
                      pad_glyphs_style() == kStyle[i],
                  "title %d: Right %d: %s, [input] button_pictures = %s, style %d", title, i + 1,
                  kText[i], kKey[i], pad_glyphs_style());
        }
        press(LT_PAD_LEFT);
        CHECK(padsText("Wii Classic Controller Pro"),
              "title %d: Left from Auto: Wii Classic Controller Pro", title);
        for (int i = 0; i < 10; i++) {
            press(LT_PAD_LEFT);
        }
        CHECK(padsText("Xbox") && pad_glyphs_style() == ICO_PAD_GLYPHS_XBOX,
              "title %d: Left ten more: Xbox", title);
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "title %d: Controls: back", title);
        path(p, sizeof(p), "settings_test.toml");
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get(t, "input.button_pictures") != NULL &&
                  strcmp(ico_toml_get(t, "input.button_pictures"), "xbox") == 0,
              "title %d: leaving Controls saved button_pictures = \"xbox\"", title);
        if (t) {
            ico_toml_free(t);
        }
    }

    /* Xbox not complete: the row skips it, the file's "xbox" reads as Auto
       (which then draws PlayStation's for an Xbox pad) */
    CHECK(pad_glyphs_test_source(ICO_PAD_GLYPHS_XBOX, 0, "<svg/>", 6) == 0 &&
              !pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX),
          "a refused piece: Xbox is not complete");
    useConfig("version = 1\n[input]\nbutton_pictures = \"xbox\"\n");
    ico_input_note_pad_kind(ICO_PAD_KIND_XBOX, "test");
    CHECK(ico_opt_button_pictures() == ICO_BUTTON_PICTURES_XBOX &&
              ui__pads_choice() == ICO_BUTTON_PICTURES_AUTO &&
              ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION &&
              padsText("Auto (PlayStation)"),
          "the key's Xbox, not complete: Auto, PlayStation's drawn for an Xbox pad");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, 1);
    CHECK(padsText("PlayStation"), "Right from Auto: PlayStation");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, 1);
    CHECK(padsText("Nintendo") &&
              strcmp(ico_config_get_string("input.button_pictures", ""), "nintendo") == 0,
          "Right again: Nintendo, Xbox skipped");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, -1);
    CHECK(padsText("PlayStation"), "Left: PlayStation, Xbox skipped");
    CHECK(pad_glyphs_test_source(ICO_PAD_GLYPHS_XBOX, 0, NULL, 0) == 1 &&
              pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX),
          "the file back: Xbox complete again");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, 1);
    CHECK(padsText("Xbox"), "Right: Xbox again");

    /* a word that is none of them: Auto */
    useConfig("version = 1\n[input]\nbutton_pictures = \"sega\"\n");
    CHECK(ico_opt_button_pictures() == ICO_BUTTON_PICTURES_AUTO && padsText("Auto (Xbox)"),
          "an unknown word: Auto");
    ico_pad_kind_reset();
    useConfig("version = 1\n");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    ui__pads_reset();
}

/* whether opt has a row on page that the page's rule shows (in the window
   or scrolled out of it): -1 for no row of opt on the page */
static int jpnRowShown(UiSettingsPage page, UiSettingsOpt opt)
{
    int labels[32], opts[32];
    const int n = ui_settings_page_rows(page, labels, opts, NULL, 32);
    for (int i = 0; i < n; i++) {
        if (opts[i] == (int)opt) {
            return ui_settings_row_shown(labels[i]);
        }
    }
    return -1;
}

/* The New Game screen's confirm starts the game with each disc's own start
   flag (port/core/region.h gflag_new_game: 382 on the European, Japanese,
   Korean and Asian discs, 349 North American, 348 August 2001 preview, 333
   June 2001 demo), the numbers each disc's la_vibe_select raises and its
   opening waits on (issue 147: the North American disc's screen raised 382
   and nothing started).  The fixture's la_host_new_game_go records the
   table's number as the game's does; Start confirms on every disc. */
static void testNewGameStartFlags(void)
{
    /* and Hard's Shadow toughness on each (plan "Presets"): American on
       the two 2001 discs that have it, the demo's own, Third journey on the
       others */
    static const struct {
        const char *slug;
        int flag, tough;
    } discs[] = {
        {"ntsc", 349, ICO_TOUGHNESS_AMERICAN},     {"aug6", 348, ICO_TOUGHNESS_AMERICAN},
        {"jun26", 333, ICO_TOUGHNESS_ORIGINAL},    {"jpn", 382, ICO_TOUGHNESS_THIRD_JOURNEY},
        {"kor", 382, ICO_TOUGHNESS_THIRD_JOURNEY}, {"cn", 382, ICO_TOUGHNESS_THIRD_JOURNEY}};

    for (size_t d = 0; d < sizeof(discs) / sizeof(discs[0]); d++) {
        CHECK(ico_region_select(discs[d].slug) == 0, "the %s disc selected", discs[d].slug);
        useConfig("version = 1\n");
        fakeTables();
        lt_ext_reset();
        ui_settings_reset();
        memset(pad, 0, sizeof(pad));
        pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
        NonLinearCameraMove = 2;
        gFlagGameClear = 0;
        init_layout_texture(2);
        const int vibe = ico_region_cur()->layout_vibe;
        settle(vibe, 4);
        const int games = s_newGames;
        s_lastStartFlag = 0;
        int ml = ui_new_game_screen_enter();
        CHECK(ml >= 0, "%s: the New Game screen is installed", discs[d].slug);
        lt_switch_layout(ml);
        CHECK(settle(ml, 60), "%s: the New Game screen (%d)", discs[d].slug, current_layout_id);
        press(0x2000); /* Right on Difficulty: Hard */
        press(0x800);  /* Start */
        CHECK(s_newGames == games + 1, "%s: the game starts", discs[d].slug);
        CHECK(ico_difficulty_active()->mode == ICO_DIFF_HARD &&
                  ico_difficulty_row(ICO_DIFF_SHADE_TOUGHNESS) == discs[d].tough &&
                  ico_difficulty_row(ICO_DIFF_KNOCK_LIMIT) == 3,
              "%s: Hard in force, toughness %d (got %d)", discs[d].slug, discs[d].tough,
              ico_difficulty_row(ICO_DIFF_SHADE_TOUGHNESS));
        ico_difficulty_reset();
        CHECK(s_lastStartFlag == discs[d].flag, "%s: start flag %d (got %d)", discs[d].slug,
              discs[d].flag, s_lastStartFlag);
        CHECK(ico_region_cur()->gflag_new_game == discs[d].flag, "%s: the table's number",
              discs[d].slug);
    }
    CHECK(ico_region_select("pal") == 0, "the European disc again");
    useConfig("version = 1\n");
    fakeTables();
}

/* settings_test DIR SLUG: the Japanese or Korean disc (ctests settings_jpn,
   settings_kor; port/core/region_<slug>.c) over the fixture's tables at that
   disc's numbers (the region row's title, pause and layout fields): the rows it has not (Video
   mode, Circle goes back) and the ones both have (Language, Menu language);
   Circle confirms, Cross and Triangle go back on the port's pages, Circle
   does not; the title's rows (Continue, New Game twice, the
   copyright's two halves) placed on the menu's pitch; the pack and
   dump notes naming the disc's serial */
static void testOtherDisc(void)
{
    const IcoRegionInfo *ri = ico_region_cur();
    /* the face that confirms on this disc and the one that goes back on the
       port's screens: Circle and Cross on the Japanese program's discs
       (jpn, kor, cn), Cross and Circle on the 2001 discs (ntsc, aug6,
       jun26), as on the European disc */
    const int conf = lt_ext_confirm_button();
    const int other = (LT_PAD_CROSS | LT_PAD_CIRCLE) & ~conf;
    if (ri->pad_back != LT_PAD_TRIANGLE) {
        CHECK(conf == 0x20 && lt_ext_port_back_buttons() == 0x50 && lt_ext_back_buttons() == 0x40,
              "the Japanese program's pad convention (confirm %#x, the port's back %#x, the "
              "game's %#x)",
              conf, lt_ext_port_back_buttons(), lt_ext_back_buttons());
    } else {
        CHECK(conf == 0x40 && lt_ext_port_back_buttons() == 0x30,
              "the European pad convention on a 2001 disc (confirm %#x, the port's back %#x)", conf,
              lt_ext_port_back_buttons());
    }
    int mainL = enterMain(1);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(jpnRowShown(UI_PAGE_MAIN, UI_OPT_LANGUAGE) == 1, "the Language row (%d)",
          jpnRowShown(UI_PAGE_MAIN, UI_OPT_LANGUAGE));
    CHECK(jpnRowShown(UI_PAGE_MAIN, UI_OPT_MENU_LANGUAGE) == 1, "the Menu language row (%d)",
          jpnRowShown(UI_PAGE_MAIN, UI_OPT_MENU_LANGUAGE));
    /* the port's text follows the disc: the row's language (Auto) */
    CHECK(ui_get_language() == ri->ui_lang_default && ui_sheet_language() == ri->menu_sheet,
          "Auto: the port's text the disc's (%d), the sheets the disc's (%d)", ui_get_language(),
          ui_sheet_language());
    CHECK(!ui_settings_opt_shown(UI_OPT_VIDEO_MODE) && ui_settings_opt_shown(UI_OPT_LANGUAGE) &&
              ui_settings_opt_shown(UI_OPT_CIRCLE_BACK) == (ri->pad_back == LT_PAD_TRIANGLE) &&
              ui_settings_opt_shown(UI_OPT_MENU_LANGUAGE),
          "no Video mode row, the Language row, Circle goes back only where Triangle cancels; "
          "Menu language");
    /* the confirm face opens Display, the other face goes back; the confirm
       face opens it again, Triangle goes back; the other face on the main
       page goes back to the title (Circle and Cross on the Japanese
       program's discs) */
    int labels[20];
    ui_settings_page_rows(UI_PAGE_MAIN, labels, NULL, NULL, 20);
    const int dispL = ui_settings_page_layout(UI_PAGE_DISPLAY);
    lt_ext_layout(mainL)->curItem = labels[0];
    press(conf);
    CHECK(settle(dispL, 60), "%#x opens Display", conf);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(jpnRowShown(UI_PAGE_DISPLAY, UI_OPT_VIDEO_MODE) <= 0, "no Video mode row from the title");
    press(other);
    CHECK(settle(mainL, 60), "%#x goes back from Display", other);
    lt_ext_layout(mainL)->curItem = labels[0];
    press(conf);
    CHECK(settle(dispL, 60), "%#x opens Display again", conf);
    press(0x10);
    CHECK(settle(mainL, 60), "Triangle goes back from Display");
    /* the pack and dump notes name the disc's folder */
    int named = 0, literal = 0;
    for (int i = LT_GAME_PROPERTY_COUNT; i < LT_GAME_PROPERTY_COUNT + lt_ext_prop_count(); i++) {
        const char *t = lt_ext_row_text(i);
        named += strstr(t, ri->pack_serial) != NULL;
        literal += strstr(t, "%s") != NULL || strstr(t, "SCES-50760") != NULL;
    }
    CHECK(named >= 2 && literal == 0,
          "the notes name %s (%d rows, %d with %%s or the "
          "European serial)",
          ri->pack_serial, named, literal);

    /* the title: its rows on the menu's pitch, the copyright's two halves
       together (settings.c placeTitle over the region's rows) */
    const int t = fxLayout(13);
    CHECK(t == ri->layout_title_new && ui_settings_entry_row(t) >= LT_GAME_PROPERTY_COUNT &&
              ui_settings_quit_row(t) >= LT_GAME_PROPERTY_COUNT,
          "the title's Settings and Quit rows on la_title_new_game_only");
    const int pitch =
        texProperty[ri->row_title_new].dispY - texProperty[ri->row_title_continue].dispY;
    CHECK(pitch > 0 &&
              texProperty[ri->row_title_new_only].dispY == texProperty[ri->row_title_new].dispY &&
              lt_ext_prop(ui_settings_entry_row(t))->dispY ==
                  texProperty[ri->row_title_new].dispY + pitch &&
              lt_ext_prop(ui_settings_quit_row(t))->dispY ==
                  texProperty[ri->row_title_new].dispY + 2 * pitch,
          "Continue %d, New Game %d and %d, Settings %d, Quit %d",
          texProperty[ri->row_title_continue].dispY, texProperty[ri->row_title_new].dispY,
          texProperty[ri->row_title_new_only].dispY, lt_ext_prop(ui_settings_entry_row(t))->dispY,
          lt_ext_prop(ui_settings_quit_row(t))->dispY);
    CHECK(texProperty[ri->row_title_copyright].dispY ==
                  texProperty[ri->row_title_copyright2].dispY &&
              texProperty[ri->row_title_copyright].dispY >
                  lt_ext_prop(ui_settings_quit_row(t))->dispY,
          "the copyright's halves together below Quit (%d, %d)",
          texProperty[ri->row_title_copyright].dispY, texProperty[ri->row_title_copyright2].dispY);
    /* the European rows are not touched */
    CHECK(texProperty[49].dispY == 0 && texProperty[48].dispY == 0 &&
              texProperty[294].right != mainL,
          "no European title or pause row moved");
    /* the other face on the main page: back to the title */
    lt_ext_layout(mainL)->curItem = labels[0];
    press(other);
    CHECK(settle(t, 60), "%#x goes back to the title (%d)", other, current_layout_id);
    /* the pause menu's Options opens the menu: rows 271 .. 273 */
    lt_switch_layout(fxLayout(57));
    CHECK(settle(ri->layout_pause, 40), "the pause menu (%d)", ri->layout_pause);
    CHECK(texProperty[ri->row_pause_options].right == mainL, "Options (%d) opens the menu",
          ri->row_pause_options);
    ui_set_language(UI_LANG_EN);
}

/* Settings > Developer > Free movement ([developer] free_movement): after the
   Debug menu, shown with Developer mode, Off by default; Right turns it on
   (ico_rows.h: the game's loops read it, achievements off), sets the key,
   which the save writes; its note under the cursor; Left turns it off */
static void testFreeMovement(void)
{
    char p[1100];

    stage_no = 11;
    useConfig("version = 1\n");
    ico_opt_reload();
    ico_opt_set_developer_mode(1);
    const int mainL = enterMain(0);
    ico_opt_set_developer_mode(1);
    const int devL = openPage(mainL, -1, UI_PAGE_DEVELOPER);
    for (int k = 0; k < 4; k++) {
        frame(0); /* the page refreshes */
    }
    const int row = ui_settings_row_of(UI_PAGE_DEVELOPER, UI_OPT_FREE_MOVEMENT);
    CHECK(row >= 0 && ui_settings_row_shown(row) &&
              strcmp(lt_ext_row_text(row), "Free movement") == 0,
          "Developer: the Free movement row");
    CHECK(row > ui_settings_row_of(UI_PAGE_DEVELOPER, UI_OPT_VAR_DEBUG_MENU),
          "Developer: after the Debug menu");
    CHECK(ico_free_movement() == 0 &&
              strcmp(ui_settings_value_text(UI_OPT_FREE_MOVEMENT), "Off") == 0,
          "Free movement: Off by default");
    lt_ext_layout(devL)->curItem = row;
    press(0x2000);
    CHECK(ico_free_movement() == 1 && ico_free_movement_row() == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_FREE_MOVEMENT), "On") == 0 &&
              ico_config_get_bool("developer.free_movement", 0) == 1,
          "Right: Free movement On, the game's loops read it, the key set");
    CHECK(noteStarting(UI_PAGE_DEVELOPER, "Press L2 to fly Ico") >= 0, "its note on the cursor");
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    IcoToml *t = ico_toml_load(p);
    CHECK(t != NULL && ico_toml_get_bool(t, "developer.free_movement", 0) == 1,
          "saved: developer.free_movement = true");
    if (t != NULL) {
        ico_toml_free(t);
    }
    /* Developer mode off: the row is hidden and does nothing */
    ico_opt_set_developer_mode(0);
    CHECK(ico_free_movement() == 0 && ico_free_movement_row() == 1,
          "Developer mode off: the row's value stays, the movement is off");
    ico_opt_set_developer_mode(1);
    press(0x8000);
    CHECK(ico_free_movement() == 0 && ico_config_get_bool("developer.free_movement", 1) == 0,
          "Left: Off again");
    press(0x10);
    CHECK(settle(mainL, 60), "Developer: back");
    ico_opt_set_developer_mode(0);
    useConfig("version = 1\n");
    ico_opt_reload();
}

/* Remap controls' shortcut rows (settings_remap.c ui__remap_item): the
   order with the "Shortcuts" heading (never a stop for the cursor or the
   pointer) before the four rows and Ask Yorda for a hint last on the discs
   with hints; a shortcut row captured like any row and written to the
   config, Square clears one ("none"), Reset gives F5 / F9 / F6 back; a
   default config writes no shortcut line; the five labels fit the label
   column (180 at 60 % of 24 at most) in every language. Every disc's run. */
static void testRemapShortcuts(void)
{
    const int hints = !ICO_NTSCAUG6JUN26;
    /* the order */
    CHECK(ui__remap_items(1) == 24 + 1 + 4 + 1 + 2 && ui__remap_items(0) == 24 + 1 + 4 + 2,
          "the items (%d, %d)", ui__remap_items(1), ui__remap_items(0));
    CHECK(ui__remap_item(0, hints) == ICO_T_CROSS &&
              ui__remap_item(23, hints) == ICO_T_RSTICK_RIGHT &&
              ui__remap_item(24, hints) == UI__REMAP_HEADING &&
              ui__remap_item(25, hints) == ICO_T_STATE_SAVE &&
              ui__remap_item(26, hints) == ICO_T_STATE_LOAD &&
              ui__remap_item(27, hints) == ICO_T_STATES_PAGE &&
              ui__remap_item(28, hints) == ICO_T_ACH_PAGE,
          "pad rows, heading, the four shortcuts");
    CHECK(ui__remap_item(29, 1) == ICO_T_HINT && ui__remap_item(30, 1) == UI__REMAP_RESET &&
              ui__remap_item(31, 1) == UI__REMAP_BACK && ui__remap_item(32, 1) == UI__REMAP_NONE,
          "with hints: the hint last, Reset, Back");
    CHECK(ui__remap_item(29, 0) == UI__REMAP_RESET && ui__remap_item(30, 0) == UI__REMAP_BACK &&
              ui__remap_item(-1, 0) == UI__REMAP_NONE,
          "without hints: Reset after the shortcuts");
    {
        /* every target once, the hint only with hints */
        int seen[ICO_T_COUNT] = {0};
        for (int d = 0; d < ui__remap_items(hints); d++) {
            const int t = ui__remap_item(d, hints);
            if (t >= 0) {
                seen[t]++;
            }
        }
        for (int t = 0; t < ICO_T_COUNT; t++) {
            CHECK(seen[t] == (t == ICO_T_HINT && !hints ? 0 : 1), "target %d listed once (%d)", t,
                  seen[t]);
        }
    }
    /* the labels fit, in every language */
    for (int g = 0; g < UI_LANG_COUNT; g++) {
        for (int id = UI_STR_REMAP_SHORTCUTS; id <= UI_STR_REMAP_ACH_PAGE; id++) {
            const char *t = ui_str_in((UiLang)g, (UiStrId)id);
            CHECK(t != NULL && t[0] != '\0' && ui_measure_menu_text(24.0f * 0.6f, t) <= 180.0f,
                  "language %d: string %d fits the remap label (%.1f)", g, id,
                  (double)ui_measure_menu_text(24.0f * 0.6f, t));
        }
    }

    /* the page: nothing written by a visit; the heading is skipped */
    useConfig("version = 1\n");
    const int mainL = enterMainKeep(1);
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    CHECK(b->kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F5 && b->kb[ICO_T_ACH_PAGE][0] == 0,
          "the defaults: F5, none");
    const int ctlL = openPage(mainL, -1, UI_PAGE_CONTROLS);
    const int remapL = openLink(ctlL, UI_PAGE_CONTROLS, UI_PAGE_REMAP);
    for (int i = 0; i < 24; i++) {
        press(LT_PAD_DOWN);
    }
    const char *cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_STATE_SAVE)) == 0,
          "24 Downs from Cross: Save state, the heading passed (%s)", cur);
    CHECK(rowWithText(UI_PAGE_REMAP, ui_str(UI_STR_REMAP_SHORTCUTS)) >= 0, "the heading shows");
    for (int i = 0; i < 3; i++) {
        press(LT_PAD_DOWN);
    }
    cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_ACH_PAGE)) == 0, "then the Achievements page (%s)", cur);
    /* a capture on it: F7 */
    press(lt_ext_confirm_button());
    frame(0);
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_F7);
    frame(0);
    CHECK(b->kb[ICO_T_ACH_PAGE][0] == ICO_KEY_F7 && b->kb[ICO_T_ACH_PAGE][1] == 0,
          "Achievements page: F7 (%d)", b->kb[ICO_T_ACH_PAGE][0]);
    for (int i = 0; i < UI_REMAP_COOLDOWN_TICKS + 2; i++) {
        frame(0);
    }
    /* Square on Save state: cleared */
    for (int i = 0; i < 3; i++) {
        press(LT_PAD_UP);
    }
    cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_STATE_SAVE)) == 0, "back on Save state (%s)", cur);
    press(LT_PAD_SQUARE);
    CHECK(b->kb[ICO_T_STATE_SAVE][0] == 0, "Square: Save state cleared");
    /* Up from Save state: the right stick's Right, not the heading */
    char rs[96];
    ui__remap_target_name(ICO_T_RSTICK_RIGHT, rs, sizeof(rs));
    press(LT_PAD_UP);
    cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, rs) == 0, "Up from Save state: %s, the heading passed (%s)", rs, cur);
    press(0x10); /* Triangle */
    CHECK(settle(ctlL, 60), "Remap: back to Controls");
    CHECK(strcmp(ico_config_get_string("input.kb.achievements_page", ""), "F7") == 0 &&
              strcmp(ico_config_get_string("input.kb.state_save", ""), "none") == 0 &&
              ico_config_get_string("input.kb.state_load", NULL) == NULL &&
              ico_config_get_string("input.kb.states_page", NULL) == NULL,
          "the two changed rows written, the others not");
    /* Reset: F5 back, F7 gone */
    const int remap2 = openLink(ctlL, UI_PAGE_CONTROLS, UI_PAGE_REMAP);
    const int resetItem = ui__remap_items(hints) - 2;
    for (int i = 0; i < resetItem - 1; i++) {
        press(LT_PAD_DOWN);
    }
    cur = lt_ext_row_text(lt_ext_layout(remap2)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_RESET)) == 0, "on Reset (%s)", cur);
    press(lt_ext_confirm_button());
    CHECK(b->kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F5 && b->kb[ICO_T_ACH_PAGE][0] == 0 &&
              b->kb[ICO_T_STATE_LOAD][0] == ICO_KEY_F9 && b->kb[ICO_T_STATES_PAGE][0] == ICO_KEY_F6,
          "Reset: F5, F9, F6, none");
    press(0x10);
    CHECK(settle(ctlL, 60), "Remap: back again");
    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* another disc's run (ctests settings_jpn, _kor, _cn, _ntsc, _aug6,
           _jun26) */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testOtherDisc();
        testRemapShortcuts();
        printf("settings_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testBuild();
    testBudget();
    testRepoint();
    testPlacement();
    testNavigation();
    testPhoto();
    testPauseStats();
    testNewGameScreen();
    testNewGameMouse();
    testNewGameStartFlags();
    testQuit();
    testCirclePortScreens();
    testCircleGameMenu();
    testValues();
    testAudio();
    testVideoGate();
    testFramerate();
    testShowFps();
    testDownsample();
    testUpscale();
    testNotesFit();
    testUpscaleFsr3();
    testFreeMovement();
    testPreset();
    testCapture();
    testBootSkip();
    testGlyphSources();
    testTitleOptionsWord();
    testGallery();
    testList();
    testGameOptions();
    testTexturePack();
    testTexturePackNoteLines();
    testModelPack();
    testEffects();
    testGlowSmooth();
    testTouch();
    testButtonPictures();
    testRemapShortcuts();
    if (failures) {
        printf("settings_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_test: ok\n");
    return 0;
}
