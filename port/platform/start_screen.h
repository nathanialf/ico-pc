/* start_screen.h: the start-up screen's state and layout, shared by its two
 * drawers (docs/port/PLATFORM.md, "The start-up screen").
 *
 * One screen for the whole start: the OpenGL shaders (OpenGL builds,
 * port/rhi/gl/gl_start_screen.c, before the renderer can draw), the
 * self-tests, the pipeline set and, on Android, the disc and game data
 * phases and "Starting the game" (port/platform/window_start.c,
 * main_host.c) feed one bar that never moves backwards.  The same component
 * in its own mode is the screen of a change during play ("Changing the
 * display", "Changing the graphics"): a title line and a bar of its own.
 *
 * Pure state and layout: no renderer, GL or SDL call, so the maths and the
 * geometry are tested on the CPU (port/platform/test/start_screen_test.c).
 * The drawers: start_screen_draw.c (the renderer's, through the
 * presentation overlay) and gl_start_screen.c (scissored clears, no
 * shader).  Both take their rectangles from start_screen_rects and
 * start_screen_word_rects below.
 *
 * Interfaces for the screen's later parts:
 *  - the title letters (a picture): start_screen_offer_picture from any
 *    thread, at any time, also while the screen is showing; the drawers
 *    take it on their own thread (start_screen_picture) and draw it centred
 *    in the centre box, scaled with its aspect kept, in place of the word;
 *  - the symbol at the top right (the music toggle): StartLayout.symbol
 *    (nothing is drawn there by this component) and StartLayout.symbolHit
 *    (the place a tap or click hits), the volume bars to its left
 *    (StartLayout.volume, .volumeHit), and start_screen_set_listener for
 *    the screen's shown / hidden events;
 *  - the lines under the centre (the onboarding texts): the lines given to
 *    the window's screen (window_start.h) are laid out in StartLayout.text,
 *    START_SCREEN_LINES_MAX at most, each drawn through the line drawer
 *    (start_screen_draw.h start_screen_set_line_drawer) when one is set.
 */
#ifndef PORT_PLATFORM_START_SCREEN_H
#define PORT_PLATFORM_START_SCREEN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --- the segments of one start, in their order -------------------------- */
typedef enum StartSeg {
    START_SEG_SHADERS = 0, /* OpenGL's start-up shaders (OpenGL builds) */
    START_SEG_SELFTESTS,   /* the blend and VU pre-pass self-tests */
    START_SEG_PIPELINES,   /* the pipeline set */
    START_SEG_CHECKS,      /* the renderer's start-up checks after the set, and the rate card */
    START_SEG_DATA,        /* Android: the disc and the game's data */
    START_SEG_GAME,        /* Android: "Starting the game", to the first frame */
    START_SEG_COUNT
} StartSeg;

/* the segments' names in the log lines and the record ("shaders", ...) */
const char *start_seg_name(int seg);

/* each segment's weight with no record (a first start, another graphics
   API than the record's): about what a slow start takes on a phone, in ms.
   Only their ratios matter */
#define START_WEIGHT_SHADERS_MS 4000.0
#define START_WEIGHT_SELFTESTS_MS 1000.0
#define START_WEIGHT_PIPELINES_MS 2000.0
#define START_WEIGHT_CHECKS_MS 8000.0
/* the same segments when their cache was empty (start_screen_set_cold:
   OpenGL's program cache dropped or absent, the driver's pipeline cache
   not loaded): every shader or pipeline compiled */
#define START_WEIGHT_SHADERS_COLD_MS 30000.0
#define START_WEIGHT_PIPELINES_COLD_MS 8000.0
#define START_WEIGHT_DATA_MS 500.0
#define START_WEIGHT_GAME_MS 1500.0
/* the disc and data segment of a first start (the copy, the check and the
   game's data: minutes), set when its first phase reports */
#define START_WEIGHT_FIRST_RUN_DATA_MS 120000.0
/* a recorded time under this counts as this much: a segment that was
   quick last time still moves the bar visibly */
#define START_WEIGHT_MIN_MS 100.0

/* Android's first-start phases inside the data segment, in their order,
   each a share of the segment (main_host.c's progress phases) */
