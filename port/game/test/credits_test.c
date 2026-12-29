/*
 * port/game/test/credits_test.c
 *
 * The staff roll's port credit and the Extras credits' lock, CPU only.
 *
 * The game's staffroll.c (its only path: every line, the port's included,
 * through font_Print's bitmap font) runs over a short table in the disc's
 * forms (the PAL ELF's staffRollNameData opens with
 * "{#FFFFFF80}{R} ICO Staff  ", its headings are "{R}< Game Design > ", its
 * names "{R}Fumito Ueda ", and it closes centred), with font_CheckAlign
 * recording each line the roll posts.  Checked: every disc line is posted,
 * then the port's, the heading and the name last, in the roll's heading and
 * name forms and right aligned; every line, the port's heading and name
 * included, is drawn by font_Print; the roll ends (staffRollStartFlag 0)
 * only after them; the port lines are ASCII and outside the range NULL.  Then
 * the lock: locked with no achievement and no key, unlocked with
 * unlock_credits=1 in the ini.  Last, the engine (credits_live.c) over
 * stubs of the game's side: a start whose stage never comes up fails after
 * its bound with the flag kept, requests the title, and puts the game's
 * state back as the title is entered; one that never
 * left the title is put back at once.  Then Start in each staff scene: the
 * playback is left once (the title requested, the streams faded, the roll
 * stopped, the game's state and flags as before, Options open on Extras'
 * Credits row), kept until the scene can be left; watched to the end it
 * comes back to the same row; a press during the first load counts, the one
 * that opened the row does not; a slow load of the title does not use up the
 * wait for its menu, and a refused reopening gives the title its rows back;
 * no other button leaves it, and the real ending's roll does not react.  The
 * roll's end is the game's own (ico2/script/src/end.c, linked whole with
 * credits_end_stubs.c): watched to the end, the playback raises no ending
 * signal and sets no clear flag.  Then the real ending from the roll's end
 * on, by each disc's own steps: the ending signal once, before the title is
 * asked for, from the save step on the discs that have one and from the logo
 * on the North American and August 2001 discs.  On a disc without the staff scenes'
 * packs (the June 2001 demo) the start is refused and nothing changes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "DisplayFont.h"
#include "adpcm_init.h"
#include "achievements.h"
#include "config.h"
#include "end.h"
#include "ico_credits.h"
#include "ico_gamestate.h"
#include "layout_texture.h"
#include "../../core/region.h"
#include "settings.h"
#include "staffroll.h"
#include "typedef.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c);                  \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* --- the game's side ------------------------------------------------------ */

static char s_l0[] = "{#FFFFFF80}{R} ICO Staff  ";
static char s_blank[] = " ";
static char s_l2[] = "{R}< Game Design > ";
static char s_l4[] = "{R}Fumito Ueda ";
static char s_l6[] = "{C}Presented by";
static char s_l8[] = "@ 2002 Sony Computer Entertainment Inc.";

/* two NULL entries at the end, as the disc's table has; the count is the
   table's less 2, as table_defs.c derives staffRollNameDataNum */
char *staffRollNameData[] = {s_l0, s_blank, s_l2, s_blank, s_l4, s_blank,
                             s_l6, s_blank, s_l8, NULL,    NULL};
int staffRollNameDataNum = (int)(sizeof(staffRollNameData) / sizeof(staffRollNameData[0])) - 2;

int systemStatus[12] = {1, 1}; /* PAL, frame step 1 */

#define MAX_POSTED 128
static const char *s_posted[MAX_POSTED];
static int s_align[MAX_POSTED];
static int s_nPosted;
static int s_fontAlign;

int font_GetHeight(void)
{
    return 20;
}

int font_GetWidth(void)
{
    return 20;
}

void font_Init(void) {}

/* font_CheckAlign's parse of {L}, {R}, {C} (the alignment holds from line
   to line); each call is one posted line */
int font_CheckAlign(SprCol *col, unsigned char *str)
{
    const char *s = (const char *)str;
    const char *p;

    for (p = s; (p = strchr(p, '{')) != NULL; p++) {
        if (p[1] == 'L' && p[2] == '}') {
            s_fontAlign = 1;
        } else if (p[1] == 'R' && p[2] == '}') {
            s_fontAlign = 2;
        } else if (p[1] == 'C' && p[2] == '}') {
            s_fontAlign = 0;
        }
    }
    memset(col, 0, sizeof(*col));
    if (s_nPosted < MAX_POSTED) {
        s_posted[s_nPosted] = s;
        s_align[s_nPosted] = s_fontAlign;
    }
    s_nPosted++;
    return s_fontAlign;
}

