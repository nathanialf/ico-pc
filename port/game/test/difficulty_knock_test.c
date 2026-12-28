/*
 * port/game/test/difficulty_knock_test.c
 *
 * The knock-down limit's game side (port/game/difficulty.h's record, driven
 * through port/game/gamestate.c with a synthetic sampler, as the program's
 * hooks drive it):
 *
 *   snapshot the boy's act mode and get-up timer, unknown (-1, 0) while his
 *            object is unreadable or the view invalid
 *   latch    ico_gs_knockdown, the hook each actCommonDown copy calls: a
 *            fall of the boy's put down by a hit counts once; the same fall
 *            (a chained hit while he lies, falls or is dead), a landing, a
 *            fall no hit caused and another actor's fall do not; the
 *            in-fall latch clears through the snapshot exactly as
 *            host_loop.c's poll passes it to ico_difficulty_tick once he is
 *            on his feet (his get-up timer may still run: a knock-down then
 *            is a new fall), and not while his object is unreadable; one log
 *            line per entry of the boy's
 *   limit    the third fall on Hard returns 1, and so does every later
 *            entry of his while the game over is due; ico_gs_knock_game_
 *            over_take answers 1 once (again after a save state's load);
 *            the watch line when he is neither down nor dead for 2 s with
 *            the game over due
 *   room     a room entry (the stage manager's STAGE_ENTER signal) starts
 *            the room's count again and keeps the journey's
 *   journey  the journey scope: the count crosses rooms and starts again
 *            after the game over it caused, not after another one; the
 *            June 2001 demo's ico_gs_signal_game_over_once (two calls, one
 *            game over)
 *   perma    Permadeath: a game over ends the journey; so does reaching the
 *            limit, at once (before he lies), and the game's own certain
 *            game overs the snapshot shows (gameover_flag: Yorda taken; Ico
 *            or Yorda in DEAD), one end each; nothing with Permadeath off
 *   off      Normal: nothing counts, no line
 *   blows    the light bar's hit: every blow that reaches the boy (a new
 *            Act.attacker / Act.hitGroup pair in the snapshot), guarded,
 *            flinched from or knocking him down, once; the same blow while
 *            he holds it, after an unreadable spell or an exact load is not
 *            a new one; the down act's hook counts none
 *   light    the light bar through the same game state (pad_light.c,
 *            ico_gs_pad_light_in as host_loop.c steps it): a flinch, a
 *            guarded blow and a knock-down each flash red; the game over's
 *            fade reaching off with the game-over screen paused, an exact
 *            load from that screen into play and onto it, Continue, Quit to
 *            the title, New Game, the game's pause holding a hit's flash
 *   hooks    text scans: the four copies of actCommonDown in commonact.c
 *            (the hook with each disc's landing argument, the lying after
 *            DownFunc and before the loop), actDownGameOver's hold (the
 *            game's own frame-rate idiom, no get-up mail),
 *            actDownGameOverNow's two game-over forms, actAfterDown's call,
 *            the after-proc run at every interrupt in both of act.c's
 *            BeforeFunc bodies, the room entry through gamestate.c's signal
 *            (StageManager.c not edited), the game over in gamestate.c's
 *            tick, host_loop.c's ico_difficulty_tick call and the light's
 *            step, state_host.c's light rebase after ico_gs_rebaseline, the
 *            snapshot's two fields; the sampler's blow pair and the tick's
 *            watch, AttackMail setting the pair in each disc's copy of
 *            attackhit.c and AttackGenerate refusing the pair he holds
 *
 * CPU only; one run per disc (the slug selects the region row).  The log
 * lines are read back on POSIX hosts only.
 *
 * Usage: difficulty_knock_test <work folder> <disc slug>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

#include "config.h"
#include "difficulty.h"
#include "ico_gamestate.h"
#include "region.h" /* port/core: the selected disc */
#include "../../input/pad_light.h"
#include "../../test/ico_check.h"

/* ico_achievements shows its unlocks through the UI's popup; no UI here */
int ui_popup_push(const char *title, const char *body);

int ui_popup_push(const char *title, const char *body)
{
    (void)title;
    (void)body;
    return 0;
}

#define DOWN 0x15 /* actModeTbl's DOWN (actCommonDown) on every disc */
#define DEAD 0x16 /* DEAD (actCommonDie) */
#define FALL 5    /* FALL */
#define STAND 1
#define MAIL 291 /* the European family's knock-down mail (only logged) */

static char s_dir[512];

/* --- the synthetic game ---------------------------------------------------------- */

static IcoGsSnapshot g;

static void sampler(IcoGsSnapshot *out)
{
    *out = g;
}

/* a running game in stage 10, 25 Main ticks a second, the boy standing */
static void world(void)
{
    memset(&g, 0, sizeof(g));
    g.valid = 1;
    g.stage_no = 10;
    g.system_status[0] = 1;
    g.system_status[1] = 2;
    g.actors_valid = 1;
    g.boy_present = 1;
    g.boy_act_mode = STAND;
    g.boy_down_timer = 0;
}

/* one Main tick and host_loop.c's poll after it (ico_host_step: the
   achievements' poll ticks the view, then the latch) */
static void tick(void)
{
    ico_gs_tick();
    {
        const int boy_mode = ico_gs_boy_act_mode();

        ico_difficulty_tick(boy_mode >= 0, boy_mode, ico_gs_boy_down_timer());
    }
}

static void ticks(int n)
{
    while (n-- > 0) {
        tick();
    }
}

static const IcoDifficulty *rec(void)
{
    return ico_difficulty_active();
}

/* the listener's events */
static int s_ev[4], s_ev_a, s_ev_b;

static void listener(IcoDiffEvent ev, int a, int b)
{
    if ((int)ev >= 0 && (int)ev < 4) {
        s_ev[ev]++;
    }
    s_ev_a = a;
    s_ev_b = b;
}

/* a knock-down by a Shadow's hit while he stands, the hook's arguments as
   the copies pass them (is_boy, landing, by_hit, get-up timer, mail) */
static int knock(void)
{
    return ico_gs_knockdown(1, 0, 1, 0, MAIL);
}

/* down, then up again with the get-up timer run out: the latch clears */
static void get_up(void)
{
    g.boy_act_mode = DOWN;
    tick();
    g.boy_act_mode = STAND;
    g.boy_down_timer = 0;
    tick();
}

static int count_of(const char *text, const char *needle)
{
    int n = 0;
    const char *p = text;
    const size_t len = strlen(needle);

    while ((p = strstr(p, needle)) != NULL) {
        n++;
        p += len;
    }
    return n;
}

/* --- stderr into a file (the log lines) -------------------------------------------- */

static char s_cap_path[700];
#ifndef _WIN32
static int s_cap_saved = -1;
#endif

