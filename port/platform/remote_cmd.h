/*
 * port/platform/remote_cmd.h
 *
 * A release candidate's remote: the commands a host sends over adb
 * (docs/port/ANDROID_REMOTE.md), their parser and the pure decisions the
 * window's side (window_remote.h) takes from them.  Pure C (no SDL, no
 * renderer, no game), tested by remote_cmd_test.  Compiled into the program
 * only with ICO_RC_TOOLS on Android (the root CMakeLists.txt's
 * "if(ICO_RC_TOOLS AND ANDROID)" block; tools/check_rc_text.py checks it).
 *
 * The channel.  A command is a file the host writes into the app's own
 * files folder, <files>/remote/cmd-<id>.txt, one or more lines
 *
 *     <id> <verb> [arguments]
 *
 * <id> a decimal number 1 .. 2147483647 the host chooses, increasing; a
 * line that does not end in a newline is not complete yet (the file is
 * read again at the next poll).  `#` starts a comment.  The verbs:
 *
 *   ping                          nothing: done at once
 *   press BUTTONS [TICKS]         BUTTONS (names joined by '+': cross,
 *                                 circle, square, triangle, start, select,
 *                                 l1, r1, l2, r2, l3, r3, up, down, left,
 *                                 right) held for TICKS Main ticks
 *                                 (default 3, 1 .. 3600), then released
 *   hold BUTTONS                  held until release
 *   release                       every button and stick let go and the
 *                                 live controls (touch, keys, pads) back
 *   stick l|r DIR|X,Y [TICKS]     a stick held for TICKS (default 3): DIR
 *                                 up, down, left, right, up-left, up-right,
 *                                 down-left, down-right, centre; or X,Y
 *                                 0 .. 255 each (128 the centre)
 *   idle TICKS                    nothing pressed for TICKS Main ticks
 *   skip-opening                  Options' Skip the opening on for this
 *                                 process alone (never written to the
 *                                 settings): it applies when taken before
 *                                 the boot reads it, so from a file left
 *                                 in the folder before the start
 *   title [TICKS]                 presses until the title menu is up
 *   play [TICKS]                  from the title: New Game (Normal) and
 *                                 Start through the scenes until the boy
 *                                 is in play
 *   skip [TICKS]                  Start through scenes and movies until
 *                                 the boy is in play
 *   new-game [TICKS]              from the title: the title's own presses
 *                                 to New Game (Start through the opening
 *                                 and the attract movie the title times
 *                                 out into, back to the title), done once
 *                                 the game leaves the title for the new
 *                                 game (the attract movie's stage is not
 *                                 that); nothing after it (the new game's
 *                                 scenes play)
 *   pause / unpause               Start where the pause menu is not up /
 *                                 is up
 *   state-load SLOT / state-save SLOT   save states' slot 1 .. 4
 *   bench-keep KIND               the newest frame the renderer holds,
 *                                 kept for the bench as KIND
 *   bench-file KIND NAME          the frame file <files>/remote/NAME (an
 *                                 .rddump: the same frame for every build)
 *   bench-run [ROWS]              the kept frames timed now; ROWS (one word,
 *                                 bench_rows.h: families effects, scene,
 *                                 shadows, glow, nodual, all, or parts of
 *                                 rows' names with '_' for a space, joined
 *                                 by '+' or ',') the rows each frame times
 *                                 beside its baseline, every row without
 *   bench-stop                    the bench stopped between replays
 *   bench-save                    every frame the bench holds now and keeps
 *                                 from here (by itself or by a command)
 *                                 also written to <files>/remote/frames/
 *                                 <kind>-<frame>.rddump, for this process
 *                                 (the frames bench-file times later)
 *   frame-save NAME               the newest frame the renderer holds
 *                                 written to <files>/remote/frames/NAME
 *                                 (an .rddump; nothing kept for the bench)
 *   held-at STAGE:TICK[,STAGE:TICK...]  moments whose frame is kept in
 *                                 memory (bench_held.h): at the first pump in
 *                                 stage STAGE (the disc's number) at Main
 *                                 tick TICK or up to 90 ticks later; best
 *                                 left in the folder before the start (at
 *                                 most 16 moments in all)
 *   held-worst                    each stage's slowest picture so far kept
 *                                 in memory, for this process
 *   held-save                     every frame held written to <files>/remote/
 *                                 frames/ (worst-<stage>-<tick>.rddump,
 *                                 at-<stage>-<tick>.rddump) with the index
 *                                 frames/held.tsv
 *   snap                          the bug report's picture (F12's dump)
 *   quit                          the app closed cleanly
 *   finger ID down SPOT           a finger (ID 1 .. 9) of the remote's own
 *   finger ID move SPOT           put down, moved, lifted on the touch
 *   finger ID up                  screen, into the port's touch handling where
 *                                 the screen's fingers go (input_sdl.c);
 *                                 done two Main ticks later (the game read
 *                                 the pad after it)
 *   drag SPOT SPOT TICKS [HOLD]   a finger of its own down at the first
 *                                 SPOT, moved in a straight line to the
 *                                 second over TICKS Main ticks (1 .. 3600),
 *                                 held there HOLD ticks (default 3, 0 ..
 *                                 3600), lifted: done when lifted
 *   blind-ab NAME [SECONDS]       the blind test (blind_ab.h,
 *                                 docs/port/PICTURE_GATE.md): the row NAME
 *                                 of blind_rows.h flipped between its arms
 *                                 at random gaps of 4 to 8 s while the game
 *                                 plays, the owner's taps on the screen's
 *                                 top quarter (F8 on a keyboard) logged;
 *                                 ends by itself after SECONDS (10 .. 3600,
 *                                 default 600); done at once
 *   blind-ab stop                 the run ended now, its summary the result
 *   asan-check heap               the AddressSanitizer build's own check
 *                                 (docs/port/ANDROID_DIAGNOSTICS_ASAN.md): a
 *                                 16-byte block written one byte past its
 *                                 end, which the sanitizer must report;
 *                                 refused in any other build
 *   asan-check arena              the same build's check of the game's own
 *                                 blocks (the marking in fumi/ios/memory.c):
 *                                 a 24-byte block of the game's allocator
 *                                 read one byte past its end, then read
 *                                 after it is freed
 *
 * SPOT, a place on the game window: X,Y as fractions of its width and height
 * (0 .. 1, a '.' in either: "0.8,0.6"), or window pixels (whole numbers:
 * "2400,900"; Android's coordinates in the window as shown, landscape); or a
 * touch control by name, its middle on the layout in use (remote_touch.h:
 * up, down, left, right (the D-pad's keys), cross, circle, square, triangle,
 * l1, r1, l2, r2, select, start, l3, r3, stick, look), with an optional
 * offset NAME:DX,DY in the control's own radius (-4 .. 4: the look pad's and
 * the stick's full push, a button's half size): "look:1,0" is the look pad
 * pushed fully right.
 *
 * TICKS after title, play and skip bounds the helper (default 3600 Main
 * ticks, about two minutes): at the bound it ends failed with the screen it
 * was on.  KIND is a bench frame kind (ico_remote_kind_from_name).
 */