/* the lines font_Print drew: the port's heading, name and last line among them */
static int s_printed, s_printedHeading, s_printedName, s_printedLast, s_printedDisc;

void font_Print(unsigned int color, unsigned char *str, float x, float y, int align, SprCol col)
{
    const char *s = (const char *)str;

    (void)color;
    (void)x;
    (void)y;
    (void)align;
    (void)col;
    s_printed++;
    s_printedHeading |= strcmp(s, "{R}< Decompilation and PC Port > ") == 0;
    s_printedName |= strcmp(s, "{R}Nathanial Fine ") == 0;
    s_printedLast |= strcmp(s, "{R}Sad Origami ") == 0;
    s_printedDisc |= strcmp(s, "{R}Fumito Ueda ") == 0;
}

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

void debug_assert(const char *file, int line)
{
    fprintf(stderr, "debug_assert %s:%d\n", file, line);
    exit(1);
}

/* the achievements: none unlocked, no clears */
int ico_ach_find(const char *id)
{
    return strcmp(id, "ra_382763") == 0 ? 0 : -1;
}

IcoAchState ico_ach_state(int i)
{
    (void)i;
    return ICO_ACH_LOCKED;
}

void ico_ach_stats(IcoAchStats *out)
{
    memset(out, 0, sizeof(*out));
}

/* the engine's view of the game (credits_live.c) */
int stage_no = 1;
struct SqEntry *titleAdpcm;
int seEnvForceClose;
int gFlagGameClear;
char gameSysMainSaveBuff[25596];
void *gameSysMemoryFuncList[1];
static unsigned char s_gflags[400];
static unsigned int s_ticks;
static int s_switchTo = -1, s_simpleTo = -1, s_loads, s_world;
static int s_simpleCalls, s_simpleOk = 1; /* the stage change: asked, taken */
PadState pad[16];
int current_layout_id;
static int s_soundRequests; /* script.c's requests not yet open */
static int s_fadeCalls, s_fadeStep;
static int s_ltFade = 2, s_ltSwitched = -1;
static int s_titleReturn = -2, s_decided, s_reopenPage = -1, s_reopenOpt = -1;
static int s_reopenTo = 77; /* the layout the reopening gives, -1 refused */

int gflagChk(int i)
{
    return s_gflags[i];
}

void gflagOn(int i)
{
    s_gflags[i] = 1;
}

void gflagOff(int i)
{
    s_gflags[i] = 0;
}

/* the "world": one int the save image carries */
void gamesysMemorySave(void **tbl, void *mem, void *arg)
{
    (void)tbl;
    (void)arg;
    memcpy(mem, &s_world, sizeof(s_world));
}

void gamesysMemoryLoad(void **tbl, void *mem, void *arg)
{
    (void)tbl;
    (void)arg;
    memcpy(&s_world, mem, sizeof(s_world));
    s_loads++;
}

const AdpcmDataRec adpcmFile[64];

void ico_adpcm_set_start(int no, int bytes)
{
    (void)no;
    (void)bytes;
}

void stgmgrForceSwitchWithFade(int stage, float fadeIn, float fadeOut)
{
    (void)fadeIn;
    (void)fadeOut;
    s_switchTo = stage;
}

void ACTGame_SetActors_Debug(int stage, unsigned char flag)
{
    (void)stage;
    (void)flag;
}

void ACTGame_StageChangeGObjID(int no, int kind, int idx)
{
    (void)no;
    (void)kind;
    s_world = idx; /* the boy's record moved to the entrance */
}

int RequestStageChangeSimple(int no, float speed, float wait, unsigned char r, unsigned char gr,
                             unsigned char b)
{
    (void)speed;
    (void)wait;
    (void)r;
    (void)gr;
    (void)b;
    s_simpleCalls++;
    if (s_simpleOk) {
        s_simpleTo = no;
    }
    return s_simpleOk;
}

int scpAdpcmPlayRequestNum(void)
{
    return s_soundRequests;
}

void AdpcmFadeCloseAll(short step)
{
    s_fadeCalls++;
    s_fadeStep = step;
}

int lt_fade_status(void)
{
    return s_ltFade;
}

void lt_switch_layout(int no)
{
    s_ltSwitched = no;
}

void ui_settings_title_return(int page)
{
    s_titleReturn = page;
}

int ui_settings_title_decided(void)
{
    return s_decided;
}

int ui_settings_reopen_row(int page, int opt)
{
    s_reopenPage = page;
    s_reopenOpt = opt;
    return s_reopenTo;
}