static void cap_begin(const char *name)
{
    snprintf(s_cap_path, sizeof(s_cap_path), "%s/%s.log", s_dir, name);
#ifndef _WIN32
    {
        int fd = open(s_cap_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);

        fflush(stderr);
        s_cap_saved = fd >= 0 ? dup(2) : -1;
        if (s_cap_saved >= 0) {
            dup2(fd, 2);
        }
        if (fd >= 0) {
            close(fd);
        }
    }
#endif
}

/* the captured text (malloc'd), or NULL where nothing is captured (Windows) */
static char *cap_end(void)
{
#ifndef _WIN32
    FILE *f;
    char *text;
    long n;

    fflush(stderr);
    if (s_cap_saved < 0) {
        return NULL;
    }
    dup2(s_cap_saved, 2);
    close(s_cap_saved);
    s_cap_saved = -1;
    f = fopen(s_cap_path, "rb");
    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = (char *)malloc((size_t)(n > 0 ? n : 0) + 1);
    if (text != NULL) {
        size_t got = n > 0 ? fread(text, 1, (size_t)n, f) : 0;

        text[got] = '\0';
    }
    fclose(f);
    remove(s_cap_path);
    return text;
#else
    return NULL;
#endif
}

/* --- the record through the view ---------------------------------------------------- */

static void start_hard(void)
{
    IcoDifficulty d;

    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    world();
    ico_difficulty_preset(ICO_DIFF_HARD, &d);
    ico_difficulty_begin(&d);
    CHECK(rec()->row[ICO_DIFF_KNOCK_LIMIT] == 3 &&
              rec()->row[ICO_DIFF_KNOCK_SCOPE] == ICO_DIFF_SCOPE_ROOM,
          "Hard: limit %d scope %d", (int)rec()->row[ICO_DIFF_KNOCK_LIMIT],
          (int)rec()->row[ICO_DIFF_KNOCK_SCOPE]);
    tick();
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, g.stage_no);
    tick();
    memset(s_ev, 0, sizeof(s_ev));
}

static void test_snapshot(void)
{
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    world();
    g.boy_act_mode = DOWN;
    g.boy_down_timer = 7;
    tick();
    CHECK(ico_gs_boy_act_mode() == DOWN && ico_gs_boy_down_timer() == 7, "mode %d timer %d",
          ico_gs_boy_act_mode(), ico_gs_boy_down_timer());
    /* his object unreadable (a stage being torn down, a movie): unknown */
    g.actors_valid = 0;
    tick();
    CHECK(ico_gs_boy_act_mode() == -1 && ico_gs_boy_down_timer() == 0);
    g.valid = 0;
    tick();
    CHECK(ico_gs_boy_act_mode() == -1 && ico_gs_boy_down_timer() == 0);
}

static void test_latch(void)
{
    char *log;

    start_hard();
    cap_begin("knock_latch");
    g.boy_act_mode = DOWN; /* the act runs from this tick; the hook is at its entry */
    CHECK(knock() == 0);
    CHECK(rec()->knocks_room == 1 && rec()->knocks_journey == 1 && rec()->in_fall == 1);
    CHECK(s_ev[ICO_DIFF_EV_KNOCK] == 1 && s_ev_a == 1 && s_ev_b == 3);
    /* the same fall: another entry while he lies (a chained hit) */
    CHECK(knock() == 0 && rec()->knocks_room == 1);
    ticks(10);
    CHECK(rec()->in_fall == 1, "the latch cleared while he lay");
    /* falling (FALL) and dead (DEAD) are not on his feet either */
    g.boy_act_mode = FALL;
    tick();
    CHECK(rec()->in_fall == 1, "the latch cleared while he fell");
    g.boy_act_mode = DEAD;
    tick();
    CHECK(rec()->in_fall == 1, "the latch cleared while he was dead");
    /* his object unreadable: the latch is kept */
    g.boy_act_mode = STAND;
    g.boy_down_timer = 54;
    g.actors_valid = 0;
    tick();
    CHECK(rec()->in_fall == 1, "the latch cleared on an unreadable snapshot");
    /* up, the get-up timer still running: back on his feet, so a knock-down
       now is a new fall (one count per fall, from the first hit until Ico
       is back on his feet) */
    g.actors_valid = 1;
    tick();
    CHECK(rec()->in_fall == 0, "the latch stayed with Ico up while the get-up timer ran");
    g.boy_act_mode = DOWN;
    CHECK(ico_gs_knockdown(1, 0, 1, 54, MAIL) == 0 && rec()->knocks_room == 2,
          "a knock-down as he got up: room %d", (int)rec()->knocks_room);
    CHECK(rec()->in_fall == 1);
    g.boy_down_timer = 0;
    get_up();
    CHECK(rec()->in_fall == 0, "the latch stayed with Ico up and the timer run out");
    /* not counted: no hit put him down (a ledge), a landing, another actor */
    CHECK(ico_gs_knockdown(1, 0, 0, 0, 290) == 0);
    CHECK(ico_gs_knockdown(1, 1, 1, 0, 56) == 0);
    CHECK(ico_gs_knockdown(0, 0, 1, 0, MAIL) == 0);
    CHECK(rec()->knocks_room == 2 && rec()->knocks_journey == 2 && rec()->in_fall == 0,
          "room %d journey %d in_fall %d", (int)rec()->knocks_room, (int)rec()->knocks_journey,
          (int)rec()->in_fall);
    log = cap_end();
    if (log != NULL) {
        CHECK(strstr(log, "difficulty: Ico down 1 (mail 291, hit 1, landing 0, get-up timer 0, "
                          "stage 10): counted; 1 in this room, 1 on this journey, limit 3 a "
                          "room") != NULL,
              "no counted line:\n%s", log);
        CHECK(strstr(log,
                     "Ico down 2 (mail 291, hit 1, landing 0, get-up timer 0, stage 10): "
                     "not counted: the same fall (he has not been on his feet since)") != NULL);
        CHECK(strstr(log, "Ico down 3 (mail 291, hit 1, landing 0, get-up timer 54, stage 10): "
                          "counted; 2 in this room, 2 on this journey, limit 3 a room") != NULL);
        CHECK(strstr(log, "Ico down 4 (mail 290, hit 0, landing 0, get-up timer 0, stage 10): "
                          "not counted: no hit put him down") != NULL);
        CHECK(strstr(log, "Ico down 5 (mail 56, hit 1, landing 1, get-up timer 0, stage 10): "
                          "not counted: the landing of the fall the down act began") != NULL);
        CHECK(count_of(log, "difficulty: Ico down ") == 5, "%d entry lines (another actor's?)",
              count_of(log, "difficulty: Ico down "));
        free(log);
    }
}

