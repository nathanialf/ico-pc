/*
 * port/game/achievements.c
 *
 * The built-in achievements (achievements.h).
 */
#include "achievements.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "diag_host.h"
#include "host_config.h"
#include "ico_gamestate.h"
#include "ico_thread.h"
#include "popup.h"
#include "region.h" /* port/core: the disc's stage ids, story flags and keys */
#include "strings.h"
#if defined(__ANDROID__) || defined(ICO_IOS)
#include "host_loop.h"
#endif

/* --- conditions ------------------------------------------------------------
 * RetroAchievements' 32 for ICO (game 1319), each the port's own condition
 * on the game-state view, written from the game's code
 * (docs/port/GAME_FEATURES.md "Achievements" names the site of each): a
 * story flag the scene raises (port/core/region.h ICO_AF_*, the disc's own
 * number), a weapon picked up, the Queen's flag, the ending.  A row fires on
 * the change (the flag rising this tick, the pick-up's signal) in play,
 * never on a state a load brought in: after any replacement of the game's
 * state (a save state, a card's Continue, New Game, the title, a game over,
 * the start) no row runs until play has settled (ico_gs_state_replaced). */

/* weapon kinds (weaponKind[10]) */
#define WK_SWORD 4
#define WK_QUEEN_SWORD 5
#define WK_LIGHT_A 8
#define WK_LIGHT_B 9

/* Master of the Castle: the ending within 2 h of the game's own play time */
#define MASTER_SECONDS (2u * 3600u)

/* A row fires only on what happens in play: ico_ach_tick runs no
   condition while the view holds after the game's state was replaced
   (ico_gs_settled, ico_gs_state_replaced: a load of any kind, New Game,
   the title, a game over, the start), so a flag rising here, a pick-up or
   the ending is the game's own in play */
static int story_rose(int n)
{
    return n >= 0 && ico_gs_flag_rose(n);
}

static int af_rose(int slot)
{
    return story_rose(ico_region_cur()->ach_flags[slot]);
}

static int picked_up(int kind)
{
    return ico_gs_signaled(ICO_GS_EV_WEAPON) && ico_gs_signal_arg(ICO_GS_EV_WEAPON) == kind;
}

static int new_game_plus(void)
{
    return ico_gs_game_clear() != 0;
}

#define AF_ROW(fn, slot)                                                                           \
    static int fn(void)                                                                            \
    {                                                                                              \
        return af_rose(slot);                                                                      \
    }

AF_ROW(c_moonlit_girl, ICO_AF_CAGE_FALL)
AF_ROW(c_fly_away, ICO_AF_BRIDGE_INTRO)
AF_ROW(c_shortcut, ICO_AF_TRUCK_BRIDGE)
AF_ROW(c_property_damage, ICO_AF_STAIRS_BOMB)
AF_ROW(c_end_of_hope, ICO_AF_GATE_ESCAPE)
AF_ROW(c_explosive_entrance, ICO_AF_GRAVE_WAY)
AF_ROW(c_back_to_life, ICO_AF_SHADOWS_IDOL)
AF_ROW(c_cover, ICO_AF_WINDMILL_BRIDGE)
AF_ROW(c_twisting_turns, ICO_AF_PLAZA_DOOR)
AF_ROW(c_dont_look_down, ICO_AF_STONE_CHAIN)
AF_ROW(c_empty_ramparts, ICO_AF_RAMPART_L_IDOL)
AF_ROW(c_light_in_the_dark, ICO_AF_REFLECTOR_E)
AF_ROW(c_familiar_venue, ICO_AF_DRAWBRIDGE_1)
AF_ROW(c_big_door, ICO_AF_SLUICE_DOOR)
AF_ROW(c_belly, ICO_AF_UNDERGROUND)
AF_ROW(c_platforming_bump, ICO_AF_TOWER_BUMP)
AF_ROW(c_rampart_flight, ICO_AF_TOWER_IDOL)
AF_ROW(c_first_gate, ICO_AF_GATE_1)
AF_ROW(c_second_gate, ICO_AF_GATE_2)
AF_ROW(c_bombs_away, ICO_AF_BOMB_PASSAGE)
AF_ROW(c_path_is_open, ICO_AF_REFLECTOR_W)
AF_ROW(c_full_loop, ICO_AF_DRAWBRIDGE_2)
AF_ROW(c_road_to_freedom, ICO_AF_ROAD_FREEDOM)
AF_ROW(c_last_horned_boy, ICO_AF_ALTAR_IDOL)

static int c_riddle_of_steel(void)
{
    /* the sword picked up (weapon.c PickupWeapon's signal) */
    return picked_up(WK_SWORD);
}

static int c_mace(void)
{
    /* the sluice's weapon scene (st06a.c actSt06aHeadChk) in a game from
       New Game: gFlagGameClear 0 shows the Mace (object 1771) */
    return af_rose(ICO_AF_MACE) && !new_game_plus();
}

static int c_powered_by_love(void)
{
    /* the same scene in a New Game+ shows the light sword (object 1772,
       gFlagGameClear set); or the light sword picked up */
    return (af_rose(ICO_AF_LIGHT_SWORD) && new_game_plus()) ||
           (ico_region_cur()->ach_flags[ICO_AF_LIGHT_SWORD] >= 0 &&
            (picked_up(WK_LIGHT_A) || picked_up(WK_LIGHT_B)));
}

static int c_blade_key(void)
{
    /* st24a.c actSt24aSwordChk's flag, or the Queen's sword picked up */
    return af_rose(ICO_AF_QUEEN_SWORD) || picked_up(WK_QUEEN_SWORD);
}

static int c_long_live_the_queen(void)
{
    return story_rose(ico_region_cur()->gflag_queen_dead); /* actSt25aQueenDeadChk */
}

static int c_you_were_there(void)
{
    /* the ending's last step: its save (end.c actEndingSave), or its logo on
       the discs without that save (actEndLogoChk_ntscaug6jun26) */
    return ico_gs_signaled(ICO_GS_EV_ENDING) != 0;
}

static int c_watermelon(void)
{
    /* actSt27aEndChk: the beach's last walk with a watermelon (held item 3)
       in a New Game+ */
    return story_rose(ico_region_cur()->gflag_beach_secret) && new_game_plus();
}

static int c_master(void)
{
    /* the ending with the play time the save screen shows (IosMcPreviewInfo,
       la_playtime_count) at 2 h or less */
    return ico_gs_signaled(ICO_GS_EV_ENDING) && ico_gs_play_seconds() <= MASTER_SECONDS;
}

/* --- the table ------------------------------------------------------------ */

typedef struct AchDef {
    unsigned ra_id; /* RetroAchievements' id: the row's key, never changed */
    unsigned points;
    UiStrId title;
    UiStrId desc;
    int (*check)(void);
    int slot; /* the region.h ICO_AF_* row it needs, -1: none (always on the disc) */
} AchDef;