unsigned int ico_host_main_ticks(void)
{
    return s_ticks;
}

/* end.c's side: the ending signal, the scenes' stage change, the actor its
   mail table is hung on, and the wait its threads sleep in */
static int s_endings, s_endingArg, s_changeTo = -1;
static int s_changes, s_changeEndings; /* stage changes, endings by the last */
static Act s_act;
static int s_rollWaits; /* waits left until the roll ends */
static int s_clearSeen; /* gFlagGameClear seen set in a wait */

static void mainTicks(int n);

void ico_gs_signal(int event, int arg)
{
    if (event == ICO_GS_EV_ENDING) {
        s_endings++;
        s_endingArg = arg;
    }
}

int RequestStageChange(int no, struct GObj *g, struct GObj *girl, float speed, float wait)
{
    (void)g;
    (void)girl;
    (void)speed;
    (void)wait;
    s_changeTo = no;
    s_changes++;
    s_changeEndings = s_endings;
    return 1;
}

struct Act *actInitialize(struct GObj *self)
{
    (void)self;
    return &s_act;
}

void _ACTWait(int frames)
{
    if (s_rollWaits > 0) {
        mainTicks(frames);
        if (--s_rollWaits == 0) {
            staffRollStartFlag = 0;
        }
        return;
    }
    /* the save step waits for its menus to be done: they are */
    s_clearSeen |= gFlagGameClear;
    current_layout_id = PAL_JPNKORCNCHN(54, 51);
}

int scpFadeChk(void)
{
    return 0;
}

/* --- the tests ------------------------------------------------------------- */

/* what the roll's bitmap font draws: ASCII 0x20-0x7E without the backtick
   (DisplayFont.c) */
static int ascii(const char *s)
{
    for (; *s; s++) {
        if ((unsigned char)*s < 0x20 || (unsigned char)*s > 0x7E || *s == '`') {
            return 0;
        }
    }
    return 1;
}

/* the port's non-blank lines, each with the blank lines before it (the
   user's lists, the handles as written): the port's credit, the
   translators, the contributors, the special thanks (the disc's own
   heading text) */
static const struct {
    int blanks;
    const char *text;
    int heading;
} kPortRoll[] = {
    {12, "{R}< Decompilation and PC Port > ", 1},
    {4, "{R}Nathanial Fine ", 0},
    {12, "{R}< Translation > ", 1},
    {4, "{R}bob-ttz ", 0},
    {2, "{R}cobra838 ", 0},
    {2, "{R}ichagas7 ", 0},
    {12, "{R}< Contributors > ", 1},
    {4, "{R}katsifolis ", 0},
    {2, "{R}braito4 ", 0},
    {2, "{R}neetgon ", 0},
    {2, "{R}KClough ", 0},
    {2, "{R}MesaBlack ", 0},
    {12, "{R}< Special Thanks > ", 1},
    {4, "{R}Sad Origami ", 0},
};

#define PORT_ROLL_N ((int)(sizeof(kPortRoll) / sizeof(kPortRoll[0])))