static void test_limit(void)
{
    char *log;

    start_hard();
    CHECK(knock() == 0);
    get_up();
    CHECK(knock() == 0);
    get_up();
    CHECK(rec()->knocks_room == 2 && rec()->over_pending == 0);
    cap_begin("knock_limit");
    g.boy_act_mode = DOWN;
    CHECK(knock() == 1, "the third fall did not reach the limit");
    CHECK(rec()->over_pending == 1 && rec()->knocks_room == 3);
    CHECK(s_ev[ICO_DIFF_EV_LIMIT] == 1 && s_ev_a == 3 && s_ev_b == 3);
    /* due: every entry of his answers 1 (another mail took him into the act
       again), a landing and a fall without a hit too, never another actor's */
    CHECK(knock() == 1);
    CHECK(ico_gs_knockdown(1, 1, 1, 0, 56) == 1);
    CHECK(ico_gs_knockdown(1, 0, 0, 0, 290) == 1);
    CHECK(ico_gs_knockdown(0, 0, 1, 0, MAIL) == 0);
    CHECK(rec()->knocks_room == 3, "a due entry counted again");
    /* asked for once: the lying's end, then actAfterDown finds it taken */
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LAY_END) == 1);
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LEFT_DOWN) == 0);
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LAY_END) == 0);
    /* lying or dead: no watch line; standing 2 s with it due: one line */
    ticks(60);
    g.boy_act_mode = DEAD;
    ticks(60);
    g.boy_act_mode = STAND;
    ticks(60);
    log = cap_end();
    if (log != NULL) {
        const char *w = strstr(log, "difficulty: the knock-down limit's game over is due but Ico "
                                    "is in act mode 1 (not down, not dead; asked 1, stage 10): "
                                    "it comes at his next knock-down");

        CHECK(strstr(log, "difficulty: Ico down 3 (mail 291, hit 1, landing 0, get-up timer 0, "
                          "stage 10): the limit's game over is due: he lies, then the game "
                          "over; 3 in this room, 3 on this journey, limit 3 a room") != NULL,
              "no limit line:\n%s", log);
        CHECK(strstr(log, "difficulty: the knock-down limit's game over asked for (he lay 2 s; "
                          "stage 10)") != NULL);
        CHECK(w != NULL, "no watch line:\n%s", log);
        CHECK(count_of(log, "is due but Ico is in act mode") == 1, "%d watch lines",
              count_of(log, "is due but Ico is in act mode"));
        free(log);
    }

    /* the game over (ACT_LAYOUT_GAMEOVER's signal): the due game over cleared,
       the room's count after the limit's game over, the journey's kept */
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    tick();
    CHECK(rec()->over_pending == 0 && rec()->knocks_room == 0 && rec()->knocks_journey == 3,
          "after the game over: pending %d room %d journey %d", (int)rec()->over_pending,
          (int)rec()->knocks_room, (int)rec()->knocks_journey);
    CHECK(ico_gs_game_overs() == 1);
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LEFT_DOWN) == 0);
    CHECK(knock() == 0 && rec()->knocks_room == 1, "the first fall after the game over");

    /* a mail took him out of the act first: actAfterDown's call asks */
    get_up();
    CHECK(knock() == 0);
    get_up();
    CHECK(knock() == 1);
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LEFT_DOWN) == 1);
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LAY_END) == 0);
    /* a save state's load takes the baseline again: the restored lying asks
       again (the state's record holds its own due game over) */
    ico_gs_rebaseline();
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LAY_END) == 1);
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    tick();
    CHECK(rec()->over_pending == 0);
}

static void test_room(void)
{
    start_hard();
    CHECK(knock() == 0);
    get_up();
    CHECK(knock() == 0);
    get_up();
    CHECK(rec()->knocks_room == 2 && rec()->knocks_journey == 2);
    /* the next room (the stage manager's signal; a Continue comes through it
       too) */
    g.stage_no = 11;
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, 11);
    CHECK(rec()->knocks_room == 0 && rec()->knocks_journey == 2,
          "the room entry: room %d journey %d", (int)rec()->knocks_room,
          (int)rec()->knocks_journey);
    tick();
    CHECK(knock() == 0 && rec()->knocks_room == 1);
    get_up();
    CHECK(knock() == 0);
    get_up();
    CHECK(knock() == 1, "the third fall in the new room");
}

static void test_journey(void)
{
    char *log;

    start_hard();
    ico_difficulty_set_row(ICO_DIFF_KNOCK_SCOPE, ICO_DIFF_SCOPE_JOURNEY);
    ico_difficulty_set_row(ICO_DIFF_KNOCK_LIMIT, 2);
    CHECK(knock() == 0);
    get_up();
    g.stage_no = 12;
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, 12);
    tick();
    CHECK(rec()->knocks_room == 0 && rec()->knocks_journey == 1);
    g.boy_act_mode = DOWN;
    CHECK(knock() == 1, "the journey's second fall");
    /* the June 2001 demo's death paths: one game over for two calls */
    cap_begin("knock_journey");
    ico_gs_signal_game_over_once();
    ico_gs_signal_game_over_once();
    tick();
    log = cap_end();
    CHECK(ico_gs_signaled(ICO_GS_EV_GAME_OVER) == 1);
    CHECK(rec()->over_pending == 0 && rec()->knocks_journey == 0 && rec()->knocks_room == 0,
          "journey scope after its game over: pending %d room %d journey %d",
          (int)rec()->over_pending, (int)rec()->knocks_room, (int)rec()->knocks_journey);
    if (log != NULL) {
        CHECK(strstr(log, "difficulty: the knock-down limit's game over: the journey's count (2) "
                          "starts again") != NULL,
              "no journey line:\n%s", log);
        free(log);
    }
    /* a game over the limit did not cause keeps the journey's count */
    g.boy_act_mode = STAND;
    get_up();
    CHECK(knock() == 0 && rec()->knocks_journey == 1);
    g.stage_no = 13;
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, 13);
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    tick();
    CHECK(rec()->knocks_journey == 1 && rec()->over_pending == 0);
}

/* a load that continues from a state's checkpoint (a game over stands
   for it): a pending game over is not carried, the journey's count starts
   again where the limit's game over would have reset it */
static void test_checkpoint(void)
{
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_KNOCK_SCOPE, ICO_DIFF_SCOPE_JOURNEY);
    ico_difficulty_set_row(ICO_DIFF_KNOCK_LIMIT, 2);
    CHECK(knock() == 0);
    get_up();
    g.boy_act_mode = DOWN;
    CHECK(knock() == 1, "the limit reached");
    CHECK(rec()->over_pending == 1);
    ico_difficulty_checkpoint_loaded();
    CHECK(rec()->over_pending == 0 && rec()->in_fall == 0 && rec()->knocks_room == 0 &&
              rec()->knocks_journey == 0,
          "after the continue: pending %d fall %d room %d journey %d", (int)rec()->over_pending,
          (int)rec()->in_fall, (int)rec()->knocks_room, (int)rec()->knocks_journey);
    g.boy_act_mode = STAND;
    get_up();
    CHECK(knock() == 0, "the next fall is no game over at once");
    /* the room's scope: the journey's count is kept, nothing was pending */
    start_hard();
    CHECK(knock() == 0);
    ico_difficulty_checkpoint_loaded();
    CHECK(rec()->in_fall == 0 && rec()->knocks_room == 0 && rec()->knocks_journey == 1,
          "a fall in progress: room %d journey %d", (int)rec()->knocks_room,
          (int)rec()->knocks_journey);
    get_up();
}