#ifndef ICO_PLATFORM_REMOTE_CMD_H
#define ICO_PLATFORM_REMOTE_CMD_H

#include <stddef.h>
#include <stdint.h>

#include "bench_rows.h" /* bench-run's ROWS */

#define ICO_REMOTE_LINE_MAX 256
#define ICO_REMOTE_NAME_MAX 96
#define ICO_REMOTE_TICKS_DEFAULT 3u
#define ICO_REMOTE_TICKS_MAX 3600u
#define ICO_REMOTE_HELPER_TICKS 3600u /* title, play and skip's bound by default */
#define ICO_REMOTE_HELPER_TICKS_MAX 36000u
/* graphics-api's word: a renderer's config name, keep or revert, shorter than this */
#define ICO_REMOTE_API_MAX 16

enum {
    ICO_RV_NONE = 0,
    ICO_RV_PING,
    ICO_RV_PRESS,
    ICO_RV_HOLD,
    ICO_RV_RELEASE,
    ICO_RV_STICK,
    ICO_RV_IDLE,
    ICO_RV_SKIP_OPENING,
    ICO_RV_TITLE,
    ICO_RV_PLAY,
    ICO_RV_SKIP,
    ICO_RV_PAUSE,
    ICO_RV_UNPAUSE,
    ICO_RV_STATE_LOAD,
    ICO_RV_STATE_SAVE,
    ICO_RV_BENCH_KEEP,
    ICO_RV_BENCH_FILE,
    ICO_RV_BENCH_RUN,
    ICO_RV_BENCH_STOP,
    ICO_RV_SNAP,
    ICO_RV_QUIT,
    ICO_RV_NEW_GAME,
    ICO_RV_BENCH_SAVE,
    ICO_RV_FRAME_SAVE,
    ICO_RV_HELD_AT,
    ICO_RV_HELD_WORST,
    ICO_RV_HELD_SAVE,
    ICO_RV_FINGER,
    ICO_RV_DRAG,
    ICO_RV_GRAPHICS_API,
    ICO_RV_BLIND_AB,
    ICO_RV_ASAN_CHECK,
    ICO_RV_COUNT
};