#define ACH(id, pts, name, fn, slot)                                                               \
    {id, pts, UI_STR_ACH_##name, UI_STR_ACH_##name##_DESC, fn, slot}

/* RetroAchievements' display order (the set's ids ascending) */
static const AchDef s_defs[] = {
    ACH(382734, 2, MOONLIT_GIRL, c_moonlit_girl, ICO_AF_CAGE_FALL),
    ACH(382735, 3, FLY_AWAY, c_fly_away, ICO_AF_BRIDGE_INTRO),
    ACH(382736, 5, SHORTCUT, c_shortcut, ICO_AF_TRUCK_BRIDGE),
    ACH(382737, 5, PROPERTY_DAMAGE, c_property_damage, ICO_AF_STAIRS_BOMB),
    ACH(382738, 3, END_OF_HOPE, c_end_of_hope, ICO_AF_GATE_ESCAPE),
    ACH(382739, 2, EXPLOSIVE_ENTRANCE, c_explosive_entrance, ICO_AF_GRAVE_WAY),
    ACH(382740, 5, BACK_TO_LIFE, c_back_to_life, ICO_AF_SHADOWS_IDOL),
    ACH(382741, 2, COVER, c_cover, ICO_AF_WINDMILL_BRIDGE),
    ACH(382742, 2, TWISTING_TURNS, c_twisting_turns, ICO_AF_PLAZA_DOOR),
    ACH(382743, 3, DONT_LOOK_DOWN, c_dont_look_down, ICO_AF_STONE_CHAIN),
    ACH(382744, 3, EMPTY_RAMPARTS, c_empty_ramparts, ICO_AF_RAMPART_L_IDOL),
    ACH(382745, 10, RIDDLE_OF_STEEL, c_riddle_of_steel, -1),
    ACH(382746, 10, LIGHT_IN_THE_DARK, c_light_in_the_dark, ICO_AF_REFLECTOR_E),
    ACH(382747, 3, FAMILIAR_VENUE, c_familiar_venue, ICO_AF_DRAWBRIDGE_1),
    ACH(382748, 3, BIG_DOOR, c_big_door, ICO_AF_SLUICE_DOOR),
    ACH(382749, 5, MACE, c_mace, ICO_AF_MACE),
    ACH(382750, 10, POWERED_BY_LOVE, c_powered_by_love, ICO_AF_LIGHT_SWORD),
    ACH(382751, 2, BELLY_OF_THE_BEAST, c_belly, ICO_AF_UNDERGROUND),
    ACH(382752, 5, PLATFORMING_BUMP, c_platforming_bump, ICO_AF_TOWER_BUMP),
    ACH(382753, 2, RAMPART_FLIGHT, c_rampart_flight, ICO_AF_TOWER_IDOL),
    ACH(382754, 2, FIRST_GATE, c_first_gate, ICO_AF_GATE_1),
    ACH(382755, 3, SECOND_GATE, c_second_gate, ICO_AF_GATE_2),
    ACH(382756, 2, BOMBS_AWAY, c_bombs_away, ICO_AF_BOMB_PASSAGE),
    ACH(382757, 10, PATH_IS_OPEN, c_path_is_open, ICO_AF_REFLECTOR_W),
    ACH(382758, 3, FULL_LOOP, c_full_loop, ICO_AF_DRAWBRIDGE_2),
    ACH(382759, 5, ROAD_TO_FREEDOM, c_road_to_freedom, ICO_AF_ROAD_FREEDOM),
    ACH(382760, 10, BLADE_KEY, c_blade_key, ICO_AF_QUEEN_SWORD),
    ACH(382761, 10, LAST_HORNED_BOY, c_last_horned_boy, ICO_AF_ALTAR_IDOL),
    ACH(382762, 10, LONG_LIVE_THE_QUEEN, c_long_live_the_queen, -1),
    ACH(382763, 25, YOU_WERE_THERE, c_you_were_there, -1),
    ACH(382764, 25, WATERMELON, c_watermelon, -1),
    ACH(382765, 50, MASTER_OF_THE_CASTLE, c_master, -1),
};

#define ACH_COUNT ((int)(sizeof(s_defs) / sizeof(s_defs[0])))
_Static_assert(sizeof(s_defs) / sizeof(s_defs[0]) == ICO_ACH_COUNT,
               "RetroAchievements' 32 for ICO, one row each");

/* the row can be earned on this disc: its scene is on it */
static int row_on_disc(int i)
{
    if (s_defs[i].slot >= 0) {
        return ico_region_cur()->ach_flags[s_defs[i].slot] >= 0;
    }
    if (s_defs[i].check == c_watermelon) {
        return ico_region_cur()->gflag_beach_secret >= 0;
    }
    return 1;
}

/* Says once per disc which rows the disc cannot give, and the one row whose
   weapon is not established from the source (the sluice's scene off the
   European program's discs shows one weapon whatever gFlagGameClear says,
   st06a.c actSt06aHeadChk_ntsc/_aug6/_jun26; which weapon it is was not
   identified: the row fires on the scene in a game from New Game). */
static void say_disc_rows(void)
{
    static const IcoRegionInfo *s_said;
    int i;

    if (s_said == ico_region_cur()) {
        return;
    }
    s_said = ico_region_cur();
    for (i = 0; i < ACH_COUNT; i++) {
        if (!row_on_disc(i)) {
            ico_diag_log("achievements: \"%s\" (RetroAchievements %u) cannot be earned on the %s "
                         "disc: its scene is not on it",
                         ui_str_in(UI_LANG_EN, s_defs[i].title), s_defs[i].ra_id,
                         ico_region_cur()->slug);
        }
    }
    if (ico_region_cur()->ach_flags[ICO_AF_LIGHT_SWORD] < 0 &&
        ico_region_cur()->ach_flags[ICO_AF_MACE] >= 0) {
        ico_diag_log("achievements: \"%s\" on the %s disc fires on the sluice's weapon scene "
                     "(flag %d) in a game from New Game; the weapon that scene shows on this disc "
                     "was not identified from the game's code",
                     ui_str_in(UI_LANG_EN, UI_STR_ACH_MACE), ico_region_cur()->slug,
                     ico_region_cur()->ach_flags[ICO_AF_MACE]);
    }
    /* the two rows whose flag is the port's reading of a scene with more
       than one candidate (docs/port/GAME_FEATURES.md, the achievements'
       table): the moment may be a scene apart from RetroAchievements' */
    ico_diag_log("achievements: \"%s\" (the bomb's blast, flag %d) and \"%s\" (the first "
                 "drawbridge, flag %d) are the port's reading of their scene: they may unlock a "
                 "scene apart from RetroAchievements' (two popups when over a minute apart)",
                 ui_str_in(UI_LANG_EN, UI_STR_ACH_PROPERTY_DAMAGE),
                 ico_region_cur()->ach_flags[ICO_AF_STAIRS_BOMB],
                 ui_str_in(UI_LANG_EN, UI_STR_ACH_FAMILIAR_VENUE),
                 ico_region_cur()->ach_flags[ICO_AF_DRAWBRIDGE_1]);
}

/* the visited stages (the run report's stats.stages line, port/platform/
   report.c): every disc's stageData fits (106 rows on the European disc,
   the most); a disc's set holds its own rows only */
#define STAGE_BITS 128
_Static_assert(STAGE_BITS >= 106, "the European disc's stageData rows fit");

/* persisted counters and sets */
static IcoAchStats s_stats;
static unsigned long long s_visited[STAGE_BITS / 64];
static int s_stats_dirty;
/* the read changed something (ACH_FILE_RESET, ending_from_visit): write the file at once */
static int s_write_due;
static unsigned int s_stats_written_tick;

/* the disc's stageData rows (at most STAGE_BITS) */
static int stage_rows(void)
{
    int n = ico_region_cur()->stage_count;

    return n > 0 && n < STAGE_BITS ? n : STAGE_BITS;
}

static int visited(const unsigned long long *set, int stage)
{
    return stage >= 0 && stage < stage_rows() && ((set[stage >> 6] >> (stage & 63)) & 1u);
}

/* --- state ------------------------------------------------------------------ */

typedef struct AchRec {
    int unlocked;
    long long time;         /* seconds since 1970 */
    unsigned int play_secs; /* the game's play time at the unlock */
    int from_account;       /* carried over from RetroAchievements' account */
    /* this session: the port's own unlock and its Main tick (pairing with
       RetroAchievements' notice) */
    int local_now;
    unsigned int local_tick;
} AchRec;

static AchRec s_rec[ACH_COUNT];
static int s_inited;
static char s_path[1024];
static int s_popups = 1;
static unsigned int s_last_main_tick;
static long long (*s_clock)(void);

/* the popup queue: indices into s_defs */
#define POPUP_QUEUE 64
static int s_popq[POPUP_QUEUE];
static int s_popq_n;
static unsigned int s_last_push_tick;
static int s_pushed_any;
/* RetroAchievements' own text for a row (ico_ach_set_remote_text) */
static IcoAchRemoteTextFn s_remote_text;

static long long now_seconds(void)
{
    return s_clock != NULL ? s_clock() : (long long)time(NULL);
}

void ico_ach_set_clock(long long (*now)(void))
{
    s_clock = now;
}

static void fmt_time(long long t, char *out, size_t size)
{
    time_t tt = (time_t)t;
    struct tm *tm = gmtime(&tt);

    if (tm == NULL) {
        snprintf(out, size, "%lld", t);
        return;
    }
    strftime(out, size, "%Y-%m-%dT%H:%M:%SZ", tm);
}

static long long parse_time(const char *s)
{
    int y, mo, d, h, mi, se;
    long long days;

    /* the widths keep sscanf in range, the checks keep the arithmetic
       below from overflowing on a hand-edited file: 0 (an unknown time)
       for anything else, the unlock itself stays */
    if (s == NULL || sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) != 6 ||
        mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || se < 0 ||
        se > 60) {
        return 0;
    }
    /* days from civil (proleptic Gregorian), UTC */
    y -= mo <= 2;
    {
        long long era = (y >= 0 ? y : y - 399) / 400;
        long long yoe = y - era * 400;
        long long doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;

        days = era * 146097 + doe - 719468;
    }
    return days * 86400 + h * 3600 + mi * 60 + se;
}

