/*
 * port/game/test/kanban_boot_test.c
 *
 * The boot's card check and signs (ico2/common/src/kanbanBoot.c, compiled in
 * below so its statics are in reach) on the CPU, for a first boot (a card
 * without the game's save) and a later one (a card with it), with the rest
 * of the game stubbed:
 *   - main.c's two boot values first, from a synthetic config: [game]
 *     language "de" and no [video] video_mode give the language 4 and 60 Hz
 *     (systemStatus[0] 0) before the first tick;
 *   - the boot then runs to kanbanBootEnd without reloading stage 1, without
 *     gsResetFunc, with one card check (one chdir on port 0), no language or
 *     50/60 Hz sign (kanbanReqAdd 0 or 1), no layout switch, never in the
 *     steps after the screens (102, 190..202), and with the Sony presents
 *     sign (kanbanReqAdd 2) shown once;
 *   - the values main.c set are the ones in force at the end, also when the
 *     card's system file holds others (a later boot: language 5, PAL);
 *   - with stage 1's load running into the check (systemStatus[6] until a
 *     set tick, as in a start-up's log: the load ends at Main tick 117, steps
 *     101, 300 and -1 are logged at 118, 119 and 120 and bootStep 3 at 121),
 *     every frame from the check's step 2 to the tick that asks for the Sony
 *     presents sign is a keep frame (fbKeep 1 at the frame's kick, after the
 *     tick and after the stage manager's end of the load), and that tick's
 *     frame is not: it carries the sign's backdrop (kanbanExec runs after
 *     kanbanBootMain in the tick, icoMisc.c).  The stage manager's end of the
 *     load is StageManager.c's fadeOut 0 path as the port has it (fadeStatus
 *     0, fbKeep 0 unless ico_kanban_boot_holds_keep), run before the tick
 *     that sees the load's end and, the other order the threads can take,
 *     between the tick before it and that tick's kick.  The step ticks are
 *     the log's.
 * With a region slug ("jpn", "kor", "cn", "ntsc", "aug6", "jun26": ctests kanban_boot_jpn,
 * kanban_boot_kor, kanban_boot_cn, kanban_boot_ntsc, kanban_boot_aug6, kanban_boot_jun26) the
 * same runs on that disc,
 * whose card check is kanbanBootMcCheck_jpn: no language step, no video
 * step, no read of the card's system file (so neither cameraMove nor
 * palMode), NonLinearCameraMove 0 (the disc has no language word) and
 * systemStatus[0] 0 (60 Hz) from the start and throughout, one card check,
 * the presents sign (its sign 0) once and no card warning (its sign 3);
 * over the load the check asks for the presents sign within a few ticks,
 * before the load ends, and every frame from its step 2 to that tick is a
 * keep frame.
 * With no card in either port, and with a full card in port 0 (no room for
 * the save), every disc's check puts up its card warning (the European
 * disc's sign 5 at step 301, the Japanese program's sign 3 at step 100); the
 * first answer is the item that checks the card again (the warning comes
 * back after one more check), the second the item that starts without a
 * card, and the boot goes on to the presents sign and its end. That item is
 * the European 41 (step 302), the Japanese 11 and the Korean 5 (step 101,
 * PAL_KOR(11, 5); upstream kanbanBoot.c), and the other program's value is
 * the one that checks again.
 * The North American disc and the August 2001 preview run the same check
 * (kanbanBootMcCheck_jpn; ico_region_info_ntsc and _aug6 have no language word and
 * a fixed 60 Hz) with two differences kanbanBoot.c carries for them: the check
 * has no retries (a card check is the two ports, 2 chdirs, 4 over the warning's two
 * answers with no card as with a full one, not 22), and the warning's "continue" is the
 * Korean disc's item 5 (11 checks again), whose signs are left to step 2's
 * kanbanReqAllDelFade.
 * The June 2001 demo has no card check in its boot at all (kanbanBootMain_jun26;
 * its kanbanBootMcCheck_jun26 is not reached): the presents sign (sign 0) goes up
 * in the first tick, step 3 lets go of the kept frame (fbKeep 0) whatever the
 * card holds, the wait is (60 - systemStatus[0] * 10) / systemStatus[1] * 3 ticks,
 * the boot then waits for the load and ends two ticks after.  Its runs are
 * bootDemo's: no chdir, no card warning with no card or a full one, with and
 * without Skip the opening and over the load.
 * With Skip the opening on ([gameplay] skip_opening, read at bootStep 0;
 * the runs above have it off): over the load, in both of the stage
 * manager's orders, no presents sign is asked for, the card check's steps
 * keep their ticks, ico_kanban_boot_holds_keep is 1 from bootStep 2 to 7
 * and 0 after, every frame from the check's step 2 to the boot's end is a
 * keep frame, and the tick that sets kanbanBootEnd lets go of it (its frame
 * is not a keep frame): two ticks after bootStep 3 on the European disc,
 * two after the load's end on the Japanese program, which waits for the
 * load at step 5.  With no card and with a full card, the card warning
 * still comes up twice and lets go of the keep at its own sign as without
 * the option (every frame before it is a keep frame); after the start
 * without a card the check's end takes the keep again until the boot's end,
 * and, with the signs fading over several ticks (here 8), step 7 waits for
 * the warning's signs to be gone and ends in the tick after.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "sysconf.h"
#include "../../core/region.h" /* ico_region_select: the Japanese run */
/* the boot, as the game's own source; stubs below satisfy it (its step
   log, diag_host.c's in ico_platform, is the test's own here) */
