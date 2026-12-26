/*
 * port/game/test/achievements_test.c
 *
 * The achievements on the CPU: the game-state view over a synthetic
 * snapshot, the signals, each of RetroAchievements' 32 rows from a crafted
 * transition of the selected disc (its region table's ach_flags: no
 * dumps), a row the disc has not staying locked, no unlock at the title,
 * in a load's tick or after a save state's rebase, New Game vs New Game+,
 * suspension (developer mode, start_stage, the Extras credits; yorda_safe
 * counts), the achievements.toml round trip, the reset of the retired
 * list's file (version 2: unlocks dropped once, counters kept), the ending
 * an earlier version did not count (END visited, no clear), one popup
 * per unlock with RetroAchievements' notice (ICO_ACH_PAIR_SECONDS), the
 * account's unlocks carried over, the popup rate limit and [game]
 * achievements = false, the discs' keys in one file and the writer.
 * argv[1]: a writable folder; argv[2]: the disc (a slug of
 * config/regions.txt, pal by default).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achievements.h"
#include "config.h"
#include "difficulty.h"
#include "host_config.h"
#include "ico_credits.h"
#include "ico_gamestate.h"
#include "options.h"
#include "popup.h"
#include "variants.h"
#include "region.h" /* port/core: the selected disc and its keys */
#define R (ico_region_cur())
/* two stage numbers of play (every disc has both: stageData's rows run
   past 40 on each; the conditions do not name stages) */
#define ST_PLAY 11
#define ST_OTHER 15
#include "strings.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* --- the popup queue (port/ui/popup.c is the program's) -------------------- */

static int s_pushes;
static int s_push_full; /* answer "queue full" */
static char s_last_title[UI_POPUP_TEXT], s_last_body[UI_POPUP_TEXT];
#define HISTORY 64
static char s_hist_title[HISTORY][UI_POPUP_TEXT], s_hist_body[HISTORY][UI_POPUP_TEXT];

int ui_popup_push(const char *title, const char *body)
{
    if (s_push_full) {
        return -1;
    }
    snprintf(s_last_title, sizeof(s_last_title), "%s", title);
    snprintf(s_last_body, sizeof(s_last_body), "%s", body);
    snprintf(s_hist_title[s_pushes % HISTORY], UI_POPUP_TEXT, "%s", title);
    snprintf(s_hist_body[s_pushes % HISTORY], UI_POPUP_TEXT, "%s", body);
    s_pushes++;
    return 0;
}

/* the body of the last popup with this title, or NULL */
static const char *pushed_body(const char *title)
{
    int i;

    for (i = s_pushes - 1; i >= 0 && i >= s_pushes - HISTORY; i--) {
        if (strcmp(s_hist_title[i % HISTORY], title) == 0) {
            return s_hist_body[i % HISTORY];
        }
    }
    return NULL;
}

/* --- the synthetic game ----------------------------------------------------- */

static IcoGsSnapshot g;

static void sampler(IcoGsSnapshot *out)
{
    *out = g;
}

static void flag(int n, int on)
{
    if (on) {
        g.gflags[n >> 3] |= (unsigned char)(1u << (n & 7));
    } else {
        g.gflags[n >> 3] &= (unsigned char)~(1u << (n & 7));
    }
}

static void ticks(int n)
{
    while (n-- > 0) {
        ico_ach_tick();
    }
}

static char s_dir[512];
static char s_path[600];
static char s_no_config[600]; /* a config.toml and ini that do not exist */

static long long fixed_clock(void)
{
    return 1759665600LL; /* 2025-10-05T12:00:00Z */
}

/* a running game in a stage, PAL (systemStatus 0 = 1, 1 = 2: 25 Main ticks
   a second), playing (layout 54) */
static void fresh_world(void)
{
    memset(&g, 0, sizeof(g));
    g.valid = 1;
    g.stage_no = 2;
    g.system_status[0] = 1;
    g.system_status[1] = 2;
    g.layout = R->layout_play;
    g.actors_valid = 1;
    g.boy_present = 1;
    g.stage_name = "title";
}

static void start(const char *name)
{
    snprintf(s_path, sizeof(s_path), "%s/%s.toml", s_dir, name);
    remove(s_path);
    ico_ach_reset(s_path);
    ico_ach_set_clock(fixed_clock);
    ico_gs_set_sampler(sampler);
    ico_opt_set_developer_mode(0);
    ico_opt_set_yorda_safe(0);
#ifdef _WIN32
    _putenv("ICO_START_STAGE=");
#else
    unsetenv("ICO_START_STAGE");
#endif
    s_pushes = 0;
    s_push_full = 0;
    fresh_world();
    ticks(1);
}

/* a new game from the title: the title's stage (1 on every disc), then the
   disc's New Game flag (382 on the European disc) */
static void new_game(void)
{
    g.stage_no = R->stage_title;
    flag(R->gflag_new_game, 0);
    ticks(1);
    flag(R->gflag_new_game, 1);
    ticks(1);
}

static int file_count(const char *needle)
{
    FILE *f;

    ico_ach_writer_idle(); /* the file is written in the background */
    f = fopen(s_path, "rb");
    char buf[16384];
    size_t n;
    int c = 0;
    const char *p;

    if (f == NULL) {
        return -1;
    }
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    for (p = buf; (p = strstr(p, needle)) != NULL; p++) {
        c++;
    }
    return c;
}

/* --- the view ------------------------------------------------------------------ */

/* Each disc's retail addresses the view test peeks at, as literals (not
   read back from gamestate.c's tables, which are under test): the European
   (s_peek_pal's sources: config/symbol_addrs.pal.data.txt and the code
   that reads them), the Japanese (config/symbol_addrs.jpn.data.txt) and
   the Korean (config/symbol_addrs.kor.data.txt: gflags 0x002A3040, stage_no
   0x00633610, gFlagGameClear 0x006342D8, current_layout_id 0x00634ECC,
   IosMcPreviewInfo 0x00299940), the North American, August 2001 and June
   2001 discs' (their symbol_addrs.<slug>.data.txt: the story flags are gFlag
   there, 46/46/44 bytes, and there is no gFlagGameClear) and the Asian
   disc's, in config/regions.txt's order.  gameClear 0: the disc has no such
   word; rows: how many rows the disc's peek table has; flagBytes: the story
   flags' served size; previewBytes: IosMcPreviewInfo's */
typedef struct PeekWant {
    unsigned int stageNo, gflags, gameClear, layout, preview;
    int rows, flagBytes, previewBytes;
    unsigned int stageRequest; /* stageMgrMsg.stage: RetroAchievements' "Map ID" */
} PeekWant;

static const PeekWant kPeekWant[] = {
    {0x00639D10u, 0x002A50C0u, 0x0063AA00u, 0x0063B60Cu, 0x0029B9D0u, 15, 50, 24,
     0x0028FE74u}, /* pal */
    {0x00633810u, 0x002A2FC0u, 0x006344C8u, 0x006350BCu, 0x002998C0u, 14, 50, 24,
     0x0028DD74u}, /* jpn */
    {0x00633610u, 0x002A3040u, 0x006342D8u, 0x00634ECCu, 0x00299940u, 14, 50, 24,
     0x0028DDF4u},                                                                    /* kor */
    {0x00631990u, 0x0028A520u, 0, 0x0063314Cu, 0x00280F78u, 13, 46, 16, 0x002757D4u}, /* ntsc */
    {0x0062BB10u, 0x00286890u, 0, 0x0062D28Cu, 0x0027D2F8u, 13, 46, 16, 0x00271B54u}, /* aug6 */
    {0x00679410u, 0x00272D30u, 0, 0x0067AB3Cu, 0x002695B8u, 13, 44, 16, 0x0025DE54u}, /* jun26 */
    {0x00633890u, 0x002A3040u, 0x00634548u, 0x0063513Cu, 0x00299940u, 14, 50, 24,
     0x0028DDF4u}, /* cn */
};
/* IosMcPreviewInfo's play time word on each disc, in config/regions.txt's
   order, as literals: [2] on the European program's discs (la_playtime_count
   counts IosMcPreviewInfo[2]), [1] on the North American disc and the 2001
   previews (their la_playtime_count / la_game_loop count [1], and
   la_save_processing puts the sofa in [2]: the decomp's 2001 McPreview); the
   sofa is the word after it (issue 160) */
static const int kPreviewPlay[] = {2, 2, 2, 1, 1, 1, 2};
#define PLAY (kPreviewPlay[ico_region])
#define SOFA (kPreviewPlay[ico_region] + 1)
_Static_assert(sizeof(kPreviewPlay) / sizeof(kPreviewPlay[0]) == ICO_REGION_COUNT,
               "a preview layout for each row of config/regions.txt");
_Static_assert(sizeof(kPeekWant) / sizeof(kPeekWant[0]) == ICO_REGION_COUNT,
               "a row of retail addresses for each row of config/regions.txt");