typedef enum StartDataPhase {
    START_DATA_COPY = 0, /* "copy": the chosen image into the app */
    START_DATA_SAVE,     /* "save" */
    START_DATA_OPEN,     /* "open" */
    START_DATA_HASH,     /* "hash": the image's check */
    START_DATA_EXTRACT,  /* the game's files into the archive */
    START_DATA_FINISH,   /* "finish" */
    START_DATA_PHASES
} StartDataPhase;

/* the phase of main_host.c's phase word ("copy", "hash", ...; anything
   else is the extraction) */
int start_data_phase_of(const char *word);

/* --- the record of the last start's times (one per device) -------------- */
/* Kept in logs/start_times.txt (window_start.c), beside the rate card's
   results file: one line, written at the end of a start whose screen was
   drawn (a quick start does not say how a slow one divides).  The data
   segment's time is kept only from a start without first-start phases. */
typedef struct StartRecord {
    int valid;
    char backend[24];           /* the graphics API the times were taken on */
    double ms[START_SEG_COUNT]; /* < 0: not taken */
    /* the shaders' and the pipelines' times with an empty cache
       ("shaders_cold=", "pipelines_cold="; < 0: not taken; an older file
       has none) */
    double coldMs[START_SEG_COUNT];
} StartRecord;

#define START_RECORD_FILE "start_times.txt"
/* "start-times 1 backend=vulkan shaders=-1 selftests=412 ..." */
void start_record_format(const StartRecord *r, char *out, size_t size);
/* 1 when buf holds a record of this format */
int start_record_parse(const char *buf, StartRecord *out);

/* --- the state ------------------------------------------------------------ */
typedef enum StartMode {
    START_MODE_START = 0, /* the start: letters or "ICO", the bar */
    START_MODE_CHANGE = 1 /* a change during play: its title line, its own bar */
} StartMode;

typedef struct StartSegState {
    double weight;        /* ms */
    uint32_t done, total; /* total 0: not known yet (counts by weight only) */
    int planned, begun, ended, skipped;
    double f0;               /* the segment's own fraction at the last re-base */
    uint64_t beginNs, endNs; /* its clock (each segment's two from one clock) */
    int phase;               /* the data segment: the phase in hand, -1 none */
    int phasePct;
    int firstRun;          /* the data segment had first-start phases */
    uint64_t countNs;      /* the last change of done (the step's creep starts there) */
    double weightGiven;    /* the weight it began with (its line), before any growth */
    double warmMs, coldMs; /* the weights for a warm and a cold cache (start_screen_set_cold) */
    int cold;              /* this start's cache was empty */
    uint32_t plan;         /* the steps counted over: total, or done + 1 past it */
} StartSegState;

typedef struct StartScreen {
    int mode;
    int open;
    StartSegState seg[START_SEG_COUNT];
    double base;    /* the fraction shown at the last re-base */
    double shown;   /* the fraction shown so far: never smaller */
    int fromRecord; /* the weights came from a record */
    int drawn;      /* draws so far */
    int finished;
    char title[64];       /* a change's title line ("Changing the display") */
    int gameNext;         /* START_EVENT_GAME_NEXT sent for this screen */
    uint64_t clockNs;     /* the draw's time (start_screen_tick): 0, the counts alone */
    uint32_t gen;         /* which opening of the screen (start_screen_reset counts them) */
    uint64_t firstDrawNs; /* its first draw by either drawer (0: none yet) */
} StartScreen;

/* Opens s for one start or change: every segment of planMask (1 << seg)
   planned, its weight from rec (when valid and of backend, NULL: none) or
   the defaults; nothing begun, the fraction 0. */
void start_screen_reset(StartScreen *s, int mode, unsigned planMask, const StartRecord *rec,
                        const char *backend);
/* A segment begins with total steps (0: not known yet; a segment begun
   again keeps its time, its total updated).  The earlier segments still
   open end there.  One not planned joins the plan (the bar re-based on what
   is shown, so it does not move back). */
void start_screen_begin(StartScreen *s, int seg, uint32_t total, uint64_t nowNs);
/* a segment's progress: done of total (begins it when it was not) */
void start_screen_progress(StartScreen *s, int seg, uint32_t done, uint32_t total, uint64_t nowNs);
/* the data segment's first-start phase and its percentage (pct < 0: no
   count); the first one sets the segment's weight to a first start's */
