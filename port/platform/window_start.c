/* window_start.c: the window's start-up screen and change screen
 * (window_start.h). */
#include "window_start.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "host_config.h"     /* ico_host_logs_dir, ico_path_join */
#include "host_fs.h"         /* ico_fopen */
#include "start_lettering.h" /* port/ui: the lines in the white menu lettering */
#include "start_letters.h"   /* start_letters_reap, _screen_over */
#include "start_change.h"
#include "start_screen.h"
#include "strings.h" /* port/ui: Android's "Press Back to stop" (UI_STR_START_BACK) */

/* file statics at the end of the file's data */
static struct {
    char backend[24];
    StartRecord prev;
    int begun;
} s_ws;

static StartPace *pace_of(void); /* at the end */
static void watch_display(SDL_Window *w);
static uint64_t begun_ns(void);
static void drawn_hook(const StartScreen *s, uint64_t nowNs); /* at the end */

static uint64_t now_ns(void)
{
    return SDL_GetTicksNS();
}

static int record_path(char *out, size_t size)
{
    char logs[ICO_PATH_MAX];

    return ico_host_logs_dir(logs, sizeof(logs)) == 0 &&
           ico_path_join(out, size, logs, START_RECORD_FILE) == 0;
}

static void record_read(StartRecord *r)
{
    char path[ICO_PATH_MAX + 32], buf[512];
    FILE *f;
    size_t n;

    memset(r, 0, sizeof(*r));
    if (!record_path(path, sizeof(path)) || (f = ico_fopen(path, "rb")) == NULL) {
        return;
    }
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    (void)start_record_parse(buf, r);
}

static int record_write(const StartRecord *r)
{
    char path[ICO_PATH_MAX + 32], line[400];
    FILE *f;
    int ok;

    if (!record_path(path, sizeof(path)) || (f = ico_fopen(path, "wb")) == NULL) {
        return 0;
    }
    start_record_format(r, line, sizeof(line));
    ok = fprintf(f, "%s\n", line) > 0;
    ok = fclose(f) == 0 && ok;
    return ok;
}

void window_start_begin(const char *backend)
{
    unsigned plan =
        (1u << START_SEG_SELFTESTS) | (1u << START_SEG_PIPELINES) | (1u << START_SEG_CHECKS);
    StartScreen *s = start_screen_main();
    char text[256];
    int i;
    size_t n = 0;

#ifdef __ANDROID__
    /* the disc and the game's data, then the game's own start, follow in
       the same window (main_host.c) */
    plan |= (1u << START_SEG_DATA) | (1u << START_SEG_GAME);
#endif
    snprintf(s_ws.backend, sizeof(s_ws.backend), "%s", backend != NULL ? backend : "none");
    record_read(&s_ws.prev);
    start_screen_reset(s, START_MODE_START, plan, &s_ws.prev, s_ws.backend);
    s_ws.begun = 1;
    start_pace_reset(pace_of(), now_ns());
    start_screen_set_draw_hook(drawn_hook);                 /* both drawers' draws in the pace */
    start_screen_set_line_drawer(ui_start_line_draw, NULL); /* the lines in the white lettering */
    text[0] = '\0';
    for (i = 0; i < START_SEG_COUNT && n < sizeof(text); i++) {
        n += (size_t)snprintf(text + n, sizeof(text) - n, "%s%s %.2f s", i ? ", " : "",
                              start_seg_name(i), s->seg[i].weight / 1000.0);
    }
    fprintf(stderr, "window: start-up screen: weights %s (%s)\n",
            s->fromRecord ? "from the last start on this device" : "by default",
            s_ws.prev.valid && !s->fromRecord ? "the record is another graphics API's" : text);
}

int window_start_open(void)
{
    const StartScreen *s = start_screen_main();

    return s_ws.begun && s->open && !s->finished;
}

void window_start_segment(int seg, uint32_t done, uint32_t total)
{
    StartScreen *s = start_screen_active();

    if (s->open && !s->finished) {
        start_screen_progress(s, seg, done, total, now_ns());
    }
}