static void test_view(void)
{
    unsigned int v;
    const IcoGsPeekEntry *table;
    int n;

    start("view");
    g.stage_no = ST_OTHER;
    g.stage_name = "st09a (WINDMILL)";
    g.game_clear = 1;
    g.mc_preview[PLAY] = 50 * 3725; /* frames at 50 a second: 1 h 2 min 5 s */
    g.weapon_kind = 5;
    g.hand_held = 1;
    g.girl_present = 1;
    flag(100, 1);
    ticks(1);
    CHECK(ico_gs_valid());
    CHECK(ico_gs_stage() == ST_OTHER);
    CHECK(strcmp(ico_gs_stage_name(), "st09a (WINDMILL)") == 0);
    CHECK(ico_gs_stage_entered());
    CHECK(strcmp(ico_gs_stage_name_of(ST_OTHER), "st09a (WINDMILL)") == 0);
    /* the stage changed since the view's tick: the log's place line named the
       new stage with the one before's name */
    CHECK(strcmp(ico_gs_stage_name_of(ST_OTHER + 1), "") == 0);
    CHECK(ico_gs_flag(100) && ico_gs_flag_rose(100) && !ico_gs_flag(101));
    CHECK(ico_gs_flag(-1) == 0 && ico_gs_flag(400) == 0);
    CHECK(ico_gs_game_clear() == 1);
    CHECK(ico_gs_tick_hz() == 25);
    CHECK(ico_gs_play_seconds() == 3725);
    CHECK(ico_gs_weapon_kind() == 5);
    CHECK(ico_gs_yorda_held() && ico_gs_yorda_present() && !ico_gs_yorda_captured());
    ticks(1);
    CHECK(!ico_gs_stage_entered() && !ico_gs_flag_rose(100));
    /* NTSC: 30 Main ticks a second */
    g.system_status[0] = 0;
    ticks(1);
    CHECK(ico_gs_tick_hz() == 30);
    g.system_status[0] = 1;

    /* the retail addresses, the selected disc's (gamestate.c s_peek_pal,
       s_peek_jpn, ...: only the European disc has a NonLinearCameraMove
       row), each checked against kPeekWant's literals */
    {
        const int pal = ico_region == ICO_REGION_PAL;
        const PeekWant *w = &kPeekWant[ico_region];
        const unsigned int stageNo = w->stageNo;
        const unsigned int gflags = w->gflags;
        const unsigned int gameClear = w->gameClear; /* 0: none on this disc */
        const unsigned int layout = w->layout;
        const unsigned int preview = w->preview;

        g.stage_no = 0x11223344;
        g.gflags[1] = 0xA5;
        g.layout = R->layout_save_complete;
        g.stage_request = 0x3B;
        ticks(1);
        CHECK(ico_gs_peek(stageNo, 4, &v) == 0 && v == 0x11223344u);
        CHECK(ico_gs_peek(stageNo + 1, 2, &v) == 0 && v == 0x2233u);
        CHECK(ico_gs_peek(stageNo + 3, 1, &v) == 0 && v == 0x11u);
        CHECK(ico_gs_peek(stageNo + 3, 2, &v) == -1); /* runs past stage_no */
        CHECK(ico_gs_peek(gflags + 1, 1, &v) == 0 && v == 0xA5u);
        CHECK(ico_gs_peek(gflags + w->flagBytes - 1, 1, &v) == 0);
        CHECK(ico_gs_peek(gflags + w->flagBytes, 1, &v) == -1);
        if (gameClear != 0) {
            CHECK(ico_gs_peek(gameClear, 4, &v) == 0 && v == 1u); /* gFlagGameClear */
        }
        CHECK(ico_gs_peek(layout, 4, &v) == 0 &&
              v == (unsigned)R->layout_save_complete); /* current_layout_id */
        CHECK(ico_gs_peek(preview + 4u * (unsigned)PLAY, 4, &v) == 0 && v == 50u * 3725u);
        CHECK(ico_gs_peek(preview + w->previewBytes - 4, 4, &v) == 0);
        CHECK(ico_gs_peek(preview + w->previewBytes, 4, &v) == -1);
        /* the stage switch's stage word: the set's 8-bit read at its first
           byte, the whole word, nothing past it */
        CHECK(ico_gs_peek(w->stageRequest, 1, &v) == 0 && v == 0x3Bu);
        CHECK(ico_gs_peek(w->stageRequest, 4, &v) == 0 && v == 0x3Bu);
        CHECK(ico_gs_peek(w->stageRequest + 3, 2, &v) == -1);
        if (pal) {
            CHECK(ico_gs_peek(0x00639EA4u, 4, &v) == -1); /* boyGObj: a pointer, not served */
        }
        CHECK(ico_gs_peek(0x01000000u, 4, &v) == -1); /* heap */
        CHECK(ico_gs_peek(stageNo, 3, &v) == -1);
        n = ico_gs_peek_table(&table);
        /* PAL's 15 rows; the Japanese, Korean and Asian discs 14 (no
           NonLinearCameraMove row); the North American, August 2001 and June
           2001 discs 13 (neither it nor gFlagGameClear) */
        CHECK(n == w->rows && table[0].addr == gflags && table[0].size == (unsigned)w->flagBytes);
    }
}

static void test_signals(void)
{
    int i;

    start("signals");
    ico_gs_signal(ICO_GS_EV_ENEMY_KILLED, 3757);
    ico_gs_signal(ICO_GS_EV_ENEMY_KILLED, 12);
    ico_gs_signal(ICO_GS_EV_NONE, 1);
    ico_gs_signal(ICO_GS_EV_COUNT, 1);
    ico_gs_signal(-3, 1);
    CHECK(ico_gs_signaled(ICO_GS_EV_ENEMY_KILLED) == 0); /* not before the tick */
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_ENEMY_KILLED) == 2);
    CHECK(ico_gs_signal_arg(ICO_GS_EV_ENEMY_KILLED) == 12);
    CHECK(ico_gs_enemies_killed() == 2);
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_ENEMY_KILLED) == 0); /* consumed in its tick */
    for (i = 0; i < 130; i++) {
        ico_gs_signal(ICO_GS_EV_CHECKPOINT, i);
    }
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_CHECKPOINT) == 128);
    CHECK(ico_gs_signals_dropped() == 2);

    /* polled: a save (layout 38 then 41), a load (25), a new game (382) */
    g.layout = R->layout_pause; /* any layout before the save-complete one */
    g.mc_preview[SOFA] = 1203;
    ticks(1);
    g.layout = R->layout_save_complete;
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_SAVE_DONE) == 1 &&
          ico_gs_signal_arg(ICO_GS_EV_SAVE_DONE) == 1203);
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_SAVE_DONE) == 0 && ico_gs_saves() == 1);
    new_game();
    CHECK(ico_gs_run_fresh());
    g.layout = R->layout_load;
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_LOAD) && !ico_gs_run_fresh());

    /* a capture (the hook, then the snapshot) and a rescue */
    new_game();
    g.stage_no = 16;
    g.girl_present = 1;
    ticks(1);
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_yorda_captured() && ico_gs_run_captures() == 1);
    ticks(3);
    g.yorda_carried_by_enemy = 0;
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_YORDA_RESCUED) == 1);
    /* one the hook missed counts too; a stage change is not a rescue */
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_run_captures() == 2);
    g.yorda_carried_by_enemy = 0;
    g.stage_no = 17;
    ticks(1);
    CHECK(ico_gs_signaled(ICO_GS_EV_YORDA_RESCUED) == 0);
    /* the game-over counters */
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    ticks(1);
    CHECK(ico_gs_game_overs() == 1 && ico_gs_run_game_overs() == 1);
    new_game();
    CHECK(ico_gs_run_game_overs() == 0 && ico_gs_run_captures() == 0);
    /* the options and the suspension: yorda_safe does not suspend */
    CHECK(!ico_gs_achievements_suspended());
    ico_opt_set_yorda_safe(1);
    CHECK(ico_gs_yorda_safe() && !ico_gs_achievements_suspended());
    ticks(1);
    CHECK(!ico_gs_run_suspended());
    ico_opt_set_yorda_safe(0);
    /* no difficulty row switches them off: One hit per swing, Shadows never
       dodge and Peaceful shadows did before v0.11.3; Ignore cutscene cameras
       (a global variant) still does */
    {
        IcoDifficulty d;

        ico_difficulty_preset(ICO_DIFF_HARD, &d);
        d.row[ICO_DIFF_ONE_HIT] = d.row[ICO_DIFF_NEVER_DODGE] = d.row[ICO_DIFF_PEACEFUL] = 1;
        d.row[ICO_DIFF_YORDA_SAFE] = d.row[ICO_DIFF_NO_SHADOWS] = 1;
        ico_difficulty_begin(&d);
        CHECK(ico_variant_one_hit() && ico_variant_never_dodge() && !ico_variant_shadow_brain());
        CHECK(!ico_gs_achievements_suspended());
        ticks(1);
        CHECK(!ico_gs_run_suspended());
        ico_variant_set(ICO_VARIANT_ONE_HIT, 0);
        ico_variant_set(ICO_VARIANT_NEVER_DODGE, 1);
        ico_variant_set(ICO_VARIANT_PEACEFUL_SHADOWS, 1);
        CHECK(!ico_gs_achievements_suspended());
        ico_difficulty_reset();
        ico_variant_set(ICO_VARIANT_IGNORE_CUTSCENE_CAMERAS, 1);
        CHECK(ico_gs_achievements_suspended());
        ticks(1);
        ico_variant_set(ICO_VARIANT_IGNORE_CUTSCENE_CAMERAS, 0);
        ticks(1);
        /* the cameras' row was on for a tick: the run is suspended */
        CHECK(!ico_gs_achievements_suspended() && ico_gs_run_suspended());
        new_game();
        CHECK(!ico_gs_run_suspended());
    }
    ico_opt_set_developer_mode(1);
    CHECK(ico_gs_developer_mode() && ico_gs_achievements_suspended());
    ticks(1);
    ico_opt_set_developer_mode(0);
    ticks(1);
    CHECK(!ico_gs_achievements_suspended() && ico_gs_run_suspended());
    new_game();
    CHECK(!ico_gs_run_suspended());
#ifndef _WIN32
    setenv("ICO_START_STAGE", "34", 1);
    CHECK(ico_gs_start_stage_used() && ico_gs_achievements_suspended());
    setenv("ICO_START_STAGE", "1", 1);
    CHECK(!ico_gs_start_stage_used());
    unsetenv("ICO_START_STAGE");
#endif
}

/* a capture counts once (issue 162): the hook fires when the shadow takes
   Yorda, her carried mode follows a tick or so later; the pause menu's
   count is ico_gs_run_captures */
static void capture_start(void)
{
    start("capture_once");
    new_game();
    g.stage_no = ST_PLAY;
    g.girl_present = 1;
    ticks(1);
}

static void test_capture_once(void)
{
    int r;
    const int saved_region = ico_region;

    /* the hook on tick N, the flag on tick N+1 (no hook): one */
    capture_start();
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    ticks(1);
    CHECK(ico_gs_run_captures() == 1);
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_run_captures() == 1);
    ticks(6); /* still carried: nothing more */
    CHECK(ico_gs_run_captures() == 1);

    /* the flag alone: one */
    capture_start();
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_run_captures() == 1);
    ticks(3);
    CHECK(ico_gs_run_captures() == 1);

    /* the hook alone (her mode never changes): one */
    capture_start();
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    ticks(10);
    CHECK(ico_gs_run_captures() == 1);

    /* the hook, the flag, a drop, a second hook and its flag: two */
    capture_start();
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    ticks(1);
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    g.yorda_carried_by_enemy = 0;
    ticks(1);
    CHECK(ico_gs_run_captures() == 1);
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    ticks(1);
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_run_captures() == 2);

    /* the flag with a hook 3 ticks back and 5 ticks back, no drop between:
       the same capture; after a drop, 5 ticks on: a new one the hook missed */
    capture_start();
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    ticks(5);
    g.yorda_carried_by_enemy = 1; /* the mail was slow: still the same capture */
    ticks(1);
    CHECK(ico_gs_run_captures() == 1);
    g.yorda_carried_by_enemy = 0;
    ticks(5);
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_run_captures() == 2);

    /* another stage clears the hooked capture: a flag-only capture counts */
    capture_start();
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 3757);
    ticks(1);
    g.stage_no = ST_OTHER;
    ticks(6);
    g.yorda_carried_by_enemy = 1;
    ticks(1);
    CHECK(ico_gs_run_captures() == 2);

    /* the June 2001 demo's game-over hook counts once per stage entry (its
       death paths have no guard flag of their own) */
    capture_start();
    ico_gs_signal_game_over_once();
    ico_gs_signal_game_over_once();
    ticks(1);
    ico_gs_signal_game_over_once();
    ticks(1);
    CHECK(ico_gs_run_game_overs() == 1 && ico_gs_game_overs() == 1);
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, ST_PLAY); /* the retry reloads the stage */
    ico_gs_signal_game_over_once();
    ticks(1);
    CHECK(ico_gs_run_game_overs() == 2 && ico_gs_game_overs() == 2);

    /* the carried mode, by disc: the disc's own mode (and only that) is
       Yorda carried by an enemy; an enemy must be the carrier */
    {
        static const int kCarried[ICO_REGION_COUNT] = {
            0x6F, /* pal */
            0x6F, /* jpn */
            0x6F, /* kor */
            107,  /* ntsc */
            107,  /* aug6 */
            106,  /* jun26 */
            0x6F, /* cn */
        };
        static const int kModes[] = {0x6F, 107, 106, 0, 105, 108, 110, 112};

        for (r = 0; r < ICO_REGION_COUNT; r++) {
            size_t m;

            ico_region = r;
            CHECK(ico_gs_carried_act_mode() == kCarried[r]);
            for (m = 0; m < sizeof(kModes) / sizeof(kModes[0]); m++) {
                CHECK(ico_gs_girl_carried_by_enemy(kModes[m], 1) == (kModes[m] == kCarried[r]));
                CHECK(!ico_gs_girl_carried_by_enemy(kModes[m], 0));
            }
        }
        ico_region = saved_region;
    }
}