static void test_roll(void)
{
    int n = staffRollNameDataNum;
    int port = ico_roll_port_count();
    int expect = 0;
    int steps = 0;
    int i, j;

    for (j = 0; j < PORT_ROLL_N; j++) {
        expect += kPortRoll[j].blanks + 1;
    }
    printf("roll: %d port lines, %d expected\n", port, expect);
    CHECK(port == expect && port == 90);
    CHECK(port == ICO_ROLL_PORT_LAST + 1);
    CHECK(ICO_ROLL_PORT_HEADING == kPortRoll[0].blanks);
    CHECK(ICO_ROLL_PORT_NAME == ICO_ROLL_PORT_HEADING + kPortRoll[1].blanks + 1);
    CHECK(ico_roll_port_line(-1) == NULL && ico_roll_port_line(port) == NULL);
    for (i = 0; i < port; i++) {
        CHECK(ico_roll_port_line(i) != NULL && *ico_roll_port_line(i) != NULL);
        CHECK(ascii(*ico_roll_port_line(i)));
        /* the same storage each time: staffroll.c keeps the pointer */
        CHECK(ico_roll_port_line(i) == ico_roll_port_line(i));
    }
    /* the table as ico_roll_port_line gives it, before any roll */
    for (i = 0, j = 0; j < PORT_ROLL_N && i < port; j++) {
        for (int b = 0; b < kPortRoll[j].blanks && i < port; b++, i++) {
            CHECK(strcmp(*ico_roll_port_line(i), " ") == 0);
        }
        if (i < port) {
            CHECK(strcmp(*ico_roll_port_line(i), kPortRoll[j].text) == 0);
            i++;
        }
    }
    CHECK(i == port && j == PORT_ROLL_N);

    staffRollStart(1.0f, 255);
    CHECK(staffRollStartFlag == 1);
    while (staffRollStartFlag != 0 && steps < 1000000) {
        staffRollMain();
        steps++;
    }
    CHECK(staffRollStartFlag == 0);
    printf("roll: %d lines posted in %d frames\n", s_nPosted, steps);
    CHECK(s_nPosted == n + port);
    if (s_nPosted != n + port || s_nPosted > MAX_POSTED) {
        return;
    }
    /* the disc's lines first, in order, untouched */
    for (i = 0; i < n; i++) {
        CHECK(s_posted[i] == staffRollNameData[i]);
    }
    /* then the port's: per block a gap of blank lines, the heading, four
       blank lines, the names with two blank lines between them */
    i = n;
    for (j = 0; j < PORT_ROLL_N; j++) {
        const char *s;

        for (int b = 0; b < kPortRoll[j].blanks; b++, i++) {
            CHECK(strcmp(s_posted[i], " ") == 0);
        }
        s = s_posted[i];
        CHECK(strcmp(s, kPortRoll[j].text) == 0);
        /* every non-blank line is right-aligned by its {R} */
        CHECK(strncmp(s, "{R}", 3) == 0 && s_align[i] == 2);
        if (kPortRoll[j].heading) {
            /* the roll's heading form: {R}, "< ", " > " */
            CHECK(strncmp(s, "{R}< ", 5) == 0 && strstr(s, " > ") != NULL);
            /* the gaps of the disc's rhythm: 7-20 blanks before a heading,
               four after it */
            CHECK(kPortRoll[j].blanks >= 7 && kPortRoll[j].blanks <= 20);
            CHECK(j + 1 < PORT_ROLL_N && !kPortRoll[j + 1].heading && kPortRoll[j + 1].blanks == 4);
        } else {
            CHECK(strstr(s, "< ") == NULL);
        }
        i++;
    }
    CHECK(i == s_nPosted);
    /* the port credit's indices among the port lines */
    CHECK(strcmp(s_posted[n + ICO_ROLL_PORT_HEADING], "{R}< Decompilation and PC Port > ") == 0);
    CHECK(strcmp(s_posted[n + ICO_ROLL_PORT_NAME], "{R}Nathanial Fine ") == 0);
    /* Sad Origami is the roll's last line */
    CHECK(strcmp(s_posted[n + ICO_ROLL_PORT_LAST], "{R}Sad Origami ") == 0);
    CHECK(s_nPosted - 1 == n + ICO_ROLL_PORT_LAST);
    /* the copyright line, centred by the disc's {C}, stays as it was */
    CHECK(s_align[n - 1] == 0);
    /* every line is drawn by the roll's own bitmap font: the
       disc's and the port's */
    printf("roll: %d font_Print calls\n", s_printed);
    CHECK(s_printed > 0 && s_printedDisc && s_printedHeading && s_printedName && s_printedLast);
}

static void test_lock(const char *dir, const char *slug)
{
    char none[600], ini[600];
    FILE *f;

    /* one pair of files a disc: the seven credits_* tests run side by side
       under ctest --parallel (CI), and a shared name raced one test's
       remove() against another's read (the arm64 job's credits_cn) */
    snprintf(none, sizeof(none), "%s/credits_no_config_%s.toml", dir, slug);
    snprintf(ini, sizeof(ini), "%s/credits_unlock_%s.ini", dir, slug);
    remove(none);
    ico_config_reset(none, none);
    CHECK(!ico_credits_unlocked());
    CHECK(!ico_credits_active());
    f = fopen(ini, "w");
    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    fputs("unlock_credits=1\n", f);
    fclose(f);
    ico_config_reset(none, ini);
    CHECK(ico_credits_unlocked());
    ico_config_reset(none, none);
    remove(ini);
    /* no engine in this program: the start fails and leaves the flag off */
    CHECK(ico_credits_start() < 0);
    CHECK(!ico_credits_active());
}

/* credits_live.c (host_loop.c declares it so too) */
void ico_credits_engine_install(void);

/* polls n Main ticks */
static void runTicks(unsigned int n)
{
    while (n-- > 0) {
        s_ticks++;
        ico_credits_host_poll();
    }
}

/* a disc whose DATA.DF has no STGSTAFF1.DF: the start is refused (logged
   "credits: failed: this disc ... has no staff roll"), nothing is kept,
   switched or moved */
