/*
 * port/platform/test/remote_cmd_test.c
 *
 * An rc build's remote: its commands (remote_cmd.h), over made-up lines and
 * screens:
 *   - every verb read with its arguments and defaults, the line's text kept
 *     without its id, comments and blank lines, a trailing CR;
 *   - held-at's moments (bench_held.h) kept as given, held-worst and
 *     held-save; refused: no list, two words, a moment not STAGE:TICK, a
 *     zero tick, a stage over 999, a ',' at the end, more than 16;
 *   - bench-run's ROWS (bench_rows.h): every row without it or with "all", a
 *     family and a part of a name, families in any case; refused: two words,
 *     an empty item, a character not taken;
 *   - the refusals: no id, a zero or too large id, no verb, an unknown
 *     verb, a missing or extra argument, an unknown button, a '+' at the
 *     end, ticks out of range, a slot out of range, an unknown frame kind, a
 *     frame name with a folder part or another ending, a line too long;
 *   - the buttons' words both ways, the sticks' directions and X,Y;
 *   - the pad script of a press, a stick, an idle and a hold (with held
 *     buttons as the rest), read back by the pad script's own format;
 *   - the command files' names and their completeness (no last newline);
 *   - the helpers' presses for every screen: title, play, skip, pause and
 *     unpause, and the boy in play (ico_remote_control).
 */
#include <stdio.h>
#include <string.h>
#include "bench_plan.h"
#include "remote_cmd.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static IcoRemoteCmd c;
static char why[256];

static int parse(const char *line)
{
    return ico_remote_parse_line(line, &c, why, sizeof(why));
}

static void refused(const char *line, const char *words)
{
    const int r = parse(line);
    CHECK(r == -1, "\"%s\" refused (%d)", line, r);
    CHECK(strstr(why, words) != NULL, "\"%s\": why \"%s\" holds \"%s\"", line, why, words);
}