static void stage(int n)
{
    g.stage_no = n;
    ticks(1);
}

/* enemies defeated (the session's and the run's counters, gamestate.c) */
static void kills(int n)
{
    while (n > 0) {
        int k = n > 100 ? 100 : n;
        int i;

        for (i = 0; i < k; i++) {
            ico_gs_signal(ICO_GS_EV_ENEMY_KILLED, 1000 + i);
        }
        ticks(1);
        n -= k;
    }
}

static void save_on(int sofa)
{
    g.layout = R->layout_pause; /* any layout before the save-complete one */
    ticks(1);
    g.mc_preview[SOFA] = sofa;
    g.layout = R->layout_save_complete;
    ticks(1);
    g.layout = R->layout_play;
    ticks(1);
}

static void ending(int clear_before, int play_seconds)
{
    g.game_clear = clear_before;
    g.mc_preview[PLAY] = play_seconds * 50;
    ico_gs_signal(ICO_GS_EV_ENDING, clear_before);
    ticks(1);
}

/* the opening's five parts (op.c's three with gflags 2..4 as they set
   them, st13b's conte 02, deja.c's), the part skip_part skipped with START;
   the parts not in `only` (a bit mask, 0: all) are not signalled */
static void opening_parts(int skip_part, unsigned int only)
{
    int p;

    for (p = 1; p <= ICO_GS_OPENING_PARTS; p++) {
        if (only != 0 && !((only >> (p - 1)) & 1u)) {
            continue;
        }
        if (p <= 3) {
            flag(p + 1, 1);
        }
        ico_gs_signal(ICO_GS_EV_DEMO_END, p * 2 + (p == skip_part));
        stage(40 + p);
    }
}

static void opening(int skip_part)
{
    opening_parts(skip_part, 0);
}

/* --- every achievement ----------------------------------------------------------- */

/* How each of the 32 rows fires, from the test's side: the region table's
   flag (port/core/region.h ICO_AF_*), a pick-up, the Queen's flag, the
   ending.  The rows' order and ids are RetroAchievements' (the set's ids
   ascending) */
enum { K_FLAG, K_MACE, K_LIGHT, K_SWORD, K_QSWORD, K_QUEEN, K_END, K_MELON, K_MASTER };

typedef struct RowWant {
    unsigned ra_id, points;
    int kind;
    int slot; /* ICO_AF_*, -1 none */
} RowWant;

static const RowWant kRows[ICO_ACH_COUNT] = {
    {382734, 2, K_FLAG, ICO_AF_CAGE_FALL},
    {382735, 3, K_FLAG, ICO_AF_BRIDGE_INTRO},
    {382736, 5, K_FLAG, ICO_AF_TRUCK_BRIDGE},
    {382737, 5, K_FLAG, ICO_AF_STAIRS_BOMB},
    {382738, 3, K_FLAG, ICO_AF_GATE_ESCAPE},
    {382739, 2, K_FLAG, ICO_AF_GRAVE_WAY},
    {382740, 5, K_FLAG, ICO_AF_SHADOWS_IDOL},
    {382741, 2, K_FLAG, ICO_AF_WINDMILL_BRIDGE},
    {382742, 2, K_FLAG, ICO_AF_PLAZA_DOOR},
    {382743, 3, K_FLAG, ICO_AF_STONE_CHAIN},
    {382744, 3, K_FLAG, ICO_AF_RAMPART_L_IDOL},
    {382745, 10, K_SWORD, -1},
    {382746, 10, K_FLAG, ICO_AF_REFLECTOR_E},
    {382747, 3, K_FLAG, ICO_AF_DRAWBRIDGE_1},
    {382748, 3, K_FLAG, ICO_AF_SLUICE_DOOR},
    {382749, 5, K_MACE, ICO_AF_MACE},
    {382750, 10, K_LIGHT, ICO_AF_LIGHT_SWORD},
    {382751, 2, K_FLAG, ICO_AF_UNDERGROUND},
    {382752, 5, K_FLAG, ICO_AF_TOWER_BUMP},
    {382753, 2, K_FLAG, ICO_AF_TOWER_IDOL},
    {382754, 2, K_FLAG, ICO_AF_GATE_1},
    {382755, 3, K_FLAG, ICO_AF_GATE_2},
    {382756, 2, K_FLAG, ICO_AF_BOMB_PASSAGE},
    {382757, 10, K_FLAG, ICO_AF_REFLECTOR_W},
    {382758, 3, K_FLAG, ICO_AF_DRAWBRIDGE_2},
    {382759, 5, K_FLAG, ICO_AF_ROAD_FREEDOM},
    {382760, 10, K_QSWORD, ICO_AF_QUEEN_SWORD},
    {382761, 10, K_FLAG, ICO_AF_ALTAR_IDOL},
    {382762, 10, K_QUEEN, -1},
    {382763, 25, K_END, -1},
    {382764, 25, K_MELON, -1},
    {382765, 50, K_MASTER, -1},
};

#define ST_PLAY 11 /* st04a (GATE_1ST): a stage of play on every disc */

static int unlocked_count(void)
{
    int i, n = 0;

    for (i = 0; i < ico_ach_count(); i++) {
        n += ico_ach_state(i) == ICO_ACH_UNLOCKED;
    }
    return n;
}

static IcoAchState row(int i)
{
    return ico_ach_state(i);
}

static int row_key_count(int i)
{
    char key[48];

    snprintf(key, sizeof(key), "[unlocked.ra_%u]", kRows[i].ra_id);
    return file_count(key);
}

/* the flag the row needs on this disc, -1 none */
static int row_flag(int i)
{
    switch (kRows[i].kind) {
    case K_QUEEN:
        return R->gflag_queen_dead;
    case K_MELON:
        return R->gflag_beach_secret;
    default:
        return kRows[i].slot >= 0 ? R->ach_flags[kRows[i].slot] : -1;
    }
}

/* the row's scene is on this disc */
static int row_on_disc(int i)
{
    switch (kRows[i].kind) {
    case K_SWORD:
    case K_END:
    case K_MASTER:
        return 1;
    default:
        return row_flag(i) >= 0;
    }
}

/* the row's trigger: a fresh New Game (clear: a New Game+), a stage of
   play, the change; the flags of earlier rows stay on */
static void fire(int i, int clear)
{
    const int f = row_flag(i);

    g.game_clear = clear;
    switch (kRows[i].kind) {
    case K_SWORD:
        ico_gs_signal(ICO_GS_EV_WEAPON, 4);
        ticks(1);
        break;
    case K_END:
        ending(clear, 9 * 3600);
        break;
    case K_MASTER:
        ending(clear, 2 * 3600);
        break;
    default:
        if (f >= 0) {
            flag(f, 0);
            ticks(1);
            flag(f, 1);
            ticks(1);
        } else if (kRows[i].kind == K_LIGHT) {
            ico_gs_signal(ICO_GS_EV_WEAPON, 9); /* a disc without the light sword */
            ticks(1);
        }
        break;
    }
}

/* a second of calm play: the hold after a replacement of the game's state
   ends (ico_gs_state_replaced) */
static void settle(void)
{
    ticks(ico_gs_settle_ticks() + 1);
}

static void play(void)
{
    stage(ST_PLAY);
    settle();
    CHECK(ico_gs_settled());
}

static void each_start(const char *name)
{
    start(name);
    new_game();
    play();
}