static void test_permadeath(void)
{
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    CHECK(!ico_difficulty_finished());
    /* any game over, here the June 2001 demo's form */
    ico_gs_signal_game_over_once();
    tick();
    CHECK(ico_difficulty_finished(), "Permadeath: the game over did not end the journey");
    CHECK(s_ev[ICO_DIFF_EV_ENDED] == 1);

    /* the limit reached ends the journey at once, before the 2 s he lies
       (a pause and End Game then does not escape it); the game over after
       it ends nothing again */
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    CHECK(knock() == 0);
    get_up();
    CHECK(knock() == 0);
    get_up();
    g.boy_act_mode = DOWN;
    CHECK(!ico_difficulty_finished());
    CHECK(knock() == 1);
    CHECK(ico_difficulty_finished() && s_ev[ICO_DIFF_EV_ENDED] == 1,
          "the limit did not end the Permadeath journey at once (finished %d, ended %d)",
          ico_difficulty_finished(), s_ev[ICO_DIFF_EV_ENDED]);
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    tick();
    CHECK(s_ev[ICO_DIFF_EV_ENDED] == 1, "%d ends", s_ev[ICO_DIFF_EV_ENDED]);

    /* the game's own certain game overs end it the tick they are seen: Yorda
       taken (gameover_flag), Ico's fatal fall and Yorda's death (DEAD) */
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    g.gameover_flag = 1;
    tick();
    CHECK(ico_difficulty_finished() && s_ev[ICO_DIFF_EV_ENDED] == 1, "Yorda taken");
    tick();
    CHECK(s_ev[ICO_DIFF_EV_ENDED] == 1, "%d ends", s_ev[ICO_DIFF_EV_ENDED]);
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    g.boy_act_mode = DEAD;
    tick();
    CHECK(ico_difficulty_finished() && s_ev[ICO_DIFF_EV_ENDED] == 1, "Ico's fatal fall");
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    g.boy_act_mode = 24; /* STONEDEAD */
    tick();
    CHECK(ico_difficulty_finished() && s_ev[ICO_DIFF_EV_ENDED] == 1, "Ico turned to stone");
    start_hard();
    ico_difficulty_set_row(ICO_DIFF_PERMADEATH, 1);
    g.girl_present = 1;
    g.girl_act_mode = DEAD;
    tick();
    CHECK(ico_difficulty_finished() && s_ev[ICO_DIFF_EV_ENDED] == 1, "Yorda's death");
    /* Permadeath off: none of them ends anything */
    start_hard();
    g.gameover_flag = 1;
    g.boy_act_mode = DEAD;
    g.girl_present = 1;
    g.girl_act_mode = DEAD;
    tick();
    CHECK(!ico_difficulty_finished() && s_ev[ICO_DIFF_EV_ENDED] == 0, "ended with Permadeath off");
}

/* Game speed's question: does the game count ticks to a game over */
static void test_dying(void)
{
    start_hard();
    CHECK(!ico_gs_dying(), "standing");
    g.boy_act_mode = DOWN;
    tick();
    CHECK(!ico_gs_dying(), "a knock-down is play");
    g.boy_act_mode = DEAD;
    tick();
    CHECK(ico_gs_dying(), "Ico in DEAD");
    g.boy_act_mode = 24; /* STONEDEAD */
    tick();
    CHECK(ico_gs_dying(), "Ico in STONEDEAD");
    /* neither control switch says anything of it */
    CHECK(!ico_gs_boy_control_off(), "the switch");
    g.boy_act_mode = STAND;
    tick();
    CHECK(!ico_gs_dying(), "a new life");
    g.girl_present = 1;
    g.girl_act_mode = DEAD;
    tick();
    CHECK(ico_gs_dying(), "Yorda in DEAD");
    g.girl_present = 0;
    tick();
    CHECK(!ico_gs_dying(), "her mode without her");
    g.gameover_flag = 1;
    tick();
    CHECK(ico_gs_dying(), "Yorda taken");
    g.gameover_flag = 0;
    g.boy_stone_level = 2;
    tick();
    CHECK(!ico_gs_dying(), "half stone: he can shake it off");
    g.boy_stone_level = 3;
    tick();
    CHECK(ico_gs_dying(), "stone: the STONE act's end");
    g.actors_valid = 0; /* the objects are gone: nothing of theirs is read */
    tick();
    CHECK(!ico_gs_dying(), "no actors");
    g.valid = 0;
    g.gameover_flag = 1;
    tick();
    CHECK(!ico_gs_dying(), "no game");

    /* the knock-down limit's 2 s on the ground; up again, it is only due */
    start_hard();
    for (int i = 0; i < 2; i++) {
        CHECK(knock() == 0);
        get_up();
    }
    CHECK(knock() == 1);
    g.boy_act_mode = DOWN;
    tick();
    CHECK(ico_gs_dying(), "he lies, the limit's game over due");
    g.boy_act_mode = STAND;
    tick();
    CHECK(!ico_gs_dying(), "up: it waits for the next knock-down");
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    g.boy_act_mode = DOWN;
    tick();
    CHECK(!ico_gs_dying(), "after it");
}

static void test_off(void)
{
    char *log;
    int i;

    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    world();
    ico_difficulty_begin(NULL); /* Normal: no limit */
    tick();
    cap_begin("knock_off");
    for (i = 0; i < 5; i++) {
        g.boy_act_mode = DOWN;
        CHECK(knock() == 0);
        get_up();
    }
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    tick();
    log = cap_end();
    CHECK(rec()->knocks_room == 0 && rec()->knocks_journey == 0 && rec()->over_pending == 0);
    CHECK(ico_gs_knock_game_over_take(ICO_GS_KNOCK_LAY_END) == 0);
    if (log != NULL) {
        CHECK(strstr(log, "Ico down") == NULL && strstr(log, "knock-down") == NULL,
              "a line with the limit off:\n%s", log);
        free(log);
    }
}

/* The light bar's events (port/input/pad_light.h, read by host_loop.c):
   Ico put down by a blow counted at the hook, with the limit off too (a
   landing, a ledge's fall and another actor not); CheckPoint's signal
   counted as a spot checkpoint (the idol doors) only with the disc's spot
   flag up (region.h gflag_ckpt_spot; the last snapshot's flags in this
   build, the live flag in the program); a scene's hold on the boy */