#define ico_host_kanban_step test_kanban_step
#include "../../../ico2/common/src/kanbanBoot.c"

static int failures;
static int s_jpn;  /* the Japanese program's run (every disc but the European) */
static int s_2001; /* the North American disc and the August 2001 preview: no card retries */
static int s_demo; /* the June 2001 demo: kanbanBootMain_jun26, no card check */

/* the language main.c sets from [game] language "de": German (4) on the
   European disc, 0 on the Japanese one (no language word) */
#define WANT_LANG (s_jpn ? 0 : 4)
/* the signs kanbanBoot.c asks for: the presents sign, the card warning */
#define SIGN_PRESENTS (s_jpn ? 0 : 2)
#define SIGN_WARNING (s_jpn ? 3 : 5)

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* --- the game's globals kanbanBoot.c reads ------------------------------- */
int systemStatus[12] = {1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7}; /* main.c's .data */
int NonLinearCameraMove;
int fbKeep;
int fadeStatus;
LtProp texLayout[LT_CHN_WARNING + 2];
McProductFile IosMcProductFile[2];

/* --- what the boot calls, counted ---------------------------------------- */
static struct {
    int reloads, layoutSwitches, gsResets, chdirs, loads, adds[LT_CHN_WARNING + 1], badStep, ticks;
    int savePresent;
    int card;       /* port 0: CARD_ROOM, CARD_NONE (no card in either port), CARD_FULL */
    int answers[2]; /* the item the card warning is answered with, first and later */
    /* the tick each step was first logged at (kanbanBootMain's entry), -1
       before: card steps 100, 101, 300 and -1, bootStep 3 */
    int at100, at101, at300, atEnd, atBoot3;
    /* the ticks a sign takes to fade once deleted (0: at once, the runs
       without the option), and each sign's ticks left */
    int fadeTicks, fade[16];
} s;

/* port/game/options.c's [gameplay] skip_opening, the test's */
static int s_skip;

int ico_opt_skip_opening(void)
{
    return s_skip;
}

enum { CARD_ROOM, CARD_NONE, CARD_FULL };

static Kanban s_signs[16];
static int s_signCount;

Kanban *kanbanReqAdd(int no, int pri)
{
    (void)pri;
    if (no >= 0 && no <= LT_CHN_WARNING) {
        s.adds[no]++;
    }
    Kanban *k = &s_signs[s_signCount % 16];
    s.fade[s_signCount++ % 16] = 0;
    memset(k, 0, sizeof(*k));
    k->layout = &texLayout[no + 1];
    k->key = 1; /* answered at once */
    if (no == SIGN_WARNING && s.card != CARD_ROOM) {
        /* the item the player picks on the card warning */
        k->layout->curItem = s.answers[s.adds[no] > 1 ? 1 : 0];
    }
    return k;
}

void kanbanReqDel(Kanban *self)
{
    self->layout = 0;
    s.fade[self - s_signs] = 0;
}

/* a deleted sign is gone at once, or after s.fadeTicks of signsTick */
static void fadeSign(Kanban *k)
{
    if (k->layout == 0 || s.fade[k - s_signs] > 0) {
        return;
    }
    if (s.fadeTicks == 0) {
        k->layout = 0;
    } else {
        s.fade[k - s_signs] = s.fadeTicks;
    }
}

void kanbanReqDelFade(Kanban *self)
{
    fadeSign(self);
}

void kanbanReqAllDelFade(void)
{
    for (int i = 0; i < 16; i++) {
        fadeSign(&s_signs[i]);
    }
}

/* kanbanExec's fade, after kanbanBootMain in the tick (icoMisc.c): a sign
   whose fade ends leaves the list */
static void signsTick(void)
{
    for (int i = 0; i < 16; i++) {
        if (s.fade[i] > 0 && --s.fade[i] == 0) {
            s_signs[i].layout = 0;
        }
    }
}

/* a formatted card in port 0 with room (CARD_ROOM; CARD_FULL: 100 free, less
   than the save's 360), none in port 1; the game's directory there when
   savePresent (sceMcChdir's result 0). CARD_NONE: no card in either port. */
void iosMcChdirProduct(McMgr *mp)
{
    s.chdirs++;
    mp->type = mp->port == 0 && s.card != CARD_NONE ? 2 : 0;
    mp->format = 1;
    mp->free = s.card == CARD_FULL ? 100 : 4000;
    mp->result = mp->port == 0 && s.savePresent ? 0 : -4;
}

int iosMcSync(McMgr *mp)
{
    (void)mp;
    return 1;
}

/* the card's system file holds another language and PAL */
void iosMcLoadProductBlock(McMgr *mp)
{
    s.loads++;
    mp->result = 0;
    IosMcProductFile[mp->port].cameraMove = 5;
    IosMcProductFile[mp->port].palMode = 1;
}

void stgmgrForceSwitchWithFade(int stage, float fadeIn, float fadeOut)
{
    (void)stage, (void)fadeIn, (void)fadeOut;
    s.reloads++;
}

void lt_switch_layout(int no)
{
    (void)no;
    s.layoutSwitches++;
}