static void test_each(void)
{
    int i, k, before;

    CHECK(ico_ach_count() == ICO_ACH_COUNT && ICO_ACH_COUNT == 32);
    for (i = 0; i < ICO_ACH_COUNT; i++) {
        CHECK(ico_ach_ra_id(i) == kRows[i].ra_id && ico_ach_points(i) == kRows[i].points);
        CHECK(ico_ach_find_ra(kRows[i].ra_id) == i && ico_ach_hidden(i) == 0);
        CHECK(ico_ach_on_disc(i) == row_on_disc(i));
        CHECK(ui_str_in(UI_LANG_EN, (UiStrId)ico_ach_title_str(i))[0] != '\0');
        CHECK(ico_ach_title_str(i) == UI_STR_ACH_FIRST + 2 * i &&
              ico_ach_desc_str(i) == UI_STR_ACH_FIRST + 2 * i + 1);
    }
    CHECK(ico_ach_ra_id(-1) == 0 && ico_ach_ra_id(ICO_ACH_COUNT) == 0 &&
          ico_ach_points(ICO_ACH_COUNT) == 0 && ico_ach_find_ra(1) == -1);
    CHECK(strcmp(ico_ach_id(0), "ra_382734") == 0 && ico_ach_find("ra_382765") == 31);

    /* each row on its own: locked, its trigger unlocks it and nothing else
       (the Mace's scene in a New Game is the light sword's in a New Game+:
       one flag, two rows), its record once */
    each_start("each");
    for (i = 0; i < ICO_ACH_COUNT; i++) {
        const int clear = kRows[i].kind == K_LIGHT || kRows[i].kind == K_MELON;

        before = unlocked_count();
        CHECK(row(i) == ICO_ACH_LOCKED);
        fire(i, clear);
        if (!row_on_disc(i)) {
            CHECK(row(i) == ICO_ACH_LOCKED && unlocked_count() == before);
            continue;
        }
        if (row(i) != ICO_ACH_UNLOCKED) {
            fprintf(stderr, "row %d (%u) did not unlock\n", i, kRows[i].ra_id);
        }
        CHECK(row(i) == ICO_ACH_UNLOCKED);
        CHECK(unlocked_count() == before + 1);
        CHECK(row_key_count(i) == 1);
        fire(i, clear);
        CHECK(row_key_count(i) == 1 && unlocked_count() == before + 1);
    }
    g.game_clear = 0;

    /* New Game only, New Game+ only */
    for (i = 0; i < ICO_ACH_COUNT; i++) {
        if (!row_on_disc(i) ||
            (kRows[i].kind != K_MACE && kRows[i].kind != K_LIGHT && kRows[i].kind != K_MELON)) {
            continue;
        }
        each_start("each_clear");
        fire(i, kRows[i].kind == K_MACE); /* the other kind of game */
        CHECK(row(i) == ICO_ACH_LOCKED);
        for (k = 0; k < ICO_ACH_COUNT; k++) {
            if (k != i && row(k) == ICO_ACH_UNLOCKED) {
                CHECK((kRows[k].kind == K_MACE || kRows[k].kind == K_LIGHT) &&
                      row_flag(k) == row_flag(i));
            }
        }
    }
    /* the light sword picked up unlocks it where the disc has it */
    each_start("each_light");
    ico_gs_signal(ICO_GS_EV_WEAPON, 8);
    ticks(1);
    CHECK(row(16) == (R->ach_flags[ICO_AF_LIGHT_SWORD] >= 0 ? ICO_ACH_UNLOCKED : ICO_ACH_LOCKED));
    /* the Queen's sword picked up */
    each_start("each_qsword");
    ico_gs_signal(ICO_GS_EV_WEAPON, 5);
    ticks(1);
    CHECK(row(26) == ICO_ACH_UNLOCKED && unlocked_count() == 1);
    /* another weapon is not the sword */
    each_start("each_stick");
    ico_gs_signal(ICO_GS_EV_WEAPON, 1);
    ticks(1);
    CHECK(unlocked_count() == 0);
    /* Master of the Castle: 2 h of play time, not a second more */
    each_start("each_master");
    ending(0, 2 * 3600 + 1);
    CHECK(row(31) == ICO_ACH_LOCKED && row(29) == ICO_ACH_UNLOCKED);
    ending(1, 2 * 3600);
    CHECK(row(31) == ICO_ACH_UNLOCKED);
}

/* the ending on a disc without its save step (end.c
   actEndLogoChk_ntscaug6jun26): the signal's tick asks for the title too, and
   the title is entered on a later one.  The rows are taken in the signal's
   own tick, so the title's hold does not cost them; in one tick with the
   title's entry only the clear count would rise */
static void test_ending_then_title(void)
{
    IcoAchStats a;

    each_start("ending_title");
    ending(0, 3600);
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, R->stage_title);
    stage(R->stage_title);
    CHECK(!ico_gs_settled());
    CHECK(row(29) == ICO_ACH_UNLOCKED && row(31) == ICO_ACH_UNLOCKED);
    ico_ach_stats(&a);
    CHECK(a.clears == 1 && ico_credits_unlocked());

    each_start("ending_with_title");
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, R->stage_title);
    g.stage_no = R->stage_title;
    ending(0, 3600);
    CHECK(row(29) == ICO_ACH_LOCKED && row(31) == ICO_ACH_LOCKED);
    ico_ach_stats(&a);
    CHECK(a.clears == 1);
}

/* developer mode, start_stage and the Extras credits suspend the rows for
   the rest of the run; yorda_safe does not */
static void test_suspended(void)
{
    const int f = R->ach_flags[ICO_AF_GATE_ESCAPE];

    each_start("suspended");
    ico_opt_set_developer_mode(1);
    flag(f, 1);
    ticks(1);
    CHECK(row(4) == ICO_ACH_LOCKED && s_pushes == 0 && file_count("[unlocked.") <= 0);
    /* switched off in the same run: still suspended */
    ico_opt_set_developer_mode(0);
    flag(f, 0);
    ticks(1);
    flag(f, 1);
    ticks(1);
    CHECK(row(4) == ICO_ACH_LOCKED);
    /* a new run without it: unlocks */
    new_game();
    play();
    flag(f, 0);
    ticks(1);
    flag(f, 1);
    ticks(1);
    CHECK(row(4) == ICO_ACH_UNLOCKED && file_count("[unlocked.ra_382738]") == 1);
    /* the Extras credits' playback of the ending */
    new_game();
    play();
    ico_credits_set_active(1);
    ending(0, 3600);
    CHECK(row(29) == ICO_ACH_LOCKED);
    ico_credits_set_active(0);
    ending(0, 3600);
    CHECK(row(29) == ICO_ACH_LOCKED);
    new_game();
    play();
    ending(0, 3600);
    CHECK(row(29) == ICO_ACH_UNLOCKED);
#ifndef _WIN32
    new_game();
    setenv("ICO_START_STAGE", "37", 1);
    play();
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    CHECK(row(11) == ICO_ACH_LOCKED);
    unsetenv("ICO_START_STAGE");
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    CHECK(row(11) == ICO_ACH_LOCKED); /* the run is still suspended */
    new_game();
    play();
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    CHECK(row(11) == ICO_ACH_UNLOCKED);
#endif
    /* yorda_safe is not an assist */
    each_start("yorda_safe");
    ico_opt_set_yorda_safe(1);
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    CHECK(row(11) == ICO_ACH_UNLOCKED && !ico_gs_run_suspended());
    ico_opt_set_yorda_safe(0);
}

/* --- the file -------------------------------------------------------------------- */