#define GUARD 19  /* actModeTbl's GUARD (actCommonGuard) on every disc */
#define DAMAGE 20 /* DAMAGE (actCommonDamage): the flinch */

/* three Shadows: their objects' addresses are all the snapshot compares */
static int s_shadow[3];

/* a blow reaching the boy as AttackMail leaves it: the attacker and the
   attack's group (attackGroup | attack row << 16) set together; his act
   then goes to mode */
static void blow(int who, int row, int mode)
{
    g.boy_attacker = &s_shadow[who];
    g.boy_hit_group = row << 16;
    g.boy_act_mode = mode;
}

/* he stands again: ACTGame_BeforeFunc clears the attacker */
static void stand(void)
{
    g.boy_attacker = NULL;
    g.boy_hit_group = 0;
    g.boy_act_mode = STAND;
}

/* The light bar's hit: every blow that reaches the boy, whatever his act
   makes of it (Automatic guard's GUARD, a flinch, the down act), counted
   once at the tick's snapshot; the pair he holds is the same blow until a
   new one or a clear */
static void test_blows(void)
{
    const unsigned int h = ico_gs_boy_hits();

    blow(0, 14, GUARD);
    tick();
    CHECK(ico_gs_boy_hits() == h + 1, "a guarded blow counts (%u)", ico_gs_boy_hits() - h);
    ticks(5);
    CHECK(ico_gs_boy_hits() == h + 1, "the same blow while he holds it (%u)",
          ico_gs_boy_hits() - h);
    stand();
    tick();
    blow(0, 14, DAMAGE);
    tick();
    CHECK(ico_gs_boy_hits() == h + 2, "the same Shadow's same attack after a clear, a flinch (%u)",
          ico_gs_boy_hits() - h);
    blow(1, 14, DAMAGE);
    tick();
    CHECK(ico_gs_boy_hits() == h + 3, "another Shadow while he flinches (%u)",
          ico_gs_boy_hits() - h);
    blow(1, 15, DOWN);
    tick();
    CHECK(ico_gs_boy_hits() == h + 4, "the same Shadow's other attack, down (%u)",
          ico_gs_boy_hits() - h);
    blow(2, 14, DOWN); /* two blows between two ticks: the last one shows */
    blow(0, 15, DOWN);
    tick();
    CHECK(ico_gs_boy_hits() == h + 5, "two blows in one tick are one (%u)", ico_gs_boy_hits() - h);
    /* his object unreadable for a while (a movie), the same blow after it */
    g.actors_valid = 0;
    ticks(3);
    g.actors_valid = 1;
    tick();
    CHECK(ico_gs_boy_hits() == h + 5, "the same blow after an unreadable spell (%u)",
          ico_gs_boy_hits() - h);
    /* an exact load of a state whose boy holds another blow: not a new one */
    blow(2, 15, DAMAGE);
    ico_gs_rebaseline();
    ticks(3);
    CHECK(ico_gs_boy_hits() == h + 5, "a loaded state's held blow (%u)", ico_gs_boy_hits() - h);
    stand();
    tick();
    CHECK(ico_gs_boy_hits() == h + 5, "a clear is no blow");
    g.actors_valid = 0;
    blow(1, 14, GUARD);
    tick();
    CHECK(ico_gs_boy_hits() == h + 5, "nothing while his object is unreadable");
    g.actors_valid = 1;
    tick();
    CHECK(ico_gs_boy_hits() == h + 6, "seen once it is readable (%u)", ico_gs_boy_hits() - h);
    stand();
    tick();
}

static void test_light_events(void)
{
    const int spot = ico_region_cur()->gflag_ckpt_spot;
    unsigned int hits, spots;

    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    world();
    ico_difficulty_begin(NULL); /* Normal: no limit */
    tick();
    CHECK(ico_gs_boy_hits() == 0 && ico_gs_spot_checkpoints() == 0 && !ico_gs_boy_control_off());
    hits = ico_gs_boy_hits();
    /* the down act's hook counts no blow (the blow is the snapshot's) */
    g.boy_act_mode = DOWN;
    (void)knock();
    (void)ico_gs_knockdown(1, 1, 1, 0, 56);   /* the landing of that fall */
    (void)ico_gs_knockdown(1, 0, 0, 0, 290);  /* a ledge's fall */
    (void)ico_gs_knockdown(0, 0, 1, 0, MAIL); /* another actor */
    CHECK(ico_gs_boy_hits() == hits, "the hook counts none (%u)", ico_gs_boy_hits());
    get_up();
    CHECK(ico_gs_boy_hits() == hits, "no blow in the snapshot, none counted");
    test_blows();

    CHECK(spot > 0 && spot < ICO_GS_GFLAG_BYTES * 8, "the spot flag %d", spot);
    spots = ico_gs_spot_checkpoints();
    ico_gs_signal(ICO_GS_EV_CHECKPOINT, g.stage_no); /* a stage script's, a couch's */
    tick();
    CHECK(ico_gs_spot_checkpoints() == spots, "a plain checkpoint");
    g.gflags[spot >> 3] |= (unsigned char)(1u << (spot & 7));
    tick();
    ico_gs_signal(ICO_GS_EV_CHECKPOINT, g.stage_no); /* scpSekizouCheckPoint's */
    CHECK(ico_gs_spot_checkpoints() == spots + 1, "a spot checkpoint counted at its signal");
    g.gflags[spot >> 3] &= (unsigned char)~(1u << (spot & 7));
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0); /* another signal with the flag up */
    tick();
    CHECK(ico_gs_spot_checkpoints() == spots + 1, "only CheckPoint's signal");

    g.boy_control_off = 1;
    tick();
    CHECK(ico_gs_boy_control_off() == 1, "a scene holds the boy");
    g.boy_control_off = 0;
    tick();
    CHECK(ico_gs_boy_control_off() == 0, "and lets him go");
    ico_gs_reset();
    CHECK(ico_gs_boy_hits() == 0 && ico_gs_spot_checkpoints() == 0, "a reset clears them");
    ico_gs_set_sampler(sampler);
    world();
    tick();
}

/* The light bar through the game state as the program runs it: host_loop.c
   steps the light once per new Main tick with ico_gs_pad_light_in, and
   state_host.c rebases it with the same after an exact load
   (ico_gs_rebaseline first).  The game over as the game makes it: the event
   and gameover_layout_flag in play, the two layout fades still in play,
   then the game-over layout sets systemStatus[5] (the game's pause) for the
   whole Continue / Quit screen. */
static IcoPadLight s_light;
static IcoPadLightIn s_light_in;

static IcoPadLightRgb light_tick(void)
{
    IcoPadLightRgb c = {7, 7, 7};

    tick();
    ico_gs_pad_light_in(&s_light_in);
    (void)ico_pad_light_step(&s_light, &s_light_in, &c);
    return c;
}