int gsResetFunc(int val)
{
    (void)val;
    s.gsResets++;
    return 0;
}

void isysGObjActiveLink(int bit, int set)
{
    (void)bit, (void)set;
}

static void firstAt(int *at, int cond)
{
    if (cond && *at < 0) {
        *at = s.ticks;
    }
}

void test_kanban_step(int boot_step, int mc_check_step)
{
    if (mc_check_step == 102 || (mc_check_step >= 190 && mc_check_step <= 202)) {
        s.badStep++;
    }
    firstAt(&s.at100, boot_step == 2 && mc_check_step == 100);
    firstAt(&s.at101, boot_step == 2 && mc_check_step == 101);
    firstAt(&s.at300, boot_step == 2 && mc_check_step == 300);
    firstAt(&s.atEnd, boot_step == 2 && mc_check_step == -1);
    firstAt(&s.atBoot3, boot_step == 3);
}

/* --- the runs ------------------------------------------------------------ */

static void writeFile(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static void boot(const char *what, int savePresent)
{
    memset(&s, 0, sizeof(s));
    s.at100 = s.at101 = s.at300 = s.atEnd = s.atBoot3 = -1;
    s.savePresent = savePresent;
    memset(IosMcProductFile, 0, sizeof(IosMcProductFile));
    /* kanbanBoot.c's .sdata as the program starts */
    bootStep = mcCheckStep = bootStarted = bootKanbanDone = 0;
    mcRetryCount = 10;
    /* main.c: the PAL default and its language 3 (the Japanese disc: 60 Hz
       from the mount, no language), then the port's values */
    systemStatus[0] = s_jpn ? 0 : 1;
    NonLinearCameraMove = s_jpn ? 0 : 3;
    systemStatus[0] = ico_boot_video_mode();
    NonLinearCameraMove = ico_boot_language();
    CHECK(systemStatus[0] == 0 && NonLinearCameraMove == WANT_LANG,
          "%s: 60 Hz and language %d before the first tick (%d, %d)", what, WANT_LANG,
          systemStatus[0], NonLinearCameraMove);
    kanbanBootInit();
    kanbanBootStart();
    while (!kanbanBootEnd && s.ticks < 1000) {
        kanbanBootMain();
        s.ticks++;
        CHECK(systemStatus[0] == 0 && NonLinearCameraMove == WANT_LANG,
              "%s: tick %d: 60 Hz and language %d stay (%d, %d)", what, s.ticks, WANT_LANG,
              systemStatus[0], NonLinearCameraMove);
        if (failures > 10) {
            return;
        }
    }
    CHECK(kanbanBootEnd, "%s: the boot ends (%d ticks)", what, s.ticks);
    CHECK(s.reloads == 0, "%s: no reload of stage 1 (%d)", what, s.reloads);
    CHECK(s.layoutSwitches == 0, "%s: no layout switch (%d)", what, s.layoutSwitches);
    CHECK(s.gsResets == 0, "%s: no gsResetFunc (%d)", what, s.gsResets);
    CHECK(s.chdirs == (s_demo ? 0 : 1), "%s: %d card check(s) (%d chdirs)", what, s_demo ? 0 : 1,
          s.chdirs);
    /* the Japanese check never reads the card's system file: no
       cameraMove, no palMode */
    CHECK(s.loads == (s_jpn ? 0 : savePresent), "%s: the system file loaded %d times", what,
          s.loads);
    if (s_jpn) {
        CHECK(s.adds[1] == 0 && s.adds[2] == 0, "%s: no card sign (no card %d, full %d)", what,
              s.adds[1], s.adds[2]);
    } else {
        CHECK(s.adds[0] == 0 && s.adds[1] == 0, "%s: no language or 50/60 Hz sign (%d, %d)", what,
              s.adds[0], s.adds[1]);
    }
    CHECK(s.adds[SIGN_PRESENTS] == 1, "%s: the presents sign once (%d)", what,
          s.adds[SIGN_PRESENTS]);
    CHECK(s.adds[SIGN_WARNING] == 0, "%s: no card warning (%d)", what, s.adds[SIGN_WARNING]);
    CHECK(s.adds[LT_CHN_WARNING] == ICO_CHN, "%s: mainland boot notice", what);
    CHECK(s.badStep == 0, "%s: no tick in steps 102 or 190..202 (%d)", what, s.badStep);
    CHECK(fbKeep == 0, "%s: the frame buffer released", what);
    if (s_demo) {
        /* the sign's wait, then steps 5 (no load), 6 and 7 */
        const int wait = (60 - 0 * 10) / systemStatus[1] * 3;

        CHECK(s.ticks == wait + 4, "%s: the demo's boot ends after %d ticks (%d)", what, wait + 4,
              s.ticks);
    }
    printf("  %s: %d ticks, %d chdir, %d load, %d reloads, %d gsResetFunc\n", what, s.ticks,
           s.chdirs, s.loads, s.reloads, s.gsResets);
}

/* --- no card, or a full one: the card warning's two answers ------------- */

/* The card warning answered first with retryItem (check the card again),
   then with startItem (start without a card): the warning twice, with the
   card checks between, then the presents sign and the end. The card checks:
   with no card, the check retries ten times (mcRetryCount) over both ports
   before the first warning and once more after the first answer (20 and 2
   chdirs); with a full card it does not retry (2 and 2). The North American
   disc and the August 2001 preview never retry (2 and 2 with no card too). */
static void bootNoCard(const char *what, int card, int startItem, int retryItem)
{
    const int subSign = card == CARD_NONE ? (s_jpn ? 1 : 3) : (s_jpn ? 2 : 4);
    const int wantChdirs = card == CARD_NONE && !s_2001 ? 22 : 4;

    memset(&s, 0, sizeof(s));
    s.at100 = s.at101 = s.at300 = s.atEnd = s.atBoot3 = -1;
    s.card = card;
    s.answers[0] = retryItem;
    s.answers[1] = startItem;
    memset(IosMcProductFile, 0, sizeof(IosMcProductFile));
    bootStep = mcCheckStep = bootStarted = bootKanbanDone = 0;
    mcRetryCount = 10;
    fbKeep = 0;
    fadeStatus = 0;
    systemStatus[6] = 0;
    systemStatus[0] = ico_boot_video_mode();
    NonLinearCameraMove = ico_boot_language();
    kanbanBootInit();
    kanbanBootStart();
    while (!kanbanBootEnd && s.ticks < 1000) {
        kanbanBootMain();
        s.ticks++;
    }
    CHECK(kanbanBootEnd, "%s: the boot ends past the card warning (%d ticks)", what, s.ticks);
    CHECK(s.adds[SIGN_WARNING] == 2,
          "%s: the card warning twice: item %d checks the card again, item %d starts (%d)", what,
          retryItem, startItem, s.adds[SIGN_WARNING]);
    CHECK(s.adds[subSign] == 2, "%s: the card sign %d beside it twice (%d)", what, subSign,
          s.adds[subSign]);
    CHECK(s.chdirs == wantChdirs, "%s: %d card checks (want %d)", what, s.chdirs, wantChdirs);
    CHECK(s.adds[SIGN_PRESENTS] == 1, "%s: the presents sign once (%d)", what,
          s.adds[SIGN_PRESENTS]);
    CHECK(s.loads == 0, "%s: no system file read (%d)", what, s.loads);
    CHECK(s.reloads == 0 && s.layoutSwitches == 0 && s.gsResets == 0,
          "%s: no reload, layout switch or gsResetFunc (%d, %d, %d)", what, s.reloads,
          s.layoutSwitches, s.gsResets);
    CHECK(s.badStep == 0, "%s: no tick in steps 102 or 190..202 (%d)", what, s.badStep);
    CHECK(fbKeep == 0, "%s: the frame buffer released", what);
    printf("  %s: %d ticks, %d chdirs, the card warning %d times (items %d then %d)\n", what,
           s.ticks, s.chdirs, s.adds[SIGN_WARNING], retryItem, startItem);
}

/* --- the start-up's frames over stage 1's load ------------------------- */

/* StageManager.c's fadeOut 0 path once the load thread has cleared
   systemStatus[6], as the port has it */
static void stageManagerLoadEnd(void)
{
    systemStatus[6] = 0;
    fadeStatus = 0;
    if (ico_kanban_boot_holds_keep() == 0) {
        fbKeep = 0;
    }
}

#define LOAD_END_TICK 117 /* the start-up log's: step 101 is logged at 118 */
#define LOAD_TICKS 400    /* the presents sign alone holds 150 ticks at 60 Hz */

/* releaseLate: the stage manager ends the load after the tick before
   LOAD_END_TICK has run and before its frame is kicked (the threads'
   other order); else before the tick LOAD_END_TICK */
static void bootOverLoad(const char *what, int releaseLate)
{
    int kickKeep[LOAD_TICKS];
    int signTick = -1, step2Tick = -1;

    memset(&s, 0, sizeof(s));
    s.at100 = s.at101 = s.at300 = s.atEnd = s.atBoot3 = -1;
    s.savePresent = 1; /* a later boot: steps 95 and 96, then 100 */
    memset(IosMcProductFile, 0, sizeof(IosMcProductFile));
    bootStep = mcCheckStep = bootStarted = bootKanbanDone = 0;
    mcRetryCount = 10;
    systemStatus[0] = ico_boot_video_mode();
    NonLinearCameraMove = ico_boot_language();
    /* main.c's stgmgrForceSwitchWithFade(1, 255.0f, 0.0f): StageManager.c's
       command 1 keeps the frame buffer and starts the load */
    fbKeep = 1;
    fadeStatus = 1;
    systemStatus[6] = 1;
    kanbanBootInit();
    kanbanBootStart();
    while (!kanbanBootEnd && s.ticks < LOAD_TICKS) {
        if (!releaseLate && s.ticks == LOAD_END_TICK) {
            stageManagerLoadEnd();
        }
        const int signs = s.adds[SIGN_PRESENTS] + s.adds[SIGN_WARNING];
        kanbanBootMain();
        if (releaseLate && s.ticks == LOAD_END_TICK - 1) {
            stageManagerLoadEnd();
        }
        if (step2Tick < 0 && bootStep == 2 && mcCheckStep > 2) {
            step2Tick = s.ticks;
        }
        if (signTick < 0 && s.adds[SIGN_PRESENTS] + s.adds[SIGN_WARNING] != signs) {
            signTick = s.ticks;
        }
        kickKeep[s.ticks] = fbKeep; /* the scheduler's kick at the next vsync */
        CHECK(systemStatus[0] == 0 && NonLinearCameraMove == WANT_LANG,
              "%s: tick %d: 60 Hz and language %d stay (%d, %d)", what, s.ticks, WANT_LANG,
              systemStatus[0], NonLinearCameraMove);
        s.ticks++;
    }
    CHECK(kanbanBootEnd, "%s: the boot ends (%d ticks)", what, s.ticks);
    CHECK(s.adds[SIGN_PRESENTS] == 1 && s.adds[SIGN_WARNING] == 0,
          "%s: the presents sign once, no card warning (%d, %d)", what, s.adds[SIGN_PRESENTS],
          s.adds[SIGN_WARNING]);
    if (s_demo) {
        /* no card check: the sign in the first tick, the frame buffer let go of
           by tick 1, step 5 waiting for the load, steps 6 and 7 after it */
        CHECK(s.chdirs == 0 && s.at100 < 0 && s.at101 < 0 && s.at300 < 0,
              "%s: no card check (%d chdirs)", what, s.chdirs);
        CHECK(signTick == 0, "%s: the presents sign asked for at tick %d (want 0)", what, signTick);
        CHECK(s.ticks == LOAD_END_TICK + 3, "%s: the boot ends after %d ticks (want %d)", what,
              s.ticks, LOAD_END_TICK + 3);
        for (int t = 1; t < s.ticks; t++) {
            CHECK(!kickKeep[t], "%s: tick %d is a keep frame", what, t);
        }
        CHECK(fbKeep == 0 && fadeStatus == 0, "%s: fbKeep %d, fadeStatus %d at the end", what,
              fbKeep, fadeStatus);
        printf("  %s: the sign at tick %d, the load ends at %d, the boot at %d\n", what, signTick,
               LOAD_END_TICK, s.ticks);
        return;
    }
    if (s_jpn) {
        /* the Japanese check does not wait for the load: a card with the
           save ends it at step 4, and the presents sign is asked for in the
           next tick, well before the load's end */
        CHECK(s.at101 < 0 && s.at300 < 0 && step2Tick >= 0 && signTick > step2Tick &&
                  signTick < LOAD_END_TICK && s.atEnd == signTick,
              "%s: no step 101 or 300 (%d, %d); the card check from tick %d, its end and the "
              "presents sign at ticks %d and %d, before the load's end %d",
              what, s.at101, s.at300, step2Tick, s.atEnd, signTick, LOAD_END_TICK);
    } else {
        CHECK(s.at101 == LOAD_END_TICK + 1 && s.at300 == LOAD_END_TICK + 2 &&
                  s.atEnd == LOAD_END_TICK + 3 && s.atBoot3 == LOAD_END_TICK + 4,
              "%s: steps 101, 300, -1 and bootStep 3 at ticks %d, %d, %d, %d (the log's %d to %d)",
              what, s.at101, s.at300, s.atEnd, s.atBoot3, LOAD_END_TICK + 1, LOAD_END_TICK + 4);
        CHECK(step2Tick >= 0 && signTick == LOAD_END_TICK + 3,
              "%s: the card check from tick %d, the presents sign asked for at tick %d (want %d)",
              what, step2Tick, signTick, LOAD_END_TICK + 3);
    }
    if (step2Tick < 0 || signTick < 0) {
        return;
    }
    int leaks = 0;
    for (int t = step2Tick; t < signTick; t++) {
        if (!kickKeep[t]) {
            leaks++;
            CHECK(0, "%s: tick %d (card step logged %s): the frame is not a keep frame", what, t,
                  t == LOAD_END_TICK       ? "100, the load's end"
                  : t == LOAD_END_TICK + 1 ? "101"
                  : t == LOAD_END_TICK + 2 ? "300"
                  : t < LOAD_END_TICK      ? "100, before the load's end is seen"
                                           : "later");
        }
    }
    CHECK(!kickKeep[signTick], "%s: the sign's tick %d is a keep frame (its backdrop unseen)", what,
          signTick);
    CHECK(fbKeep == 0 && fadeStatus == 0, "%s: fbKeep %d, fadeStatus %d at the end", what, fbKeep,
          fadeStatus);
    printf("  %s: load ends at tick %d; steps 101/300/-1 and bootStep 3 at %d/%d/%d/%d; keep "
           "frames from tick %d to %d (%d not kept), the sign's frame at %d\n",
           what, LOAD_END_TICK, s.at101, s.at300, s.atEnd, s.atBoot3, step2Tick, signTick - 1,
           leaks, signTick);
}

/* --- Skip the opening ---------------------------------------------------- */

/* the option on, over stage 1's load as bootOverLoad (a later boot) */
static void bootSkipOverLoad(const char *what, int releaseLate)
{
    int kickKeep[LOAD_TICKS] = {0};
    int step2Tick = -1, endTick = -1, holdsBad = 0;

    memset(&s, 0, sizeof(s));
    s.at100 = s.at101 = s.at300 = s.atEnd = s.atBoot3 = -1;
    s.savePresent = 1;
    memset(IosMcProductFile, 0, sizeof(IosMcProductFile));
    bootStep = mcCheckStep = bootStarted = bootKanbanDone = 0;
    mcRetryCount = 10;
    bootKanban = bootKanbanSub = waitKanban = 0;
    systemStatus[0] = ico_boot_video_mode();
    NonLinearCameraMove = ico_boot_language();
    fbKeep = 1;
    fadeStatus = 1;
    systemStatus[6] = 1;
    s_skip = 1;
    kanbanBootInit();
    kanbanBootStart();
    while (!kanbanBootEnd && s.ticks < LOAD_TICKS) {
        if (!releaseLate && s.ticks == LOAD_END_TICK) {
            stageManagerLoadEnd();
        }
        kanbanBootMain();
        signsTick();
        if (releaseLate && s.ticks == LOAD_END_TICK - 1) {
            stageManagerLoadEnd();
        }
        if (step2Tick < 0 && bootStep == 2 && mcCheckStep > 2) {
            step2Tick = s.ticks;
        }
        if (bootStep >= 2 && bootStep <= 7 && !ico_kanban_boot_holds_keep()) {
            holdsBad++;
            CHECK(0, "%s: tick %d: bootStep %d does not hold the keep", what, s.ticks, bootStep);
        }
        if (kanbanBootEnd && endTick < 0) {
            endTick = s.ticks;
        }
        kickKeep[s.ticks] = fbKeep;
        s.ticks++;
    }
    s_skip = 0;
    CHECK(kanbanBootEnd && endTick >= 0, "%s: the boot ends (%d ticks)", what, s.ticks);
    CHECK(bootStep == 8 && !ico_kanban_boot_holds_keep(), "%s: no hold after the end (step %d)",
          what, bootStep);
    CHECK(s.adds[SIGN_PRESENTS] == 0 && s.adds[SIGN_WARNING] == 0 && s.adds[LT_CHN_WARNING] == 0,
          "%s: no presents sign, no card warning (%d, %d)", what, s.adds[SIGN_PRESENTS],
          s.adds[SIGN_WARNING]);
    CHECK(s.chdirs == 1 && s.badStep == 0, "%s: one card check (%d), no step 102 or 190..202 (%d)",
          what, s.chdirs, s.badStep);
    /* the card check's ticks are the option-off run's; then steps 3 to 5
       in one tick (no wait), 6, and 7 at once (no sign to fade) */
    const int wantEnd = s_jpn ? LOAD_END_TICK + 2 : LOAD_END_TICK + 6;
    if (s_jpn) {
        CHECK(s.atBoot3 >= 0 && s.atBoot3 < LOAD_END_TICK && endTick == wantEnd,
              "%s: bootStep 3 at tick %d, before the load's end; the end at %d (want %d)", what,
              s.atBoot3, endTick, wantEnd);
    } else {
        CHECK(s.at101 == LOAD_END_TICK + 1 && s.at300 == LOAD_END_TICK + 2 &&
                  s.atEnd == LOAD_END_TICK + 3 && s.atBoot3 == LOAD_END_TICK + 4 &&
                  endTick == s.atBoot3 + 2,
              "%s: steps 101, 300, -1, bootStep 3 and the end at ticks %d, %d, %d, %d, %d (want "
              "%d to %d, %d)",
              what, s.at101, s.at300, s.atEnd, s.atBoot3, endTick, LOAD_END_TICK + 1,
              LOAD_END_TICK + 4, wantEnd);
    }
    if (step2Tick < 0 || endTick < 0) {
        return;
    }
    int leaks = 0;
    for (int t = step2Tick; t < endTick; t++) {
        if (!kickKeep[t]) {
            leaks++;
            CHECK(0, "%s: tick %d (before the end at %d): the frame is not a keep frame", what, t,
                  endTick);
        }
    }
    CHECK(!kickKeep[endTick], "%s: the end's tick %d lets go of the keep", what, endTick);
    CHECK(fbKeep == 0 && fadeStatus == 0, "%s: fbKeep %d, fadeStatus %d at the end", what, fbKeep,
          fadeStatus);
    printf("  %s: load ends at tick %d; bootStep 3 at %d, the end at %d; keep frames from tick %d "
           "to %d (%d not kept, %d ticks not holding)\n",
           what, LOAD_END_TICK, s.atBoot3, endTick, step2Tick, endTick - 1, leaks, holdsBad);
}

/* the option on with the card warning (bootNoCard's answers), the signs
   fading over SKIP_FADE ticks */
#define SKIP_FADE 8

static void bootSkipNoCard(const char *what, int card, int startItem, int retryItem)
{
    int kickKeep[1000] = {0};
    int step2Tick = -1, warnTick = -1, startTick = -1, goneTick = -1, endTick = -1, waits = 0;

    memset(&s, 0, sizeof(s));
    s.at100 = s.at101 = s.at300 = s.atEnd = s.atBoot3 = -1;
    s.card = card;
    s.answers[0] = retryItem;
    s.answers[1] = startItem;
    s.fadeTicks = SKIP_FADE;
    memset(IosMcProductFile, 0, sizeof(IosMcProductFile));
    bootStep = mcCheckStep = bootStarted = bootKanbanDone = 0;
    mcRetryCount = 10;
    bootKanban = bootKanbanSub = waitKanban = 0;
    fbKeep = 1; /* main.c's load of stage 1 */
    fadeStatus = 0;
    systemStatus[6] = 0;
    systemStatus[0] = ico_boot_video_mode();
    NonLinearCameraMove = ico_boot_language();
    s_skip = 1;
    kanbanBootInit();
    kanbanBootStart();
    while (!kanbanBootEnd && s.ticks < 1000) {
        const int warnings = s.adds[SIGN_WARNING];
        const int stepBefore = bootStep;
        if (bootStep == 7 && bootWarningUp()) {
            waits++; /* step 7 waits for the warning's signs */
        }
        kanbanBootMain();
        const int up = bootWarningUp();
        signsTick();
        if (step2Tick < 0 && bootStep == 2 && mcCheckStep > 2) {
            step2Tick = s.ticks;
        }
        if (warnTick < 0 && s.adds[SIGN_WARNING] != warnings) {
            warnTick = s.ticks;
        }
        if (startTick < 0 && stepBefore == 2 && bootStep == 3) {
            startTick = s.ticks; /* the check's end */
        }
        if (up && !bootWarningUp()) {
            goneTick = s.ticks; /* the last of the warning's signs left */
        }
        if (kanbanBootEnd && endTick < 0) {
            endTick = s.ticks;
        }
        kickKeep[s.ticks] = fbKeep;
        s.ticks++;
    }
    s_skip = 0;
    CHECK(kanbanBootEnd && endTick >= 0, "%s: the boot ends past the card warning (%d ticks)", what,
          s.ticks);
    CHECK(s.adds[SIGN_WARNING] == 2 && s.adds[SIGN_PRESENTS] == 0,
          "%s: the card warning twice (%d), no presents sign (%d)", what, s.adds[SIGN_WARNING],
          s.adds[SIGN_PRESENTS]);
    CHECK(s.reloads == 0 && s.layoutSwitches == 0 && s.gsResets == 0 && s.badStep == 0,
          "%s: no reload, layout switch, gsResetFunc or step 102/190..202", what);
    if (step2Tick < 0 || warnTick < 0 || startTick < 0 || endTick < 0) {
        CHECK(0, "%s: ticks step 2 %d, warning %d, start %d, end %d", what, step2Tick, warnTick,
              startTick, endTick);
        return;
    }
    for (int t = step2Tick; t < warnTick; t++) {
        CHECK(kickKeep[t], "%s: tick %d, before the warning at %d: not a keep frame", what, t,
              warnTick);
    }
    CHECK(!kickKeep[warnTick],
          "%s: the warning's tick %d lets go of the keep, as without the option", what, warnTick);
    for (int t = startTick; t < endTick; t++) {
        CHECK(kickKeep[t],
              "%s: tick %d, from the check's end at %d to the end at %d: not a keep "
              "frame",
              what, t, startTick, endTick);
    }
    CHECK(!kickKeep[endTick], "%s: the end's tick %d lets go of the keep", what, endTick);
    CHECK(waits > 0 && goneTick >= 0 && endTick == goneTick + 1,
          "%s: step 7 waited %d ticks for the warning's signs, gone at %d, the end at %d", what,
          waits, goneTick, endTick);
    CHECK(fbKeep == 0, "%s: the frame buffer released", what);
    printf("  %s: keep frames to the warning at tick %d, again from the check's end at %d; step 7 "
           "waited %d ticks, the signs gone at %d, the end at %d\n",
           what, warnTick, startTick, waits, goneTick, endTick);
}

/* --- the June 2001 demo's boot ------------------------------------------ */

/* kanbanBootMain_jun26 on a card that is there, absent or full, with the
   presents sign or Skip the opening, with the stage manager's load running
   until tick loadEnd (0: no load): no chdir, no card sign, the frame buffer let
   go of in tick 1 (step 3), the wait, step 5 for the load, steps 6 and 7. */
static void bootDemo(const char *what, int card, int skip, int loadEnd)
{
    int kickKeep[LOAD_TICKS] = {0};
    int signTick = -1;
    const int wait = skip ? 0 : (60 - systemStatus[0] * 10) / systemStatus[1] * 3;
    int step5 = wait + 1; /* the tick step 5 is first reached (step 4's timer is -1) */

    memset(&s, 0, sizeof(s));
    s.at100 = s.at101 = s.at300 = s.atEnd = s.atBoot3 = -1;
    s.card = card;
    s.savePresent = card == CARD_ROOM;
    memset(IosMcProductFile, 0, sizeof(IosMcProductFile));
    bootStep = mcCheckStep = bootStarted = bootKanbanDone = 0;
    mcRetryCount = 10;
    bootKanban = bootKanbanSub = waitKanban = 0;
    systemStatus[0] = ico_boot_video_mode();
    NonLinearCameraMove = ico_boot_language();
    fbKeep = loadEnd > 0;
    fadeStatus = loadEnd > 0;
    systemStatus[6] = loadEnd > 0;
    s_skip = skip;
    kanbanBootInit();
    kanbanBootStart();
    while (!kanbanBootEnd && s.ticks < LOAD_TICKS) {
        const int signs = s.adds[SIGN_PRESENTS];

        if (loadEnd > 0 && s.ticks == loadEnd) {
            stageManagerLoadEnd();
        }
        kanbanBootMain();
        signsTick();
        if (signTick < 0 && s.adds[SIGN_PRESENTS] != signs) {
            signTick = s.ticks;
        }
        kickKeep[s.ticks] = fbKeep;
        CHECK(systemStatus[0] == 0 && NonLinearCameraMove == 0,
              "%s: tick %d: 60 Hz and language 0 stay (%d, %d)", what, s.ticks, systemStatus[0],
              NonLinearCameraMove);
        s.ticks++;
    }
    s_skip = 0;
    if (loadEnd > step5) {
        step5 = loadEnd;
    }
    CHECK(kanbanBootEnd, "%s: the boot ends (%d ticks)", what, s.ticks);
    CHECK(s.ticks == step5 + 3,
          "%s: the boot ends after %d ticks (want %d: step 5 at %d, then "
          "steps 6 and 7)",
          what, s.ticks, step5 + 3, step5);
    CHECK(s.chdirs == 0 && s.loads == 0, "%s: no card check, no system file (%d chdirs, %d loads)",
          what, s.chdirs, s.loads);
    CHECK(s.adds[1] == 0 && s.adds[2] == 0 && s.adds[SIGN_WARNING] == 0,
          "%s: no card sign or warning (%d, %d, %d)", what, s.adds[1], s.adds[2],
          s.adds[SIGN_WARNING]);
    CHECK(s.adds[SIGN_PRESENTS] == (skip ? 0 : 1) && signTick == (skip ? -1 : 0),
          "%s: the presents sign %d times, at tick %d", what, s.adds[SIGN_PRESENTS], signTick);
    CHECK(s.reloads == 0 && s.layoutSwitches == 0 && s.gsResets == 0 && s.badStep == 0,
          "%s: no reload, layout switch, gsResetFunc or step 102/190..202", what);
    for (int t = 1; t < s.ticks; t++) {
        CHECK(!kickKeep[t], "%s: tick %d is a keep frame (step 3 lets go in tick 1)", what, t);
    }
    CHECK(fbKeep == 0, "%s: the frame buffer released", what);
    printf("  %s: %d ticks, the sign %d times, no card check\n", what, s.ticks,
           s.adds[SIGN_PRESENTS]);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char p[1100];
    if (argc > 2) {
        if (ico_region_select(argv[2]) != 0) {
            printf("kanban_boot_test: no region %s\n", argv[2]);
            return 1;
        }
        /* s_jpn: the Japanese program's flow (every disc but the European: the
           Japanese, Korean and Asian discs, and the three 2001 discs, whose boot is
           kanbanBootMcCheck_jpn but for what the header says) */
        s_jpn = ICO_JPNKORNTSCAUG6JUN26CNCHN;
        s_2001 = ICO_NTSCAUG6;
        s_demo = ICO_JUN26;
        /* select_disc (main_host.c): the Japanese program's word starts at 0 */
        systemStatus[0] = 0;
    }
    /* a file of this disc's own: the discs' tests run side by side from one
       directory, and with one name a test read the file another had just
       written or removed (CI run 44433959013, asan 2/6: kanban_boot read
       language 2 while kanban_boot_ntsc ran) */
    snprintf(p, sizeof(p), "%s/kanban_boot_test_%s.toml", dir, argc > 2 ? argv[2] : "pal");
    writeFile(p, "version = 1\n[game]\nlanguage = \"de\"\n");
    ico_config_reset(p, "");
    ico_sysconf_reset();
    boot("first boot (no save)", 0);
    boot("later boot (a save)", 1);
    bootOverLoad("over the load, the stage manager first", 0);
    bootOverLoad("over the load, the stage manager after the tick", 1);
    if (s_demo) {
        /* no card check in the demo's boot: the card, none or a full one change nothing */
        bootDemo("no card", CARD_NONE, 0, 0);
        bootDemo("a full card", CARD_FULL, 0, 0);
        bootDemo("Skip the opening", CARD_ROOM, 1, 0);
        bootDemo("Skip the opening, no card", CARD_NONE, 1, 0);
        bootDemo("over the load, the stage manager first", CARD_ROOM, 0, LOAD_END_TICK);
        bootDemo("Skip the opening over the load", CARD_ROOM, 1, LOAD_END_TICK);
    } else {
        /* the item that starts without a card, and one that checks again:
           the European 41 (step 302; 40 stands for any other item), the
           Japanese and Asian 11 and the Korean 5 (step 101's PAL_KORNTSCAUG6JUN26(11, 5):
           the Asian ELF's kanbanBootMcCheck at 0x1B94F8 loads 11 where the Korean one
           at 0x1B9528 loads 5), each checked against the other disc's value */
        const int startItem = !s_jpn ? 41 : ICO_KOR || s_2001 ? 5 : 11;
        const int retryItem = !s_jpn ? 40 : ICO_KOR || s_2001 ? 11 : 5;
        bootNoCard("no card", CARD_NONE, startItem, retryItem);
        bootNoCard("a full card", CARD_FULL, startItem, retryItem);
        bootSkipNoCard("Skip the opening, no card", CARD_NONE, startItem, retryItem);
        bootSkipNoCard("Skip the opening, a full card", CARD_FULL, startItem, retryItem);
    }
    if (!s_demo) {
        bootSkipOverLoad("Skip the opening over the load, the stage manager first", 0);
        bootSkipOverLoad("Skip the opening over the load, the stage manager after the tick", 1);
    }
    remove(p);
    if (failures) {
        printf("kanban_boot_test %s: %d failures\n", ico_region_cur()->slug, failures);
        return 1;
    }
    printf("kanban_boot_test %s: ok\n", ico_region_cur()->slug);
    return 0;
}
