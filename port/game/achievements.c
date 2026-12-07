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
 * Each returns nonzero when its achievement's condition holds.  They read
 * only the game-state view and the counters below. */

/* stages (stageData rows; the names are the game's), the disc's own
   numbers from the region table (port/core/region.h ach_stages, in this
   order; the same rows on all seven discs, 11 .. 39: each disc's stageData
   read by name) */
enum {
    AS_GATE,       /* st04a (GATE_1ST), 11 */
    AS_GRAVE,      /* st18a (GRAVE), 13 */
    AS_WINDMILL,   /* st09a (WINDMILL), 15 */
    AS_SYMMETRY_L, /* st04b (SYMMETRY_L), 18 */
    AS_WATERFALL,  /* st02a (WATERFALL), 22 */
    AS_GONDOLA,    /* st20a (GONDOLA), 25 */
    AS_WATERTOWER, /* st10r (WATERTOWER), 26 */
    AS_SYMMETRY_R, /* st05b (SYMMETRY_R), 27 */
    AS_CLIFF,      /* st22a (CLIFF), 31 */
    AS_QUEEN,      /* st25a (QUEEN), 37 */
    AS_BEACH,      /* st27a (BEACH), 39 */
    AS_COUNT
};

_Static_assert(AS_COUNT == ICO_REGION_ACH_STAGES, "region.h ach_stages is this list");
#define ST(as) (ico_region_cur()->ach_stages[as])
#define ST_GATE ST(AS_GATE)
#define ST_GRAVE ST(AS_GRAVE)
#define ST_WINDMILL ST(AS_WINDMILL)
#define ST_SYMMETRY_L ST(AS_SYMMETRY_L)
#define ST_WATERFALL ST(AS_WATERFALL)
#define ST_GONDOLA ST(AS_GONDOLA)
#define ST_WATERTOWER ST(AS_WATERTOWER)
#define ST_SYMMETRY_R ST(AS_SYMMETRY_R)
#define ST_CLIFF ST(AS_CLIFF)
#define ST_QUEEN ST(AS_QUEEN)
#define ST_BEACH ST(AS_BEACH)
/* the visited set's bits: every disc's stageData fits (106 rows on the
   European disc, the most; 104 on the Japanese); a disc's set holds its
   own rows only, 0 .. stage_count - 1 */
#define STAGE_BITS 128
_Static_assert(STAGE_BITS >= 106, "the European disc's stageData rows fit");

/* story flags, the disc's (region.h: the queen 338 on the European,
   Japanese, Korean and Asian discs, 307 on the North American, 306 on the
   August 2001 preview, 292 on the June 2001 demo; the beach secret 354 on
   the first four, none (-1) on the three 2001 discs) */
#define GF_QUEEN_DEAD (ico_region_cur()->gflag_queen_dead) /* actSt25aQueenDeadChk */
#define GF_BEACH_SECRET                                                                            \
    (ico_region_cur()->gflag_beach_secret) /* actSt27aEndChk: item
                                                                  kind 3 held */

/* weapon kinds (weaponKind[10]) */
#define WK_SWORD 4
#define WK_QUEEN_SWORD 5
#define WK_LIGHT_A 8
#define WK_LIGHT_B 9

#define FAST_SECONDS (3u * 3600u)
#define HAND_10_MIN_MS (10ull * 60ull * 1000ull)
#define HAND_60_MIN_MS (60ull * 60ull * 1000ull)
#define SOFA_MAX 64

/* persisted counters and sets */
static IcoAchStats s_stats;
static int s_sofa[SOFA_MAX];
static unsigned long long s_visited[STAGE_BITS / 64];
static int s_stats_dirty;
static int s_dirty_other; /* dirty by more than the hand's milliseconds */
static unsigned int s_stats_written_tick;
static unsigned int s_hand_rem; /* hand_ms's sub-millisecond carry, in 1/hz ms */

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

static int in_stage(int stage)
{
    return ico_gs_valid() && ico_gs_stage() == stage;
}

static int c_opening(void)
{
    /* a run from a new game in which every opening part was watched to its
       end: op.c's three, st13b's conte 02 and deja.c's (DEMO_END parts 1 to
       5), none skipped with START; true from the last part's end on */
    return ico_gs_run_fresh() && !ico_gs_run_opening_skipped() &&
           ico_gs_run_opening_parts() == (1u << ICO_GS_OPENING_PARTS) - 1u;
}