void start_screen_data_phase(StartScreen *s, int phase, int pct, uint64_t nowNs);
/* a segment ends (its time taken at nowNs) */
void start_screen_end(StartScreen *s, int seg, uint64_t nowNs);
/* a planned segment that will not run this time (a lazy start's pipelines):
   out of the plan, the bar re-based forward */
void start_screen_skip(StartScreen *s, int seg);
/* The fraction to show, 0..1: never smaller than the one before, 1 only
   once every planned segment has ended.  A begun segment's own fraction
   never reaches 1 before its end:
    - with a count (done of total; a done past the total taken as the
      total, a plan that counted fewer): the count fills START_COUNT_SPAN
      of the segment, done / total of it; after start_screen_tick the step
      in hand creeps on with the time since the count last moved, up to
      START_STEP_CREEP of a step, never reaching it (a step's expected
      time: the weight over the total); once the count is in, the rest of
      the segment (its work after the last step) creeps the same way over
      the remaining span;
    - without one: its elapsed time against its weight, START_TIME_LINEAR
      of the segment at the weight;
    - at each tick, a segment that has run past its weight has its weight
      grown to START_WEIGHT_GROW times its time so far (the bar re-based on
      what is shown): it takes more of what is left of the bar and keeps
      moving, more and more slowly, for as long as it runs.
   The data segment's first-start phases keep their own percentages. */
double start_screen_fraction(StartScreen *s);
#define START_TIME_LINEAR 0.5
#define START_STEP_CREEP 0.9
#define START_COUNT_SPAN 0.9
#define START_WEIGHT_GROW 2.0

/* The fraction a drawer draws (both drawers, at each draw): never below
   the one it drew before for the same opening of the same screen (s and
   its gen), whatever it is given; a new screen or a new opening starts from
   its own.  The floor is kept per mode (the start's, a change's), so a
   change shown during a start does not lower the start's bar after it. */
typedef struct StartBarFloor {
    const void *screen[2];
    uint32_t gen[2];
    double f[2];
} StartBarFloor;

double start_bar_floor(StartBarFloor *b, const StartScreen *s, double f);
/* what both drawers draw: start_screen_fraction through the process's one
   floor (main thread) */
double start_screen_drawn_fraction(StartScreen *s);
/* the time the next fractions are taken at (each draw's; 0: none); the
   segments past their weight grow it there */
void start_screen_tick(StartScreen *s, uint64_t nowNs);
/* a segment's own fraction by its time alone: elapsedMs against weightMs
   (START_TIME_LINEAR at the weight, not beyond) */
double start_screen_time_frac(double elapsedMs, double weightMs);
/* the segment's cache was empty (cold 1) or loaded (0), known before its
   first step: its weight becomes the record's or the default's for that
   case, the bar re-based (the record keeps the two apart) */
void start_screen_set_cold(StartScreen *s, int seg, int cold);
/* the start's end: every open segment ended at nowNs; the fraction is 1 */
void start_screen_finish(StartScreen *s, uint64_t nowNs);
/* the times of this start into rec (the record rule above: kept from
   prev where this start took none) */
void start_screen_record(const StartScreen *s, const StartRecord *prev, const char *backend,
                         StartRecord *rec);
/* "shaders 2.1 s (weight 4.0 s), selftests ..." for the start's line */
void start_screen_times_text(const StartScreen *s, char *out, size_t size);

/* The process's two screens, the start's and a change's, and the one in
   force (the change's while one is open).  Main thread only. */
StartScreen *start_screen_main(void);
StartScreen *start_screen_change(void);
StartScreen *start_screen_active(void);
void start_screen_set_change_open(int open);

/* the shown / hidden events (the music toggle): shown at the screen's
   first draw, hidden when it closes after one (start_screen_note_drawn,
   start_screen_note_hidden); fn NULL: none.  Main thread.
   START_EVENT_GAME_NEXT, once a screen (drawn or not yet): every planned
   segment before START_SEG_GAME is over (ended, skipped, or counted to its
   total: the pipeline set's last step on a change's screen; a start's
   checks segment, planned after the set, ends at the rate card's end), so
   what follows is the game's own
   start (on Android the "Starting the game" segment, on desktop the tables
   and the boot after the window); sent from start_screen_begin, _progress,
   _end and _skip (the start-up music's fade out begins there,
   port/audio/start_music.h). */