static IcoPadLightRgb light_ticks(int n)
{
    IcoPadLightRgb c = {7, 7, 7};

    while (n-- > 0) {
        c = light_tick();
    }
    return c;
}

static int is_off(IcoPadLightRgb c)
{
    return c.r == 0 && c.g == 0 && c.b == 0;
}

static int same_rgb(IcoPadLightRgb a, IcoPadLightRgb b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

/* the state after the load: ico_gs_rebaseline, then the light's rebase */
static void exact_load(void)
{
    IcoPadLightIn in;

    ico_gs_rebaseline();
    ico_gs_pad_light_in(&in);
    ico_pad_light_rebase(&s_light, &in);
}

static void test_light_game_over(void)
{
    /* 25 Main ticks a second (world): 40 ms a tick */
    const int tickMs = 40;
    const int fade = (ICO_PAD_LIGHT_GAME_OVER_FADE_MS + tickMs - 1) / tickMs;
    const int cross = (ICO_PAD_LIGHT_CROSSFADE_MS + tickMs - 1) / tickMs + 1;
    const IcoPadLightRgb present =
        ico_pad_light_scale(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT);
    const IcoPadLightRgb held = ico_pad_light_scale(ICO_PAD_LIGHT_WHITE, 100);
    IcoPadLightRgb c;
    int i;

    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    world();
    ico_difficulty_begin(NULL);
    ico_pad_light_init(&s_light);
    g.girl_present = 1;
    c = light_ticks(10);
    CHECK(s_light_in.active == 1 && s_light_in.tick_hz == 25 && same_rgb(c, present),
          "in play, Yorda present (%d %d %d)", c.r, c.g, c.b);

    /* the game over: in play for the two layout fades, then paused */
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    g.gameover_layout_flag = 1;
    light_ticks(4);
    g.system_status[5] = 1; /* la_game_over_continue's first call */
    c = light_tick();
    CHECK(s_light_in.active == 0 && s_light_in.game_over_up == 1,
          "the game-over screen reads as paused (active %d)", s_light_in.active);
    c = light_ticks(fade);
    CHECK(is_off(c), "the fade reaches off on the paused screen (%d %d %d)", c.r, c.g, c.b);
    c = light_ticks(100);
    CHECK(is_off(c), "and stays off");

    /* an exact load from the game-over screen into play: the light follows
       the loaded game (no game over), no event from the load */
    g.system_status[5] = 0;
    g.gameover_layout_flag = 0;
    g.hand_held = 1;
    exact_load();
    c = light_ticks(cross);
    CHECK(s_light_in.active == 1 && same_rgb(c, held), "the load into play: Yorda held (%d %d %d)",
          c.r, c.g, c.b);
    for (i = 0; i < 200; i++) {
        c = light_tick();
        CHECK(same_rgb(c, held), "no game over after the load (tick %d)", i);
    }

    /* a state taken on the game-over screen: off at once */
    g.hand_held = 0;
    g.gameover_layout_flag = 1;
    g.system_status[5] = 1;
    exact_load();
    c = light_tick();
    CHECK(is_off(c), "loaded onto the game-over screen: off (%d %d %d)", c.r, c.g, c.b);

    /* Continue: the stage manager's entry, the flag cleared with the scene,
       play again */
    g.system_status[5] = 0;
    g.gameover_layout_flag = 0;
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, g.stage_no);
    c = light_ticks(cross);
    CHECK(same_rgb(c, present), "Continue: the state again (%d %d %d)", c.r, c.g, c.b);

    /* a second game over, Quit to the title, New Game */
    ico_gs_signal(ICO_GS_EV_GAME_OVER, 0);
    g.gameover_layout_flag = 1;
    light_ticks(4);
    g.system_status[5] = 1;
    c = light_ticks(fade + 1);
    CHECK(is_off(c), "the second game over reaches off");
    g.system_status[5] = 0;
    g.gameover_layout_flag = 0;
    g.stage_no = ico_region_cur()->stage_title;
    c = light_ticks(50);
    CHECK(s_light_in.active == 0 && is_off(c), "the title holds off");
    g.stage_no = 10;
    g.girl_present = 0;
    ico_gs_signal(ICO_GS_EV_STAGE_ENTER, g.stage_no);
    c = light_ticks(cross);
    CHECK(same_rgb(c, ico_pad_light_scale(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT)),
          "New Game: the state (%d %d %d)", c.r, c.g, c.b);

    /* a blow he only flinches from (no down act, no knock-down hook):
       the flash; then the game's own pause (no game over): the flash holds */
    blow(0, 14, DAMAGE);
    c = light_tick();
    CHECK(same_rgb(c, ico_pad_light_scale(ICO_PAD_LIGHT_RED, 100)), "a flinch flashes");
    stand();
    c = light_ticks(cross);
    blow(1, 14, GUARD);
    c = light_tick();
    CHECK(same_rgb(c, ico_pad_light_scale(ICO_PAD_LIGHT_RED, 100)), "a guarded blow flashes");
    stand();
    c = light_ticks(cross);
    blow(2, 15, DOWN);
    (void)knock();
    c = light_tick();
    CHECK(same_rgb(c, ico_pad_light_scale(ICO_PAD_LIGHT_RED, 100)), "a knock-down flashes");
    g.system_status[5] = 1;
    for (i = 0; i < 100; i++) {
        CHECK(same_rgb(light_tick(), c), "the pause holds the flash (tick %d)", i);
    }
    g.system_status[5] = 0;
    get_up();
    stand();
    ico_gs_reset();
    ico_gs_set_sampler(sampler);
    world();
    tick();
}

/* --- the hooks ------------------------------------------------------------------------ */

static char *read_source(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *text;
    long n;

    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = (char *)malloc((size_t)(n > 0 ? n : 0) + 1);
    if (text != NULL) {
        size_t got = n > 0 ? fread(text, 1, (size_t)n, f) : 0;

        text[got] = '\0';
    }
    fclose(f);
    return text;
}

/* the function whose definition starts with head: a malloc'd copy from head
   to its closing brace, or NULL */
static char *body_of(const char *text, const char *head)
{
    const char *p = strstr(text, head);
    const char *q;
    int depth = 0;
    char *out;

    if (p == NULL || (q = strchr(p, '{')) == NULL) {
        return NULL;
    }
    for (; *q != '\0'; q++) {
        if (*q == '{') {
            depth++;
        } else if (*q == '}' && --depth == 0) {
            break;
        }
    }
    if (*q == '\0') {
        return NULL;
    }
    out = (char *)malloc((size_t)(q - p) + 2);
    if (out != NULL) {
        memcpy(out, p, (size_t)(q - p) + 1);
        out[q - p + 1] = '\0';
    }
    return out;
}