static void test_persistence(void)
{
    IcoAchStats a, b;
    int i;
    int states[ICO_ACH_COUNT];
    long long times[ICO_ACH_COUNT];
    unsigned int plays[ICO_ACH_COUNT];

    each_start("persist");
    g.mc_preview[PLAY] = 50 * 754;
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    ending(0, 754);
    ico_ach_flush();
    ico_ach_stats(&a);
    CHECK(a.clears == 1);
    for (i = 0; i < ICO_ACH_COUNT; i++) {
        states[i] = (int)ico_ach_state(i);
        times[i] = ico_ach_time(i);
        plays[i] = ico_ach_play_time(i);
    }
    CHECK(row(11) == ICO_ACH_UNLOCKED && ico_ach_time(11) == fixed_clock());
    CHECK(ico_ach_play_time(11) == 754 && ico_ach_time(0) == 0 && ico_ach_play_time(0) == 0);
    CHECK(file_count("[unlocked.ra_382745]") == 1 && file_count("[unlocked.ra_382763]") == 1);
    CHECK(file_count("time = \"2025-10-05T12:00:00Z\"") >= 2);
    CHECK(file_count("play_time = 754") >= 2 && file_count("version = 4") == 1);
    CHECK(file_count("clears = 1") == 1);

    /* read back */
    ico_config_reset(s_no_config, s_no_config);
    ico_ach_init(s_path);
    ico_ach_stats(&b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    for (i = 0; i < ICO_ACH_COUNT; i++) {
        CHECK((int)ico_ach_state(i) == states[i]);
        CHECK(ico_ach_time(i) == times[i]);
        CHECK(ico_ach_play_time(i) == plays[i]);
    }
    /* unlocked ones stay unlocked: no second record, no popup */
    s_pushes = 0;
    ico_gs_set_sampler(sampler);
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(2);
    CHECK(s_pushes == 0 && file_count("[unlocked.ra_382745]") == 1);
    /* a missing file is an empty record */
    remove(s_path);
    ico_ach_init(s_path);
    CHECK(row(11) == ICO_ACH_LOCKED);
}

/* The retired list's file (version 2, the port's own 30): its unlocks are
   dropped once at the first read, the counters and the save slots' run
   entries kept; the new version is written at once, so a second start
   drops nothing (the file's text is the proof: no [unlocked.*] of the old
   ids, version 3, the old counters' lines as they were) */
static void test_reset(void)
{
    static const char kOld[] = "version = 2\n"
                               "[stats]\n"
                               "enemies = 120\n"
                               "hand_ms = 4000000\n"
                               "saves = 9\n"
                               "clears = 4\n"
                               "couches = \"12,17\"\n"
                               "stages = \"00000000000000000000000000008804\"\n"
                               "[run]\n"
                               "slot_2_sum = 55\n"
                               "slot_2_fresh = true\n"
                               "slot_2_saves = 3\n"
                               "slot_2_enemies = 7\n"
                               "[unlocked.gate]\n"
                               "time = \"2025-10-05T12:00:00Z\"\n"
                               "play_time = 1\n"
                               "[unlocked.finish]\n"
                               "time = \"2025-10-05T12:00:00Z\"\n"
                               "play_time = 2\n"
                               "[unlocked.shore_secret]\n"
                               "time = \"2025-10-05T12:00:00Z\"\n"
                               "play_time = 3\n";
    IcoAchStats a;
    FILE *f;
    int i;

    snprintf(s_path, sizeof(s_path), "%s/reset.toml", s_dir);
    f = fopen(s_path, "wb");
    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    fputs(kOld, f);
    fclose(f);
    ico_config_reset(s_no_config, s_no_config);
    ico_ach_init(s_path);
    ico_ach_set_clock(fixed_clock);
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    CHECK(unlocked_count() == 0);
    ico_ach_stats(&a);
    CHECK(a.clears == 4);
    CHECK(file_count("[unlocked.") == 0 && file_count("version = 4") == 1);
    CHECK(file_count("enemies = 120") == 1 && file_count("hand_ms = 4000000") == 1);
    if (ico_region == ICO_REGION_PAL) {
        CHECK(file_count("stages = \"00000000000000000000000000008804\"") == 1);
    }
    /* the run entry answers its save (European keys: the European disc) */
    CHECK(ico_ach_slot_loaded(2, 55u) == (ico_region == ICO_REGION_PAL));
    /* the credits stay unlocked for a player who saw the ending */
    CHECK(ico_credits_unlocked());
    /* a second start: nothing to drop, the record as it was */
    ico_ach_init(s_path);
    CHECK(unlocked_count() == 0 && file_count("version = 4") == 1);
    /* a new unlock after the reset is the new list's */
    play();
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    CHECK(file_count("[unlocked.ra_382745]") == 1);
    ico_ach_init(s_path);
    for (i = 0; i < ICO_ACH_COUNT; i++) {
        CHECK(row(i) == (i == 11 ? ICO_ACH_UNLOCKED : ICO_ACH_LOCKED));
    }
    /* a file of version 1 (no version key) is the old list's too */
    f = fopen(s_path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fputs("[stats]\nclears = 1\n[unlocked.queen]\ntime = \"2025-10-05T12:00:00Z\"\n", f);
        fclose(f);
    }
    ico_ach_reread_file();
    ico_ach_init(s_path);
    CHECK(unlocked_count() == 0 && file_count("[unlocked.") == 0);

    /* version 3 (whose builds also unlocked from a loaded game's flags):
       its local unlocks go once, the account's carried ones stay, the
       counters stay */
    f = fopen(s_path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fputs("version = 3\n"
              "[stats]\n"
              "clears = 2\n"
              "[unlocked.ra_382735]\n"
              "time = \"2025-10-05T12:00:00Z\"\n"
              "play_time = 1147\n"
              "[unlocked.ra_382734]\n"
              "time = \"2025-10-05T12:00:00Z\"\n"
              "play_time = 0\n"
              "account = true\n"
              "[unlocked.ra_382738]\n"
              "time = \"2025-10-05T12:00:00Z\"\n"
              "play_time = 1147\n"
              "account = false\n",
              f);
        fclose(f);
    }
    ico_ach_reread_file();
    ico_ach_init(s_path);
    CHECK(unlocked_count() == 1 && row(0) == ICO_ACH_UNLOCKED && ico_ach_from_account(0));
    CHECK(row(1) == ICO_ACH_LOCKED && row(4) == ICO_ACH_LOCKED);
    ico_ach_stats(&a);
    CHECK(a.clears == 2);
    CHECK(file_count("[unlocked.ra_382734]") == 1 && file_count("[unlocked.ra_382735]") == 0 &&
          file_count("[unlocked.ra_382738]") == 0 && file_count("version = 4") == 1);
    /* once: a second start keeps the record as it is */
    ico_ach_init(s_path);
    CHECK(unlocked_count() == 1 && row(0) == ICO_ACH_UNLOCKED);
}

/* --- an ending an earlier version did not count ------------------------------------ */

/* the visited set with END alone: stage 63 on the European disc, 61 on the
   others (literals, not read from the region table) */
static const char *end_bit(int region)
{
    return region == ICO_REGION_PAL ? "00000000000000008000000000000000"
                                    : "00000000000000002000000000000000";
}

/* a file of the current version with these lines, then a start that reads it */
static void visit_start(const char *body)
{
    FILE *f;

    start("visit");
    ico_ach_writer_idle();
    f = fopen(s_path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fprintf(f, "version = 4\n%s", body);
        fclose(f);
    }
    ico_ach_reread_file();
    ico_ach_init(s_path);
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    s_pushes = 0;
    fresh_world();
}

/* this disc's visited set in the file has END */
static int end_in_file(void)
{
    char key[64];
    const char *v;
    IcoToml *t;
    unsigned long long lo = 0;

    ico_ach_flush();
    t = ico_toml_load(s_path);
    if (t == NULL) {
        return -1;
    }
    snprintf(key, sizeof(key), "stats.stages%s", R->key_suffix);
    v = ico_toml_get(t, key);
    if (v != NULL && strlen(v) == 32) {
        lo = strtoull(v + 16, NULL, 16);
    }
    ico_toml_free(t);
    return (lo >> (ico_region == ICO_REGION_PAL ? 63 : 61)) & 1u;
}

/* The North American disc's and the August 2001 preview's ending gave no
   signal in earlier versions: a file that has END visited there and no
   ending counted gets the clear count and the port's own You Were There,
   once and with no popup.  Not Master of the Castle, not on another disc,
   not from another disc's set, and END is never marked by developer mode,
   start_stage or the Extras credits */
static void test_ending_from_visit(void)
{
    const int counted = ico_region == ICO_REGION_NTSC || ico_region == ICO_REGION_AUG6;
    char body[1024];
    size_t n;
    IcoAchStats a;
    int r;

    snprintf(body, sizeof(body), "[stats]\nclears = 0\nstages%s = \"%s\"\n", R->key_suffix,
             end_bit(ico_region));
    visit_start(body);
    ico_ach_stats(&a);
    CHECK(a.clears == (unsigned)counted && ico_credits_unlocked() == counted);
    CHECK(row(29) == (counted ? ICO_ACH_UNLOCKED : ICO_ACH_LOCKED));
    CHECK(unlocked_count() == counted && row(31) == ICO_ACH_LOCKED);
    CHECK(!ico_ach_from_account(29) && ico_ach_time(29) == (counted ? fixed_clock() : 0));
    ticks(200);
    CHECK(s_pushes == 0 && ico_ach_pending_popups() == 0);
    ico_ach_flush();
    CHECK(file_count("[unlocked.ra_382763]") == counted && file_count("clears = 1") == counted);
    /* the next start: nothing more, the count as it is */
    ico_ach_init(s_path);
    ico_ach_stats(&a);
    CHECK(a.clears == (unsigned)counted && unlocked_count() == counted);
    CHECK(file_count("[unlocked.") == counted);

    /* an ending counted already: nothing is added */
    snprintf(body, sizeof(body), "[stats]\nclears = 2\nstages%s = \"%s\"\n", R->key_suffix,
             end_bit(ico_region));
    visit_start(body);
    ico_ach_stats(&a);
    CHECK(a.clears == 2 && unlocked_count() == 0);

    /* You Were There there already (the account's): kept as it is */
    snprintf(body, sizeof(body),
             "[stats]\nstages%s = \"%s\"\n[unlocked.ra_382763]\n"
             "time = \"2025-01-01T00:00:00Z\"\nplay_time = 0\naccount = true\n",
             R->key_suffix, end_bit(ico_region));
    visit_start(body);
    ico_ach_stats(&a);
    CHECK(a.clears == (unsigned)counted && row(29) == ICO_ACH_UNLOCKED);
    CHECK(ico_ach_from_account(29) && ico_ach_time(29) == 1735689600LL);

    /* every stage but END, and every other disc's END */
    n = (size_t)snprintf(body, sizeof(body), "[stats]\nstages%s = \"000003ff%s\"\n", R->key_suffix,
                         ico_region == ICO_REGION_PAL ? "ffffffff7fffffffffffffff"
                                                      : "ffffffffdfffffffffffffff");
    for (r = 0; r < ICO_REGION_COUNT; r++) {
        if (r != ico_region) {
            n += (size_t)snprintf(body + n, sizeof(body) - n, "stages%s = \"%s\"\n",
                                  ico_region_at(r)->key_suffix, end_bit(r));
        }
    }
    CHECK(n < sizeof(body));
    visit_start(body);
    ico_ach_stats(&a);
    CHECK(a.clears == 0 && unlocked_count() == 0 && !ico_credits_unlocked());

    /* what may not mark END: developer mode (and the rest of its run), the
       Extras credits, start_stage; play does */
    each_start("visit_marks");
    ico_opt_set_developer_mode(1);
    stage(R->stage_end);
    ico_opt_set_developer_mode(0);
    stage(R->stage_end);
    CHECK(end_in_file() == 0);
    new_game();
    play();
    ico_credits_set_active(1);
    stage(R->stage_end);
    ico_credits_set_active(0);
    CHECK(end_in_file() == 0);
#ifndef _WIN32
    new_game();
    play();
    setenv("ICO_START_STAGE", "37", 1);
    stage(R->stage_end);
    unsetenv("ICO_START_STAGE");
    CHECK(end_in_file() == 0);
#endif
    new_game();
    play();
    stage(R->stage_end);
    CHECK(end_in_file() == 1);
    remove(s_path);
}

/* --- the game's state replaced: only play counts --------------------------------- */

/* The ways a game's state is replaced, as the view sees each (the owner's
   rule: a row unlocks only on what happens in play, never from a loaded
   game).  Each leaves a flag already up (the loaded game's) and, with
   sword, a pick-up signal (a weapon the loaded game puts in his hand). */
enum {
    E_STATE,     /* a save state's exact load: ico_gs_rebaseline */
    E_CKPT,      /* a save state's checkpoint way: state_checkpoint_live.c, a stage switch */
    E_CARD,      /* a memory card's Continue or Load: la_load_processing, then the stage */
    E_NEW_GAME,  /* New Game */
    E_TITLE,     /* End Game: the title, a card loaded there, then play */
    E_GAME_OVER, /* a game over: the checkpoint's restart */
    E_DISC,      /* another disc selected */
    E_BOOT,      /* the first ticks after the start */
    E_COUNT
};

static const char *const kEntry[E_COUNT] = {"state", "checkpoint", "card", "new game",
                                            "title", "game over",  "disc", "boot"};

/* the replacement, with flag f (-1 none) up and, with sword, the pick-up */
static void replace_state(int e, int f, int sword)
{
    switch (e) {
    case E_STATE:
        /* as state_host.c's load: the view rebased, then the tracker's
           hook (the port's list has no block in a state: its unlocks and
           the file are not rewound by a load) */
        if (f >= 0) {
            flag(f, 1);
        }
        ico_gs_rebaseline();
        ico_ach_host_state_loaded(ico_gs_ticks());
        break;
    case E_CKPT:
        ico_gs_state_replaced("the test's checkpoint");
        if (f >= 0) {
            flag(f, 1);
        }
        g.stage_no = ST_OTHER;
        g.system_status[6] = 1; /* the stage switch it asks for */
        ticks(1);
        g.system_status[6] = 0;
        break;
    case E_CARD:
        g.layout = R->layout_load;
        ticks(1);
        if (f >= 0) {
            flag(f, 1);
        }
        ticks(3);
        g.layout = R->layout_play;
        g.stage_no = ST_OTHER;
        break;
    case E_NEW_GAME:
        g.stage_no = R->stage_title;
        flag(R->gflag_new_game, 0);
        ticks(1);
        flag(R->gflag_new_game, 1);
        if (f >= 0) {
            flag(f, 1);
        }
        ticks(1);
        g.stage_no = ST_PLAY;
        break;
    case E_TITLE:
        g.stage_no = R->stage_title;
        ticks(2);
        if (f >= 0) {
            flag(f, 1);
        }
        ticks(1);
        g.stage_no = ST_PLAY;
        break;
    case E_GAME_OVER:
        g.gameover_flag = 1;
        ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
        ticks(3);
        if (f >= 0) {
            flag(f, 1);
        }
        ticks(1);
        g.gameover_flag = 0;
        ico_gs_signal(ICO_GS_EV_STAGE_ENTER, ST_PLAY);
        break;
    case E_DISC: {
        const int me = ico_region;

        ico_region = me == 0 ? 1 : 0;
        ticks(1);
        ico_region = me;
        if (f >= 0) {
            flag(f, 1);
        }
        break;
    }
    case E_BOOT:
        ico_gs_reset();
        ico_gs_set_sampler(sampler);
        ticks(1);
        if (f >= 0) {
            flag(f, 1);
        }
        break;
    default:
        break;
    }
    if (sword) {
        ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    }
    ticks(1);
}

static void test_replaced(void)
{
    int e, i;

    for (e = 0; e < E_COUNT; e++) {
        /* every flag row a game from New Game can give: up in the loaded
           game, nothing; up again in play after the hold, unlocked */
        for (i = 0; i < ICO_ACH_COUNT; i++) {
            const int f = row_flag(i);

            if (!row_on_disc(i) || f < 0 || kRows[i].kind == K_LIGHT || kRows[i].kind == K_MELON) {
                continue;
            }
            each_start("replaced");
            replace_state(e, f, 0);
            CHECK(!ico_gs_settled());
            settle();
            CHECK(ico_gs_settled());
            if (row(i) != ICO_ACH_LOCKED || unlocked_count() != 0) {
                fprintf(stderr, "%s: row %d (%u) unlocked from the loaded game\n", kEntry[e], i,
                        kRows[i].ra_id);
            }
            CHECK(row(i) == ICO_ACH_LOCKED && unlocked_count() == 0);
            flag(f, 0);
            ticks(1);
            flag(f, 1);
            ticks(1);
            CHECK(row(i) == ICO_ACH_UNLOCKED);
        }
        /* the sword in the loaded game's hand: nothing; picked up in play:
           Riddle of Steel */
        each_start("replaced_sword");
        replace_state(e, -1, 1);
        settle();
        CHECK(row(11) == ICO_ACH_LOCKED);
        ico_gs_signal(ICO_GS_EV_WEAPON, 4);
        ticks(1);
        CHECK(row(11) == ICO_ACH_UNLOCKED);
        /* the ending's signal inside the hold (a state loaded at the
           ending): nothing; the next ending in play counts */
        each_start("replaced_end");
        replace_state(e, -1, 0);
        ending(0, 3600);
        CHECK(row(29) == ICO_ACH_LOCKED);
        settle();
        ending(0, 3600);
        CHECK(row(29) == ICO_ACH_UNLOCKED && row(31) == ICO_ACH_UNLOCKED);
    }
    /* the owner's case: a checkpoint state whose flags (Fly Away, End of
       All Hope, Property Damage) are up unlocks none of them; Moonlit Girl
       raised in play afterwards does */
    each_start("replaced_owner");
    ico_gs_state_replaced("the test's checkpoint");
    flag(R->ach_flags[ICO_AF_BRIDGE_INTRO], 1);
    flag(R->ach_flags[ICO_AF_GATE_ESCAPE], 1);
    ticks(1);
    g.stage_no = ST_OTHER;
    flag(R->ach_flags[ICO_AF_STAIRS_BOMB], 1);
    ticks(1);
    settle();
    CHECK(unlocked_count() == 0);
    flag(R->ach_flags[ICO_AF_CAGE_FALL], 1);
    ticks(1);
    CHECK(row(0) == ICO_ACH_UNLOCKED && unlocked_count() == 1);
    /* a stage change in play is not a replacement: the next room's rise counts at once */
    stage(ST_PLAY);
    flag(R->ach_flags[ICO_AF_GRAVE_WAY], 1);
    ticks(1);
    CHECK(ico_gs_settled() && row(5) == ICO_ACH_UNLOCKED);
}

/* --- one unlock, one popup ------------------------------------------------------- */

static int remote(unsigned id)
{
    return ico_ach_remote_unlocked(id, "Server title", "Server text");
}

/* the server's text for one id (the port's popup of a row uses it when the
   set gives one) */
static int remote_text(unsigned ra_id, char *title, size_t title_n, char *desc, size_t desc_n)
{
    if (ra_id != 382755) {
        return 0;
    }
    snprintf(title, title_n, "Second gate, server");
    snprintf(desc, desc_n, "The server's words");
    return 1;
}

/* The port first, RetroAchievements' notice within ICO_ACH_PAIR_SECONDS:
   one popup (the port's); after the window: a second.  RetroAchievements
   first: its popup, the row unlocked locally from the account, the port's
   own condition later shows nothing.  Only RetroAchievements, or an id the
   list has not: one popup each.  The popup queue full: offered again.  The
   port's popup is the server's text when the set gives one. */
static void test_pairing(void)
{
    each_start("pairing");
    CHECK(ICO_ACH_PAIR_SECONDS == 60);
    CHECK(ico_ach_pair_ticks() == 60 * ico_gs_tick_hz());
    s_pushes = 0;
    flag(R->ach_flags[ICO_AF_GATE_ESCAPE], 1);
    ticks(1);
    CHECK(s_pushes == 1 && row(4) == ICO_ACH_UNLOCKED);
    ticks(10);
    CHECK(remote(382738) == 0 && s_pushes == 1);
    /* the window's edge: still one */
    flag(R->gflag_queen_dead, 1);
    ticks(ico_ach_popup_gap_ticks() + 1);
    CHECK(s_pushes == 2 && row(28) == ICO_ACH_UNLOCKED);
    ticks(ico_ach_pair_ticks() - ico_ach_popup_gap_ticks() - 1);
    CHECK(remote(382762) == 0 && s_pushes == 2);
    /* past the window: RetroAchievements' notice shows too */
    flag(R->ach_flags[ICO_AF_GRAVE_WAY], 1);
    ticks(1);
    CHECK(s_pushes == 3);
    ticks(ico_ach_pair_ticks() + 1);
    CHECK(remote(382739) == 0 && s_pushes == 4);
    /* RetroAchievements first: its popup, the row unlocked from the
       account; the port's condition later, near or far: nothing */
    CHECK(remote(382745) == 0 && s_pushes == 5 && strcmp(s_last_title, "Server title") == 0);
    CHECK(row(11) == ICO_ACH_UNLOCKED && ico_ach_from_account(11));
    ticks(5);
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(s_pushes == 5 && ico_ach_pending_popups() == 0);
    /* only RetroAchievements (a disc or a moment the port missed), and an
       id the list has not: one popup each */
    CHECK(remote(382734) == 0 && remote(1) == 0 && s_pushes == 7);
    CHECK(row(0) == ICO_ACH_UNLOCKED && ico_ach_from_account(0));
    /* the popup queue full: offered again, not yet unlocked */
    s_push_full = 1;
    CHECK(remote(382735) == -1 && row(1) == ICO_ACH_LOCKED);
    s_push_full = 0;
    CHECK(remote(382735) == 0 && s_pushes == 8 && row(1) == ICO_ACH_UNLOCKED);
    /* the port's popup in the server's words when the set gives them */
    ico_ach_set_remote_text(remote_text);
    flag(R->ach_flags[ICO_AF_GATE_2], 1);
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(s_pushes == 9 && strcmp(s_last_title, "Second gate, server") == 0 &&
          strcmp(s_last_body, "The server's words") == 0);
    ico_ach_set_remote_text(NULL);
}

/* --- the opening's parts (the run's record, no achievement) ------------------ */

static void test_opening(void)
{
    int p;

    start("opening");
    for (p = 1; p <= ICO_GS_OPENING_PARTS; p++) {
        /* each part skipped on its own: recorded, with a part unseen too */
        new_game();
        opening(p);
        CHECK(ico_gs_run_opening_skipped() == 1);
        new_game();
        opening_parts(0, 0x1Fu & ~(1u << (p - 1)));
        CHECK(ico_gs_run_opening_parts() == (0x1Fu & ~(1u << (p - 1))));
    }
    new_game();
    opening_parts(0, 0x0Fu);
    opening_parts(0, 0x10u);
    CHECK(ico_gs_run_opening_parts() == 0x1Fu && ico_gs_run_opening_skipped() == 0);
}

/* --- run state per save slot ------------------------------------------------------- */

static void save_slot(int slot, unsigned int sum)
{
    ico_ach_slot_saved(slot, sum);
}

static void test_run_slots(void)
{
    IcoGsRun r;

    start("runslots");
    new_game();
    opening_parts(0, 0x07u);
    g.stage_no = ST_PLAY;
    ico_gs_signal(ICO_GS_EV_YORDA_GRABBED, 5);
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    ticks(1);
    save_slot(3, 0xFFFFFFF0u);
    CHECK(file_count("slot_3_sum = 4294967280") == 1);
    CHECK(file_count("slot_3_fresh = true") == 1);
    CHECK(file_count("slot_3_captures = 1") == 1);
    CHECK(file_count("slot_3_game_overs = 2") == 1);

    /* another save in slot 4 after more play */
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    ticks(1);
    save_slot(4, 77u);

    /* quit and continue: a new process reads the file, the load restores */
    ico_config_reset(s_no_config, s_no_config);
    ico_ach_reset(s_path);
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    CHECK(ico_gs_run_fresh() == 0 && ico_gs_run_captures() == 0);
    g.layout = R->layout_load; /* la_load_processing */
    ticks(1);
    g.layout = R->layout_play;
    ticks(1);
    CHECK(ico_ach_slot_loaded(3, 0xFFFFFFF0u) == 1);
    ico_gs_run_get(&r);
    CHECK(r.fresh == 1 && r.captures == 1 && r.game_overs == 2);
    CHECK(r.opening_parts == 0x07u && r.opening_skipped == 0 && r.suspended == 0);
    ticks(3);
    CHECK(ico_gs_run_fresh() == 1 && ico_gs_run_game_overs() == 2);
    /* slot 4's run is its own */
    CHECK(ico_ach_slot_loaded(4, 77u) == 1);
    CHECK(ico_gs_run_game_overs() == 3);
    /* a save with another checksum, or no entry, restores nothing */
    memset(&r, 0, sizeof(r));
    ico_gs_run_set(&r);
    CHECK(ico_ach_slot_loaded(3, 0x1234u) == 0);
    CHECK(ico_ach_slot_loaded(9, 0u) == 0);
    CHECK(ico_ach_slot_loaded(-1, 0u) == 0);
    CHECK(ico_gs_run_fresh() == 0);

    CHECK(ico_ach_slot_loaded(4, 77u) == 1);

    /* a skipped part and a suspended run are kept too */
    start("runslots2");
    new_game();
    opening(2);
    ico_opt_set_developer_mode(1);
    ticks(1);
    save_slot(0, 1u);
    ico_opt_set_developer_mode(0);
    ico_ach_reset(s_path);
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    CHECK(ico_ach_slot_loaded(0, 1u) == 1);
    ico_gs_run_get(&r);
    CHECK(r.opening_skipped == 1 && r.suspended == 1 && r.fresh == 1);

    /* New Game after loading slot 0 clears that slot's entry */
    new_game();
    CHECK(ico_gs_run_fresh() == 1 && ico_gs_run_opening_parts() == 0);
    CHECK(ico_ach_slot_loaded(0, 1u) == 0);
    /* and the next save there writes the new run */
    save_slot(0, 2u);
    CHECK(ico_ach_slot_loaded(0, 2u) == 1);
    CHECK(ico_gs_run_fresh() == 1 && ico_gs_run_opening_skipped() == 0);
    /* a New Game that followed no load clears nothing: slot 4 stays */
    start("runslots3");
    save_slot(4, 5u);
    ico_ach_reset(s_path);
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    new_game();
    CHECK(ico_ach_slot_loaded(4, 5u) == 1);
    /* a clean run saved, the process restarted, the game continued to its
       ending */
    start("runslots4");
    new_game();
    save_slot(6, 9u);
    ico_ach_reset(s_path);
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    CHECK(ico_ach_slot_loaded(6, 9u) == 1 && ico_gs_run_fresh() == 1);
}

/* The journey's saves and enemies defeated (the pause menu's lines): counted
   in the run as the session counts them, reset at the title and by a New
   Game, written with the slot (the save that writes it included) and
   restored by its load */
static void test_run_counts(void)
{
    IcoGsRun r;

    start("runcounts");
    new_game();
    g.stage_no = ST_PLAY;
    ticks(1);
    kills(3);
    CHECK(ico_gs_run_enemies() == 3 && ico_gs_enemies_killed() == 3);
    CHECK(ico_gs_run_saves() == 0);
    /* la_save_processing writes the slot, then "File saved." comes up */
    save_slot(2, 11u);
    save_on(329);
    CHECK(ico_gs_run_saves() == 1 && ico_gs_saves() == 1);
    CHECK(file_count("slot_2_saves = 1") == 1);
    CHECK(file_count("slot_2_enemies = 3") == 1);
    ico_gs_run_get(&r);
    CHECK(r.saves == 1 && r.enemies == 3);
    save_slot(2, 12u);
    save_on(329);
    CHECK(ico_gs_run_saves() == 2 && file_count("slot_2_saves = 2") == 1);

    /* quit and continue: the load restores the slot's counts, play goes on
       from them */
    ico_ach_reset(s_path);
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    CHECK(ico_gs_run_saves() == 0 && ico_gs_run_enemies() == 0);
    CHECK(ico_ach_slot_loaded(2, 12u) == 1);
    CHECK(ico_gs_run_saves() == 2 && ico_gs_run_enemies() == 3);
    kills(1);
    CHECK(ico_gs_run_enemies() == 4);

    /* the title ends the run; the session's counts stay */
    stage(R->stage_title);
    CHECK(ico_gs_run_saves() == 0 && ico_gs_run_enemies() == 0);
    CHECK(ico_gs_saves() == 0 && ico_gs_enemies_killed() == 1);
    /* a New Game starts from nothing */
    new_game();
    g.stage_no = ST_PLAY;
    ticks(1);
    kills(2);
    save_on(331);
    CHECK(ico_gs_run_saves() == 1 && ico_gs_run_enemies() == 2);
    new_game();
    CHECK(ico_gs_run_saves() == 0 && ico_gs_run_enemies() == 0);

    /* a run set without them has none */
    memset(&r, 0, sizeof(r));
    r.captures = 1;
    ico_gs_run_set(&r);
    CHECK(ico_gs_run_saves() == 0 && ico_gs_run_enemies() == 0 && ico_gs_run_captures() == 1);

    CHECK(!ico_gs_run_partial());

    /* a slot saved before v0.4.0 (no saves or enemies keys): the run is
       partial, the flag kept across a save and its load, cleared by a New
       Game */
    {
        IcoToml *t;

        ico_ach_reread_file(); /* the edit below is to the file on disk */
        t = ico_toml_load(s_path);
        CHECK(t != NULL);
        if (t != NULL) {
            char key[64];

            /* the selected disc's keys (run.slot_7_*, run.jpn_slot_7_*) */
            snprintf(key, sizeof(key), "run.%sslot_7_sum", ico_region_cur()->key_prefix);
            ico_toml_set_int(t, key, 70);
            snprintf(key, sizeof(key), "run.%sslot_7_captures", ico_region_cur()->key_prefix);
            ico_toml_set_int(t, key, 2);
            snprintf(key, sizeof(key), "run.%sslot_7_game_overs", ico_region_cur()->key_prefix);
            ico_toml_set_int(t, key, 4);
            CHECK(ico_toml_save(t, s_path) == 0);
            ico_toml_free(t);
        }
        CHECK(ico_ach_slot_loaded(7, 70u) == 1);
        CHECK(ico_gs_run_partial() && ico_gs_run_captures() == 2 && ico_gs_run_game_overs() == 4);
        save_slot(7, 71u);
        CHECK(file_count("slot_7_partial = true") == 1);
        ico_ach_reset(s_path);
        ico_gs_set_sampler(sampler);
        fresh_world();
        ticks(1);
        CHECK(!ico_gs_run_partial());
        CHECK(ico_ach_slot_loaded(7, 71u) == 1 && ico_gs_run_partial());
        /* a save with no entry at all: nothing known, partial too */
        memset(&r, 0, sizeof(r));
        ico_gs_run_set(&r);
        CHECK(ico_ach_slot_loaded(8, 5u) == 0 && ico_gs_run_partial());
        CHECK(ico_ach_slot_loaded(7, 71u) == 1);
        new_game();
        CHECK(!ico_gs_run_partial());
        g.stage_no = ST_PLAY;
        ticks(1);
        save_slot(7, 72u);
        CHECK(ico_ach_slot_loaded(7, 72u) == 1 && !ico_gs_run_partial());
    }
}

/* --- the account's unlocks ------------------------------------------------------- */

/* The owner's rule: what RetroAchievements has unlocked for the signed-in
   account is unlocked in the port's list too (ra_host.c hands the ids over
   at the set's load): with the account's time, play time 0, no popup, one
   write and one log line; ids the list has not are ignored, rows already
   unlocked keep their own record; a second hand-over (another load, another
   account) adds nothing and writes nothing.  An unlock now (the notice)
   unlocks the row too, with one popup.  The marks survive a restart (a
   sign-out changes nothing in the file). */
static void test_carry(void)
{
    static const unsigned kIds[4] = {382734, 382745, 999, 382738};
    static const long long kTimes[4] = {1700000000LL, 0, 5, 1700000100LL};
    unsigned int sub0, wr0, rep0, sub, wr, rep;
    const int f = R->ach_flags[ICO_AF_GATE_ESCAPE];

    each_start("carry");
    /* row 4 (Explosive Entrance) earned here first: kept as the port's */
    flag(f, 1);
    ticks(ico_ach_popup_gap_ticks() + 1);
    CHECK(row(4) == ICO_ACH_UNLOCKED && !ico_ach_from_account(4));
    s_pushes = 0;
    ico_ach_writer_idle();
    ico_ach_writer_counts(&sub0, &wr0, &rep0);
    CHECK(ico_ach_account_unlocks(kIds, kTimes, 4) == 2);
    ico_ach_writer_idle();
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 1);
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(s_pushes == 0 && ico_ach_pending_popups() == 0);
    CHECK(row(0) == ICO_ACH_UNLOCKED && ico_ach_from_account(0) &&
          ico_ach_time(0) == 1700000000LL && ico_ach_play_time(0) == 0);
    CHECK(row(11) == ICO_ACH_UNLOCKED && ico_ach_from_account(11) &&
          ico_ach_time(11) == fixed_clock());
    CHECK(!ico_ach_from_account(4) && ico_ach_time(4) == fixed_clock());
    CHECK(file_count("account = true") == 2 && file_count("[unlocked.ra_382734]") == 1);
    /* again: nothing new, nothing written */
    CHECK(ico_ach_account_unlocks(kIds, kTimes, 4) == 0);
    ico_ach_writer_idle();
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 1);
    /* the port's own condition for a carried row: no popup */
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(s_pushes == 0);
    /* an unlock on the account now: one popup, the row unlocked locally */
    CHECK(ico_ach_remote_unlocked(382762, "Long Live the Queen", "Server text") == 0);
    CHECK(s_pushes == 1 && row(28) == ICO_ACH_UNLOCKED && ico_ach_from_account(28));
    flag(R->gflag_queen_dead, 1);
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(s_pushes == 1);
    /* a restart (signed out or not): the marks stay */
    ico_ach_flush();
    ico_ach_init(s_path);
    CHECK(row(0) == ICO_ACH_UNLOCKED && ico_ach_from_account(0) && ico_ach_time(0) == 1700000000LL);
    CHECK(row(28) == ICO_ACH_UNLOCKED && ico_ach_from_account(28));
    CHECK(row(4) == ICO_ACH_UNLOCKED && !ico_ach_from_account(4));
    CHECK(ico_ach_account_unlocks(NULL, NULL, 0) == 0);
}