/* finger's ID (1 .. ICO_REMOTE_FINGERS; drag's own finger is 0) and its
   moves (the values of touch.h's ICO_TOUCH_DOWN / MOVE / UP) */
#define ICO_REMOTE_FINGERS 9
#define ICO_REMOTE_HOLD_DEFAULT 3u

enum { ICO_RF_DOWN = 0, ICO_RF_MOVE = 1, ICO_RF_UP = 2 };

/* a SPOT: fractions of the window, window pixels, or a touch control (ctl:
   the touch buttons in touch.h's ICO_TOUCH_B_* order, 0 .. 15, then the
   stick and the look pad) with an offset in its radius */
enum { ICO_RSPOT_NONE = 0, ICO_RSPOT_FRAC, ICO_RSPOT_PX, ICO_RSPOT_CTL };

#define ICO_RSPOT_STICK 16
#define ICO_RSPOT_LOOK 17
#define ICO_RSPOT_CTLS 18
#define ICO_RSPOT_OFFSET_MAX 4.0f

typedef struct IcoRemoteSpot {
    int kind;   /* ICO_RSPOT_* */
    int ctl;    /* CTL: 0 .. ICO_RSPOT_CTLS - 1 */
    float x, y; /* FRAC: 0 .. 1; PX: pixels; CTL: the offset in the control's radius */
} IcoRemoteSpot;

typedef struct IcoRemoteCmd {
    uint32_t id;
    int verb;                       /* ICO_RV_* */
    unsigned buttons;               /* press, hold: the pad word (pad_script.h ICO_PAD_*) */
    unsigned ticks;                 /* press, stick, idle; the helpers' bound */
    int stick;                      /* stick: 0 left, 1 right */
    unsigned char x, y;             /* stick: 0 .. 255 */
    int slot;                       /* state-load, state-save: 1 .. 4 */
    int kind;                       /* bench-keep, bench-file: the bench's kind (bench_plan.h) */
    char name[ICO_REMOTE_NAME_MAX]; /* bench-file, frame-save: the file's name (an .rddump);
                                       graphics-api: the renderer, keep or revert */
    char text[ICO_REMOTE_LINE_MAX]; /* the line as given, without its id */
    char rows[ICO_BENCH_ROWS_TEXT]; /* bench-run: ROWS as given ("" every row) */
    IcoBenchRows rowSel;            /* bench-run: ROWS read */
    char list[ICO_REMOTE_LINE_MAX]; /* held-at: its moments as given (checked) */
    int finger;                     /* finger: 1 .. ICO_REMOTE_FINGERS */
    int touch;                      /* finger: ICO_RF_* */
    IcoRemoteSpot spot[2];          /* finger down / move: [0]; drag: from, to */
    unsigned hold;                  /* drag: the ticks held at the end */
    unsigned seconds;               /* blind-ab: the run's own end (0: blind-ab stop; name
                                       holds the row) */
} IcoRemoteCmd;

/* One line (no newline needed): 1 a command into *out, 0 a blank or comment
   line, -1 refused with the reason in why (n bytes; out->id set when the id
   was read, else 0) */
int ico_remote_parse_line(const char *line, IcoRemoteCmd *out, char *why, size_t n);
/* "press", "state-load", ... (ICO_RV_*), "?" out of range */
const char *ico_remote_verb_name(int verb);
/* The pad word of names joined by '+' ("cross+up"): 0 and *mask set, -1
   for an unknown name (its text in why) */
int ico_remote_buttons(const char *names, unsigned *mask, char *why, size_t n);
/* "cross+up" for a mask (the order of the table), "none" for 0 */
const char *ico_remote_buttons_words(unsigned mask, char *buf, size_t n);
/* A stick direction or "X,Y": 0 and the axes, -1 refused */
int ico_remote_stick(const char *dir, unsigned char *x, unsigned char *y);
/* The bench's kind by name ("lamps-volume", "lamps", "dark", "sun",
   "pause", "boat", "hall43", "hall45", "room3", "effects", "play3",
   "deja"), -1 none */
