/*
 * port/game/test/game_journal_test.c
 *
 * The game journal (port/game/game_journal.h) on the CPU, both halves: the
 * game's side (game_journal_live.c, compiled in, the game stubbed below)
 * reads synthetic objects into its samples and the first half
 * (game_journal.c) writes the lines.  Checked: every line's head (the
 * reader's `game: <event>: ...` form); the values block at the start, at a
 * stage change only when a value changed, with each value's source; a
 * capture that circles its portal twice and is taken in (turn, circles,
 * path nodes, the dive, the portal), one rescued at the portal, one dropped
 * on the way, one cut off by a save state's load; a fight's Shadows came,
 * killed and gone; a fall's height, a knock-down, a death; the per-kind
 * budget and its note; the report's text and ring; the motion kinds of
 * every disc; and the cost of a tick.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "typedef.h"
#include "main.h"
#include "enemy_act.h"
#include "enemy.h"
#include "gobj.h"

#include "../../core/region.h"
#include "../../data/tables.h"
#include "config.h"
#include "difficulty.h"
#include "game_journal.h"
#include "ico_gamestate.h"
#include "options.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* --- the game, stubbed -------------------------------------------------------- */

GObj *boyGObj;
GObj *girlGObj;
int stage_no = 4;
int gameover_flag;
int stageManagerFreeResourceFlag;
int mpegPlay;
int systemStatus[12] = {0, 2};
const int enemyKindRows_pal = 45, enemyKindRows_jpn = 45, enemyKindRows_ntsc = 45,
          enemyKindRows_aug6 = 45, enemyKindRows_jun26 = 18;

#define CARRIED_MODE 107 /* the North American disc's carried act (gamestate.c) */

static GObj s_boy, s_girl, s_portal, s_sh[4];
static Act s_boyAct, s_girlAct, s_shAct[4];
static Sub15C s_boyD, s_girlD, s_portalD, s_shD[4];
static EnemyBattleWork s_shWork[4];
static int s_nsh; /* Shadows on the enemy list */
static unsigned s_tick = 1000;
static int s_count[ICO_GS_EV_COUNT], s_arg[ICO_GS_EV_COUNT];

void *isysGObjSearchFromObjKindID_begin(int kind)
{
    return kind == 4 && s_nsh > 0 ? &s_sh[0] : NULL;
}

void *isysGObjSearchFromObjKindID_next(GObj *g)
{
    return g->kindNext;
}

const char *ico_gs_stage_name(void)
{
    return stage_no == 4 ? "st04 (TEST)" : "st05 (NEXT)";
}

int ico_gs_tick_hz(void)
{
    return 30;
}

int ico_gs_girl_carried_by_enemy(int act_mode, int carrier_is_enemy)
{
    return act_mode == CARRIED_MODE && carrier_is_enemy;
}

int ico_gs_signaled(IcoGsEvent e)
{
    return s_count[e];
}

int ico_gs_signal_arg(IcoGsEvent e)
{
    return s_arg[e];
}

unsigned int ico_host_main_ticks(void)
{
    return s_tick;
}

uint32_t ico_tables_loaded_rows(void)
{
    return 73;
}

uint32_t ico_tables_loaded_records(void)
{
    return 27938;
}

static const IcoTableSet kSet = {"ntsc", "SCUS-97113", "SCUS_971.13", "the North American disc"};
const IcoTableSet *const ico_table_sets[ICO_TABLE_SET_COUNT] = {&kSet, &kSet, &kSet, &kSet,
                                                                &kSet, &kSet, &kSet};

static void place(GObj *o, Sub15C *d, float x, float y, float z)
{
    d->root.pos[0] = x;
    d->root.pos[1] = y;
    d->root.pos[2] = z;
    d->root.pos[3] = 1.0f;
    d->root.height = 0.0f;
    o->dobj = d;
}