/* --- the discs ------------------------------------------------------------------- */

/* The file holds every disc: each disc's visited stages and per-slot runs
   are its own keys, the unlocks one set for the player (RetroAchievements'
   ids carry no disc).  The selected disc reads and writes its keys; the
   other disc's stay as the file has them.  The popup gap is 5 s of Main
   ticks: 125 at 25 Hz, 150 at 30 Hz. */
static void test_discs(void)
{
    const int me = ico_region;
    const int other = me == 0 ? 1 : 0;
    const char *meSfx = ico_region_at(me)->key_suffix;
    const char *otherSfx = ico_region_at(other)->key_suffix;
    const char *mePfx = ico_region_at(me)->key_prefix;
    const char *otherPfx = ico_region_at(other)->key_prefix;
    char key[96];
    char want[128];
    IcoToml *t;

    each_start("discs");
    CHECK(ico_gs_tick_hz() == 25 && ico_ach_popup_gap_ticks() == 125);
    g.system_status[0] = 0;
    ticks(1);
    CHECK(ico_gs_tick_hz() == 30 && ico_ach_popup_gap_ticks() == 150);
    s_pushes = 0;
    flag(R->ach_flags[ICO_AF_GATE_ESCAPE], 1); /* shown now */
    ticks(1);
    flag(R->ach_flags[ICO_AF_GRAVE_WAY], 1); /* waits the gap */
    ticks(1);
    CHECK(s_pushes == 1 && ico_ach_pending_popups() == 1);
    ticks(150 - 2);
    CHECK(s_pushes == 1);
    ticks(1);
    CHECK(s_pushes == 2 && ico_ach_pending_popups() == 0);
    g.system_status[0] = 1;

    /* the file as the other disc left it: its visited set (stage 0), a run
       in its slot 3, an unlock */
    snprintf(s_path, sizeof(s_path), "%s/discs.toml", s_dir);
    ico_ach_writer_idle();
    remove(s_path);
    t = ico_toml_parse("");
    CHECK(t != NULL);
    if (t == NULL) {
        return;
    }
    ico_toml_set_int(t, "version", 4);
    snprintf(key, sizeof(key), "stats.stages%s", otherSfx);
    ico_toml_set_string(t, key, "00000000000000000000000000000001");
    snprintf(key, sizeof(key), "run.%sslot_3_sum", otherPfx);
    ico_toml_set_int(t, key, 4660);
    snprintf(key, sizeof(key), "run.%sslot_3_captures", otherPfx);
    ico_toml_set_int(t, key, 2);
    ico_toml_set_string(t, "unlocked.ra_382738.time", "2025-10-05T12:00:00Z");
    ico_toml_set_int(t, "unlocked.ra_382738.play_time", 1);
    CHECK(ico_toml_save(t, s_path) == 0);
    ico_toml_free(t);

    ico_config_reset(s_no_config, s_no_config);
    ico_ach_init(s_path);
    ico_ach_set_clock(fixed_clock);
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    s_pushes = 0;
    fresh_world(); /* stage 2 */
    ticks(1);
    /* one set of unlocks: the other disc's is this disc's too */
    CHECK(row(4) == ICO_ACH_UNLOCKED);
    play();
    flag(R->ach_flags[ICO_AF_GATE_ESCAPE], 1);
    ticks(2);
    CHECK(s_pushes == 0);
    /* the other disc's slot 3 is not this disc's slot 3 */
    CHECK(ico_ach_slot_loaded(3, 4660u) == 0);
    save_slot(5, 85u);
    ico_ach_flush();
    snprintf(want, sizeof(want), "\nstages%s = \"00000000000000000000000000000001\"", otherSfx);
    CHECK(file_count(want) == 1);
    snprintf(want, sizeof(want), "\nstages%s = \"", meSfx);
    CHECK(file_count(want) == 1);
    snprintf(want, sizeof(want), "\n%sslot_5_sum = 85", mePfx);
    CHECK(file_count(want) == 1);
    snprintf(want, sizeof(want), "\n%sslot_3_sum = 4660", otherPfx);
    CHECK(file_count(want) == 1);
    snprintf(want, sizeof(want), "\n%sslot_5_sum", otherPfx);
    CHECK(file_count(want) == 0);
    CHECK(file_count("[unlocked.ra_382738]") == 1 && file_count("version = 4") == 1);
    CHECK(file_count("unlocked.jpn") == 0 && file_count("_jpn]") == 0);

    /* the other disc reads its own: its slot 3 answers, this disc's slot 5
       does not, and its set is its own (stage 0, then 3: 0x9) */
    ico_region = other;
    ico_ach_init(s_path);
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    fresh_world();
    g.stage_no = 3;
    ticks(1);
    CHECK(ico_ach_slot_loaded(3, 4660u) == 1 && ico_gs_run_captures() == 2);
    CHECK(ico_ach_slot_loaded(5, 85u) == 0);
    ico_ach_flush();
    snprintf(want, sizeof(want), "\nstages%s = \"00000000000000000000000000000009\"", otherSfx);
    CHECK(file_count(want) == 1);
    CHECK(file_count("[unlocked.ra_382738]") == 1);
    ico_region = me;
    remove(s_path);
}