static void verbs(void)
{
    CHECK(parse("1 ping\n") == 1 && c.id == 1 && c.verb == ICO_RV_PING, "ping");
    CHECK(strcmp(c.text, "ping") == 0, "the text without its id (%s)", c.text);
    CHECK(parse("7 press cross\r\n") == 1 && c.verb == ICO_RV_PRESS && c.buttons == 0x0040u &&
              c.ticks == ICO_REMOTE_TICKS_DEFAULT,
          "press cross: 3 ticks by default (%u, %u)", c.buttons, c.ticks);
    CHECK(parse("8 press cross+up 12") == 1 && c.buttons == (0x0040u | 0x1000u) && c.ticks == 12,
          "press cross+up 12");
    CHECK(parse("9   press   start   3600   # the longest") == 1 && c.buttons == 0x0800u &&
              c.ticks == 3600 && strcmp(c.text, "press start 3600") == 0,
          "spaces and a comment (%s)", c.text);
    CHECK(parse("10 hold r1+l1") == 1 && c.verb == ICO_RV_HOLD && c.buttons == 0x000Cu &&
              c.ticks == 0,
          "hold");
    CHECK(parse("11 release") == 1 && c.verb == ICO_RV_RELEASE, "release");
    CHECK(parse("12 stick l up 60") == 1 && c.verb == ICO_RV_STICK && c.stick == 0 && c.x == 128 &&
              c.y == 0 && c.ticks == 60,
          "stick l up 60");
    CHECK(parse("13 stick r 10,250") == 1 && c.stick == 1 && c.x == 10 && c.y == 250 &&
              c.ticks == 3,
          "stick r 10,250");
    CHECK(parse("14 idle 90") == 1 && c.verb == ICO_RV_IDLE && c.ticks == 90, "idle");
    CHECK(parse("15 skip-opening") == 1 && c.verb == ICO_RV_SKIP_OPENING, "skip-opening");
    CHECK(parse("16 title") == 1 && c.verb == ICO_RV_TITLE && c.ticks == ICO_REMOTE_HELPER_TICKS,
          "title");
    CHECK(parse("17 play 9000") == 1 && c.verb == ICO_RV_PLAY && c.ticks == 9000, "play 9000");
    CHECK(parse("28 new-game") == 1 && c.verb == ICO_RV_NEW_GAME &&
              c.ticks == ICO_REMOTE_HELPER_TICKS && strcmp(c.text, "new-game") == 0,
          "new-game");
    CHECK(parse("29 new-game 6000") == 1 && c.ticks == 6000, "new-game 6000");
    CHECK(parse("18 skip") == 1 && c.verb == ICO_RV_SKIP, "skip");
    CHECK(parse("19 pause") == 1 && c.verb == ICO_RV_PAUSE && c.ticks == ICO_REMOTE_HELPER_TICKS,
          "pause");
    CHECK(parse("20 unpause") == 1 && c.verb == ICO_RV_UNPAUSE, "unpause");
    CHECK(parse("21 state-load 4") == 1 && c.verb == ICO_RV_STATE_LOAD && c.slot == 4, "load");
    CHECK(parse("22 state-save 1") == 1 && c.verb == ICO_RV_STATE_SAVE && c.slot == 1, "save");
    CHECK(parse("23 bench-keep effects") == 1 && c.verb == ICO_RV_BENCH_KEEP &&
              c.kind == ICO_BENCH_EFFECTS,
          "bench-keep");
    CHECK(parse("24 bench-file room3 first-room.rddump") == 1 && c.verb == ICO_RV_BENCH_FILE &&
              c.kind == ICO_BENCH_ROOM3 && strcmp(c.name, "first-room.rddump") == 0,
          "bench-file");
    CHECK(parse("25 bench-run") == 1 && c.verb == ICO_RV_BENCH_RUN && c.rows[0] == '\0' &&
              !c.rowSel.any,
          "bench-run: every row");
    CHECK(parse("25 bench-run glow+list_3:_the_shadow_count") == 1 && c.verb == ICO_RV_BENCH_RUN &&
              strcmp(c.rows, "glow+list_3:_the_shadow_count") == 0 && c.rowSel.any &&
              c.rowSel.fam == ICO_BENCH_FAM_GLOW && c.rowSel.nWords == 1 &&
              strcmp(c.rowSel.word[0], "list 3: the shadow count") == 0,
          "bench-run ROWS: a family and a part of a name (%s, 0x%x, %d)", c.rows, c.rowSel.fam,
          c.rowSel.nWords);
    CHECK(parse("25 bench-run Effects,NODUAL") == 1 &&
              c.rowSel.fam == (ICO_BENCH_FAM_EFFECTS | ICO_BENCH_FAM_NODUAL) &&
              c.rowSel.nWords == 0,
          "bench-run ROWS: families by ',' in any case (0x%x)", c.rowSel.fam);
    CHECK(parse("25 bench-run all") == 1 && c.rows[0] == '\0' && !c.rowSel.any,
          "bench-run all: every row");
    CHECK(parse("26 bench-stop") == 1 && c.verb == ICO_RV_BENCH_STOP, "bench-stop");
    CHECK(parse("27 snap") == 1 && c.verb == ICO_RV_SNAP, "snap");
    CHECK(parse("30 bench-save") == 1 && c.verb == ICO_RV_BENCH_SAVE &&
              strcmp(c.text, "bench-save") == 0,
          "bench-save");
    CHECK(parse("31 frame-save horsemen41.rddump") == 1 && c.verb == ICO_RV_FRAME_SAVE &&
              strcmp(c.name, "horsemen41.rddump") == 0 &&
              strcmp(ico_remote_verb_name(ICO_RV_FRAME_SAVE), "frame-save") == 0,
          "frame-save");
    CHECK(parse("32 held-at 42:4428,40:11714") == 1 && c.verb == ICO_RV_HELD_AT &&
              strcmp(c.list, "42:4428,40:11714") == 0 &&
              strcmp(ico_remote_verb_name(ICO_RV_HELD_AT), "held-at") == 0,
          "held-at: its moments kept as given (%s)", c.list);
    CHECK(parse("33 held-worst") == 1 && c.verb == ICO_RV_HELD_WORST, "held-worst");
    CHECK(parse("34 held-save") == 1 && c.verb == ICO_RV_HELD_SAVE &&
              strcmp(ico_remote_verb_name(ICO_RV_HELD_SAVE), "held-save") == 0,
          "held-save");
    CHECK(parse("2147483647 quit") == 1 && c.verb == ICO_RV_QUIT && c.id == 2147483647u, "quit");
    CHECK(parse("") == 0 && parse("   # only a note") == 0 && parse("\n") == 0,
          "blank and comment lines");
    for (int v = 1; v < ICO_RV_COUNT; v++) {
        CHECK(strcmp(ico_remote_verb_name(v), "?") != 0, "verb %d has a name", v);
    }
    CHECK(strcmp(ico_remote_verb_name(0), "?") == 0 &&
              strcmp(ico_remote_verb_name(ICO_RV_COUNT), "?") == 0,
          "out of range");
}