static void setup(void)
{
    int i;

    memset(&s_boy, 0, sizeof s_boy);
    memset(&s_girl, 0, sizeof s_girl);
    memset(&s_portal, 0, sizeof s_portal);
    s_boy.self = &s_boy;
    s_boy.kind = 1;
    s_boy.act = (ICO_WORD_PTR(void *)) & s_boyAct;
    place(&s_boy, &s_boyD, 0, 0, 0);
    s_girl.self = &s_girl;
    s_girl.kind = 2;
    s_girl.act = (ICO_WORD_PTR(void *)) & s_girlAct;
    place(&s_girl, &s_girlD, 10, 0, 0);
    s_portal.self = &s_portal;
    s_portal.kind = 33;
    s_portal.labelId = 77;
    place(&s_portal, &s_portalD, 500, 0, 0);
    for (i = 0; i < 4; i++) {
        memset(&s_sh[i], 0, sizeof s_sh[i]);
        memset(&s_shAct[i], 0, sizeof s_shAct[i]);
        s_sh[i].self = &s_sh[i];
        s_sh[i].kind = 4;
        s_sh[i].labelId = 2100 + i;
        s_sh[i].active = 1;
        s_sh[i].act = (ICO_WORD_PTR(void *)) & s_shAct[i];
        s_sh[i].kindNext = i < 3 ? &s_sh[i + 1] : NULL;
        s_shAct[i].enemy = &s_shWork[i];
        s_shAct[i].mother = &s_portal;
        place(&s_sh[i], &s_shD[i], 100.0f * (float)i, 0, 300);
        s_shD[i].modelId = 23;
    }
    boyGObj = &s_boy;
    girlGObj = &s_girl;
    s_nsh = 0;
}

static void shadows(int n)
{
    int i;

    s_nsh = n;
    for (i = 0; i < 4; i++) {
        s_sh[i].kindNext = i + 1 < n ? &s_sh[i + 1] : NULL;
    }
}

/* --- the lines --------------------------------------------------------------- */

static char s_lines[4096][1024];
static int s_n;

static void sink(const char *line)
{
    if (s_n < 4096) {
        snprintf(s_lines[s_n], sizeof s_lines[0], "%s", line);
    }
    s_n++;
}

/* the last line holding text, or NULL */
static const char *find(const char *text)
{
    int i;

    for (i = (s_n < 4096 ? s_n : 4096) - 1; i >= 0; i--) {
        if (strstr(s_lines[i], text) != NULL) {
            return s_lines[i];
        }
    }
    return NULL;
}

static int count_lines(const char *text)
{
    int i, c = 0;

    for (i = 0; i < (s_n < 4096 ? s_n : 4096); i++) {
        c += strstr(s_lines[i], text) != NULL;
    }
    return c;
}

/* the reader's form: "game: <event>: tick <T>, stage <S>", the event lower
   case words (and digits, '_') */
static int form_ok(const char *l)
{
    const char *p = l + 6;
    unsigned t;
    int st;

    if (strncmp(l, "game: ", 6) != 0) {
        return 0;
    }
    while ((*p >= 'a' && *p <= 'z') || *p == ' ' || *p == '_' || (*p >= '0' && *p <= '9')) {
        p++;
    }
    return p > l + 6 && p[0] == ':' && sscanf(p, ": tick %u, stage %d", &t, &st) == 2;
}

static float num_after(const char *line, const char *key)
{
    const char *p = line != NULL ? strstr(line, key) : NULL;
    float v = -1.0f;

    if (p != NULL) {
        sscanf(p + strlen(key), "%f", &v);
    }
    return v;
}

static void tick(void)
{
    s_tick++;
    ico_journal_live_tick();
    memset(s_count, 0, sizeof s_count);
    memset(s_arg, 0, sizeof s_arg);
}

/* --- the tests ---------------------------------------------------------------- */