typedef enum StartEvent {
    START_EVENT_SHOWN = 1,
    START_EVENT_HIDDEN = 2,
    START_EVENT_GAME_NEXT = 3,
    /* a segment's begin, progress, data phase or end (start_screen_begin,
       _progress, _data_phase, _end): the start is between two pieces of
       its work (the music, on the main thread, takes in a disc named,
       starts its worker and writes its setting there, never in a draw) */
    START_EVENT_PROGRESS = 4
} StartEvent;

typedef void (*StartListenerFn)(int event, int mode, void *user);
void start_screen_set_listener(StartListenerFn fn, void *user);
void start_screen_note_drawn(StartScreen *s);
/* the same at nowNs, by either drawer (the renderer's screen, OpenGL's own
   while the shaders compile): the first draw's time kept (firstDrawNs) and
   the draw hook told; start_screen_note_drawn is this at no time (no hook) */
void start_screen_note_drawn_at(StartScreen *s, uint64_t nowNs);
/* the draw hook: fn(s, nowNs) at each start_screen_note_drawn_at (the
   window's draw pace counts both drawers' draws); NULL: none.  Main thread */
typedef void (*StartDrawHookFn)(const StartScreen *s, uint64_t nowNs);
void start_screen_set_draw_hook(StartDrawHookFn fn);
void start_screen_note_hidden(StartScreen *s);

/* --- the title letters' picture ----------------------------------------- */
typedef struct StartPicture {
    uint32_t w, h;
    uint8_t *rgba; /* w * h * 4, straight alpha, rows from the top */
} StartPicture;

/* From any thread: p (made with malloc, its rgba too) is handed over; a
   picture offered before and not yet taken is freed.  NULL withdraws one. */
void start_screen_offer_picture(StartPicture *p);
/* On the drawer's thread: the picture in force (the latest offered),
   NULL for none; *generation changes with each new picture */
const StartPicture *start_screen_picture(uint32_t *generation);
/* the picture freed (the start over) */
void start_screen_drop_picture(void);

/* --- the layout ------------------------------------------------------------ */
typedef struct StartRectI {
    int x, y, w, h; /* pixels, rows from the top */
} StartRectI;

typedef struct StartInsets {
    int left, top, right, bottom; /* the safe area's insets, pixels */
} StartInsets;

/* the bar: 80 % of the surface's width (never past the safe area's sides
   less START_BAR_SIDE_MIN_PX), START_BAR_HEIGHT_FRAC of its height and at
   least START_BAR_MIN_PX, its bottom START_BAR_LIFT_FRAC of the height
   above the safe area's bottom; no border */
#define START_BAR_WIDTH_FRAC 0.80
#define START_BAR_SIDE_MIN_PX 8
#define START_BAR_HEIGHT_FRAC 0.009
#define START_BAR_MIN_PX 2
#define START_BAR_LIFT_FRAC 0.06
/* the centre box (the letters or the word): of the safe area's 4:3 part
   (its width, at most 4/3 of its height), centred in the safe area */
#define START_CENTRE_W_FRAC 0.50
#define START_CENTRE_H_FRAC 0.22
/* the word "ICO" with no picture: its capitals this share of the box */
#define START_WORD_CAP_FRAC 0.55
/* the symbol at the top right: a square of this share of the safe area's
   smaller side, at least START_SYMBOL_MIN_PX, this share in from its
   corner; its hit rectangle grown by START_SYMBOL_HIT_GROW of its side on
   each side (clipped to the surface) */
#define START_SYMBOL_FRAC 0.06
#define START_SYMBOL_MIN_PX 20
#define START_SYMBOL_MARGIN_FRAC 0.03
#define START_SYMBOL_HIT_GROW 0.5
/* the volume bars to the left of the symbol: START_VOLUME_STEPS bars in a
   box as high as the symbol, each START_VOLUME_BAR_FRAC of its side wide
   (at least START_VOLUME_BAR_MIN_PX) with START_VOLUME_GAP_FRAC between two
   (at least 1 pixel), the box's right edge where the symbol's hit rectangle
   begins; its own hit rectangle reaches from there as far left again as
   the symbol's reaches past the symbol, over the symbol's hit rows */