static void refusals(void)
{
    char longline[400];

    refused("ping", "no command id");
    refused("0 ping", "no command id");
    refused("2147483648 ping", "no command id");
    refused("-3 ping", "no command id");
    refused("5", "no verb");
    refused("5 jump", "no verb \"jump\"");
    refused("5 ping now", "takes no argument");
    refused("5 press", "press BUTTONS");
    refused("5 press cross 3 4", "press BUTTONS");
    refused("5 press cross+", "a '+' with no button");
    refused("5 press cross+jump", "no button \"jump\"");
    refused("5 press cross 0", "TICKS is a number");
    refused("5 press cross 3601", "TICKS is a number");
    refused("5 press cross 3x", "TICKS is a number");
    refused("5 hold", "hold BUTTONS");
    refused("5 stick up", "stick l|r");
    refused("5 stick x up", "stick l|r");
    refused("5 stick l sideways", "no stick direction");
    refused("5 stick l 300,1", "no stick direction");
    refused("5 idle", "idle TICKS");
    refused("5 idle 0", "idle TICKS");
    refused("5 play 40000", "TICKS is a number");
    refused("5 state-load 5", "state-load SLOT");
    refused("5 state-save", "state-save SLOT");
    refused("5 bench-keep", "bench-keep KIND");
    refused("5 bench-keep pizza", "no frame kind");
    refused("5 bench-file room3", "bench-file KIND NAME");
    refused("5 bench-file room3 ../x.rddump", "no folder part");
    refused("5 bench-file room3 .x.rddump", "no folder part");
    refused("5 bench-file room3 frame.zip", "ending in .rddump");
    refused("5 bench-save now", "takes no argument");
    refused("5 frame-save", "frame-save NAME");
    refused("5 frame-save a.rddump b.rddump", "frame-save NAME");
    refused("5 frame-save ../x.rddump", "no folder part");
    refused("5 frame-save .x.rddump", "no folder part");
    refused("5 frame-save frame.png", "ending in .rddump");
    refused("5 held-at", "held-at STAGE:TICK");
    refused("5 held-at 42:4428 40:11714", "held-at STAGE:TICK");
    refused("5 held-at 42-4428", "a moment is STAGE:TICK");
    refused("5 held-at 42:0", "a moment is STAGE:TICK");
    refused("5 held-at 1000:5", "a moment is STAGE:TICK");
    refused("5 held-at 42:4428,", "a ',' with no moment");
    refused("5 held-at 1:1,1:2,1:3,1:4,1:5,1:6,1:7,1:8,1:9,1:10,1:11,1:12,1:13,1:14,1:15,1:16,1:17",
            "more than 16 moments");
    refused("5 held-worst on", "takes no argument");
    refused("5 held-save now", "takes no argument");
    refused("5 a b c d e f g", "too many words");
    refused("5 bench-run glow scene", "ROWS is one word");
    refused("5 bench-run glow++scene", "an empty item");
    refused("5 bench-run glow+", "an empty item at the end");
    refused("5 bench-run glow+a;b", "not ';'");
    CHECK(parse("5 jump") == -1 && c.id == 5, "a refused line keeps its id (%u)", c.id);
    memset(longline, 'a', sizeof(longline) - 1);
    longline[sizeof(longline) - 1] = '\0';
    refused(longline, "longer than");
}