static void test_motions(void)
{
    CHECK(ico_journal_motion_kind("ntsc", 888) == ICO_JN_MOT_CARRY_WALK);
    CHECK(ico_journal_motion_kind("ntsc", 889) == ICO_JN_MOT_CARRY_RUN);
    CHECK(ico_journal_motion_kind("ntsc", 792) == ICO_JN_MOT_CARRY_FLY);
    CHECK(ico_journal_motion_kind("ntsc", 790) == ICO_JN_MOT_FLY);
    CHECK(ico_journal_motion_kind("ntsc", 797) == ICO_JN_MOT_RUN);
    CHECK(ico_journal_motion_kind("ntsc", 899) == ICO_JN_MOT_DIVE);
    CHECK(ico_journal_motion_kind("ntsc", 903) == ICO_JN_MOT_DIVE);
    CHECK(ico_journal_motion_kind("ntsc", 904) == ICO_JN_MOT_OTHER);
    CHECK(ico_journal_motion_kind("pal", 941) == ICO_JN_MOT_CARRY_RUN);
    CHECK(ico_journal_motion_kind("pal", 942) == ICO_JN_MOT_CARRY_RUN);
    CHECK(ico_journal_motion_kind("jpn", 838) == ICO_JN_MOT_CARRY_FLY);
    CHECK(ico_journal_motion_kind("kor", 948) == ICO_JN_MOT_DIVE);
    CHECK(ico_journal_motion_kind("aug6", 890) == ICO_JN_MOT_CARRY_WALK);
    CHECK(ico_journal_motion_kind("aug6", 905) == ICO_JN_MOT_DIVE);
    CHECK(ico_journal_motion_kind("jun26", 923) == ICO_JN_MOT_CARRY_WALK);
    CHECK(ico_journal_motion_kind("jun26", 942) == ICO_JN_MOT_FLY);
    CHECK(ico_journal_motion_kind("jun26", 938) == ICO_JN_MOT_DIVE);
    CHECK(strcmp(ico_journal_motion_name(ICO_JN_MOT_DIVE), "dive") == 0);
}

static void test_start_and_stage(void)
{
    const char *l;

    tick();
    /* the first tick: the values block, every value with its source */
    l = find("game: values: tick 1001, stage 4 \"st04 (TEST)\"; 12 lines follow (start)");
    CHECK(l != NULL);
    CHECK(find("game: value tick_rate: tick 1001, stage 4 \"st04 (TEST)\"; 30 a second (60 Hz: "
               "the disc's only video mode)") != NULL);
    CHECK(find("game: value disc_tables: tick 1001, stage 4 \"st04 (TEST)\"; 73 rows (27938 "
               "records) read from SCUS_971.13 on the North American disc") != NULL);
    CHECK(find("value enemy_table:") != NULL &&
          strstr(find("value enemy_table:"), "SCUS-97113's own, 45 rows") != NULL);
    CHECK(find("value difficulty:") != NULL &&
          strstr(find("value difficulty:"), "every row the game's own") != NULL);
    CHECK(find("value shadow_speed:") != NULL &&
          strstr(find("value shadow_speed:"), "x1.00, turn x1.00") != NULL);
    CHECK(find("value pit_time:") != NULL && strstr(find("value pit_time:"), "original") != NULL);
    CHECK(find("value hold_type:") != NULL);
    CHECK(find("value door_fix:") != NULL && strstr(find("value door_fix:"), "off") != NULL);
    CHECK(find("value stick_fix:") != NULL);
    CHECK(find("value variants:") != NULL &&
          strstr(find("value variants:"), "each the game's own") != NULL);
    CHECK(find("value developer:") != NULL);
    /* a stage change with the same values: the stage line, no block */
    stage_no = 5;
    boyGObj = NULL;
    tick();
    CHECK(find("game: stage:") == NULL); /* Ico not placed yet: waits */
    boyGObj = &s_boy;
    s_boyD.root.pos[0] = 40.0f;
    tick();
    l = find("game: stage: tick 1003, stage 5 \"st05 (NEXT)\"; entered from 4 \"st04 (TEST)\"");
    CHECK(l != NULL && strstr(l, "Ico at (40, 0, 0), Yorda here") != NULL &&
          strstr(l, "values of tick 1001") != NULL);
    CHECK(count_lines("game: values:") == 1);
    /* a value changes: the next stage change writes the block */
    ico_opt_set_shadow_speed(ICO_SPEED_FASTER);
    stage_no = 4;
    tick();
    CHECK(count_lines("game: values:") == 2);
    l = find("value difficulty:");
    CHECK(l != NULL && strstr(l, "rows not the game's own: shadow_speed=faster") != NULL);
    CHECK(find("value shadow_speed:") != NULL &&
          strstr(find("value shadow_speed:"), "x1.25, turn x1.25") != NULL);
    CHECK(find("(stage change: a value changed)") != NULL);
    ico_opt_set_shadow_speed(ICO_SPEED_ORIGINAL);
}