int ico_remote_kind_from_name(const char *name);
const char *ico_remote_kind_name(int kind);
/* A SPOT's text: 0 and *out, -1 refused (why) */
int ico_remote_spot(const char *text, IcoRemoteSpot *out, char *why, size_t n);
/* A control's name ("r2", "look"), "?" out of range */
const char *ico_remote_spot_ctl_name(int ctl);
/* A SPOT as words: "look:1,0", "0.8,0.6", "2400,900 px" */
const char *ico_remote_spot_words(const IcoRemoteSpot *s, char *buf, size_t n);

/* The pad script (pad_script.h) for a press: from Main tick `from` the
   buttons and the sticks (lx ly rx ry) for `ticks` ticks, then the rest
   (the buttons held by hold, the sticks centred); ticks 0 (hold) keeps
   them with no second line.  The text's length (as snprintf), the tick the
   rest begins in *end (from + ticks; from for a hold) */
int ico_remote_press_script(char *out, size_t n, unsigned from, unsigned buttons,
                            const unsigned char sticks[4], unsigned ticks, unsigned rest,
                            unsigned *end);

/* A command file's text is complete when it is not empty and ends in a
   newline (the host's write may be seen half done) */
int ico_remote_file_complete(const char *text, size_t len);
/* The id of a command file's name "cmd-<id>.txt" (leading zeros allowed),
   0 for any other name */
uint32_t ico_remote_file_id(const char *name);

/* One line of the start's switch file <files>/remote/env.txt (an rc build's
   own; tools/phone_run.py --env writes it before a start, the game reads it
   at the window's opening, before the renderer, and removes it): NAME=VALUE
   with NAME a renderer or graphics backend switch (ICO_VK_, ICO_RD_ or
   ICO_RHI_ and capitals, digits, underscores, at most 47 characters) and
   VALUE one word of letters, digits and _.,:+- (at most 47).  1 with name
   and value filled, 0 for a blank or # line, -1 with why for any other */
#define ICO_REMOTE_ENV_MAX 48
int ico_remote_env_line(const char *line, char name[ICO_REMOTE_ENV_MAX],
                        char value[ICO_REMOTE_ENV_MAX], char *why, size_t n);

/* ---------------------------------------------------------- the helpers */

/* What the game shows, read by the window each poll */
typedef struct IcoRemoteSeen {
    int titleStage;  /* stage_no is the title's (the boot, the opening, the menus) */
    int sceneLayout; /* the disc's scene layout (an opening, a cutscene: empty) */
    int playLayout;  /* the disc's play layout */
    int pauseLayout; /* the pause menu */
    int titleMenu;   /* the title's menu (with Continue or New Game alone) */
    int movie;       /* a movie plays */
    int loading;     /* the game is loading */
    int control;     /* the boy is in play: ico_remote_control */
    /* the title timed out into the attract movie: past the title's stage,
       the stage the movie returns to the title's (op.c's mode 2 sets
       mpegPlayReturnStage to it before its switch to the movie's stage;
       the title's start, init_layout_texture, puts it back to 0), from the
       switch on, before the movie plays as while it plays */
    int attract;
    /* the boot: no stage entered yet (stage_no 0, main.c's start, until the first stage switch;
       the window's remote takes commands from its opening, about 0.1 to 1 s before it on the
       phone): a title or new-game command waits for the title's stage */
    int boot;
} IcoRemoteSeen;

/* the boy is in play: past the title, on the play layout, no movie, no
   load, nothing paused (systemStatus[5]) and the boy there */
int ico_remote_control(int titleStage, int playLayout, int movie, int loading, int paused, int boy);

enum {
    ICO_RG_DONE = 0, /* the goal is reached */
    ICO_RG_WAIT,     /* nothing to press now */
    ICO_RG_START,    /* press START */
    ICO_RG_MENU,     /* a title screen: the title's own presses (the window's journey) */
    ICO_RG_FAILED    /* the goal cannot be reached from here */
};

/* The press for a helper (ICO_RV_TITLE, ICO_RV_PLAY, ICO_RV_NEW_GAME,
   ICO_RV_SKIP, ICO_RV_PAUSE, ICO_RV_UNPAUSE) at what is seen; why gets the
   words (static text) */
int ico_remote_go(int verb, const IcoRemoteSeen *s, const char **why);

/* Ticks a helper leaves between two presses: a press takes 3 ticks and the
   screen it opens a fade of about a second before it takes the next */
#define ICO_REMOTE_PRESS_GAP 40u

#endif /* ICO_PLATFORM_REMOTE_CMD_H */