static void words(void)
{
    char buf[128];
    unsigned m = 0;
    unsigned char x = 0, y = 0;

    CHECK(ico_remote_buttons("triangle+circle+square+select+l3+r3+l2+r2+down+left+right", &m, why,
                             sizeof(why)) == 0 &&
              m == (0x0010u | 0x0020u | 0x0080u | 0x0100u | 0x0200u | 0x0400u | 0x0001u | 0x0002u |
                    0x4000u | 0x8000u | 0x2000u),
          "every name (%#x)", m);
    CHECK(strcmp(ico_remote_buttons_words(0x0040u | 0x1000u, buf, sizeof(buf)), "cross+up") == 0,
          "words: %s", buf);
    CHECK(strcmp(ico_remote_buttons_words(0, buf, sizeof(buf)), "none") == 0, "none");
    CHECK(ico_remote_buttons_words(0xFFFFu, buf, 8) == buf && strlen(buf) == 7, "cut to size");
    CHECK(ico_remote_stick("down-right", &x, &y) == 0 && x == 255 && y == 255, "down-right");
    CHECK(ico_remote_stick("centre", &x, &y) == 0 && x == 128 && y == 128, "centre");
    CHECK(ico_remote_stick("0,255", &x, &y) == 0 && x == 0 && y == 255, "0,255");
    CHECK(ico_remote_stick("1,", &x, &y) == -1 && ico_remote_stick(",1", &x, &y) == -1,
          "half a pair");
    CHECK(ico_remote_kind_from_name("lamps-volume") == ICO_BENCH_LAMPS_VOLUME &&
              ico_remote_kind_from_name("pause") == ICO_BENCH_PAUSE &&
              ico_remote_kind_from_name("hall45") == ICO_BENCH_HALL45 &&
              ico_remote_kind_from_name("play3") == ICO_BENCH_PLAY3 &&
              ico_remote_kind_from_name("title") == ICO_BENCH_TITLE,
          "kinds");
    for (int k = 0; k < ICO_BENCH_KINDS; k++) {
        CHECK(ico_remote_kind_from_name(ico_remote_kind_name(k)) == k, "kind %d both ways", k);
    }
}

static void scripts(void)
{
    static const unsigned char centre[4] = {128, 128, 128, 128};
    static const unsigned char walk[4] = {128, 0, 128, 128};
    char text[160];
    unsigned end = 0;

    (void)ico_remote_press_script(text, sizeof(text), 100, 0x0040u, centre, 3, 0, &end);
    CHECK(strcmp(text, "100 40 128 128 128 128\n103 0\n") == 0 && end == 103, "press: %s", text);
    (void)ico_remote_press_script(text, sizeof(text), 7, 0, walk, 60, 0x0008u, &end);
    CHECK(strcmp(text, "7 0 128 0 128 128\n67 8\n") == 0 && end == 67,
          "a stick with R1 held as the rest: %s", text);
    (void)ico_remote_press_script(text, sizeof(text), 50, 0x0008u, centre, 0, 0x0008u, &end);
    CHECK(strcmp(text, "50 8 128 128 128 128\n") == 0 && end == 50, "hold: %s", text);
    CHECK(ico_remote_press_script(text, 8, 100, 0x40u, centre, 3, 0, &end) > 8,
          "the length as snprintf's");
}