static int c_hand(void)
{
    return ico_gs_yorda_held();
}

static int c_gate(void)
{
    return in_stage(ST_GATE);
}

static int c_windmill(void)
{
    return in_stage(ST_WINDMILL);
}

static int c_grave(void)
{
    return in_stage(ST_GRAVE);
}

static int c_waterfall(void)
{
    return in_stage(ST_WATERFALL);
}

static int c_gondola(void)
{
    return in_stage(ST_GONDOLA);
}

static int c_watertower(void)
{
    return in_stage(ST_WATERTOWER);
}

static int c_cliff(void)
{
    return in_stage(ST_CLIFF);
}

static int c_wings(void)
{
    return visited(s_visited, ST_SYMMETRY_L) && visited(s_visited, ST_SYMMETRY_R);
}

static int c_queen(void)
{
    return in_stage(ST_QUEEN);
}

static int c_queen_defeated(void)
{
    return ico_gs_flag(GF_QUEEN_DEAD);
}

static int c_beach(void)
{
    return in_stage(ST_BEACH);
}

static int c_clear(void)
{
    return ico_gs_signaled(ICO_GS_EV_ENDING) != 0;
}

static int c_clear2(void)
{
    /* the ending of a New Game+ journey, from a cleared save or chosen on the
       New Game screen (gFlagGameClear 1 as the ending starts; actEndingSave
       only saves when it is 0) */
    return ico_gs_signaled(ICO_GS_EV_ENDING) && ico_gs_signal_arg(ICO_GS_EV_ENDING) != 0;
}

static int c_first_kill(void)
{
    return s_stats.enemies >= 1;
}

static int c_kills_25(void)
{
    return s_stats.enemies >= 25;
}

static int c_kills_100(void)
{
    return s_stats.enemies >= 100;
}

static int c_rescue(void)
{
    return ico_gs_signaled(ICO_GS_EV_YORDA_RESCUED) != 0;
}

static int c_hand_10(void)
{
    return s_stats.hand_ms >= HAND_10_MIN_MS;
}

static int c_hand_60(void)
{
    return s_stats.hand_ms >= HAND_60_MIN_MS;
}

static int c_first_save(void)
{
    return ico_gs_signaled(ICO_GS_EV_SAVE_DONE) != 0;
}

static int c_sofas_5(void)
{
    return s_stats.sofas >= 5;
}

static int weapon_is(int k)
{
    return ico_gs_weapon_kind() == k ||
           (ico_gs_signaled(ICO_GS_EV_WEAPON) && ico_gs_signal_arg(ICO_GS_EV_WEAPON) == k);
}

static int c_sword(void)
{
    return weapon_is(WK_SWORD);
}

static int c_queen_sword(void)
{
    return weapon_is(WK_QUEEN_SWORD);
}

static int c_light_blade(void)
{
    return weapon_is(WK_LIGHT_A) || weapon_is(WK_LIGHT_B);
}

static int c_no_capture(void)
{
    return ico_gs_signaled(ICO_GS_EV_ENDING) && ico_gs_run_fresh() && ico_gs_run_captures() == 0;
}

static int c_no_gameover(void)
{
    return ico_gs_signaled(ICO_GS_EV_ENDING) && ico_gs_run_fresh() && ico_gs_run_game_overs() == 0;
}

static int c_fast(void)
{
    return ico_gs_signaled(ICO_GS_EV_ENDING) && ico_gs_play_seconds() < FAST_SECONDS;
}

static int c_secret(void)
{
    /* the 2001 builds have no beach secret (region.h: -1): the achievement is out of reach
       there, said once */
    if (GF_BEACH_SECRET < 0) {
        static int s_said = 0;

        if (!s_said) {
            s_said = 1;
            fprintf(stderr, "achievements: this disc has no beach secret; that achievement "
                            "cannot be earned\n");
        }
        return 0;
    }
    return ico_gs_flag(GF_BEACH_SECRET);
}

/* --- the table ------------------------------------------------------------ */

typedef struct AchDef {
    const char *id; /* the key in achievements.toml; never renamed */
    UiStrId title;
    UiStrId desc;
    int (*check)(void);
    int hidden; /* the Extras list shows it as hidden until it is unlocked */
} AchDef;