/* the hook in one copy: the call with its landing argument, then the lying
   after the copy's DownFunc and before its loop */
static void check_copy(const char *text, const char *head, const char *landing)
{
    char *b = body_of(text, head);
    char call[160];

    CHECK(b != NULL, "commonact.c: no %s", head);
    if (b == NULL) {
        return;
    }
    snprintf(call, sizeof(call), "over = ico_gs_knockdown(self == boyGObj, %s, ", landing);
    CHECK(count_of(b, call) == 1, "%s: the hook \"%s\"", head, call);
    CHECK(count_of(b, "GOBJ_ACT(self)->attacker != 0,") == 1, "%s: by_hit", head);
    CHECK(count_of(b, "ico_gs_game_down_timer(self), s->intrKind);") == 1, "%s: the timer", head);
    CHECK(count_of(b, "if (over) {\n        actDownGameOver(self); /* PC port: never returns */") ==
              1,
          "%s: the lying", head);
    {
        const char *after = strstr(b, "ACT_AFTER_PROC(s) = (void (*)(GObj *))actAfterDown;");
        const char *hook = strstr(b, call);
        const char *down = strstr(b, "DownFunc(self);");
        const char *lie = strstr(b, "actDownGameOver(self);");
        const char *loop = strstr(b, "while (1) {");

        CHECK(after != NULL && hook != NULL && down != NULL && lie != NULL && loop != NULL &&
                  after < hook && hook < down && down < lie && lie < loop,
              "%s: the order (after-proc, hook, DownFunc, lying, loop)", head);
    }
    free(b);
}