/* the carrier on a circle of radius r around (cx, cz), dt degrees a tick */
static void carry_ticks(int n, float cx, float cz, float r, float deg0, float dt, int motion,
                        int node_every)
{
    int i;

    for (i = 0; i < n; i++) {
        const float a = (deg0 + dt * (float)i) * 3.14159265f / 180.0f;

        s_shD[0].root.pos[0] = cx + r * __builtin_sinf(a);
        s_shD[0].root.pos[2] = cz + r * __builtin_cosf(a);
        s_shD[0].ctrl.motion = motion;
        if (node_every > 0 && i % node_every == 0) {
            s_shAct[0].wayNodeX = (float)i;
        }
        tick();
    }
}

static void grab(void)
{
    s_girlAct.actMode = CARRIED_MODE;
    s_girlAct.carrier = &s_sh[0];
    s_shAct[0].brainTarget = &s_portal;
    s_shWork[0].mode = 5; /* TO_GENE */
    s_count[ICO_GS_EV_YORDA_GRABBED] = 1;
    s_arg[ICO_GS_EV_YORDA_GRABBED] = 2100;
}

static void test_captures(void)
{
    const char *l;

    shadows(1);
    s_shD[0].root.pos[0] = 400;
    s_shD[0].root.pos[2] = 100;
    tick();
    CHECK(find("game: fight: ") != NULL && strstr(find("game: fight: "), "1 Shadows came (labels "
                                                                         "2100)") != NULL);
    /* 1: two full circles of radius 100 round the portal (500, 0), a flight
       on the way whose landing sets the European after-fly bit, then the
       dive and the game over: taken in */
    grab();
    carry_ticks(30, 500, 0, 100, 0, 10.0f, 889, 12);
    s_shAct[0].actMode = 6;
    carry_ticks(6, 500, 0, 100, 300, 10.0f, 792, 0);
    s_shAct[0].actMode = 0;
    s_shAct[0].flags20.ll = 0x200;
    carry_ticks(36, 500, 0, 100, 360, 10.0f, 889, 12); /* 720 degrees in all */
    s_shAct[0].flags20.ll = 0;
    l = find("game: capture: ");
    CHECK(l != NULL && strstr(l, "1, Shadow label 2100 (model 23, from generator 77)") != NULL);
    carry_ticks(10, 500, 0, 0, 0, 0, 900, 0);
    gameover_flag = 1;
    tick();
    l = find("game: capture end: ");
    CHECK(l != NULL && strstr(l, "1, portal (she was taken in: the game over)") != NULL);
    CHECK(l != NULL && strstr(l, "the dive from its tick 73") != NULL);
    CHECK(l != NULL && strstr(l, "(2 full circles)") != NULL);
    /* 71 heading changes of 10 on the circle, and the turn onto the portal */
    CHECK(num_after(l, "net ") >= 710.0f && num_after(l, "net ") < 800.0f);
    CHECK(num_after(l, "path nodes ") == 5.0f); /* 6 node values: 5 changes */
    CHECK(num_after(l, "carry run ") == 66.0f && num_after(l, "carry fly ") == 6.0f &&
          num_after(l, ", dive ") == 11.0f);
    CHECK(num_after(l, "round the portal ") >= 1.9f && num_after(l, "round the portal ") <= 2.1f);
    CHECK(num_after(l, "nearest ") == 0.0f && strstr(l, "reached it yes") != NULL);
    CHECK(num_after(l, "flights ") == 1.0f && num_after(l, "bit 0 rose ") == 0.0f &&
          num_after(l, "bit 9 rose ") == 1.0f);
    CHECK(l != NULL && strstr(l, "portal label 77 at (500, 0, 0)") != NULL);
    CHECK(l != NULL && strstr(l, "brain TO_GENE at the end") != NULL);
    gameover_flag = 0;
    s_girlAct.actMode = 0;
    tick();
    /* 2: straight to the portal, the dive, pulled out: rescued */
    s_shAct[0].wayNodeX = 0;
    grab();
    carry_ticks(10, 400, 0, 0, 0, 0, 889, 0);
    carry_ticks(5, 500, 0, 0, 0, 0, 901, 0);
    s_girlAct.actMode = 0;
    tick();
    l = find("game: capture end: ");
    CHECK(l != NULL && strstr(l, "2, rescued (pulled out at the portal)") != NULL);
    /* 3: let go on the way: dropped */
    grab();
    carry_ticks(5, 300, 0, 0, 0, 0, 888, 0);
    s_girlAct.actMode = 0;
    tick();
    l = find("game: capture end: ");
    CHECK(l != NULL && strstr(l, "3, dropped (before the portal)") != NULL &&
          strstr(l, "carry walk 5") != NULL);
    /* 4: a save state's load cuts it off, and ends the fight */
    grab();
    carry_ticks(3, 300, 0, 0, 0, 0, 888, 0);
    ico_journal_live_state_loaded();
    l = find("game: capture end: ");
    CHECK(l != NULL && strstr(l, "4, cut off (a save state was loaded)") != NULL);
    CHECK(find("game: state load: ") != NULL);
    CHECK(find("(state load)") != NULL);
    l = find("game: fight end: ");
    CHECK(l != NULL && strstr(l, "a save state was loaded") != NULL &&
          strstr(l, "captures 4") != NULL);
    s_girlAct.actMode = 0;
    tick();
    CHECK(count_lines("game: capture: ") == 4 && count_lines("game: capture end: ") == 4);
}