/* --- the file's write path (the writer thread) ---------------------------------- */

static char *read_whole(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *buf = malloc(65536);
    size_t n;

    if (f == NULL || buf == NULL) {
        if (f != NULL) {
            fclose(f);
        }
        free(buf);
        return NULL;
    }
    n = fread(buf, 1, 65535, f);
    fclose(f);
    buf[n] = '\0';
    return buf;
}

/* a stage of play not seen yet: the visited set changes (written at the
   period), nothing unlocks */
static int s_next_stage = 20;

static void new_stage(void)
{
    stage(s_next_stage++);
}

static void test_write_path(void)
{
    unsigned int sub0, wr0, rep0, sub, wr, rep;
    char *text;
    char *disk;
    char bad[700];

    each_start("writepath");
    ico_ach_flush();
    /* a counter's change (a stage visited) writes at the period */
    ico_ach_writer_counts(&sub0, &wr0, &rep0);
    new_stage();
    ticks(ICO_ACH_STATS_FLUSH_TICKS - 20);
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0);
    ticks(40);
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 1);
    /* an unlock writes at once */
    ico_ach_writer_idle();
    ico_ach_writer_counts(&sub0, &wr0, &rep0);
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(1);
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 1);

    /* the text handed to the writer is the file's: held back, a newer text
       replaces the waiting one, and the newer one is what lands on disk */
    ico_ach_writer_idle();
    ico_ach_writer_hold(1);
    ico_ach_writer_counts(&sub0, &wr0, &rep0);
    new_stage();
    ticks(ICO_ACH_STATS_FLUSH_TICKS + 20);
    new_stage();
    ticks(ICO_ACH_STATS_FLUSH_TICKS + 20);
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 2);
    CHECK(rep == rep0 + 1);
    CHECK(wr == wr0);
    CHECK(ico_ach_written_text() != NULL);
    text = ico_ach_written_text() != NULL ? strdup(ico_ach_written_text()) : NULL;
    CHECK(text != NULL && strstr(text, "[unlocked.ra_382745]") != NULL);
    ico_ach_writer_hold(0);
    ico_ach_flush();
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(wr == wr0 + 1);
    disk = read_whole(s_path);
    CHECK(disk != NULL && text != NULL && strcmp(disk, text) == 0);
    free(disk);
    free(text);

    /* a write that fails stays pending: the next period hands the text over again */
    snprintf(bad, sizeof(bad), "%s/no_such_folder_for_ach/x.toml", s_dir);
    ico_ach_reset(bad);
    ico_ach_set_clock(fixed_clock);
    ico_gs_set_sampler(sampler);
    fresh_world();
    ticks(1);
    new_game();
    play();
    ico_gs_signal(ICO_GS_EV_WEAPON, 4); /* an unlock: its write fails at once */
    ticks(1);
    ico_ach_writer_idle();
    ico_ach_writer_counts(&sub0, &wr0, &rep0);
    ticks(ICO_ACH_STATS_FLUSH_TICKS + 20);
    ico_ach_writer_idle();
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 1 && wr == wr0 + 1);
    ticks(ICO_ACH_STATS_FLUSH_TICKS + 20);
    ico_ach_writer_counts(&sub, &wr, &rep);
    CHECK(sub == sub0 + 2);
    ico_ach_flush();
}