static void test_hooks(void)
{
    char *t = read_source(ICO_COMMONACT_SRC);
    char *b;

    CHECK(t != NULL, "no %s", ICO_COMMONACT_SRC);
    if (t != NULL) {
        check_copy(t, "static void actCommonDown_ntsc(GObj *volatile self)", "0");
        check_copy(t, "inline static void actCommonDown_jun26(GObj *volatile self)", "0");
        check_copy(t, "static void actCommonDown_aug6(GObj *volatile self)", "0");
        check_copy(t, "void actCommonDown(GObj *volatile self)\n{", "!notDamage");
        CHECK(count_of(t, "ico_gs_knockdown(") == 4, "commonact.c: %d hook calls",
              count_of(t, "ico_gs_knockdown("));
        CHECK(count_of(t, "actDownGameOver(self); /* PC port: never returns */") == 4);
        /* the lying: the game's own frame-rate idiom (actCommonDie's), the hit
           flag every frame, no get-up mail */
        b = body_of(t, "static void actDownGameOver(GObj *volatile self)");
        CHECK(b != NULL);
        if (b != NULL) {
            CHECK(count_of(b, "cnt <= ((60 - systemStatus[0] * 10) / systemStatus[1]) * 2;") == 1);
            CHECK(count_of(b, "GOBJ_ACT(self)->hit = 1;") == 2);
            CHECK(count_of(b, "actDownGameOverNow(ICO_GS_KNOCK_LAY_END);") == 1);
            CHECK(count_of(b, "ACTSendMailCorrect") == 0 && count_of(b, "iosOmSendMail") == 0);
            free(b);
        }
        /* the game over: once, the demo's own form there */
        b = body_of(t, "static void actDownGameOverNow(int why)");
        CHECK(b != NULL);
        if (b != NULL) {
            CHECK(count_of(b, "if (!ico_gs_knock_game_over_take(why)) {") == 1);
            CHECK(count_of(b, "if (ICO_JUN26) {") == 1);
            CHECK(count_of(b, "ico_gs_signal_game_over_once();") == 1);
            CHECK(count_of(b, "lt_switch_layout(PAL_JPNKORCN_NTSCAUG6JUN26(62, 59, 58));") == 1);
            CHECK(count_of(b, "ACT_LAYOUT_GAMEOVER();") == 1);
            CHECK(count_of(b, "enable_game_pause") == 0 &&
                      count_of(b, "scpBoyControlReadDisable") == 0,
                  "the game over leaves the pause and control flags as the boy's death does");
            free(b);
        }
        /* the layout is ACT_LAYOUT_GAMEOVER's own */
        b = body_of(t, "void ACT_LAYOUT_GAMEOVER(void)");
        CHECK(b != NULL &&
              strstr(b, "lt_switch_layout(PAL_JPNKORCN_NTSCAUG6JUN26(62, 59, 58));") != NULL);
        free(b);
        /* a mail took him out of the act: the game over at once */
        b = body_of(t, "inline void actAfterDown(GObj *volatile self)\n{"); /* not the prototype */
        CHECK(b != NULL);
        if (b != NULL) {
            CHECK(count_of(b, "if (self == boyGObj) {\n        "
                              "actDownGameOverNow(ICO_GS_KNOCK_LEFT_DOWN);") == 1);
            free(b);
        }
        free(t);
    }

    /* the after-proc runs at every interrupt's mode change, in both bodies of
       BeforeFunc (act.c beside commonact.c): actAfterDown runs whenever the
       down act is left through a mail, on every disc */
    {
        char path[1024];
        const char *src = ICO_COMMONACT_SRC;
        const char *slash = strrchr(src, '/');
        const int dir = slash != NULL ? (int)(slash - src) + 1 : 0;

        snprintf(path, sizeof(path), "%.*sact.c", dir, src);
        t = read_source(path);
        CHECK(t != NULL, "no %s", path);
        if (t != NULL) {
            const char *run = "if (ACT_AFTER_PROC(w) != 0) {\n                "
                              "ACT_AFTER_PROC(w)((GObj *)self);";
            char *j = body_of(t, "static void BeforeFunc_jun26(GObj *self)");
            char *m = body_of(t, "void BeforeFunc(GObj *self)\n{");

            CHECK(j != NULL && count_of(j, run) == 1, "act.c: BeforeFunc_jun26's after-proc");
            CHECK(m != NULL && count_of(m, run) == 1, "act.c: BeforeFunc's after-proc");
            free(j);
            free(m);
            free(t);
        }
    }

    /* the room entry: the stage manager's one signal, which gamestate.c's
       ico_gs_signal hands to the record (StageManager.c is not edited) */
    t = read_source(ICO_STAGEMANAGER_SRC);
    CHECK(t != NULL);
    if (t != NULL) {
        b = body_of(t, "static void start_stage_Load_thread(int stage)");
        CHECK(b != NULL && count_of(b, "ico_gs_signal(ICO_GS_EV_STAGE_ENTER, stage);") == 1);
        free(b);
        CHECK(count_of(t, "ICO_GS_EV_STAGE_ENTER") == 1 && count_of(t, "ico_difficulty") == 0);
        free(t);
    }
    t = read_source(ICO_GAMESTATE_SRC);
    CHECK(t != NULL);
    if (t != NULL) {
        b = body_of(t, "void ico_gs_signal(int event, int arg)");
        CHECK(b != NULL && count_of(b, "ico_difficulty_stage_enter(arg);") == 1);
        free(b);
        b = body_of(t, "void ico_gs_tick(void)");
        CHECK(b != NULL && count_of(b, "if (s_count[ICO_GS_EV_GAME_OVER] != 0) {") == 1 &&
              count_of(b, "ico_difficulty_game_over();") == 1);
        free(b);
        CHECK(count_of(t, "ico_difficulty_game_over()") == 1 &&
              count_of(t, "ico_difficulty_stage_enter(") == 1);
        CHECK(count_of(t, "s->boy_act_mode = a->actMode;") == 1 &&
              count_of(t, "s->boy_down_timer = ico_gs_game_down_timer(boyGObj);") == 1 &&
              count_of(t, "a->enemy->stoneLevel") == 1);
        /* the light bar's hit: the blow's pair in the snapshot, watched at
           the tick; the down act's hook counts none */
        CHECK(count_of(t, "s->boy_attacker = (const void *)a->attacker;") == 1 &&
                  count_of(t, "s->boy_hit_group = a->hitGroup;") == 1,
              "gamestate.c: the sampler reads the blow's pair");
        b = body_of(t, "void ico_gs_tick(void)");
        CHECK(b != NULL && count_of(b, "blow_watch();") == 1, "gamestate.c: the tick's blow watch");
        free(b);
        b = body_of(t, "int ico_gs_knockdown(int is_boy, int landing, int by_hit,");
        CHECK(b != NULL && count_of(b, "s_boy_hits") == 0, "gamestate.c: the hook counts no blow");
        free(b);
        CHECK(count_of(t, "s_boy_hits++;") == 1, "gamestate.c: one place counts a blow");
        free(t);
    }
    /* every blow on the boy passes AttackMail, which sets the pair together
       in each disc's copy (attackhit.c beside commonact.c's folder) */
    {
        char path[1024];
        const char *src = ICO_COMMONACT_SRC;
        const char *slash = strrchr(src, '/');
        const int dir = slash != NULL ? (int)(slash - src) + 1 : 0;
        static const char *const heads[] = {
            "static void AttackMail_ntsc(GObj *self, AttackPack *pack)",
            "static void AttackMail_aug6jun26(GObj *self, AttackPack *pack)",
            "static void AttackMail(GObj *self, AttackPack *pack)",
        };
        size_t i;

        snprintf(path, sizeof(path), "%.*s../../omori/src/attackhit.c", dir, src);
        t = read_source(path);
        CHECK(t != NULL, "no %s", path);
        if (t != NULL) {
            for (i = 0; i < sizeof(heads) / sizeof(heads[0]); i++) {
                b = body_of(t, heads[i]);
                CHECK(b != NULL && count_of(b, "->attacker = attacker;") == 1 &&
                          count_of(b, "->hitGroup = pack->group2;") == 1 &&
                          count_of(b, "iosOmSendMail(self, ") == 1,
                      "attackhit.c: %s sets the pair and mails the blow", heads[i]);
                free(b);
            }
            /* a second blow with the pair he holds is refused (each
               AttackGenerate copy) */
            CHECK(count_of(t, "GOBJ_ACT(g)->attacker != 0 &&\n            "
                              "GOBJ_ACT(g)->hitGroup == pack->group2) {") == 3,
                  "attackhit.c: the held pair refused in the three AttackGenerate copies");
            free(t);
        }
    }
    /* the latch's poll, after the achievements' (it ticks the view) */
    t = read_source(ICO_HOST_LOOP_SRC);
    CHECK(t != NULL);
    if (t != NULL) {
        const char *poll = strstr(t, "ico_ach_host_poll(ico_host_main_ticks());");
        const char *call =
            strstr(t, "ico_difficulty_tick(boy_mode >= 0, boy_mode, ico_gs_boy_down_timer());");

        CHECK(poll != NULL && call != NULL && poll < call &&
                  count_of(t, "ico_difficulty_tick(") == 1,
              "host_loop.c: the latch's poll");
        CHECK(count_of(t, "const int boy_mode = ico_gs_boy_act_mode();") == 1);
        free(t);
    }
    /* the light bar: host_loop.c steps it from ico_gs_pad_light_in;
       state_host.c rebases it right after ico_gs_rebaseline */
    t = read_source(ICO_HOST_LOOP_SRC);
    CHECK(t != NULL);
    if (t != NULL) {
        const char *in = strstr(t, "ico_gs_pad_light_in(&in);");
        const char *step = strstr(t, "ico_pad_light_host_step(&in);");

        CHECK(in != NULL && step != NULL && in < step &&
                  count_of(t, "ico_pad_light_host_step(") == 1,
              "host_loop.c: the light's step from ico_gs_pad_light_in");
        free(t);
    }
    t = read_source(ICO_STATE_HOST_SRC);
    CHECK(t != NULL);
    if (t != NULL) {
        const char *base = strstr(t, "ico_gs_rebaseline();");
        const char *in = base != NULL ? strstr(base, "ico_gs_pad_light_in(&light);") : NULL;
        const char *rebase = in != NULL ? strstr(in, "ico_pad_light_host_rebase(&light);") : NULL;

        CHECK(count_of(t, "ico_gs_rebaseline();") == 1 && in != NULL && rebase != NULL &&
                  rebase - base < 600,
              "state_host.c: the light rebased after ico_gs_rebaseline");
        free(t);
    }
    t = read_source(ICO_GAMESTATE_HDR);
    CHECK(t != NULL);
    if (t != NULL) {
        CHECK(count_of(t, "int boy_act_mode;") == 1 && count_of(t, "int boy_down_timer;") == 1);
        free(t);
    }
}

int main(int argc, char **argv)
{
    char cfg[600];

    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    if (argc > 2 && ico_region_select(argv[2]) != 0) {
        fprintf(stderr, "difficulty_knock_test: no region %s\n", argv[2]);
        return 1;
    }
    printf("difficulty_knock_test: the %s disc\n", ico_region_cur()->slug);
    /* no config.toml or ico-pc.ini of the build folder; the sidecar here */
    snprintf(cfg, sizeof(cfg), "%s/difficulty_knock_no_config.toml", s_dir);
    remove(cfg);
    ico_config_reset(cfg, cfg);
    ico_difficulty_file_init(s_dir);
    ico_difficulty_set_listener(listener);

    test_snapshot();
    test_latch();
    test_limit();
    test_room();
    test_journey();
    test_checkpoint();
    test_permadeath();
    test_dying();
    test_off();
    test_light_events();
    test_light_game_over();
    test_hooks();

    ico_difficulty_set_listener(NULL);
    ico_gs_set_sampler(NULL);
    return ico_check_summary("difficulty_knock_test");
}