static void test_fight(void)
{
    const char *l;
    int i;

    shadows(0);
    for (i = 0; i < 90; i++) {
        tick(); /* the fight of the captures ends */
    }
    shadows(3);
    tick();
    CHECK(find("game: fight: ") != NULL &&
          strstr(find("game: fight: "), "3 Shadows came (labels 2100, 2101, 2102)") != NULL);
    s_count[ICO_GS_EV_ENEMY_KILLED] = 2;
    tick();
    shadows(1); /* two dissolved */
    tick();
    shadows(0); /* the third went into a portal */
    for (i = 0; i < 90; i++) {
        tick();
    }
    l = find("game: fight end: ");
    CHECK(l != NULL && strstr(l, "no Shadow for 3 s") != NULL &&
          strstr(l, "Shadows came 3 (at most 3 at once), killed 2, gone otherwise 1, left 0") !=
              NULL);
}

static void test_bodies(void)
{
    const char *l;

    s_boyD.root.pos[1] = 500;
    s_boyAct.actMode = 5; /* FALL */
    tick();
    s_boyD.root.pos[1] = 200;
    tick();
    s_boyAct.actMode = 0;
    tick();
    l = find("game: fall: ");
    CHECK(l != NULL && strstr(l, "Ico fell 300 units in 2 ticks from (40, 500, 0), landed in act "
                                 "mode 0") != NULL);
    s_boyAct.actMode = 0x15;
    tick();
    CHECK(find("game: down: ") != NULL && strstr(find("game: down: "), "Ico knocked down") != NULL);
    s_boyAct.actMode = 0x16;
    tick();
    CHECK(find("game: death: ") != NULL && strstr(find("game: death: "), "a fatal fall") != NULL);
    s_boyAct.actMode = 0;
    tick();
}

static void test_story(void)
{
    s_count[ICO_GS_EV_SAVE_DONE] = 1;
    s_arg[ICO_GS_EV_SAVE_DONE] = 312;
    s_count[ICO_GS_EV_CHECKPOINT] = 1;
    s_count[ICO_GS_EV_DEMO_END] = 1;
    s_arg[ICO_GS_EV_DEMO_END] = 2 * 3 + 1;
    tick();
    CHECK(find("game: save: ") != NULL && strstr(find("game: save: "), "couch label 312") != NULL);
    CHECK(find("game: checkpoint: ") != NULL);
    CHECK(find("game: cutscene: ") != NULL &&
          strstr(find("game: cutscene: "), "part 3 skipped") != NULL);
    s_count[ICO_GS_EV_LOAD] = 1;
    tick();
    CHECK(find("game: load: ") != NULL && find("(card load)") != NULL);
}

static void test_budget(void)
{
    const unsigned long left0 = ico_journal_left_out();
    int i;

    for (i = 0; i < 900; i++) {
        s_boyAct.actMode = (i & 1) ? 0 : 0x15;
        tick();
    }
    CHECK(find("game: journal full: ") != NULL &&
          strstr(find("game: journal full: "), "400 down lines this run") != NULL);
    CHECK(count_lines("game: down: ") <= 400 + 2);
    CHECK(ico_journal_left_out() > left0);
    s_boyAct.actMode = 0;
    tick();
}