static void files(void)
{
    CHECK(ico_remote_file_id("cmd-5.txt") == 5 && ico_remote_file_id("cmd-000042.txt") == 42,
          "file ids");
    CHECK(ico_remote_file_id("cmd-.txt") == 0 && ico_remote_file_id("cmd-5.tmp") == 0 &&
              ico_remote_file_id("cmd-0.txt") == 0 && ico_remote_file_id("status.txt") == 0 &&
              ico_remote_file_id("cmd-5x.txt") == 0 &&
              ico_remote_file_id("cmd-99999999999.txt") == 0,
          "other names");
    CHECK(ico_remote_file_complete("1 ping\n", 7) && !ico_remote_file_complete("1 ping", 6) &&
              !ico_remote_file_complete("", 0) && !ico_remote_file_complete(NULL, 0),
          "complete only with its last newline");
}

static IcoRemoteSeen seen(int title, int scene, int play, int pause, int menu, int movie,
                          int loading, int control)
{
    IcoRemoteSeen s;
    memset(&s, 0, sizeof(s));
    s.titleStage = title;
    s.sceneLayout = scene;
    s.playLayout = play;
    s.pauseLayout = pause;
    s.titleMenu = menu;
    s.movie = movie;
    s.loading = loading;
    s.control = control;
    return s;
}