/* --- the file --------------------------------------------------------------
 *   version = 3
 *   [stats]  clears, stages (128-bit hex, the European disc's stageData
 *            rows), stages_jpn, stages_kor, ... (the other discs': their rows
 *            are other numbers)
 *   [unlocked.ra_<RetroAchievements id>]  time = "2026-12-08T12:00:00Z",
 *            play_time = <seconds>, account = true when it was carried
 *            over from the RetroAchievements account (play_time 0).
 * Unknown keys are ignored and kept.  A file of an earlier version (the
 * port's own 30 achievements, versions 1 and 2) has its [unlocked.*]
 * sections dropped once at the first read (ACH_FILE_RESET): the list is
 * RetroAchievements' now; its counters and run.* entries stay.  A file of
 * version 3 (the first builds of this list, which also unlocked a row from
 * the story flags a loaded game brought in) has its local unlocks dropped
 * once, the ones carried over from the account (account = true) kept: an
 * unlock earned in play cannot be told apart from one a load gave, and the
 * account's come back at its next sign-in.
 */

static void hex_set(const unsigned long long *set, char *out, size_t size)
{
    snprintf(out, size, "%016llx%016llx", set[1], set[0]);
}

static void hex_parse(const char *s, unsigned long long *set)
{
    char hi[17], lo[17];

    set[0] = set[1] = 0;
    if (s == NULL || strlen(s) != 32) {
        return;
    }
    memcpy(hi, s, 16);
    hi[16] = '\0';
    memcpy(lo, s + 16, 16);
    lo[16] = '\0';
    set[1] = strtoull(hi, NULL, 16);
    set[0] = strtoull(lo, NULL, 16);
}

#define FILE_VERSION 4

/* stats.<name>, def when absent or not a number; a negative or too large
   value from a hand-edited file is read as def */
static long long get_counter(const IcoToml *t, const char *name, long long def, long long max)
{
    char key[64];
    long long v;

    snprintf(key, sizeof(key), "stats.%s", name);
    v = ico_toml_get_int(t, key, def);
    return v < 0 || v > max ? def : v;
}

static void unlock_key(int i, const char *name, char *key, size_t size)
{
    snprintf(key, size, "unlocked.ra_%u.%s", s_defs[i].ra_id, name);
}

/* --- the file's writer ---------------------------------------------------------
   The game thread renders the file's text in memory, over the text the file
   had when it was read (keys and comments the port does not know stay), and
   hands it to one writer thread, which writes the temporary file, syncs it
   and renames it over the file. A drive that takes 100 ms for that (a
   network share, a slow disc) no longer stops a game step. At most one text
   waits: a newer one replaces it (the latest wins). */

static char *s_base; /* the file's text: as read, then as last rendered */
static int s_base_read;
static IcoMutex *s_wmx;
static IcoCond *s_wcv;
static IcoThread *s_wthread;
static char *s_wtext; /* the waiting text (the writer owns it once taken) */
static char s_wtext_path[1024];
static int s_wbusy;   /* the writer is writing a taken text */
static int s_wquit;   /* the writer returns when nothing waits */
static int s_whold;   /* tests: the writer leaves the waiting text alone */
static int s_wfailed; /* a write failed since the game thread looked */
static unsigned int s_w_submitted, s_w_written, s_w_replaced;

#define SLOW_WRITE_MS 20.0

static const char *base_text(void)
{
    if (!s_base_read) {
        s_base = ico_toml_read_text(s_path);
        s_base_read = 1;
    }
    return s_base;
}

static IcoToml *base_parse(void)
{
    const char *b = base_text();

    return ico_toml_parse(b != NULL ? b : "");
}

static void write_one(const char *text, const char *path)
{
    double t0 = ico_thread_now_ms();
    int rc = ico_toml_write_text(text, path);
    double ms = ico_thread_now_ms() - t0;

    if (rc != 0) {
        ico_diag_log("achievements: cannot write %s", path);
        __atomic_store_n(&s_wfailed, 1, __ATOMIC_RELAXED);
    }
    if (ms > SLOW_WRITE_MS) {
        ico_log_limited("achievements: slow write",
                        "achievements: the file write took %.0f ms (%s)", ms, path);
    }
}