static void test_engine_refused(void)
{
    ico_credits_engine_install();
    stage_no = 1;
    systemStatus[6] = 0;
    s_world = 7;
    s_switchTo = -1;
    s_simpleTo = -1;
    s_loads = 0;
    memset(s_gflags, 0, sizeof(s_gflags));
    s_gflags[10] = 1;
    CHECK(ico_credits_start() < 0);
    CHECK(!ico_credits_active() && s_switchTo == -1 && s_world == 7 && s_loads == 0);
    runTicks(5000);
    CHECK(!ico_credits_active() && s_simpleTo == -1 && s_loads == 0 && s_gflags[10] == 1);
    ico_credits_set_engine(NULL);
}

static void test_engine_failure(void)
{
    if (!ico_region_cur()->credits_staff_packs) {
        test_engine_refused();
        return;
    }
    ico_credits_engine_install();
    /* a stage change that starts and never ends */
    stage_no = 1;
    systemStatus[6] = 0;
    s_world = 7;
    gFlagGameClear = 1;
    memset(s_gflags, 0, sizeof(s_gflags));
    s_gflags[10] = 1;
    gameSysMainSaveBuff[0] = 'C';
    s_loads = 0;
    const int to = ico_credits_start();
    CHECK(to == ico_region_cur()->layout_scene && ico_credits_active() &&
          s_switchTo == ICO_CREDITS_STAGE);
    /* the boy at the ending's entrance: the disc's exit into STAFF1 (216 on
       the European disc, 212 on the North American and the August 2001
       preview; test_region holds each row's) */
    CHECK(s_world == ico_region_cur()->credits_entrance_exit);
    /* the roll's start logs the song's place against the table's (the
       engine's roll: no song opened here, so -1) */
    ico_roll_started(3);
    systemStatus[6] = 1;
    s_gflags[10] = 0; /* what the staff scenes would change */
    s_gflags[20] = 1;
    gameSysMainSaveBuff[0] = 'X';
    runTicks(2000);
    /* past REACH_TICKS with the stage change running: still waiting */
    CHECK(ico_credits_active() && s_simpleTo == -1 && s_loads == 0);
    runTicks(3000);
    /* past REACH_LIMIT: failed, the title requested, the flag kept */
    CHECK(s_simpleTo == 1 && ico_credits_active() && s_loads == 0);
    /* a late STAFF1 entry does not end it; the title's does, the state put
       back */
    ico_credits_stage_enter(ICO_CREDITS_STAGE);
    CHECK(ico_credits_active());
    stage_no = 1;
    systemStatus[6] = 0;
    ico_credits_stage_enter(1);
    CHECK(!ico_credits_active() && s_loads == 1 && s_world == 7);
    CHECK(s_gflags[10] == 1 && s_gflags[20] == 0 && gFlagGameClear == 1);
    CHECK(gameSysMainSaveBuff[0] == 'C');

    /* the title never left: put back once REACH_TICKS pass */
    s_simpleTo = -1;
    s_loads = 0;
    CHECK(ico_credits_start() >= 0 && ico_credits_active());
    runTicks(1600);
    CHECK(!ico_credits_active() && s_loads == 1 && s_world == 7 && s_simpleTo == -1);

    /* the title does not come back either: put back after RETURN_TICKS */
    s_loads = 0;
    CHECK(ico_credits_start() >= 0);
    systemStatus[6] = 1;
    runTicks(4600);
    CHECK(s_simpleTo == 1 && ico_credits_active());
    runTicks(1600);
    CHECK(!ico_credits_active() && s_loads == 1 && s_world == 7);
    systemStatus[6] = 0;
    ico_credits_set_engine(NULL);
}

/* one Main tick: the pad's press edges as Main read them, then the two host
   polls of its vsyncs */
static void mainTick(int flags)
{
    pad[0].flags = flags;
    ico_credits_main_tick();
    s_ticks++;
    ico_credits_host_poll();
    ico_credits_host_poll();
    pad[0].flags = 0;
}

static void mainTicks(int n)
{
    while (n-- > 0) {
        mainTick(0);
    }
}

#define PRESS_START 0x800

/* the playback started from the title, STAFF1's load running */
static void startLoad(void)
{
    stage_no = 1;
    systemStatus[6] = 0;
    s_world = 7;
    gFlagGameClear = 1;
    memset(s_gflags, 0, sizeof(s_gflags));
    s_gflags[10] = 1;
    s_simpleTo = -1;
    s_simpleCalls = s_loads = s_fadeCalls = s_soundRequests = 0;
    s_simpleOk = 1;
    s_titleReturn = -2;
    s_reopenPage = s_reopenOpt = s_ltSwitched = -1;
    s_reopenTo = 77;
    s_decided = 0;
    CHECK(ico_credits_start() >= 0);
    systemStatus[6] = 1;
}