#define START_VOLUME_STEPS 8
#define START_VOLUME_BAR_FRAC 0.10
#define START_VOLUME_BAR_MIN_PX 2
#define START_VOLUME_GAP_FRAC 0.06
/* a bar's height, of the box's: the first START_VOLUME_LOW_FRAC, the last
   START_VOLUME_HIGH_FRAC, evenly between; a bar above the step is a stub
   START_VOLUME_STUB_FRAC high (at least 1 pixel); all stand on the line
   START_VOLUME_FOOT_FRAC down the box (the speaker's foot) */
#define START_VOLUME_LOW_FRAC 0.16
#define START_VOLUME_HIGH_FRAC 0.72
#define START_VOLUME_STUB_FRAC 0.06
#define START_VOLUME_FOOT_FRAC 0.86
/* the text block under the centre: a line START_LINE_FRAC of the safe
   area's 4:3 height (at least START_LINE_MIN_PX), the text
   START_TEXT_OF_LINE of it; the block starts START_TEXT_GAP_FRAC below the
   centre box */
#define START_LINE_FRAC 0.05
#define START_LINE_MIN_PX 12
#define START_TEXT_OF_LINE 0.70
#define START_TEXT_GAP_FRAC 0.03
#define START_SCREEN_LINES_MAX 6
/* a change's title line: this share of the 4:3 height, centred above the
   centre */
#define START_TITLE_FRAC 0.066

typedef struct StartLayout {
    int surfaceW, surfaceH;
    StartRectI safe;      /* the safe area */
    StartRectI box43;     /* its centred 4:3 part (the game's picture) */
    StartRectI centre;    /* the letters or the word */
    StartRectI bar;       /* the bar's whole length (the track) */
    StartRectI symbol;    /* the symbol's box (nothing drawn by this component) */
    StartRectI symbolHit; /* where a tap or click hits it */
    StartRectI volume;    /* the volume bars' box, left of the symbol */
    StartRectI volumeHit; /* where a tap, click or drag sets the volume */
    StartRectI text;      /* the lines under the centre */
    int linePx, textPx;   /* a line's height and its text's size */
    StartRectI title;     /* a change's title line */
    int titlePx;
} StartLayout;

/* the layout for a w x h surface with insets (NULL: none) */
void start_screen_layout(int w, int h, const StartInsets *insets, StartLayout *L);
/* the box of line i of the text block */
StartRectI start_screen_line_box(const StartLayout *L, int i);

/* --- the rectangles both drawers draw ------------------------------------- */
typedef enum StartColour {
    START_COL_TRACK = 0, /* the bar's unfilled part */
    START_COL_FILL,      /* the bar's filled part */
    START_COL_WORD,      /* the word "ICO" */
    START_COL_TEXT,      /* the lines and a change's title */
    START_COL_SYMBOL,    /* the music's symbol at full brightness (drawn at its level) */
    START_COL_COUNT
} StartColour;

/* the colours, 8-bit RGB */
extern const uint8_t start_screen_rgb[START_COL_COUNT][3];

typedef struct StartRect {
    StartRectI r;
    int colour; /* StartColour */
} StartRect;

/* the bar at fraction: the track, then the fill (none at 0).  Returns the
   count (at most 2). */
int start_screen_rects(const StartLayout *L, double fraction, StartRect *out, int max);
/* text in block letters (5 x 7 cells, the shaderless screen's), centred on
   cx with its baseline at y, cell px: the lit runs as rectangles; returns
   the count (written up to max; letters it has no cell for are spaces) */
int start_screen_block_rects(const char *text, int cx, int y, int px, int colour, StartRect *out,
                             int max);
/* the word "ICO" in block letters fitted to the centre box */
int start_screen_word_rects(const StartLayout *L, StartRect *out, int max);
/* the block letters' cell for a line px high (9 rows a line) */
int start_screen_block_px(int linePx);
/* the picture's place: w x h scaled into the centre box, aspect kept,
   centred */
StartRectI start_screen_picture_rect(const StartLayout *L, uint32_t w, uint32_t h);