static void writer_main(void *arg)
{
    (void)arg;
    ico_mutex_lock(s_wmx);
    for (;;) {
        char *text;
        char path[sizeof(s_wtext_path)];

        while ((s_wtext == NULL && !s_wquit) || (s_wtext != NULL && s_whold && !s_wquit)) {
            ico_cond_wait(s_wcv, s_wmx);
        }
        if (s_wtext == NULL) {
            break; /* quit, nothing left */
        }
        text = s_wtext;
        s_wtext = NULL;
        memcpy(path, s_wtext_path, sizeof(path));
        s_wbusy = 1;
        ico_mutex_unlock(s_wmx);
        write_one(text, path);
        free(text);
        ico_mutex_lock(s_wmx);
        s_wbusy = 0;
        s_w_written++;
        ico_cond_broadcast(s_wcv);
    }
    ico_mutex_unlock(s_wmx);
}

/* Takes text (malloc'd); 0, or -1 when the write was made here and failed */
static int writer_submit(char *text, const char *path)
{
    if (s_wmx == NULL) {
        s_wmx = ico_mutex_create();
        s_wcv = ico_cond_create();
    }
    if (s_wmx != NULL && s_wcv != NULL) {
        ico_mutex_lock(s_wmx);
        if (s_wthread == NULL) {
            s_wquit = 0;
            s_wthread = ico_thread_create(writer_main, NULL);
        }
        if (s_wthread != NULL) {
            if (s_wtext != NULL) {
                free(s_wtext);
                s_w_replaced++;
            }
            s_wtext = text;
            snprintf(s_wtext_path, sizeof(s_wtext_path), "%s", path);
            s_w_submitted++;
            ico_cond_broadcast(s_wcv);
            ico_mutex_unlock(s_wmx);
            return 0;
        }
        ico_mutex_unlock(s_wmx);
    }
    /* no thread to be had: write here, as the port did before */
    write_one(text, path);
    free(text);
    return __atomic_exchange_n(&s_wfailed, 0, __ATOMIC_RELAXED) != 0 ? -1 : 0;
}

/* The writer finishes what waits and returns (joined). */
static void writer_drain(void)
{
    if (s_wthread == NULL) {
        return;
    }
    ico_mutex_lock(s_wmx);
    s_wquit = 1;
    ico_cond_broadcast(s_wcv);
    ico_mutex_unlock(s_wmx);
    ico_thread_join(s_wthread);
    s_wthread = NULL;
    s_wquit = 0;
}

/* Renders t over the base text, keeps the result as the new base and hands a
   copy to the writer. t is freed. */
static int commit(IcoToml *t)
{
    char *text = ico_toml_render(t, base_text());
    char *copy;
    size_t n;

    ico_toml_free(t);
    if (text == NULL) {
        return -1;
    }
    n = strlen(text) + 1;
    copy = malloc(n);
    if (copy == NULL) {
        free(text);
        return -1;
    }
    memcpy(copy, text, n);
    free(s_base);
    s_base = text;
    return writer_submit(copy, s_path);
}

static int write_file(void)
{
    IcoToml *t = base_parse();
    char buf[64];
    char key[160];
    int i;
    int rc;

    if (t == NULL) {
        s_stats_dirty = 1; /* retried, as a failed write below */
        return -1;
    }
    ico_toml_set_int(t, "version", FILE_VERSION);
    ico_toml_set_int(t, "stats.clears", s_stats.clears);
    hex_set(s_visited, buf, sizeof(buf));
    /* the disc's own set (the region's key_suffix): the other discs' keys
       stay as the file has them */
    if (ico_region_key_suffixed("stats.stages", key, (int)sizeof(key)) == 0) {
        ico_toml_set_string(t, key, buf);
    }
    for (i = 0; i < ACH_COUNT; i++) {
        if (!s_rec[i].unlocked) {
            continue;
        }
        fmt_time(s_rec[i].time, buf, sizeof(buf));
        unlock_key(i, "time", key, sizeof(key));
        ico_toml_set_string(t, key, buf);
        unlock_key(i, "play_time", key, sizeof(key));
        ico_toml_set_int(t, key, s_rec[i].play_secs);
        if (s_rec[i].from_account) {
            unlock_key(i, "account", key, sizeof(key));
            ico_toml_set_bool(t, key, 1);
        }
    }
    rc = commit(t);
    if (rc != 0) {
        ico_diag_log("achievements: cannot write %s", s_path);
    }
    /* a failed write stays pending: the flush retries it every
       ICO_ACH_STATS_FLUSH_TICKS and at exit, so an unlock or a counter is
       not lost to one failure (a locked file, a full disk); the writer
       thread's failure comes back through s_wfailed (take_write_failure) */
    s_stats_dirty = rc != 0;
    s_stats_written_tick = ico_gs_ticks();
    return rc;
}

/* A failed write on the writer thread makes the counters pending again. */
static void take_write_failure(void)
{
    if (__atomic_exchange_n(&s_wfailed, 0, __ATOMIC_RELAXED) != 0) {
        s_stats_dirty = 1;
    }
}

/* the line's first non-blank character, at a "[unlocked." section header */
static int unlocked_header(const char *line, const char *end)
{
    while (line < end && (*line == ' ' || *line == '\t')) {
        line++;
    }
    return (size_t)(end - line) >= 10 && memcmp(line, "[unlocked.", 10) == 0;
}

static int section_header(const char *line, const char *end)
{
    while (line < end && (*line == ' ' || *line == '\t')) {
        line++;
    }
    return line < end && *line == '[';
}

/* "account = true" (any spacing) among the lines [b, end) */
static int has_account_line(const char *b, const char *end)
{
    while (b < end) {
        const char *nl = memchr(b, '\n', (size_t)(end - b));
        const char *e = nl != NULL ? nl : end;
        const char *p = b;

        while (p < e && (*p == ' ' || *p == '\t')) {
            p++;
        }
        if ((size_t)(e - p) >= 7 && memcmp(p, "account", 7) == 0) {
            p += 7;
            while (p < e && (*p == ' ' || *p == '\t' || *p == '=')) {
                p++;
            }
            if ((size_t)(e - p) >= 4 && memcmp(p, "true", 4) == 0) {
                return 1;
            }
        }
        b = nl != NULL ? nl + 1 : end;
    }
    return 0;
}

/* ACH_FILE_RESET: the base text without its [unlocked.*] sections (each
   header to the next header), or (keep_account) without those that have no
   account = true line; the number of sections dropped, *kept the number
   kept */