/* the load over: the scene `stage` up, the roll running, the state the
   scenes would leave behind */
static void sceneUp(int stage)
{
    stage_no = ICO_CREDITS_STAGE;
    systemStatus[6] = 0;
    mainTick(0);
    stage_no = stage;
    staffRollStartFlag = 1;
    s_gflags[10] = 0;
    s_gflags[20] = 1;
}

static void startScene(int stage)
{
    startLoad();
    sceneUp(stage);
}

/* the title entered, then its menu up: the state as before the playback and
   Options on Extras' Credits row, once */
static void backAtTitle(void)
{
    stage_no = 1;
    ico_credits_stage_enter(1);
    CHECK(!ico_credits_active() && staffRollStartFlag == 0);
    CHECK(s_loads == 1 && s_world == 7 && gFlagGameClear == 1);
    CHECK(s_gflags[10] == 1 && s_gflags[20] == 0);
    CHECK(s_titleReturn == UI_PAGE_EXTRAS);
    current_layout_id = ico_region_cur()->layout_title_new;
    mainTicks(5);
    CHECK(s_reopenPage == -1); /* the title's card check has not decided */
    s_decided = 1;
    mainTicks(5);
    CHECK(s_reopenPage == UI_PAGE_EXTRAS && s_reopenOpt == UI_OPT_EXTRAS_CREDITS);
    CHECK(s_ltSwitched == 77);
}

/* the last scene's own thread (end.c actStaff3RollChk) until the roll ends:
   the title requested, no ending signal, no clear flag; then the game's
   logo and, on the discs that have it, save step, reached by hand: silent
   under the playback */
static void test_watched(void)
{
    const int hasStep = !ICO_NTSCAUG6JUN26;

    startScene(ICO_CREDITS_STAGE + 2);
    gFlagGameClear = 0; /* a first ending: its save step would set it */
    s_endings = 0;
    s_changeTo = -1;
    s_rollWaits = 200;
    actStaff3RollChk(NULL);
    CHECK(s_simpleTo == ICO_CREDITS_TITLE_STAGE && s_simpleCalls == 1 && s_changeTo == -1);
    CHECK(s_endings == 0 && gFlagGameClear == 0);
    actEndLogoChk(NULL);
    if (hasStep) {
        s_clearSeen = 0;
        s_act.mail[0].func(NULL);
        CHECK(!s_clearSeen);
    }
    CHECK(s_endings == 0);
    backAtTitle();
    CHECK(s_endings == 0);
}

/* the real ending from the roll's end to the title, each disc's own steps
   (end.c), in a first journey and in a New Game+: the roll's end asks for the
   beach and signals nothing; the END stage's logo, then the save step where
   the disc has one, signal the ending once, with the clear flag as it was,
   before they ask for the title.  The clear flag is set by the save step only
   and so never on the discs without it */
static void test_real_ending(void)
{
    const int hasStep = !ICO_NTSCAUG6JUN26;

    if (!ico_region_cur()->credits_staff_packs) {
        return; /* the June 2001 demo: no staff scene and no END stage on the disc */
    }
    for (int clear = 0; clear < 2; clear++) {
        CHECK(!ico_credits_active());
        gFlagGameClear = clear;
        s_endings = s_changes = s_clearSeen = 0;
        s_endingArg = s_changeTo = -1;
        staffRollStartFlag = 1;
        s_rollWaits = 200;
        actStaff3RollChk(NULL);
        CHECK(s_endings == 0 && s_changes == 1 && s_changeTo == 1);

        actEndLogo(NULL);
        CHECK(s_act.mail[0].func == actEndLogoChk);
        s_act.mail[0].func(NULL);
        if (hasStep) {
            CHECK(s_endings == 0 && s_changes == 1 && s_act.mail[0].func != actEndLogoChk);
            s_act.mail[0].func(NULL);
        }
        CHECK(s_endings == 1 && s_endingArg == clear);
        CHECK(s_changes == 2 && s_changeTo == 1 && s_changeEndings == 1);
        CHECK(s_clearSeen == (hasStep || clear));
        CHECK(gFlagGameClear == clear);
    }
    gFlagGameClear = 0;
}