#define ACH(id, name, fn, hidden) {id, UI_STR_ACH_##name, UI_STR_ACH_##name##_DESC, fn, hidden}

static const AchDef s_defs[] = {
    /* story */
    ACH("opening", OPENING, c_opening, 0),
    ACH("hand_in_hand", HAND, c_hand, 0),
    ACH("gate", GATE, c_gate, 0),
    ACH("windmill", WINDMILL, c_windmill, 0),
    ACH("graveyard", GRAVE, c_grave, 0),
    ACH("waterfall", WATERFALL, c_waterfall, 0),
    ACH("gondola", GONDOLA, c_gondola, 0),
    ACH("water_tower", WATERTOWER, c_watertower, 0),
    ACH("cliff", CLIFF, c_cliff, 0),
    ACH("east_and_west", WINGS, c_wings, 0),
    ACH("queen", QUEEN, c_queen, 0),
    ACH("queen_defeated", QUEEN_DEFEATED, c_queen_defeated, 0),
    ACH("shore", BEACH, c_beach, 0),
    ACH("finish", CLEAR, c_clear, 0),
    ACH("finish_again", CLEAR2, c_clear2, 0),
    /* shadows and Yorda */
    ACH("first_shadow", FIRST_KILL, c_first_kill, 0),
    ACH("shadows_25", KILLS_25, c_kills_25, 0),
    ACH("shadows_100", KILLS_100, c_kills_100, 0),
    ACH("rescue", RESCUE, c_rescue, 0),
    ACH("hand_10_minutes", HAND_10, c_hand_10, 0),
    ACH("hand_60_minutes", HAND_60, c_hand_60, 0),
    /* couches */
    ACH("first_save", FIRST_SAVE, c_first_save, 0),
    ACH("couches_5", SOFAS_5, c_sofas_5, 0),
    /* weapons */
    ACH("sword", SWORD, c_sword, 0),
    ACH("queen_sword", QUEEN_SWORD, c_queen_sword, 0),
    ACH("light_blade", LIGHT_BLADE, c_light_blade, 1),
    /* challenges */
    ACH("never_taken", NO_CAPTURE, c_no_capture, 0),
    ACH("unbroken", NO_GAMEOVER, c_no_gameover, 0),
    ACH("swift", FAST, c_fast, 0),
    ACH("shore_secret", SECRET, c_secret, 1),
};

#define ACH_COUNT ((int)(sizeof(s_defs) / sizeof(s_defs[0])))

/* --- state ------------------------------------------------------------------ */