static int drop_unlocked_sections(int keep_account, int *kept)
{
    const char *b = s_base;
    char *out;
    size_t n, o = 0;
    int dropped = 0;

    *kept = 0;
    if (b == NULL) {
        return 0;
    }
    n = strlen(b);
    out = malloc(n + 1);
    if (out == NULL) {
        return 0;
    }
    while (*b != '\0') {
        const char *nl = strchr(b, '\n');
        const char *end = nl != NULL ? nl + 1 : b + strlen(b);

        if (section_header(b, end) && unlocked_header(b, end)) {
            /* the section: its header to the next header or the end */
            const char *sec_end = end;

            while (*sec_end != '\0') {
                const char *nl2 = strchr(sec_end, '\n');
                const char *e2 = nl2 != NULL ? nl2 + 1 : sec_end + strlen(sec_end);

                if (section_header(sec_end, e2)) {
                    break;
                }
                sec_end = e2;
            }
            if (keep_account && has_account_line(end, sec_end)) {
                memcpy(out + o, b, (size_t)(sec_end - b));
                o += (size_t)(sec_end - b);
                (*kept)++;
            } else {
                dropped++;
            }
            b = sec_end;
            continue;
        }
        memcpy(out + o, b, (size_t)(end - b));
        o += (size_t)(end - b);
        b = end;
    }
    out[o] = '\0';
    free(s_base);
    s_base = out;
    return dropped;
}

/* A finished game that was not counted: on the North American disc and the
   August 2001 preview the ending gave no signal before the port raised it at
   the logo (end.c actEndLogoChk_ntscaug6jun26).  The disc's visited stages
   name END, which follows the staff roll and the beach and which only play
   that counts marks (update_stats: not developer mode, start_stage or the
   Extras credits), so with no ending counted yet it counts as one: the clear
   count, which opens Extras > Credits, and the port's own You Were There,
   with no popup.  Master of the Castle needs the play time at the ending,
   which was not kept.  Local only: the RetroAchievements client judges the
   game's memory by itself and is never given the port's marks (port/ra). */
static void ending_from_visit(void)
{
    const int i = ico_ach_find_ra(382763);
    int had;

    if ((ico_region != ICO_REGION_NTSC && ico_region != ICO_REGION_AUG6) || s_stats.clears != 0 ||
        i < 0 || !visited(s_visited, ico_region_cur()->stage_end)) {
        return;
    }
    had = s_rec[i].unlocked;
    s_stats.clears = 1;
    if (!had) {
        s_rec[i].unlocked = 1;
        s_rec[i].time = now_seconds(); /* when it was is not known */
    }
    s_write_due = 1;
    ico_diag_log("achievements: the %s disc's ending was reached but not counted: "
                 "the clear count is 1 (Extras > Credits opens), \"%s\" %s; \"%s\" "
                 "needs the ending again (its play time was not kept)",
                 ico_region_cur()->slug, ui_str_in(UI_LANG_EN, s_defs[i].title),
                 had ? "was unlocked already" : "unlocked in the port's own list",
                 ui_str_in(UI_LANG_EN, UI_STR_ACH_MASTER_OF_THE_CASTLE));
}

static void read_file(void)
{
    IcoToml *t;
    char key[160];
    long long version;
    int i;

    if (base_text() == NULL) {
        return; /* no file yet */
    }
    t = base_parse();
    if (t == NULL) {
        return;
    }
    version = ico_toml_get_int(t, "version", 0);
    if (version < FILE_VERSION) {
        /* ACH_FILE_RESET: the port's own achievements are retired; their
           unlocks are dropped once, the counters and the save slots' run
           entries kept */
        int dropped, kept;

        ico_toml_free(t);
        if (version < 3) {
            dropped = drop_unlocked_sections(0, &kept);
            ico_diag_log("achievements: %d earlier unlock(s) dropped from %s (file version %lld): "
                         "the achievements are now RetroAchievements' 32 for ICO and start "
                         "locked; the counters are kept",
                         dropped, s_path, version);
        } else {
            dropped = drop_unlocked_sections(1, &kept);
            ico_diag_log("achievements: %d local unlock(s) dropped from %s (file version %lld, "
                         "whose builds also unlocked from the story flags a loaded game brought "
                         "in): only what happens in play counts now; %d carried over from the "
                         "RetroAchievements account kept (the account's come back at its next "
                         "sign-in)",
                         dropped, s_path, version, kept);
        }
        t = base_parse();
        if (t == NULL) {
            return;
        }
        s_write_due = 1; /* with the new version */
    }
    s_stats.clears = (unsigned int)get_counter(t, "clears", 0, 0xFFFFFFFFLL);
    /* stats.stages is the European disc's, stats.stages_jpn ... the
       other discs': the stage numbers differ */
    if (ico_region_key_suffixed("stats.stages", key, (int)sizeof(key)) == 0) {
        hex_parse(ico_toml_get(t, key), s_visited);
    }
    for (i = 0; i < ACH_COUNT; i++) {
        unlock_key(i, "time", key, sizeof(key));
        /* an unlock is a record with a time */
        if (!ico_toml_has(t, key)) {
            continue;
        }
        s_rec[i].unlocked = 1;
        s_rec[i].time = parse_time(ico_toml_get(t, key));
        unlock_key(i, "play_time", key, sizeof(key));
        s_rec[i].play_secs = (unsigned int)ico_toml_get_int(t, key, 0);
        unlock_key(i, "account", key, sizeof(key));
        s_rec[i].from_account = ico_toml_get_bool(t, key, 0) != 0;
    }
    ico_toml_free(t);
    ending_from_visit();
}

/* --- run state per save slot ----------------------------------------------------- */

/* run.slot_N_*: the run (ico_gs_run_get) as the save in slot N (the game's
   file number) left it, with run.slot_N_sum the save block's checksum, as
   options.c keeps [mirror] slot_N.  A load whose checksum differs finds no
   entry.  A sum of -1 marks a cleared entry. */
#define RUN_NO_SUM (-1LL)
#define RUN_SKIPPED_BIT 0x100

static int s_run_slot = -1; /* the slot the run was last loaded from or saved to */

static int run_key(int slot, const char *name, char *key, size_t size)
{
    char base[64];

    if (slot < 0 || slot > 99) {
        return -1;
    }
    /* run.slot_N_* for the European disc's saves, run.jpn_slot_N_* and
       run.kor_slot_N_* for the Japanese and Korean discs' (the region's key_prefix), as options.c keeps
       [mirror] */
    snprintf(base, sizeof(base), "slot_%d%s", slot, name);
    return ico_region_key_prefixed("run", base, key, (int)size);
}

static void run_slot_write(int slot, const IcoGsRun *run, long long sum)
{
    IcoToml *t = base_parse();
    char key[64];
    int rc;

    if (t == NULL) {
        return;
    }
    ico_toml_set_int(t, "version", FILE_VERSION);
    run_key(slot, "_sum", key, sizeof(key));
    ico_toml_set_int(t, key, sum);
    if (run != NULL) {
        run_key(slot, "_fresh", key, sizeof(key));
        ico_toml_set_bool(t, key, run->fresh);
        run_key(slot, "_captures", key, sizeof(key));
        ico_toml_set_int(t, key, run->captures);
        run_key(slot, "_game_overs", key, sizeof(key));
        ico_toml_set_int(t, key, run->game_overs);
        run_key(slot, "_opening", key, sizeof(key));
        ico_toml_set_int(
            t, key, (long long)run->opening_parts | (run->opening_skipped ? RUN_SKIPPED_BIT : 0));
        run_key(slot, "_suspended", key, sizeof(key));
        ico_toml_set_bool(t, key, run->suspended);
        run_key(slot, "_saves", key, sizeof(key));
        ico_toml_set_int(t, key, run->saves);
        run_key(slot, "_enemies", key, sizeof(key));
        ico_toml_set_int(t, key, run->enemies);
        run_key(slot, "_partial", key, sizeof(key));
        ico_toml_set_bool(t, key, run->partial);
    }
    rc = commit(t);
    if (rc != 0) {
        ico_diag_log("achievements: cannot write %s", s_path);
    }
}