void window_start_end_segment(int seg)
{
    StartScreen *s = start_screen_active();

    if (s->open && !s->finished) {
        start_screen_end(s, seg, now_ns());
    }
}

void window_start_set_cold(int seg, int cold)
{
    StartScreen *s = start_screen_active();

    if (s->open && !s->finished) {
        start_screen_set_cold(s, seg, cold);
    }
}

void window_start_skip(int seg)
{
    StartScreen *s = start_screen_active();

    if (s->open && !s->finished) {
        start_screen_skip(s, seg);
    }
}

void window_start_data_phase(const char *word, int pct)
{
    StartScreen *s = start_screen_main();

    if (window_start_open()) {
        start_screen_data_phase(s, start_data_phase_of(word), pct, now_ns());
    }
}

void window_start_finish(void)
{
    StartScreen *s = start_screen_main();
    StartRecord rec;
    char times[400];
    const char *saved = "not written (the screen was not drawn: a quick start says nothing of "
                        "a slow one)";
    const int drawn = s->drawn;
    const StartPace *pace = pace_of();
    char gap[120];

    /* the letters' worker (start_letters.h): a picture still being made is
       dropped, not offered, whether the screen showed or not */
    start_letters_screen_over();
    if (!window_start_open()) {
        start_screen_drop_picture(); /* one offered to a start with no screen */
        return;
    }
    start_screen_finish(s, now_ns());
    start_screen_times_text(s, times, sizeof(times));
    if (drawn > 0) {
        start_screen_record(s, &s_ws.prev, s_ws.backend, &rec);
        saved = record_write(&rec) ? "written for the next start" : "not written (no file)";
    }
    gap[0] = '\0';
    if (pace->draws > 1) {
        snprintf(gap, sizeof(gap), ", the longest wait between two %.0f ms%s%s%s",
                 (double)pace->longestNs / 1e6, pace->longestIn[0] ? " (in \"" : "",
                 pace->longestIn, pace->longestIn[0] ? "\")" : "");
    }
    fprintf(stderr, "window: start-up screen: %s; drawn %d time%s%s; the times %s\n", times, drawn,
            drawn == 1 ? "" : "s", gap, saved);
    start_screen_note_hidden(s);
    start_screen_drop_picture();
    start_screen_draw_forget();
    start_screen_set_line_drawer(NULL, NULL); /* a change's lines: the plain text */
}

void window_start_change_open(const char *title, unsigned planMask)
{
    StartScreen *c = start_screen_change();

    if (c->open) {
        window_start_change_close();
    }
    start_screen_reset(c, START_MODE_CHANGE, planMask, NULL, NULL);
    snprintf(c->title, sizeof(c->title), "%s", title != NULL ? title : "");
    start_screen_set_change_open(1);
    start_pace_reset(pace_of(), now_ns());
}

void window_start_change_close(void)
{
    StartScreen *c = start_screen_change();

    if (!c->open) {
        return;
    }
    start_screen_note_hidden(c);
    start_screen_set_change_open(0);
}

/* the safe area's insets in the window's pixels (none reported: none) */
static void insets_of(SDL_Window *w, StartInsets *in)
{
    int pw = 0, ph = 0, ww = 0, wh = 0;
    SDL_Rect r;

    memset(in, 0, sizeof(*in));
    if (w == NULL || !SDL_GetWindowSizeInPixels(w, &pw, &ph) || pw <= 0 || ph <= 0 ||
        !SDL_GetWindowSize(w, &ww, &wh) || ww <= 0 || wh <= 0 || !SDL_GetWindowSafeArea(w, &r) ||
        r.w <= 0 || r.h <= 0) {
        return;
    }
    {
        const double kx = (double)pw / ww, ky = (double)ph / wh;

        in->left = (int)(r.x * kx + 0.5);
        in->top = (int)(r.y * ky + 0.5);
        in->right = pw - (int)((r.x + r.w) * kx + 0.5);
        in->bottom = ph - (int)((r.y + r.h) * ky + 0.5);
    }
}