/* --- the symbol (the music's toggle, port/audio/start_music.h) --------------
 * A speaker in StartLayout.symbol: On, the body with two sound arcs; Off,
 * the body with a slash across it and no arcs.  Dim (START_SYMBOL_DIM of
 * white) so it stays out of the way, brighter for START_SYMBOL_BRIGHT_MS
 * after a toggle.  Both drawers ask start_screen_symbol at each draw; the
 * program's music side is its source (port/platform/start_music_host.c);
 * with none it is not drawn. */
#define START_SYMBOL_DIM 0.55
#define START_SYMBOL_BRIGHT_MS 600.0

typedef struct StartSymbol {
    int shown;   /* draw it */
    int on;      /* the music's setting */
    float level; /* its brightness, 0..1 of white */
    int volume;  /* the volume's step, 1..START_VOLUME_STEPS (the bars; 0: none drawn) */
} StartSymbol;

typedef void (*StartSymbolFn)(StartSymbol *out, void *user);
/* the symbol's source (NULL: none).  Main thread. */
void start_screen_set_symbol_source(StartSymbolFn fn, void *user);
/* the symbol for this draw (zeroed: not shown).  Any thread with the
   music's source (start_music_host.c: its On/Off and toggle time are
   atomics the event filter sets; its own polling only when called on the
   main thread). */
void start_screen_symbol(StartSymbol *out);
/* the brightness ms after a toggle (START_SYMBOL_DIM after
   START_SYMBOL_BRIGHT_MS, full at 0; a negative time: dim) */
float start_screen_symbol_level(double msSinceToggle);
/* each drawer, at each draw: the layout it drew (where the symbol and its
   hit rectangle are, for the toggle's taps and clicks) */
void start_screen_note_layout(const StartLayout *L);
/* the layout noted last: 1, or 0 when none was */
int start_screen_noted_layout(StartLayout *out);
/* whether the point (pixels of the layout's surface) hits the symbol */
int start_screen_symbol_hit(const StartLayout *L, double x, double y);
/* the shaderless screen's symbol (scissored clears only): rectangles in
   box, colour START_COL_SYMBOL.  On: the body (a rectangle), the cone (three
   rectangles widening to the right) and two arcs (each a tall bar with a
   short one above and below, set back towards the speaker); Off: the body
   and the cone, and a slash from the top left to the bottom right as a
   staircase of overlapping squares.  The count (written up to max). */
int start_symbol_rects(const StartRectI *box, int on, StartRect *out, int max);

/* --- the volume bars (the music's volume, port/audio/start_music.h) ---------
 * START_VOLUME_STEPS bars rising to the right in StartLayout.volume, the
 * symbol's colour and brightness: with the music On the first `step` bars
 * stand at their heights and the rest are stubs on the foot line; Off,
 * all are stubs.  Both drawers take each bar from start_volume_bar. */
static inline int start_volume_px(double v)
{
    return (int)(v + 0.5);
}

/* bar i (0 the first) of the bars in box, lit (at its height) or a stub */
static inline StartRectI start_volume_bar(const StartRectI *box, int i, int lit)
{
    const int barW = start_volume_px(START_VOLUME_BAR_FRAC * box->h) > START_VOLUME_BAR_MIN_PX
                         ? start_volume_px(START_VOLUME_BAR_FRAC * box->h)
                         : START_VOLUME_BAR_MIN_PX;
    const int gap = start_volume_px(START_VOLUME_GAP_FRAC * box->h) > 1
                        ? start_volume_px(START_VOLUME_GAP_FRAC * box->h)
                        : 1;
    const double share = START_VOLUME_LOW_FRAC + (START_VOLUME_HIGH_FRAC - START_VOLUME_LOW_FRAC) *
                                                     (double)i / (double)(START_VOLUME_STEPS - 1);
    const int full = start_volume_px(share * box->h) > 2 ? start_volume_px(share * box->h) : 2;
    const int stub = start_volume_px(START_VOLUME_STUB_FRAC * box->h) > 1
                         ? start_volume_px(START_VOLUME_STUB_FRAC * box->h)
                         : 1;
    const int foot = box->y + start_volume_px(START_VOLUME_FOOT_FRAC * box->h);
    StartRectI r;

    r.w = barW;
    r.h = lit ? full : stub;
    r.x = box->x + i * (barW + gap);
    r.y = foot - r.h;
    return r;
}