void ico_ach_slot_saved(int slot, unsigned int sum)
{
    IcoGsRun run;

    if (slot < 0 || slot > 99) {
        return;
    }
    if (!s_inited) {
        ico_ach_init(NULL);
    }
    ico_gs_run_get(&run);
    /* this save: la_save_processing calls here before it shows "File
       saved." (layout 41), and the tick counts the save when that layout
       comes up, after the slot is written; a load of this slot then finds
       the count the run has once the save is done */
    run.saves++;
    run_slot_write(slot, &run, (long long)sum);
    s_run_slot = slot;
}

int ico_ach_slot_loaded(int slot, unsigned int sum)
{
    IcoToml *t;
    IcoGsRun run;
    char key[64];
    long long v;

    s_run_slot = -1;
    if (slot < 0 || slot > 99) {
        return 0;
    }
    if (!s_inited) {
        ico_ach_init(NULL);
    }
    s_run_slot = slot; /* a New Game from this slot's load clears its entry */
    if (base_text() == NULL) {
        return 0;
    }
    t = base_parse();
    if (t == NULL) {
        return 0;
    }
    run_key(slot, "_sum", key, sizeof(key));
    if (ico_toml_get_int(t, key, RUN_NO_SUM) != (long long)sum) {
        ico_toml_free(t);
        /* nothing kept for this save: its saves and enemies are not known */
        ico_gs_run_get(&run);
        run.partial = 1;
        ico_gs_run_set(&run);
        return 0;
    }
    memset(&run, 0, sizeof(run));
    run_key(slot, "_fresh", key, sizeof(key));
    run.fresh = ico_toml_get_bool(t, key, 0) != 0;
    run_key(slot, "_captures", key, sizeof(key));
    v = ico_toml_get_int(t, key, 0);
    run.captures = v < 0 || v > 0xFFFFFFFFLL ? 0u : (unsigned int)v;
    run_key(slot, "_game_overs", key, sizeof(key));
    v = ico_toml_get_int(t, key, 0);
    run.game_overs = v < 0 || v > 0xFFFFFFFFLL ? 0u : (unsigned int)v;
    run_key(slot, "_opening", key, sizeof(key));
    v = ico_toml_get_int(t, key, 0);
    if (v < 0) {
        v = 0;
    }
    run.opening_parts = (unsigned int)(v & 0xFF);
    run.opening_skipped = (v & RUN_SKIPPED_BIT) != 0;
    run_key(slot, "_suspended", key, sizeof(key));
    run.suspended = ico_toml_get_bool(t, key, 0) != 0;
    run_key(slot, "_saves", key, sizeof(key));
    v = ico_toml_get_int(t, key, 0);
    run.saves = v < 0 || v > 0xFFFFFFFFLL ? 0u : (unsigned int)v;
    run_key(slot, "_enemies", key, sizeof(key));
    v = ico_toml_get_int(t, key, 0);
    run.enemies = v < 0 || v > 0xFFFFFFFFLL ? 0u : (unsigned int)v;
    /* a slot saved before v0.4.0 has no saves or enemies keys: those two
       count from this load only, and stay marked so through later saves
       until a New Game starts a journey counted from its start */
    run_key(slot, "_partial", key, sizeof(key));
    run.partial = ico_toml_get_bool(t, key, 0) != 0;
    run_key(slot, "_saves", key, sizeof(key));
    if (!ico_toml_has(t, key)) {
        run.partial = 1;
    }
    run_key(slot, "_enemies", key, sizeof(key));
    if (!ico_toml_has(t, key)) {
        run.partial = 1;
    }
    ico_toml_free(t);
    ico_gs_run_set(&run);
    return 1;
}

/* New Game on a slot that was loaded (a cleared save's New Game) ends that
   slot's run: its entry is cleared, the next save there writes the new one */
static void run_slot_clear(void)
{
    if (s_run_slot >= 0) {
        run_slot_write(s_run_slot, NULL, RUN_NO_SUM);
        s_run_slot = -1;
    }
}

/* --- init and reset ---------------------------------------------------------- */

static void clear_state(void)
{
    writer_drain(); /* a text for the old path is written before the new state */
    free(s_base);
    s_base = NULL;
    s_base_read = 0;
    memset(&s_stats, 0, sizeof(s_stats));
    memset(s_rec, 0, sizeof(s_rec));
    memset(s_visited, 0, sizeof(s_visited));
    s_stats_dirty = 0;
    s_write_due = 0;
    s_stats_written_tick = 0;
    s_popq_n = 0;
    s_last_push_tick = 0;
    s_pushed_any = 0;
    s_last_main_tick = 0;
}

void ico_ach_reset(const char *path)
{
    clear_state();
    ico_gs_reset();
    s_run_slot = -1;
    snprintf(s_path, sizeof(s_path), "%s", path != NULL ? path : "achievements.toml");
    s_popups = 1;
    s_inited = 1;
}

void ico_ach_flush(void)
{
    int pass;

    if (!s_inited) {
        return;
    }
    /* what waits is written and the writer joined; a write that failed gets
       one more try here, on this thread's turn, before the program ends */
    for (pass = 0; pass < 2; pass++) {
        if (s_stats_dirty) {
            write_file();
        }
        writer_drain();
        take_write_failure();
        if (!s_stats_dirty) {
            break;
        }
    }
}

const char *ico_ach_written_text(void)
{
    return base_text();
}

void ico_ach_writer_hold(int hold)
{
    if (s_wmx == NULL) {
        s_wmx = ico_mutex_create();
        s_wcv = ico_cond_create();
    }
    ico_mutex_lock(s_wmx);
    s_whold = hold != 0;
    ico_cond_broadcast(s_wcv);
    ico_mutex_unlock(s_wmx);
}

void ico_ach_writer_idle(void)
{
    if (s_wmx == NULL) {
        return;
    }
    ico_mutex_lock(s_wmx);
    while (s_wtext != NULL || s_wbusy) {
        ico_cond_wait(s_wcv, s_wmx);
    }
    ico_mutex_unlock(s_wmx);
}

void ico_ach_reread_file(void)
{
    ico_ach_writer_idle();
    free(s_base);
    s_base = NULL;
    s_base_read = 0;
}

void ico_ach_writer_counts(unsigned int *submitted, unsigned int *written, unsigned int *replaced)
{
    if (s_wmx != NULL) {
        ico_mutex_lock(s_wmx);
    }
    *submitted = s_w_submitted;
    *written = s_w_written;
    *replaced = s_w_replaced;
    if (s_wmx != NULL) {
        ico_mutex_unlock(s_wmx);
    }
}