static void test_leave(void)
{
    if (!ico_region_cur()->credits_staff_packs) {
        return;
    }
    ico_credits_engine_install();
    /* Start in each of the three staff scenes */
    for (int k = 0; k < 3; k++) {
        startScene(ICO_CREDITS_STAGE + k);
        mainTicks(100);
        CHECK(s_simpleCalls == 0 && ico_credits_active());
        mainTick(PRESS_START);
        CHECK(s_simpleTo == ICO_CREDITS_TITLE_STAGE && s_fadeCalls == 1 && s_fadeStep > 0);
        /* the roll goes on under the fade; a second press asks nothing */
        CHECK(staffRollStartFlag == 1 && ico_credits_active());
        mainTick(PRESS_START);
        mainTicks(10);
        CHECK(s_simpleCalls == 1 && s_fadeCalls == 1);
        backAtTitle();
    }

    /* the other buttons do not leave (Triangle, Cross, Circle, the rest) */
    startScene(ICO_CREDITS_STAGE);
    mainTicks(100);
    mainTick(0xFFFF & ~PRESS_START);
    mainTicks(100);
    CHECK(s_simpleCalls == 0 && s_fadeCalls == 0 && ico_credits_active());
    backAtTitle();
    /* watched to the end */
    test_watched();

    /* the press that opened the row (Start with it here) is still in the
       flags at the end of that tick: not counted */
    startLoad();
    mainTick(0x40 | PRESS_START);
    mainTicks(300);
    sceneUp(ICO_CREDITS_STAGE);
    mainTicks(200);
    CHECK(s_simpleCalls == 0 && ico_credits_active());
    mainTick(PRESS_START);
    backAtTitle();

    /* Start during STAFF1's load: kept, and the scene left once it can be */
    startLoad();
    mainTick(0x40);
    mainTicks(5);
    mainTick(PRESS_START);
    mainTicks(300);
    CHECK(s_simpleCalls == 0 && ico_credits_active());
    sceneUp(ICO_CREDITS_STAGE);
    mainTicks(100);
    CHECK(s_simpleTo == ICO_CREDITS_TITLE_STAGE && s_simpleCalls == 1 && s_fadeCalls == 1);
    backAtTitle();

    /* the title's load takes longer than the wait for its menu: that wait
       starts with the title up, so Options still open on Extras */
    startScene(ICO_CREDITS_STAGE);
    mainTicks(100);
    mainTick(PRESS_START);
    stage_no = 1;
    systemStatus[6] = 1;
    ico_credits_stage_enter(1);
    mainTicks(1000);
    CHECK(s_titleReturn == UI_PAGE_EXTRAS && s_reopenPage == -1);
    systemStatus[6] = 0;
    current_layout_id = ico_region_cur()->layout_title_new;
    mainTicks(20);
    s_decided = 1;
    mainTicks(5);
    CHECK(s_reopenPage == UI_PAGE_EXTRAS && s_ltSwitched == 77);

    /* the reopening refused: no layout switched to, the return taken back so
       the title shows its rows, and not tried again */
    startScene(ICO_CREDITS_STAGE);
    mainTicks(100);
    mainTick(PRESS_START);
    stage_no = 1;
    ico_credits_stage_enter(1);
    s_decided = 1;
    s_reopenTo = -1;
    mainTick(0);
    CHECK(s_reopenPage == UI_PAGE_EXTRAS && s_ltSwitched == -1 && s_titleReturn == -1);
    s_reopenPage = -1;
    mainTicks(5);
    CHECK(s_reopenPage == -1);

    /* a press as a scene comes up is kept until its sound request is made
       and open, or that stream would play on over the title */
    startScene(ICO_CREDITS_STAGE + 2);
    mainTick(PRESS_START);
    mainTicks(5);
    CHECK(s_simpleCalls == 0 && s_fadeCalls == 0);
    s_soundRequests = 1;
    mainTicks(60);
    CHECK(s_simpleCalls == 0 && s_fadeCalls == 0);
    s_soundRequests = 0;
    mainTick(0);
    CHECK(s_simpleTo == ICO_CREDITS_TITLE_STAGE && s_fadeCalls == 1);
    backAtTitle();

    /* a press while the scene's own change to the next is asked (refused),
       then under way: left in the next scene, the song not cut before */
    startScene(ICO_CREDITS_STAGE);
    mainTicks(100);
    s_simpleOk = 0;
    mainTick(PRESS_START);
    CHECK(s_simpleTo == -1 && s_fadeCalls == 0);
    systemStatus[6] = 1;
    mainTicks(50);
    s_simpleOk = 1;
    s_simpleCalls = 0;
    mainTicks(50);
    CHECK(s_simpleCalls == 0);
    stage_no = ICO_CREDITS_STAGE + 1;
    systemStatus[6] = 0;
    mainTicks(100);
    CHECK(s_simpleTo == ICO_CREDITS_TITLE_STAGE && s_simpleCalls == 1 && s_fadeCalls == 1);
    backAtTitle();

    /* a title whose menu never comes: Options stay closed, the title shown */
    startScene(ICO_CREDITS_STAGE);
    mainTicks(100);
    mainTick(PRESS_START);
    stage_no = 1;
    ico_credits_stage_enter(1);
    mainTicks(400);
    CHECK(s_reopenPage == -1 && s_titleReturn == -1);

    /* the real ending's roll: no playback, so Start does nothing, in any of
       its scenes, and the flags the ending sets are left alone */
    s_simpleCalls = s_fadeCalls = s_loads = 0;
    for (int k = 0; k < 3; k++) {
        stage_no = ICO_CREDITS_STAGE + k;
        staffRollStartFlag = 1;
        s_gflags[20] = 1;
        mainTicks(100);
        mainTick(PRESS_START);
        mainTicks(100);
        CHECK(s_simpleCalls == 0 && s_fadeCalls == 0 && s_loads == 0);
        CHECK(staffRollStartFlag == 1 && s_gflags[20] == 1 && !ico_credits_active());
    }
    staffRollStartFlag = 0;
    stage_no = 1;
    ico_credits_set_engine(NULL);
}