static void view_symbol(StartView *v, SDL_Window *w); /* at the end */

void window_start_view(StartView *v, SDL_Window *w, const char *title, const char *phase, int pct,
                       int allowCancel, const char *note0, const char *note1)
{
    StartScreen *s = start_screen_active();
    const char *const given[3] = {phase, note0, note1};
    int i;

    /* the letters' worker, once done, joined and its mount given back
       (early_disc.h: the early mount goes once no reader holds it) */
    start_letters_reap();
    memset(v, 0, sizeof(*v));
    insets_of(w, &v->insets);
    watch_display(w);
    v->nowNs = now_ns(); /* the fade from the word to the letters */
    if (s->open && !s->finished) {
        start_screen_tick(s, v->nowNs); /* the bar moves with a step's time */
        v->mode = s->mode;
        v->fraction = start_screen_drawn_fraction(s); /* never below the last drawn */
        v->title = s->mode == START_MODE_CHANGE ? s->title : NULL;
    } else {
        /* no screen open (the loss bisect's): a change's look, the caller's
           title and bar */
        v->mode = START_MODE_CHANGE;
        v->fraction = pct < 0 ? 0.0 : pct > 100 ? 1.0 : pct / 100.0;
        v->title = title;
    }
    for (i = 0; i < 3; i++) {
        if (given[i] != NULL && given[i][0] != '\0' && v->nLines < START_SCREEN_LINES_MAX) {
            v->lines[v->nLines++] = given[i];
        }
    }
#ifdef __ANDROID__
    if (allowCancel && v->nLines > 0 && v->nLines < START_SCREEN_LINES_MAX) {
        v->lines[v->nLines++] = ui_str(UI_STR_START_BACK);
    }
#else
    (void)allowCancel;
#endif
    if (v->mode == START_MODE_START) {
        view_symbol(v, w);
    }
}

void window_start_drawn(void)
{
    StartScreen *s = start_screen_active();

    (void)start_screen_take_redraw();
    if (s->open && !s->finished) {
        start_screen_note_drawn_at(s, now_ns()); /* the pace through drawn_hook */
    } else {
        start_pace_drawn(pace_of(), now_ns());
    }
}

/* the change's progress screen: start_change.h's rule on SDL's clock */
static StartChange s_change;

void window_start_change_plan(double expectMs, int known, int now, int resized)
{
    start_change_open(&s_change, now_ns(), expectMs, known, now, resized);
}

int window_start_change_due(uint32_t done, uint32_t total)
{
    return start_change_due(&s_change, done, total, now_ns()) ||
           (s_change.draws > 0 && done < total && start_screen_redraw_asked());
}

void window_start_change_drew(void)
{
    start_change_drawn(&s_change, now_ns());
}

uint64_t window_start_change_hold(void)
{
    const uint64_t ns = start_change_hold_ns(&s_change, now_ns());

    if (ns > 0 && !(s_change.heldMs > 0.0)) {
        s_change.heldMs = (double)ns / 1e6;
    }
    return ns;
}

void window_start_change_said(void)
{
    char text[400];

    start_change_text(&s_change, now_ns(), text, sizeof(text));
    fprintf(stderr, "window: display change: %s\n", text);
}

int window_start_due(void)
{
    return start_pace_due(pace_of(), now_ns(), start_screen_redraw_asked());
}

int window_start_shown_screen(void)
{
    const StartScreen *s = start_screen_active();

    return s->open && !s->finished;
}

void window_start_step(const char *step)
{
    start_pace_step(pace_of(), step);
}

/* the music's symbol for this draw, and the layout in the window's pixels
   noted for its taps and clicks (start_screen.h; the overlay lays out the
   same at the output's size, the window's in pixels) */
static void view_symbol(StartView *v, SDL_Window *w)
{
    StartSymbol sym;
    StartLayout L;
    int pw = 0, ph = 0;

    if (w != NULL && SDL_GetWindowSizeInPixels(w, &pw, &ph) && pw > 0 && ph > 0) {
        start_screen_layout(pw, ph, &v->insets, &L);
        start_screen_note_layout(&L);
    }
    start_screen_symbol(&sym);
    v->symbolShown = sym.shown;
    v->symbolOn = sym.on;
    v->symbolLevel = sym.level;
}