void ico_ach_init(const char *path)
{
    int i, n = 0;

    clear_state();
    if (path != NULL) {
        snprintf(s_path, sizeof(s_path), "%s", path);
    } else {
        char dir[900];

        ico_host_pref_dir(dir, sizeof(dir));
        snprintf(s_path, sizeof(s_path), "%s/achievements.toml", dir);
    }
    s_popups = ico_config_get_bool("game.achievements", 1) != 0;
    read_file();
    for (i = 0; i < ACH_COUNT; i++) {
        n += s_rec[i].unlocked;
    }
    ico_diag_log("achievements: %d of %d unlocked (RetroAchievements' list for ICO), popups %s, %s",
                 n, ACH_COUNT, s_popups ? "on" : "off", s_path);
    if (s_write_due) {
        s_write_due = 0;
        write_file(); /* so that neither is done twice */
    }
    say_disc_rows();
    if (!s_inited) {
#if defined(__ANDROID__) || defined(ICO_IOS)
        /* Mobile: Quit returns from ico_host_main, which runs this */
        ico_host_at_shutdown(ico_ach_flush);
#else
        atexit(ico_ach_flush);
#endif
    }
    s_inited = 1;
}

/* --- per tick ------------------------------------------------------------------- */

static void mark_stage(unsigned long long *set, int stage)
{
    if (stage >= 0 && stage < stage_rows()) {
        set[stage >> 6] |= 1ull << (stage & 63);
    }
}

static void update_stats(void)
{
    int endings = ico_gs_signaled(ICO_GS_EV_ENDING);

    if (endings) {
        s_stats.clears += (unsigned int)endings;
        s_stats_dirty = 1;
    }
    if (ico_gs_valid()) {
        int st = ico_gs_stage();

        if (!visited(s_visited, st)) {
            mark_stage(s_visited, st);
            s_stats_dirty = 1;
        }
    }
}

static void queue_popup(int i)
{
    int k;

    for (k = 0; k < s_popq_n; k++) {
        if (s_popq[k] == i) {
            return;
        }
    }
    if (s_popq_n < POPUP_QUEUE) {
        s_popq[s_popq_n++] = i;
    }
}

int ico_ach_pair_ticks(void)
{
    int hz = ico_gs_tick_hz();

    return ICO_ACH_PAIR_SECONDS * (hz > 0 ? hz : 25);
}

static void unlock(int i)
{
    const unsigned int now = ico_gs_ticks();

    s_rec[i].unlocked = 1;
    s_rec[i].time = now_seconds();
    s_rec[i].play_secs = ico_gs_play_seconds();
    s_rec[i].local_now = 1;
    s_rec[i].local_tick = now;
    ico_diag_log("achievements: unlocked \"%s\" (RetroAchievements %u) at Main tick %u, stage %d "
                 "%s, play time %us",
                 ui_str_in(UI_LANG_EN, s_defs[i].title), s_defs[i].ra_id, now, ico_gs_stage(),
                 ico_gs_stage_name(), s_rec[i].play_secs);
    write_file();
    if (s_popups) {
        queue_popup(i);
    }
}

/* Breaks text into lines of at most POPUP_LINE columns at spaces, a wide
   (CJK, fullwidth) character or a Hangul one two columns (strings.h
   ui_wide_char, ui_hangul_char), so a Japanese or Korean line is half as
   many characters as a Latin one.  Text with no
   space to break at (Japanese) is left to the popup, which breaks a body
   wider than its panel by the Japanese line rules (popup.c). */
#define POPUP_LINE 44