static void helpers(void)
{
    const IcoRemoteSeen opening = seen(1, 1, 0, 0, 0, 0, 0, 0);
    const IcoRemoteSeen attract = seen(1, 0, 0, 0, 0, 1, 0, 0);
    const IcoRemoteSeen menu = seen(1, 0, 0, 0, 1, 0, 0, 0);
    const IcoRemoteSeen sign = seen(1, 0, 0, 0, 0, 0, 0, 0);
    const IcoRemoteSeen titleLoad = seen(1, 0, 0, 0, 0, 0, 1, 0);
    const IcoRemoteSeen scene = seen(0, 1, 0, 0, 0, 0, 0, 0);
    const IcoRemoteSeen movie = seen(0, 0, 0, 0, 0, 1, 0, 0);
    const IcoRemoteSeen load = seen(0, 0, 0, 0, 0, 0, 1, 0);
    const IcoRemoteSeen play = seen(0, 0, 1, 0, 0, 0, 0, 1);
    const IcoRemoteSeen paused = seen(0, 0, 0, 1, 0, 0, 0, 0);
    const IcoRemoteSeen other = seen(0, 0, 0, 0, 0, 0, 0, 0);
    const char *w = NULL;

    CHECK(ico_remote_go(ICO_RV_TITLE, &opening, &w) == ICO_RG_START && w != NULL, "title: opening");
    CHECK(ico_remote_go(ICO_RV_TITLE, &attract, &w) == ICO_RG_START, "title: the attract movie");
    CHECK(ico_remote_go(ICO_RV_TITLE, &menu, &w) == ICO_RG_DONE, "title: the menu");
    CHECK(ico_remote_go(ICO_RV_TITLE, &sign, &w) == ICO_RG_MENU, "title: a sign");
    CHECK(ico_remote_go(ICO_RV_TITLE, &titleLoad, &w) == ICO_RG_WAIT, "title: loading");
    CHECK(ico_remote_go(ICO_RV_TITLE, &play, &w) == ICO_RG_FAILED, "title: from play");

    CHECK(ico_remote_go(ICO_RV_PLAY, &opening, &w) == ICO_RG_START, "play: opening");
    CHECK(ico_remote_go(ICO_RV_PLAY, &menu, &w) == ICO_RG_MENU, "play: the menu (New Game)");
    CHECK(ico_remote_go(ICO_RV_PLAY, &titleLoad, &w) == ICO_RG_WAIT, "play: loading at the title");
    CHECK(ico_remote_go(ICO_RV_PLAY, &scene, &w) == ICO_RG_START, "play: a scene");
    CHECK(ico_remote_go(ICO_RV_PLAY, &movie, &w) == ICO_RG_START, "play: a movie");
    CHECK(ico_remote_go(ICO_RV_PLAY, &load, &w) == ICO_RG_WAIT, "play: a load");
    CHECK(ico_remote_go(ICO_RV_PLAY, &paused, &w) == ICO_RG_START, "play: the pause menu");
    CHECK(ico_remote_go(ICO_RV_PLAY, &other, &w) == ICO_RG_WAIT, "play: another screen");
    CHECK(ico_remote_go(ICO_RV_PLAY, &play, &w) == ICO_RG_DONE, "play: in play");

    /* new-game: the title's screens alone, nothing once the game left it */
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &opening, &w) == ICO_RG_START, "new-game: opening");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &menu, &w) == ICO_RG_MENU, "new-game: the menu");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &sign, &w) == ICO_RG_MENU, "new-game: a sign");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &titleLoad, &w) == ICO_RG_WAIT, "new-game: loading");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &scene, &w) == ICO_RG_DONE,
          "new-game: a scene of the new game is not pressed");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &movie, &w) == ICO_RG_DONE, "new-game: a movie past it");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &load, &w) == ICO_RG_DONE, "new-game: a load past it");
    CHECK(ico_remote_go(ICO_RV_NEW_GAME, &play, &w) == ICO_RG_DONE, "new-game: play");
    CHECK(ico_remote_go(ICO_RV_SKIP, &menu, &w) == ICO_RG_FAILED, "skip: at the title");
    CHECK(ico_remote_go(ICO_RV_SKIP, &scene, &w) == ICO_RG_START, "skip: a scene");
    CHECK(ico_remote_go(ICO_RV_SKIP, &play, &w) == ICO_RG_DONE, "skip: in play");

    CHECK(ico_remote_go(ICO_RV_PAUSE, &play, &w) == ICO_RG_START, "pause: in play");
    CHECK(ico_remote_go(ICO_RV_PAUSE, &paused, &w) == ICO_RG_DONE, "pause: paused");
    CHECK(ico_remote_go(ICO_RV_PAUSE, &scene, &w) == ICO_RG_WAIT, "pause: a scene: wait");
    CHECK(ico_remote_go(ICO_RV_PAUSE, &menu, &w) == ICO_RG_FAILED, "pause: at the title");
    CHECK(ico_remote_go(ICO_RV_UNPAUSE, &paused, &w) == ICO_RG_START, "unpause: paused");
    CHECK(ico_remote_go(ICO_RV_UNPAUSE, &play, &w) == ICO_RG_DONE, "unpause: in play");
    CHECK(ico_remote_go(ICO_RV_PRESS, &play, &w) == ICO_RG_FAILED, "not a helper");

    CHECK(ico_remote_control(0, 1, 0, 0, 0, 1) == 1, "in play");
    CHECK(ico_remote_control(1, 1, 0, 0, 0, 1) == 0, "the title stage");
    CHECK(ico_remote_control(0, 0, 0, 0, 0, 1) == 0, "not the play layout");
    CHECK(ico_remote_control(0, 1, 1, 0, 0, 1) == 0, "a movie");
    CHECK(ico_remote_control(0, 1, 0, 1, 0, 1) == 0, "loading");
    CHECK(ico_remote_control(0, 1, 0, 0, 1, 1) == 0, "paused");
    CHECK(ico_remote_control(0, 1, 0, 0, 0, 0) == 0, "no boy");
}

int main(void)
{
    verbs();
    refusals();
    words();
    scripts();
    files();
    helpers();
    if (fails) {
        printf("remote_cmd: %d failures\n", fails);
        return 1;
    }
    printf("remote_cmd: ok\n");
    return 0;
}