/* the draws' paces: the start's, a change's, and the one with no screen
   open (the loss bisect's: from its first ask) */
static StartPace s_pace[3];

static StartPace *pace_of(void)
{
    const StartScreen *s = start_screen_active();
    StartPace *p;

    if (s->open && !s->finished) {
        return &s_pace[s->mode == START_MODE_CHANGE ? 1 : 0];
    }
    p = &s_pace[2];
    if (p->openNs == 0) {
        start_pace_reset(p, now_ns());
    }
    return p;
}

static uint64_t begun_ns(void)
{
    return s_pace[0].openNs;
}

/* The display's orientation and the window's size in pixels at the
   screen's draws, logged at the first and at each change, with the time
   since the start's screen opened: whether the system showed the display
   turned the window's way while the start ran (the Pixel 4 XL's start
   seen in a portrait display with a 3040x1440 window) */
static struct {
    int known, orient, pw, ph;
} s_disp;

static const char *orient_name(int o)
{
    switch (o) {
    case SDL_ORIENTATION_LANDSCAPE:
        return "landscape";
    case SDL_ORIENTATION_LANDSCAPE_FLIPPED:
        return "landscape (flipped)";
    case SDL_ORIENTATION_PORTRAIT:
        return "portrait";
    case SDL_ORIENTATION_PORTRAIT_FLIPPED:
        return "portrait (flipped)";
    default:
        return "of unknown orientation";
    }
}

static void watch_display(SDL_Window *w)
{
    const SDL_DisplayID d = w != NULL ? SDL_GetDisplayForWindow(w) : 0;
    const int o = d != 0 ? (int)SDL_GetCurrentDisplayOrientation(d) : (int)SDL_ORIENTATION_UNKNOWN;
    int pw = 0, ph = 0;
    int land, disagree;

    if (w == NULL || !SDL_GetWindowSizeInPixels(w, &pw, &ph)) {
        return;
    }
    if (s_disp.known && o == s_disp.orient && pw == s_disp.pw && ph == s_disp.ph) {
        return;
    }
    land = o == SDL_ORIENTATION_LANDSCAPE || o == SDL_ORIENTATION_LANDSCAPE_FLIPPED;
    disagree = o != SDL_ORIENTATION_UNKNOWN && (pw > ph) != land;
    {
        /* the screen's first draw by either drawer: OpenGL's own while the
           shaders compiled comes before the renderer's first (this one) */
        const StartScreen *s = start_screen_main();
        const uint64_t t0 = begun_ns();
        const uint64_t first = !s_disp.known && s->firstDrawNs != 0 ? s->firstDrawNs : now_ns();
        char gl[96] = "";

        if (!s_disp.known && s->drawn > 0) {
            snprintf(gl, sizeof(gl), " (OpenGL's own screen, %d draws; the renderer's at %.2f s)",
                     s->drawn, t0 != 0 ? (double)(now_ns() - t0) / 1e9 : 0.0);
        }
        fprintf(stderr,
                "window: start-up screen: %s at %.2f s%s: the display %s, the window %dx%d "
                "pixels%s\n",
                s_disp.known ? "changed" : "first draw",
                t0 != 0 && first > t0 ? (double)(first - t0) / 1e9 : 0.0, gl, orient_name(o), pw,
                ph,
                disagree ? " (they disagree: the system has not turned the display the window's "
                           "way)"
                         : "");
    }
    s_disp.known = 1;
    s_disp.orient = o;
    s_disp.pw = pw;
    s_disp.ph = ph;
}

/* each draw of either drawer (start_screen_note_drawn_at): the pace of the
   screen it drew */
static void drawn_hook(const StartScreen *s, uint64_t nowNs)
{
    (void)s;
    start_pace_drawn(pace_of(), nowNs);
}