/* the code point of the UTF-8 sequence at s (its lead byte) */
static uint32_t lead_cp(const unsigned char *s)
{
    if (s[0] < 0x80) {
        return s[0];
    }
    if ((s[0] & 0xE0) == 0xC0 && s[1]) {
        return ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
    }
    if ((s[0] & 0xF0) == 0xE0 && s[1] && s[2]) {
        return ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    }
    if ((s[0] & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        return ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
               ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    }
    return 0xFFFD;
}

static int columns(const unsigned char *s)
{
    const uint32_t cp = lead_cp(s);

    return ui_wide_char(cp) || ui_hangul_char(cp) ? 2 : 1;
}

static void wrap(const char *in, char *out, size_t size)
{
    size_t o = 0;
    size_t last_space = (size_t)-1;
    int col = 0;

    for (; *in != '\0' && o + 1 < size; in++) {
        unsigned char c = (unsigned char)*in;

        out[o] = (char)c;
        if (c == '\n') {
            col = 0;
            last_space = (size_t)-1;
        } else if ((c & 0xC0) != 0x80) {
            if (c == ' ') {
                last_space = o;
            }
            col += columns((const unsigned char *)in);
            if (col > POPUP_LINE && last_space != (size_t)-1) {
                size_t k;

                out[last_space] = '\n';
                col = 0;
                for (k = last_space + 1; k < o; k++) {
                    if (((unsigned char)out[k] & 0xC0) != 0x80) {
                        col += columns((const unsigned char *)&out[k]);
                    }
                }
                col += columns((const unsigned char *)in);
                last_space = (size_t)-1;
            }
        }
        o++;
    }
    out[o] = '\0';
}

int ico_ach_popup_gap_ticks(void)
{
    int hz = ico_gs_tick_hz();

    return 5 * (hz > 0 ? hz : 25);
}

static void pump_popups(void)
{
    unsigned int now = ico_gs_ticks();
    char text[UI_POPUP_TEXT];
    int i;

    if (s_popq_n == 0) {
        return;
    }
    if (s_pushed_any && now - s_last_push_tick < (unsigned int)ico_ach_popup_gap_ticks()) {
        return;
    }
    i = s_popq[0];
    {
        char title[UI_POPUP_TEXT];
        char desc[UI_POPUP_TEXT];
        int pushed;

        /* signed in with the set loaded: the server's text, else the port's */
        if (s_remote_text == NULL ||
            s_remote_text(s_defs[i].ra_id, title, sizeof(title), desc, sizeof(desc)) == 0) {
            snprintf(title, sizeof(title), "%s", ui_str(s_defs[i].title));
            snprintf(desc, sizeof(desc), "%s", ui_str(s_defs[i].desc));
        }
        wrap(desc, text, sizeof(text));
        pushed = ui_popup_push(title, text);
        if (pushed != 0) {
            return; /* the popup queue is full: try again next tick */
        }
    }
    memmove(s_popq, s_popq + 1, (size_t)(s_popq_n - 1) * sizeof(s_popq[0]));
    s_popq_n--;
    s_last_push_tick = now;
    s_pushed_any = 1;
}

void ico_ach_tick(void)
{
    int i;

    if (!s_inited) {
        ico_ach_init(NULL);
    }
    ico_gs_tick();
    if (!ico_gs_valid()) {
        return;
    }
    if (ico_gs_signaled(ICO_GS_EV_NEW_GAME)) {
        run_slot_clear();
    }
    /* suspended (developer mode or start_stage, now or earlier in this
       run): no counter advances and nothing unlocks; the popup queue and
       the file's write still run */
    if (!ico_gs_achievements_suspended() && !ico_gs_run_suspended()) {
        update_stats();
        /* the game's state replaced a moment ago: the rows wait for play
           (the one rule, ico_gs_state_replaced) */
        for (i = 0; ico_gs_settled() && i < ACH_COUNT; i++) {
            if (!s_rec[i].unlocked && s_defs[i].check()) {
                unlock(i);
            }
        }
    }
    pump_popups();
    take_write_failure();
    if (s_stats_dirty &&
        ico_gs_ticks() - s_stats_written_tick >= (unsigned int)ICO_ACH_STATS_FLUSH_TICKS) {
        write_file();
    }
}

void ico_ach_host_state_loaded(unsigned int main_ticks)
{
    /* the restored Main tick is earlier: the per-tick check resumes from it
       (the poll's catch-up loop would count up to it through the wrap) */
    s_last_main_tick = main_ticks;
}

void ico_ach_host_poll(unsigned int main_ticks)
{
    if (!s_inited) {
        ico_ach_init(NULL);
        s_last_main_tick = main_ticks;
    }
    /* Main ticks at most once per vsync; a backlog runs one check per tick */
    while (s_last_main_tick != main_ticks) {
        s_last_main_tick++;
        ico_ach_tick();
    }
}

/* --- queries ------------------------------------------------------------------- */

int ico_ach_count(void)
{
    return ACH_COUNT;
}

unsigned ico_ach_ra_id(int index)
{
    return index >= 0 && index < ACH_COUNT ? s_defs[index].ra_id : 0u;
}

unsigned ico_ach_points(int index)
{
    return index >= 0 && index < ACH_COUNT ? s_defs[index].points : 0u;
}

int ico_ach_find_ra(unsigned ra_id)
{
    int i;

    for (i = 0; i < ACH_COUNT; i++) {
        if (s_defs[i].ra_id == ra_id) {
            return i;
        }
    }
    return -1;
}

const char *ico_ach_id(int i)
{
    static char s_ids[ICO_ACH_COUNT][16];

    if (i < 0 || i >= ACH_COUNT) {
        return "";
    }
    if (s_ids[i][0] == '\0') {
        snprintf(s_ids[i], sizeof(s_ids[i]), "ra_%u", s_defs[i].ra_id);
    }
    return s_ids[i];
}

int ico_ach_find(const char *id)
{
    int i;

    for (i = 0; id != NULL && i < ACH_COUNT; i++) {
        if (strcmp(ico_ach_id(i), id) == 0) {
            return i;
        }
    }
    return -1;
}

int ico_ach_on_disc(int i)
{
    return i >= 0 && i < ACH_COUNT && row_on_disc(i);
}

IcoAchState ico_ach_state(int i)
{
    return i >= 0 && i < ACH_COUNT && s_rec[i].unlocked ? ICO_ACH_UNLOCKED : ICO_ACH_LOCKED;
}

int ico_ach_hidden(int i)
{
    (void)i;
    return 0;
}

long long ico_ach_time(int i)
{
    return i >= 0 && i < ACH_COUNT ? s_rec[i].time : 0;
}

unsigned int ico_ach_play_time(int i)
{
    return i >= 0 && i < ACH_COUNT ? s_rec[i].play_secs : 0u;
}

int ico_ach_title_str(int i)
{
    return i >= 0 && i < ACH_COUNT ? (int)s_defs[i].title : 0;
}

int ico_ach_desc_str(int i)
{
    return i >= 0 && i < ACH_COUNT ? (int)s_defs[i].desc : 0;
}

int ico_ach_popups_enabled(void)
{
    return s_popups;
}

void ico_ach_set_popups(int on)
{
    s_popups = on != 0;
    if (!s_popups) {
        s_popq_n = 0;
    }
}

int ico_ach_pending_popups(void)
{
    return s_popq_n;
}

void ico_ach_stats(IcoAchStats *out)
{
    *out = s_stats;
}

void ico_ach_popup_wrap(const char *in, char *out, size_t size)
{
    if (out == NULL || size == 0) {
        return;
    }
    wrap(in != NULL ? in : "", out, size);
}

void ico_ach_set_remote_text(IcoAchRemoteTextFn fn)
{
    s_remote_text = fn;
}

int ico_ach_remote_unlocked(unsigned ra_id, const char *title, const char *body)
{
    const int i = ico_ach_find_ra(ra_id);
    const unsigned int now = ico_gs_ticks();
    char text[UI_POPUP_TEXT];

    if (!s_inited) {
        ico_ach_init(NULL);
    }
    if (i >= 0 && s_rec[i].local_now &&
        now - s_rec[i].local_tick <= (unsigned int)ico_ach_pair_ticks()) {
        /* the port unlocked this row a moment ago: its popup is the one */
        ico_diag_log("achievements: RetroAchievements unlocked %u, the port's \"%s\" %u Main "
                     "tick(s) before: one popup",
                     ra_id, ui_str_in(UI_LANG_EN, s_defs[i].title), now - s_rec[i].local_tick);
        return 0;
    }
    wrap(body != NULL ? body : "", text, sizeof(text));
    if (ui_popup_push(title != NULL ? title : "", text) != 0) {
        return -1; /* offered again at the next vsync */
    }
    if (i >= 0) {
        if (!s_rec[i].unlocked) {
            /* the owner's rule: the account's unlock is the port's too (its
               popup was this one; the port's own condition, later, finds it
               unlocked) */
            s_rec[i].unlocked = 1;
            s_rec[i].from_account = 1;
            s_rec[i].time = now_seconds();
            s_rec[i].play_secs = ico_gs_play_seconds();
            ico_diag_log("achievements: \"%s\" (RetroAchievements %u) unlocked from the account "
                         "at Main tick %u",
                         ui_str_in(UI_LANG_EN, s_defs[i].title), ra_id, now);
            write_file();
        }
    }
    return 0;
}

int ico_ach_account_unlocks(const unsigned *ids, const long long *times, int n)
{
    char list[ICO_ACH_COUNT * 8 + 8];
    size_t len = 0;
    int k, got = 0;

    if (!s_inited) {
        ico_ach_init(NULL);
    }
    list[0] = '\0';
    for (k = 0; ids != NULL && k < n; k++) {
        const int i = ico_ach_find_ra(ids[k]);

        if (i < 0 || s_rec[i].unlocked) {
            continue;
        }
        s_rec[i].unlocked = 1;
        s_rec[i].from_account = 1;
        s_rec[i].time = times != NULL && times[k] > 0 ? times[k] : now_seconds();
        s_rec[i].play_secs = 0; /* earned elsewhere: no play time of this game's */
        got++;
        if (len + 9 < sizeof(list)) {
            len += (size_t)snprintf(list + len, sizeof(list) - len, len ? " %u" : "%u", ids[k]);
        }
    }
    if (got > 0) {
        ico_diag_log("achievements: %d carried over from the account: %s", got, list);
        write_file();
    }
    return got;
}

int ico_ach_from_account(int i)
{
    return i >= 0 && i < ACH_COUNT && s_rec[i].unlocked && s_rec[i].from_account;
}