/* the region's numbers the playback runs on: STAFF1, the ending's song, the
   empty layout a scene switches to (port/core/region.h) */
static void test_region(void)
{
    /* each disc's numbers as its region file states them, literal here (not
       read back from the table under test), in config/regions.txt's order:
       STAFF1, the empty scene layout, the roll's offset in the song, the
       song's adpcmFile row, the exit row into STAFF1, the boy's record,
       whether DATA.DF holds the staff scenes' packs (STGSTAFF1.DF ..).  The
       Japanese, Korean and Asian discs share the Japanese program's numbers
       (region_kor.c's and region_cn.c's rows copy region_jpn.c's); the North
       American, August 2001 and June 2001 discs differ in the exit, the boy
       and, on the demo, the song and STAFF1 (TARGETS.md); the demo's DATA.DF
       (49 entries) has none of the staff scenes' packs */
    static const struct {
        int stage, scene, roll_ms, song, exit, boy, packs;
    } want[] = {
        {60, 55, 151080, 47, 216, 54, 1}, /* pal */
        {58, 52, 151050, 47, 216, 54, 1}, /* jpn */
        {58, 52, 151050, 47, 216, 54, 1}, /* kor */
        {58, 51, 151050, 47, 212, 51, 1}, /* ntsc */
        {58, 51, 151050, 47, 212, 50, 1}, /* aug6 */
        {59, 51, 151050, 46, 212, 47, 0}, /* jun26 */
        {58, 52, 151050, 47, 216, 54, 1}, /* cn */
        {58, 52, 151050, 47, 216, 54, 1}, /* chn */
    };

    const int n = (int)(sizeof(want) / sizeof(want[0]));

    CHECK(n == ICO_REGION_COUNT);
    if (ico_region < 0 || ico_region >= n) {
        CHECK(0);
        return;
    }
    CHECK(ICO_CREDITS_STAGE == want[ico_region].stage);
    CHECK(ICO_CREDITS_TITLE_STAGE == 1);
    CHECK(ico_region_cur()->credits_song == want[ico_region].song);
    CHECK(ico_region_cur()->layout_scene == want[ico_region].scene);
    CHECK(ico_region_cur()->credits_roll_ms == want[ico_region].roll_ms);
    CHECK(ico_region_cur()->credits_entrance_exit == want[ico_region].exit &&
          ico_region_cur()->credits_boy_label == want[ico_region].boy);
    CHECK(ico_region_cur()->credits_staff_packs == want[ico_region].packs);
}

int main(int argc, char **argv)
{
    /* credits_test DIR [SLUG]: that disc's region (ctests credits_<slug>) */
    if (argc > 2) {
        CHECK(ico_region_select(argv[2]) == 0);
    }
    test_region();
    test_roll();
    test_lock(argc > 1 ? argv[1] : ".", argc > 2 ? argv[2] : "pal");
    test_engine_failure();
    test_leave();
    test_real_ending();
    if (failures) {
        fprintf(stderr, "credits_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("credits_test: ok (%s)\n", ico_region_cur()->disc_id);
    return 0;
}