/* --- popups ---------------------------------------------------------------------- */

static void test_popups(void)
{
    char cfg[600];
    FILE *f;

    each_start("popups");
    s_pushes = 0;
    /* three at once: one popup now, the next after the gap */
    flag(R->ach_flags[ICO_AF_GATE_ESCAPE], 1);
    flag(R->ach_flags[ICO_AF_GRAVE_WAY], 1);
    flag(R->ach_flags[ICO_AF_GATE_1], 1);
    ticks(1);
    CHECK(s_pushes == 1);
    /* in the list's order: End of All Hope, then Explosive Entrance */
    CHECK(strcmp(s_last_title, ui_str_in(UI_LANG_EN, UI_STR_ACH_END_OF_HOPE)) == 0);
    CHECK(strcmp(s_last_body, ui_str_in(UI_LANG_EN, UI_STR_ACH_END_OF_HOPE_DESC)) == 0);
    CHECK(ico_ach_pending_popups() == 2);
    ticks(ico_ach_popup_gap_ticks() - 1);
    CHECK(s_pushes == 1);
    ticks(1);
    CHECK(s_pushes == 2);
    CHECK(strcmp(s_last_title, ui_str_in(UI_LANG_EN, UI_STR_ACH_EXPLOSIVE_ENTRANCE)) == 0);
    /* the UI queue full: kept and retried */
    s_push_full = 1;
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(s_pushes == 2 && ico_ach_pending_popups() == 1);
    s_push_full = 0;
    ticks(1);
    CHECK(s_pushes == 3 && ico_ach_pending_popups() == 0);
    /* a long description is broken into lines of at most 44 letters */
    {
        const int i = 13; /* Familiar Venue: the longest */
        const char *d = ui_str_in(UI_LANG_EN, (UiStrId)ico_ach_desc_str(i));
        const char *b;

        CHECK(strlen(d) > 44);
        flag(R->ach_flags[ICO_AF_DRAWBRIDGE_1], 1);
        ticks(ico_ach_popup_gap_ticks() * 2);
        b = pushed_body(ui_str_in(UI_LANG_EN, (UiStrId)ico_ach_title_str(i)));
        CHECK(b != NULL);
        if (b != NULL) {
            const char *nl = strchr(b, '\n');

            CHECK(nl != NULL && nl - b <= 44 && strlen(nl + 1) <= 44);
            CHECK(strlen(b) == strlen(d)); /* only spaces became line breaks */
        }
    }

    /* [game] achievements = false: recorded, no popup */
    snprintf(cfg, sizeof(cfg), "%s/popups_off_config.toml", s_dir);
    f = fopen(cfg, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fputs("[game]\nachievements = false\n", f);
        fclose(f);
    }
    snprintf(s_path, sizeof(s_path), "%s/popups_off.toml", s_dir);
    remove(s_path);
    ico_config_reset(cfg, s_no_config);
    ico_ach_init(s_path);
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    CHECK(!ico_ach_popups_enabled());
    s_pushes = 0;
    fresh_world();
    ticks(1);
    play();
    ico_gs_signal(ICO_GS_EV_WEAPON, 4);
    ticks(ico_ach_popup_gap_ticks() * 2);
    CHECK(row(11) == ICO_ACH_UNLOCKED);
    CHECK(s_pushes == 0 && ico_ach_pending_popups() == 0);
    ico_config_reset(s_no_config, s_no_config);
}

int main(int argc, char **argv)
{
    if (argc > 2 && ico_region_select(argv[2]) != 0) {
        fprintf(stderr, "achievements_test: no region %s\n", argv[2]);
        return 1;
    }
    printf("achievements_test: the %s disc\n", ico_region_cur()->slug);
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    /* no config.toml or ico-pc.ini of the build folder */
    snprintf(s_no_config, sizeof(s_no_config), "%s/achievements_no_config.toml", s_dir);
    remove(s_no_config);
    ico_config_reset(s_no_config, s_no_config);
    test_view();
    test_signals();
    test_capture_once();
    test_each();
    test_opening();
    test_run_slots();
    test_run_counts();
    test_ending_then_title();
    test_suspended();
    test_persistence();
    test_reset();
    test_ending_from_visit();
    test_replaced();
    test_pairing();
    test_carry();
    test_write_path();
    test_popups();
    test_discs();
    if (failures) {
        fprintf(stderr, "achievements_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("achievements_test: ok (%d achievements)\n", ico_ach_count());
    return 0;
}