static void test_forms_and_report(void)
{
    static char text[96 * 1024];
    size_t n;
    int i, bad = 0;

    for (i = 0; i < (s_n < 4096 ? s_n : 4096); i++) {
        if (!form_ok(s_lines[i])) {
            fprintf(stderr, "not the reader's form: %s\n", s_lines[i]);
            bad++;
        }
        CHECK(strlen(s_lines[i]) < ICO_JN_LINE);
    }
    CHECK(bad == 0);
    /* the text the live half hands the report (report.c game-journal.txt) */
    n = ico_journal_report_text(text, sizeof text);
    CHECK(n > 0 && n < sizeof text);
    CHECK(strstr(text, "values in effect (the block of tick") != NULL);
    CHECK(strstr(text, "value tick_rate:") != NULL);
    CHECK(strstr(text, "the last 160 lines:") != NULL);
    CHECK(strstr(text, s_lines[(s_n < 4096 ? s_n : 4096) - 1]) != NULL);
    /* a small buffer is cut, never overrun */
    CHECK(ico_journal_report_text(text, 64) == 63 && strlen(text) == 63);
}

/* A slot caught mid-rewrite (its 480 bytes written, its NUL not yet) is
   printed as its first 479 bytes, never run on into the next slot (or past
   the ring for the last one). */
static void test_torn_slot(void)
{
    static char text[96 * 1024];
    char want[ICO_JN_RING_LINE + 2];
    char *slot = ico_journal__ring_slot(0);

    CHECK(ico_journal__ring_slot(1)[0] != '\0'); /* the ring is full: slot 1 follows */
    memset(slot, 'x', ICO_JN_RING_LINE);
    CHECK(ico_journal_report_text(text, sizeof text) > 0);
    want[0] = '\n';
    memset(want + 1, 'x', ICO_JN_RING_LINE - 1);
    want[ICO_JN_RING_LINE] = '\n';
    want[ICO_JN_RING_LINE + 1] = '\0';
    CHECK(strstr(text, want) != NULL);
    want[ICO_JN_RING_LINE] = 'x';
    CHECK(strstr(text, want) == NULL);
    slot[0] = '\0';
}

static void test_cost(void)
{
    const int n = 200000;
    struct timespec a, b;
    double ns;
    int i;

    /* a capture in progress with three Shadows on the list: the dearest
       tick (no line written) */
    ico_journal_set_sink(NULL);
    shadows(3);
    grab();
    tick();
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (i = 0; i < n; i++) {
        s_shD[0].root.pos[0] = (float)(i % 50);
        s_tick++;
        ico_journal_live_tick();
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    ns = ((double)(b.tv_sec - a.tv_sec) * 1e9 + (double)(b.tv_nsec - a.tv_nsec)) / n;
    printf("game_journal_test: %.0f ns a tick (capture in progress, 3 Shadows)\n", ns);
    CHECK(ns < 50000.0); /* 50 us: far above any machine's; a runaway loop fails it */
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    ico_config_reset("/nonexistent/game_journal_test.toml", "/nonexistent/game_journal_test.ini");
    CHECK(ico_region_select("ntsc") == 0);
    ico_opt_reload();
    ico_journal_reset();
    ico_journal_set_sink(sink);
    setup();
    test_motions();
    test_start_and_stage();
    test_captures();
    test_fight();
    test_bodies();
    test_story();
    test_budget();
    test_forms_and_report();
    test_torn_slot();
    test_cost();
    if (failures != 0) {
        int i;

        for (i = 0; i < (s_n < 4096 ? s_n : 4096); i++) {
            fprintf(stderr, "line %d: %s\n", i, s_lines[i]);
        }
        fprintf(stderr, "game_journal_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("game_journal_test: the first capture's end: %s\n",
           find("game: capture end: tick 1088") != NULL ? find("game: capture end: tick 1088")
                                                        : "(none)");
    printf("game_journal_test: ok (%d lines)\n", s_n);
    return 0;
}