/* the box's width for a symbol of this side (the layout's) */
static inline int start_volume_width(int side)
{
    StartRectI box = {0, 0, 0, 0}, last;

    box.h = side;
    last = start_volume_bar(&box, START_VOLUME_STEPS - 1, 1);
    return last.x + last.w;
}

/* the shaderless screen's bars: rectangles, colour START_COL_SYMBOL; the
   count (written up to max) */
int start_volume_rects(const StartRectI *box, int step, int on, StartRect *out, int max);
/* the step the point (pixels of the layout's surface) picks in the volume's
   hit rectangle: 1..START_VOLUME_STEPS (left of the first bar's middle the
   first, right of the last's the last), 0 outside it */
int start_screen_volume_hit(const StartLayout *L, double x, double y);
/* the step at x alone, held to 1..START_VOLUME_STEPS (a drag that began in
   the hit rectangle goes on outside it) */
int start_screen_volume_step_at(const StartLayout *L, double x);

/* --- the draws' pace -------------------------------------------------------
 * Wherever the main thread can draw during a start or a change (the
 * pipeline set's waits about every 50 ms, between two self-tests, between
 * the start's steps), it asks start_pace_due: the first draw once the
 * screen has been open START_DRAW_AFTER_MS (a quick start draws nothing),
 * then one every START_DRAW_EVERY_MS, and at once when a redraw was asked
 * (start_screen_request_redraw: the music's toggle).  The longest gap
 * between two draws and the step it fell in are kept for the start's line.
 * Pure: the caller's clock. */
#define START_DRAW_AFTER_MS 250.0
#define START_DRAW_EVERY_MS 66.0

typedef struct StartPace {
    uint64_t openNs; /* the screen opened */
    uint64_t lastNs; /* the last draw (0: none yet) */
    int draws;
    uint64_t longestNs; /* the longest gap between two draws */
    char longestIn[64]; /* the step running when it ended ("" none named) */
    char step[64];      /* the step running now */
} StartPace;

void start_pace_reset(StartPace *p, uint64_t nowNs);
/* the step now running (NULL or "": unnamed) */
void start_pace_step(StartPace *p, const char *step);
/* whether a draw is due at nowNs (asked: a redraw was asked) */
int start_pace_due(const StartPace *p, uint64_t nowNs, int asked);
/* a draw was made at nowNs */
void start_pace_drawn(StartPace *p, uint64_t nowNs);

/* From any thread: the screen drawn again at the next chance (the
   symbol's state changed).  The drawer takes it (start_screen_take_redraw:
   1 once a request, then 0). */
void start_screen_request_redraw(void);
int start_screen_redraw_asked(void);
int start_screen_take_redraw(void);

/* --- the fade from the word to the picture ---------------------------------- */
/* The picture's weight over START_PICTURE_FADE_NS from the first draw that
   has it, the word's 1 minus it (both drawers: the renderer's blends them,
   the shaderless OpenGL screen scales both over black and adds them) */
#define START_PICTURE_FADE_NS 300000000ull

typedef struct StartFade {
    int known;     /* gen holds the picture last seen */
    uint32_t gen;  /* its generation (start_screen_picture) */
    int wordShown; /* the word was drawn since the last picture shown whole */
    int fading;    /* a fade is running since `since` */
    uint64_t since;
} StartFade;

/* At a draw at nowNs: the picture's weight, 0 (the word alone) to 1 (the
   picture alone).  havePic: a picture of generation gen is in force.  With
   none: 0, and the word counts as shown.  A picture new at a draw (another
   generation) after the word was shown fades in from that draw, smoothly
   (3t^2 - 2t^3 of the time's share); one there at the screen's first draw,
   or replacing a picture shown whole, shows at once.  A drawer that has no
   clock passes nowNs 0: no fade. */
double start_screen_fade(StartFade *f, int havePic, uint32_t gen, uint64_t nowNs);

/* --- a picture asked for from any thread ------------------------------------ */
/* Something on the screen changed outside the drawers' own state (the
   music's symbol toggled on the event filter's thread, which may be
   Android's UI thread while the main thread is busy): the generation goes
   up.  A drawer's rule draws as soon as it can when the generation differs
   from the one it drew last (start_screen_redraw_generation at its draw).
   Both any thread (an atomic). */
unsigned start_screen_redraw_generation(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_START_SCREEN_H */