typedef struct AchRec {
    int unlocked;
    long long time;         /* seconds since 1970 */
    unsigned int play_secs; /* the game's play time at the unlock */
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
 *   version = 2
 *   [stats]  enemies, hand_ms, saves, clears, couches ("id,id,..."),
 *            stages (128-bit hex, the European disc's stageData rows),
 *            stages_jpn, stages_kor (the other discs': their rows are other numbers)
 *   [unlocked.<id>]  time = "2026-10-05T12:00:00Z", play_time = <seconds>.
 * Unknown keys are ignored.
 */

static void sofa_list(const int *set, int n, char *out, size_t size)
{
    int i;
    size_t len = 0;

    out[0] = '\0';
    for (i = 0; i < n && len + 16 < size; i++) {
        len += (size_t)snprintf(out + len, size - len, i ? ",%d" : "%d", set[i]);
    }
}

static int sofa_parse(const char *s, int *set)
{
    int n = 0;

    while (s != NULL && *s != '\0' && n < SOFA_MAX) {
        char *end;
        long v = strtol(s, &end, 10);

        if (end == s) {
            break;
        }
        set[n++] = (int)v;
        s = *end == ',' ? end + 1 : end;
    }
    return n;
}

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

#define FILE_VERSION 2

/* stats.<name>, def when absent or not a number; a negative or too large
   value from a hand-edited file is not wrapped into a huge count (which
   would unlock the counting achievements) but read as def */
static long long get_counter(const IcoToml *t, const char *name, long long def, long long max)
{
    char key[64];
    long long v;

    snprintf(key, sizeof(key), "stats.%s", name);
    v = ico_toml_get_int(t, key, def);
    return v < 0 || v > max ? def : v;
}

static const char *get_counter_str(const IcoToml *t, const char *name)
{
    char key[64];

    snprintf(key, sizeof(key), "stats.%s", name);
    return ico_toml_get(t, key);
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
    char buf[SOFA_MAX * 12 + 8];
    char key[160];
    int i;
    int rc;

    if (t == NULL) {
        s_stats_dirty = s_dirty_other = 1; /* retried, as a failed write below */
        return -1;
    }
    ico_toml_set_int(t, "version", FILE_VERSION);
    ico_toml_set_int(t, "stats.enemies", s_stats.enemies);
    ico_toml_set_int(t, "stats.hand_ms", (long long)s_stats.hand_ms);
    ico_toml_set_int(t, "stats.saves", s_stats.saves);
    ico_toml_set_int(t, "stats.clears", s_stats.clears);
    sofa_list(s_sofa, s_stats.sofas, buf, sizeof(buf));
    ico_toml_set_string(t, "stats.couches", buf);
    hex_set(s_visited, buf, sizeof(buf));
    /* the disc's own set (the region's key_suffix): the other disc's key
       stays as the file has it */
    if (ico_region_key_suffixed("stats.stages", key, (int)sizeof(key)) == 0) {
        ico_toml_set_string(t, key, buf);
    }
    for (i = 0; i < ACH_COUNT; i++) {
        if (!s_rec[i].unlocked) {
            continue;
        }
        fmt_time(s_rec[i].time, buf, sizeof(buf));
        snprintf(key, sizeof(key), "unlocked.%s.time", s_defs[i].id);
        ico_toml_set_string(t, key, buf);
        snprintf(key, sizeof(key), "unlocked.%s.play_time", s_defs[i].id);
        ico_toml_set_int(t, key, s_rec[i].play_secs);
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
    s_dirty_other = rc != 0;
    s_stats_written_tick = ico_gs_ticks();
    return rc;
}

/* A failed write on the writer thread makes the counters pending again. */
static void take_write_failure(void)
{
    if (__atomic_exchange_n(&s_wfailed, 0, __ATOMIC_RELAXED) != 0) {
        s_stats_dirty = s_dirty_other = 1;
    }
}

static void read_file(void)
{
    IcoToml *t;
    char key[160];
    int i;

    if (base_text() == NULL) {
        return; /* no file yet */
    }
    t = base_parse();
    if (t == NULL) {
        return;
    }
    s_stats.enemies = (unsigned int)get_counter(t, "enemies", 0, 0xFFFFFFFFLL);
    s_stats.hand_ms = (unsigned long long)get_counter(t, "hand_ms", 0, 0x7FFFFFFFFFFFFFFFLL);
    s_stats.saves = (unsigned int)get_counter(t, "saves", 0, 0xFFFFFFFFLL);
    s_stats.clears = (unsigned int)get_counter(t, "clears", 0, 0xFFFFFFFFLL);
    s_stats.sofas = sofa_parse(get_counter_str(t, "couches"), s_sofa);
    /* stats.stages is the European disc's, stats.stages_jpn and
       stats.stages_kor the Japanese and Korean discs': the stage numbers differ */
    if (ico_region_key_suffixed("stats.stages", key, (int)sizeof(key)) == 0) {
        hex_parse(ico_toml_get(t, key), s_visited);
    }
    for (i = 0; i < ACH_COUNT; i++) {
        snprintf(key, sizeof(key), "unlocked.%s.time", s_defs[i].id);
        /* an unlock is a record with a time */
        if (!ico_toml_has(t, key)) {
            continue;
        }
        s_rec[i].unlocked = 1;
        s_rec[i].time = parse_time(ico_toml_get(t, key));
        snprintf(key, sizeof(key), "unlocked.%s.play_time", s_defs[i].id);
        s_rec[i].play_secs = (unsigned int)ico_toml_get_int(t, key, 0);
    }
    ico_toml_free(t);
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
    s_dirty_other = 0;
    memset(&s_stats, 0, sizeof(s_stats));
    memset(s_rec, 0, sizeof(s_rec));
    memset(s_visited, 0, sizeof(s_visited));
    s_stats_dirty = 0;
    s_stats_written_tick = 0;
    s_hand_rem = 0;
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

int ico_ach_flush_due_ticks(void)
{
    int hz = ico_gs_tick_hz();

    return s_dirty_other ? ICO_ACH_STATS_FLUSH_TICKS
                         : ICO_ACH_HAND_FLUSH_SECONDS * (hz > 0 ? hz : 25);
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
    ico_diag_log("achievements: %d of %d unlocked, popups %s, %s", n, ACH_COUNT,
                 s_popups ? "on" : "off", s_path);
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

static void add_sofa(int *set, int *n, int id)
{
    int i;

    for (i = 0; i < *n; i++) {
        if (set[i] == id) {
            return;
        }
    }
    if (*n < SOFA_MAX) {
        set[(*n)++] = id;
    }
}

static void mark_stage(unsigned long long *set, int stage)
{
    if (stage >= 0 && stage < stage_rows()) {
        set[stage >> 6] |= 1ull << (stage & 63);
    }
}

static void update_stats(void)
{
    int kills = ico_gs_signaled(ICO_GS_EV_ENEMY_KILLED);
    int saves = ico_gs_signaled(ICO_GS_EV_SAVE_DONE);
    int endings = ico_gs_signaled(ICO_GS_EV_ENDING);

    if (kills) {
        s_stats.enemies += (unsigned int)kills;
        s_dirty_other = s_stats_dirty = 1;
    }
    if (ico_gs_yorda_held() && !ico_gs_paused()) {
        /* a tick's milliseconds, the remainder carried: 30 ticks a second
           (60 Hz) count 33, 33, 34, not 33 every tick (1 % short) */
        int hz = ico_gs_tick_hz();
        unsigned int n = hz > 0 ? (unsigned int)hz : 25u;
        unsigned int ms = (1000u + s_hand_rem) / n;

        s_hand_rem = (1000u + s_hand_rem) % n;
        s_stats.hand_ms += ms;
        s_stats_dirty = 1;
    }
    if (saves) {
        int sofa = ico_gs_signal_arg(ICO_GS_EV_SAVE_DONE);

        s_stats.saves += (unsigned int)saves;
        if (sofa >= 0) {
            add_sofa(s_sofa, &s_stats.sofas, sofa);
        }
        s_dirty_other = s_stats_dirty = 1;
    }
    if (endings) {
        s_stats.clears += (unsigned int)endings;
        s_dirty_other = s_stats_dirty = 1;
    }
    if (ico_gs_valid()) {
        int st = ico_gs_stage();

        if (!visited(s_visited, st)) {
            mark_stage(s_visited, st);
            s_dirty_other = s_stats_dirty = 1;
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

static void unlock(int i)
{
    s_rec[i].unlocked = 1;
    s_rec[i].time = now_seconds();
    s_rec[i].play_secs = ico_gs_play_seconds();
    ico_diag_log("achievements: unlocked \"%s\" at Main tick %u, stage %d %s, play time %us",
                 s_defs[i].id, ico_gs_ticks(), ico_gs_stage(), ico_gs_stage_name(),
                 s_rec[i].play_secs);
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
    wrap(ui_str(s_defs[i].desc), text, sizeof(text));
    if (ui_popup_push(ui_str(s_defs[i].title), text) != 0) {
        return; /* the popup queue is full: try again next tick */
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
        for (i = 0; i < ACH_COUNT; i++) {
            if (!s_rec[i].unlocked && s_defs[i].check()) {
                unlock(i);
            }
        }
    }
    pump_popups();
    take_write_failure();
    if (s_stats_dirty &&
        ico_gs_ticks() - s_stats_written_tick >= (unsigned int)ico_ach_flush_due_ticks()) {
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

const char *ico_ach_id(int i)
{
    return i >= 0 && i < ACH_COUNT ? s_defs[i].id : "";
}

int ico_ach_find(const char *id)
{
    int i;

    for (i = 0; i < ACH_COUNT; i++) {
        if (strcmp(s_defs[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

IcoAchState ico_ach_state(int i)
{
    return i >= 0 && i < ACH_COUNT && s_rec[i].unlocked ? ICO_ACH_UNLOCKED : ICO_ACH_LOCKED;
}

int ico_ach_hidden(int i)
{
    return i >= 0 && i < ACH_COUNT ? s_defs[i].hidden : 0;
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
