/* start_screen.c: the start-up screen's state and layout (start_screen.h).
 * No renderer, GL or SDL call: the drawers are start_screen_draw.c and
 * port/rhi/gl/gl_start_screen.c. */
#include "start_screen.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_seg_names[START_SEG_COUNT] = {"shaders", "selftests", "pipelines",
                                                         "checks",  "data",      "game"};

static const double k_seg_default_ms[START_SEG_COUNT] = {
    START_WEIGHT_SHADERS_MS, START_WEIGHT_SELFTESTS_MS, START_WEIGHT_PIPELINES_MS,
    START_WEIGHT_CHECKS_MS,  START_WEIGHT_DATA_MS,      START_WEIGHT_GAME_MS};

/* a cold cache's default weight (start_screen_set_cold), < 0: the segment
   has no such case (its warm weight stands) */
static const double k_seg_cold_ms[START_SEG_COUNT] = {
    START_WEIGHT_SHADERS_COLD_MS, -1.0, START_WEIGHT_PIPELINES_COLD_MS, -1.0, -1.0, -1.0};

/* the first-start phases' shares of the data segment (the copy and the
   game's data are the long ones) */
static void game_next_check(StartScreen *s); /* at the end */
static uint32_t next_opening(void);          /* at the end */
static void progress_event(StartScreen *s);  /* at the end */

static const double k_data_share[START_DATA_PHASES] = {40.0, 2.0, 2.0, 16.0, 36.0, 4.0};

/* the bar short of full while a planned segment is still open */
#define START_OPEN_MAX 0.999

const char *start_seg_name(int seg)
{
    return seg >= 0 && seg < START_SEG_COUNT ? k_seg_names[seg] : "?";
}

int start_data_phase_of(const char *word)
{
    if (word == NULL) {
        return START_DATA_EXTRACT;
    }
    if (strcmp(word, "copy") == 0) {
        return START_DATA_COPY;
    }
    if (strcmp(word, "save") == 0) {
        return START_DATA_SAVE;
    }
    if (strcmp(word, "open") == 0) {
        return START_DATA_OPEN;
    }
    if (strcmp(word, "hash") == 0) {
        return START_DATA_HASH;
    }
    if (strcmp(word, "finish") == 0) {
        return START_DATA_FINISH;
    }
    return START_DATA_EXTRACT;
}

/* --- the record ------------------------------------------------------------ */

void start_record_format(const StartRecord *r, char *out, size_t size)
{
    size_t n;
    int i;

    if (size == 0) {
        return;
    }
    n = (size_t)snprintf(out, size, "start-times 1 backend=%s",
                         r->backend[0] != '\0' ? r->backend : "none");
    for (i = 0; i < START_SEG_COUNT && n < size; i++) {
        n += (size_t)snprintf(out + n, size - n, " %s=%.0f", k_seg_names[i],
                              r->ms[i] >= 0.0 ? r->ms[i] : -1.0);
    }
    for (i = 0; i < START_SEG_COUNT && n < size; i++) {
        if (k_seg_cold_ms[i] >= 0.0) {
            n += (size_t)snprintf(out + n, size - n, " %s_cold=%.0f", k_seg_names[i],
                                  r->coldMs[i] >= 0.0 ? r->coldMs[i] : -1.0);
        }
    }
}

/* the number after key (" shaders="), into *v (< 0: -1); 1 when found */
static int record_value(const char *buf, const char *name, const char *suffix, double *v)
{
    char key[40];
    const char *k;
    char *end = NULL;
    double x;

    snprintf(key, sizeof(key), " %s%s=", name, suffix);
    k = strstr(buf, key);
    if (k == NULL) {
        return 0;
    }
    x = strtod(k + strlen(key), &end);
    if (end == k + strlen(key) || !isfinite(x)) {
        return 0;
    }
    *v = x < 0.0 ? -1.0 : x;
    return 1;
}

int start_record_parse(const char *buf, StartRecord *out)
{
    const char *p;
    int i, have = 0;

    memset(out, 0, sizeof(*out));
    for (i = 0; i < START_SEG_COUNT; i++) {
        out->ms[i] = -1.0;
        out->coldMs[i] = -1.0;
    }
    if (buf == NULL || strncmp(buf, "start-times 1 ", 14) != 0) {
        return 0;
    }
    p = strstr(buf, "backend=");
    if (p == NULL) {
        return 0;
    }
    p += 8;
    for (i = 0; i < (int)sizeof(out->backend) - 1 && p[i] != '\0' && p[i] != ' ' && p[i] != '\n' &&
                p[i] != '\r';
         i++) {
        out->backend[i] = p[i];
    }
    out->backend[i] = '\0';
    for (i = 0; i < START_SEG_COUNT; i++) {
        have += record_value(buf, k_seg_names[i], "", &out->ms[i]);
        (void)record_value(buf, k_seg_names[i], "_cold", &out->coldMs[i]);
    }
    out->valid = have > 0 && out->backend[0] != '\0';
    return out->valid;
}

/* --- the fraction ---------------------------------------------------------- */

double start_screen_time_frac(double elapsedMs, double weightMs)
{
    if (!(elapsedMs > 0.0) || !(weightMs > 0.0)) {
        return 0.0;
    }
    /* past the weight it waits for the tick's growth (start_screen_tick) */
    return elapsedMs >= weightMs ? START_TIME_LINEAR : START_TIME_LINEAR * elapsedMs / weightMs;
}

static double count_frac(const StartSegState *g, int seg); /* below */

/* the steps a count is taken over: its plan (start_screen_progress: the
   total, or one more than the count once the count passes it) */
static double count_total(const StartSegState *g)
{
    return g->plan > g->total ? (double)g->plan : (double)g->total;
}

/* a segment's own fraction, 0..1, under 1 until it ends: its count's (the
   step in hand creeping with the time since the count moved), else its
   time's; at no clock (clockNs 0) the count alone */
static double seg_frac(const StartSegState *g, int seg, uint64_t clockNs)
{
    const double c = count_frac(g, seg);

    if (g->ended || !g->begun || clockNs <= g->beginNs ||
        (seg == START_SEG_DATA && g->phase >= 0)) {
        return c;
    }
    if (g->total > 0) {
        const double tot = count_total(g);
        const uint64_t from = g->countNs > g->beginNs ? g->countNs : g->beginNs;
        const double dt = clockNs > from ? (double)(clockNs - from) / 1e6 : 0.0;
        /* the step in hand's expected time, or the tail's once the count
           is in (the segment's work after its last step) */
        const double stepMs = g->done >= tot ? g->weight : g->weight / tot;
        const double creep = dt / (dt + (stepMs > 1.0 ? stepMs : 1.0));

        if (g->done >= count_total(g)) {
            return START_COUNT_SPAN + (1.0 - START_COUNT_SPAN) * START_STEP_CREEP * creep;
        }
        return c + START_COUNT_SPAN * START_STEP_CREEP * creep / tot;
    }
    return start_screen_time_frac((double)(clockNs - g->beginNs) / 1e6, g->weight);
}

static double count_frac(const StartSegState *g, int seg)
{
    if (g->ended) {
        return 1.0;
    }
    if (!g->begun) {
        return 0.0;
    }
    if (seg == START_SEG_DATA && g->phase >= 0) {
        double before = 0.0, all = 0.0;
        int p;

        for (p = 0; p < START_DATA_PHASES; p++) {
            all += k_data_share[p];
            if (p < g->phase) {
                before += k_data_share[p];
            }
        }
        if (g->phasePct > 0) {
            before += k_data_share[g->phase] * (g->phasePct > 100 ? 100 : g->phasePct) / 100.0;
        }
        return all > 0.0 ? before / all : 0.0;
    }
    if (g->total == 0) {
        return 0.0; /* by weight only */
    }
    /* the count fills START_COUNT_SPAN of the segment, its tail the rest */
    return START_COUNT_SPAN * (double)g->done / count_total(g);
}

/* in the plan the fraction is counted over since the last re-base */
static int seg_counted(const StartSegState *g)
{
    return g->planned && !g->skipped && g->f0 >= 0.0;
}

static double raw_fraction(const StartScreen *s, int *allEnded)
{
    double sumW = 0.0, sum = 0.0;
    int i, open = 0;

    for (i = 0; i < START_SEG_COUNT; i++) {
        const StartSegState *g = &s->seg[i];

        if (g->planned && !g->skipped && !g->ended) {
            open = 1;
        }
        if (!seg_counted(g)) {
            continue;
        }
        {
            const double f = seg_frac(g, i, s->clockNs);
            double part;

            if (g->ended || g->f0 >= 1.0) {
                part = 1.0;
            } else {
                part = (f - g->f0) / (1.0 - g->f0);
                part = part < 0.0 ? 0.0 : part > 1.0 ? 1.0 : part;
            }
            sumW += g->weight;
            sum += g->weight * part;
        }
    }
    if (allEnded != NULL) {
        *allEnded = !open;
    }
    if (sumW <= 0.0) {
        return open ? s->base : 1.0;
    }
    return s->base + (1.0 - s->base) * sum / sumW;
}

double start_screen_fraction(StartScreen *s)
{
    int allEnded = 0;
    double raw = raw_fraction(s, &allEnded);

    if (!allEnded && raw > START_OPEN_MAX) {
        raw = START_OPEN_MAX;
    }
    if (s->finished) {
        raw = 1.0;
    }
    if (raw > s->shown) {
        s->shown = raw;
    }
    return s->shown;
}

static void rebase(StartScreen *s); /* below */

void start_screen_tick(StartScreen *s, uint64_t nowNs)
{
    int i, grown = 0;

    if (nowNs <= s->clockNs) {
        return;
    }
    (void)start_screen_fraction(s); /* what the old clock showed is kept */
    s->clockNs = nowNs;
    for (i = 0; i < START_SEG_COUNT; i++) {
        StartSegState *g = &s->seg[i];
        double ms;

        if (!g->planned || g->skipped || !g->begun || g->ended || nowNs <= g->beginNs ||
            (i == START_SEG_DATA && g->phase >= 0)) {
            continue;
        }
        ms = (double)(nowNs - g->beginNs) / 1e6;
        if (ms > g->weight) {
            if (!grown) {
                (void)start_screen_fraction(s); /* at the new clock, before the growth */
            }
            g->weight = ms * START_WEIGHT_GROW;
            grown = 1;
        }
    }
    if (grown) {
        rebase(s);
    }
}

void start_screen_set_cold(StartScreen *s, int seg, int cold)
{
    StartSegState *g;

    if (seg < 0 || seg >= START_SEG_COUNT || s->finished || k_seg_cold_ms[seg] < 0.0) {
        return; /* no cold case: its weight stands */
    }
    g = &s->seg[seg];
    if (g->ended || g->cold == (cold != 0)) {
        return;
    }
    (void)start_screen_fraction(s);
    g->cold = cold != 0;
    g->weight = g->weightGiven = g->cold && g->coldMs > 0.0 ? g->coldMs : g->warmMs;
    rebase(s);
}

/* what is shown becomes the base the open segments share the rest from:
   used whenever the plan or a weight changes (the caller has taken the
   fraction before the change), so the bar never moves back */
static void rebase(StartScreen *s)
{
    int i;

    s->base = s->shown;
    for (i = 0; i < START_SEG_COUNT; i++) {
        StartSegState *g = &s->seg[i];

        /* an ended one is in the base now: -1 takes it out of the sum */
        g->f0 = g->planned && !g->skipped && !g->ended ? seg_frac(g, i, s->clockNs) : -1.0;
    }
}

void start_screen_reset(StartScreen *s, int mode, unsigned planMask, const StartRecord *rec,
                        const char *backend)
{
    const int useRec =
        rec != NULL && rec->valid && backend != NULL && strcmp(rec->backend, backend) == 0;
    int i;

    memset(s, 0, sizeof(*s));
    s->gen = next_opening();
    s->mode = mode;
    s->open = 1;
    s->fromRecord = useRec;
    for (i = 0; i < START_SEG_COUNT; i++) {
        StartSegState *g = &s->seg[i];
        double w = k_seg_default_ms[i], wc = k_seg_cold_ms[i];

        if (useRec && rec->ms[i] >= 0.0) {
            w = rec->ms[i] < START_WEIGHT_MIN_MS ? START_WEIGHT_MIN_MS : rec->ms[i];
        }
        if (useRec && wc >= 0.0 && rec->coldMs[i] >= 0.0) {
            wc = rec->coldMs[i] < START_WEIGHT_MIN_MS ? START_WEIGHT_MIN_MS : rec->coldMs[i];
        }
        g->weight = g->weightGiven = g->warmMs = w;
        g->coldMs = wc;
        g->planned = (planMask >> i) & 1u;
        g->f0 = 0.0;
        g->phase = -1;
    }
}

static void end_seg(StartScreen *s, int seg, uint64_t nowNs)
{
    StartSegState *g = &s->seg[seg];

    if (!g->begun || g->ended) {
        return;
    }
    (void)start_screen_fraction(s); /* what it reached is kept */
    g->ended = 1;
    g->endNs = nowNs;
}

static void begin_seg(StartScreen *s, int seg, uint32_t total, uint64_t nowNs)
{
    StartSegState *g;
    int i;

    if (seg < 0 || seg >= START_SEG_COUNT || s->finished) {
        return;
    }
    g = &s->seg[seg];
    if (g->begun && !g->ended) {
        if (total != 0) {
            g->total = total;
            g->plan = g->done > total ? g->done + 1u : total;
        }
        return;
    }
    for (i = 0; i < seg; i++) {
        end_seg(s, i, nowNs);
    }
    if (!g->planned || g->skipped || g->ended) {
        /* joins the plan (begun again after its end: counted afresh) */
        (void)start_screen_fraction(s);
        g->planned = 1;
        g->skipped = 0;
        g->ended = 0;
        g->begun = 1;
        g->done = 0;
        g->total = g->plan = total;
        g->beginNs = nowNs;
        g->countNs = 0;
        rebase(s);
        return;
    }
    g->begun = 1;
    g->done = 0;
    g->total = g->plan = total;
    g->beginNs = nowNs;
    g->countNs = 0;
}

void start_screen_begin(StartScreen *s, int seg, uint32_t total, uint64_t nowNs)
{
    begin_seg(s, seg, total, nowNs);
    game_next_check(s);
    progress_event(s);
}

void start_screen_progress(StartScreen *s, int seg, uint32_t done, uint32_t total, uint64_t nowNs)
{
    StartSegState *g;

    if (seg < 0 || seg >= START_SEG_COUNT || s->finished) {
        return;
    }
    g = &s->seg[seg];
    if (!g->begun || g->ended) {
        start_screen_begin(s, seg, total, nowNs);
    }
    {
        const uint32_t t = total != 0 ? total : g->total;
        const uint32_t plan = t != 0 && done > t ? done + 1u : t;

        /* a changed plan (a set resumed, a count past its total: the plan
           one more than the count) re-bases at the count before this step:
           what is shown stays, the rest is shared out from there, so the bar
           never waits for the count to catch up */
        if (plan != (uint32_t)count_total(g)) {
            const int counted = g->total != 0;

            (void)start_screen_fraction(s);
            g->total = t;
            g->plan = plan;
            if (counted) {
                rebase(s);
            }
        }
        if (done != g->done) {
            g->countNs = nowNs; /* the next step's creep starts here */
        }
        g->done = done;
    }
    game_next_check(s);
    progress_event(s);
}

void start_screen_data_phase(StartScreen *s, int phase, int pct, uint64_t nowNs)
{
    StartSegState *g = &s->seg[START_SEG_DATA];

    if (phase < 0 || phase >= START_DATA_PHASES || s->finished) {
        return;
    }
    if (!g->begun || g->ended) {
        start_screen_begin(s, START_SEG_DATA, 0, nowNs);
    }
    if (!g->firstRun) {
        (void)start_screen_fraction(s);
        g->firstRun = 1;
        g->weight = g->weightGiven = START_WEIGHT_FIRST_RUN_DATA_MS;
        g->phase = phase;
        g->phasePct = pct;
        rebase(s);
        progress_event(s);
        return;
    }
    g->phase = phase;
    g->phasePct = pct;
    progress_event(s);
}

void start_screen_end(StartScreen *s, int seg, uint64_t nowNs)
{
    if (seg >= 0 && seg < START_SEG_COUNT) {
        end_seg(s, seg, nowNs);
    }
    game_next_check(s);
    progress_event(s);
}

void start_screen_skip(StartScreen *s, int seg)
{
    StartSegState *g;

    if (seg < 0 || seg >= START_SEG_COUNT) {
        return;
    }
    g = &s->seg[seg];
    if (!g->planned || g->begun || g->skipped) {
        return;
    }
    (void)start_screen_fraction(s);
    g->skipped = 1;
    rebase(s);
    game_next_check(s);
}

void start_screen_finish(StartScreen *s, uint64_t nowNs)
{
    int i;

    for (i = 0; i < START_SEG_COUNT; i++) {
        end_seg(s, i, nowNs);
    }
    s->finished = 1;
    (void)start_screen_fraction(s);
}

void start_screen_record(const StartScreen *s, const StartRecord *prev, const char *backend,
                         StartRecord *rec)
{
    const int samePrev =
        prev != NULL && prev->valid && backend != NULL && strcmp(prev->backend, backend) == 0;
    int i;

    memset(rec, 0, sizeof(*rec));
    snprintf(rec->backend, sizeof(rec->backend), "%s", backend != NULL ? backend : "none");
    for (i = 0; i < START_SEG_COUNT; i++) {
        const StartSegState *g = &s->seg[i];

        rec->ms[i] = samePrev ? prev->ms[i] : -1.0;
        rec->coldMs[i] = samePrev ? prev->coldMs[i] : -1.0;
        if (g->begun && g->ended && g->endNs >= g->beginNs &&
            !(i == START_SEG_DATA && g->firstRun)) {
            /* a cold cache's time kept apart: a quick cached start says
               nothing of a compile, nor a compile of a cached start */
            if (g->cold && k_seg_cold_ms[i] >= 0.0) {
                rec->coldMs[i] = (double)(g->endNs - g->beginNs) / 1e6;
            } else {
                rec->ms[i] = (double)(g->endNs - g->beginNs) / 1e6;
            }
        }
    }
    rec->valid = 1;
}

void start_screen_times_text(const StartScreen *s, char *out, size_t size)
{
    size_t n = 0;
    int i;

    if (size == 0) {
        return;
    }
    out[0] = '\0';
    for (i = 0; i < START_SEG_COUNT && n < size; i++) {
        const StartSegState *g = &s->seg[i];
        const char *sep = i ? ", " : "";

        if (g->skipped) {
            n += (size_t)snprintf(out + n, size - n, "%s%s skipped", sep, k_seg_names[i]);
        } else if (g->begun && g->ended) {
            n += (size_t)snprintf(out + n, size - n, "%s%s %.2f s (weight %.2f s%s%s)", sep,
                                  k_seg_names[i], (double)(g->endNs - g->beginNs) / 1e9,
                                  g->weightGiven / 1000.0, g->cold ? ", cache empty" : "",
                                  i == START_SEG_DATA && g->firstRun ? ", first start" : "");
        } else {
            n += (size_t)snprintf(out + n, size - n, "%s%s not run", sep, k_seg_names[i]);
        }
    }
}

/* --- the process's screens --------------------------------------------------- */

/* file statics at the end of the file's data (the start, a change, which
   is in force, the listener) */
static StartScreen s_main, s_change;
static int s_changeOpen;
static StartListenerFn s_listener;
static void *s_listenerUser;

StartScreen *start_screen_main(void)
{
    return &s_main;
}

StartScreen *start_screen_change(void)
{
    return &s_change;
}

StartScreen *start_screen_active(void)
{
    return s_changeOpen ? &s_change : &s_main;
}

void start_screen_set_change_open(int open)
{
    s_changeOpen = open != 0;
}

void start_screen_set_listener(StartListenerFn fn, void *user)
{
    s_listener = fn;
    s_listenerUser = user;
}

void start_screen_note_drawn(StartScreen *s)
{
    if (s->drawn++ == 0 && s_listener != NULL) {
        s_listener(START_EVENT_SHOWN, s->mode, s_listenerUser);
    }
}

void start_screen_note_hidden(StartScreen *s)
{
    if (s->drawn > 0) {
        s->drawn = 0;
        if (s_listener != NULL) {
            s_listener(START_EVENT_HIDDEN, s->mode, s_listenerUser);
        }
    }
    s->open = 0;
}

/* --- the picture ------------------------------------------------------------ */

static StartPicture *s_picPending; /* offered, not yet taken (any thread) */
static StartPicture *s_picCurrent; /* the drawers' (their thread) */
static uint32_t s_picGeneration;

static void picture_free(StartPicture *p)
{
    if (p != NULL) {
        free(p->rgba);
        free(p);
    }
}

void start_screen_offer_picture(StartPicture *p)
{
    StartPicture *old = __atomic_exchange_n(&s_picPending, p, __ATOMIC_ACQ_REL);

    picture_free(old);
}

const StartPicture *start_screen_picture(uint32_t *generation)
{
    StartPicture *p = __atomic_exchange_n(&s_picPending, (StartPicture *)NULL, __ATOMIC_ACQ_REL);

    if (p != NULL) {
        if (p->rgba == NULL || p->w == 0 || p->h == 0) {
            picture_free(p);
            p = NULL;
        }
        picture_free(s_picCurrent);
        s_picCurrent = p;
        s_picGeneration++;
    }
    if (generation != NULL) {
        *generation = s_picGeneration;
    }
    return s_picCurrent;
}

void start_screen_drop_picture(void)
{
    picture_free(__atomic_exchange_n(&s_picPending, (StartPicture *)NULL, __ATOMIC_ACQ_REL));
    picture_free(s_picCurrent);
    s_picCurrent = NULL;
    s_picGeneration++;
}

/* --- the layout --------------------------------------------------------------- */

static int iround(double v)
{
    return (int)floor(v + 0.5);
}

static int imax(int a, int b)
{
    return a > b ? a : b;
}

static int imin(int a, int b)
{
    return a < b ? a : b;
}

void start_screen_layout(int w, int h, const StartInsets *insets, StartLayout *L)
{
    StartInsets in = {0, 0, 0, 0};
    int w43, h43, small, side, margin, grow, bw, bh, bottom;

    memset(L, 0, sizeof(*L));
    w = imax(w, 1);
    h = imax(h, 1);
    if (insets != NULL) {
        in = *insets;
    }
    in.left = imax(in.left, 0);
    in.top = imax(in.top, 0);
    in.right = imax(in.right, 0);
    in.bottom = imax(in.bottom, 0);
    L->surfaceW = w;
    L->surfaceH = h;
    L->safe.x = imin(in.left, w - 1);
    L->safe.y = imin(in.top, h - 1);
    L->safe.w = imax(w - L->safe.x - in.right, 1);
    L->safe.h = imax(h - L->safe.y - in.bottom, 1);

    /* the safe area's 4:3 part */
    w43 = imin(L->safe.w, iround(L->safe.h * 4.0 / 3.0));
    h43 = imin(L->safe.h, iround(w43 * 3.0 / 4.0));
    L->box43.w = imax(w43, 1);
    L->box43.h = imax(h43, 1);
    L->box43.x = L->safe.x + (L->safe.w - L->box43.w) / 2;
    L->box43.y = L->safe.y + (L->safe.h - L->box43.h) / 2;

    /* the centre box, centred in the safe area */
    L->centre.w = imax(iround(START_CENTRE_W_FRAC * L->box43.w), 1);
    L->centre.h = imax(iround(START_CENTRE_H_FRAC * L->box43.h), 1);
    L->centre.x = L->safe.x + (L->safe.w - L->centre.w) / 2;
    L->centre.y = L->safe.y + (L->safe.h - L->centre.h) / 2;

    /* the bar: of the surface (the thin side of a portrait one), inside the
       safe area */
    small = imin(w, h);
    bw = iround(START_BAR_WIDTH_FRAC * w);
    bw = imin(bw, L->safe.w - 2 * START_BAR_SIDE_MIN_PX);
    bw = imax(bw, 1);
    bh = imax(iround(START_BAR_HEIGHT_FRAC * small), START_BAR_MIN_PX);
    bottom = L->safe.y + L->safe.h - iround(START_BAR_LIFT_FRAC * small);
    bottom = imax(bottom, L->safe.y + bh);
    L->bar.w = bw;
    L->bar.h = bh;
    L->bar.x = L->safe.x + (L->safe.w - bw) / 2;
    L->bar.y = bottom - bh;

    /* the symbol at the top right of the safe area */
    small = imin(L->safe.w, L->safe.h);
    side = imax(iround(START_SYMBOL_FRAC * small), START_SYMBOL_MIN_PX);
    margin = iround(START_SYMBOL_MARGIN_FRAC * small);
    L->symbol.w = L->symbol.h = side;
    L->symbol.x = L->safe.x + L->safe.w - margin - side;
    L->symbol.y = L->safe.y + margin;
    grow = iround(START_SYMBOL_HIT_GROW * side);
    {
        const int x0 = imax(L->symbol.x - grow, 0), y0 = imax(L->symbol.y - grow, 0);
        const int x1 = imin(L->symbol.x + side + grow, w), y1 = imin(L->symbol.y + side + grow, h);

        L->symbolHit.x = x0;
        L->symbolHit.y = y0;
        L->symbolHit.w = imax(x1 - x0, 0);
        L->symbolHit.h = imax(y1 - y0, 0);
    }
    /* the level bar: its right end where the symbol's hit rectangle
       begins, its middle on the symbol's; its own hit rectangle goes on to
       the left from there */
    L->volume.w = imax(iround(START_VOLUME_W_FRAC * side), 2 * START_VOLUME_MIN_H_PX);
    L->volume.h = imax(iround(START_VOLUME_H_FRAC * side), START_VOLUME_MIN_H_PX);
    L->volume.x = L->symbol.x - grow - L->volume.w;
    L->volume.y = L->symbol.y + (side - L->volume.h) / 2;
    {
        const int x0 = imax(L->volume.x - grow, 0);
        const int x1 = imax(L->symbol.x - grow, x0);

        L->volumeHit.x = x0;
        L->volumeHit.y = L->symbolHit.y;
        L->volumeHit.w = x1 - x0;
        L->volumeHit.h = L->symbolHit.h;
    }

    /* the lines under the centre, down to the bar */
    L->linePx = imax(iround(START_LINE_FRAC * L->box43.h), START_LINE_MIN_PX);
    L->textPx = imax(iround(START_TEXT_OF_LINE * L->linePx), 1);
    L->text.x = L->box43.x;
    L->text.w = L->box43.w;
    L->text.y = L->centre.y + L->centre.h + iround(START_TEXT_GAP_FRAC * L->box43.h);
    L->text.h = imax(L->bar.y - L->linePx / 2 - L->text.y, 0);

    /* a change's title line, centred where the letters would be */
    L->titlePx = imax(iround(START_TITLE_FRAC * L->box43.h), 1);
    L->title.x = L->box43.x;
    L->title.w = L->box43.w;
    L->title.h = imax(iround(L->titlePx * 1.4), 1);
    L->title.y = L->centre.y + (L->centre.h - L->title.h) / 2;
}

StartRectI start_screen_line_box(const StartLayout *L, int i)
{
    StartRectI r = {L->text.x, L->text.y + i * L->linePx, L->text.w, L->linePx};

    if (i < 0 || i >= START_SCREEN_LINES_MAX || (i + 1) * L->linePx > L->text.h) {
        r.h = 0; /* past the block: not drawn */
    }
    return r;
}

/* --- the rectangles ------------------------------------------------------------ */

const uint8_t start_screen_rgb[START_COL_COUNT][3] = {
    {24, 24, 24},    /* the track */
    {200, 180, 120}, /* the fill */
    {255, 248, 224}, /* the word */
    {204, 200, 188}, /* the lines */
    {255, 255, 255}, /* the symbol */
};

int start_screen_rects(const StartLayout *L, double fraction, StartRect *out, int max)
{
    int n = 0, fw;

    if (max < 1) {
        return 0;
    }
    fraction = fraction < 0.0 ? 0.0 : fraction > 1.0 ? 1.0 : fraction;
    out[n].r = L->bar;
    out[n].colour = START_COL_TRACK;
    n++;
    fw = iround(L->bar.w * fraction);
    if (fw > 0 && n < max) {
        out[n].r = L->bar;
        out[n].r.w = fw;
        out[n].colour = START_COL_FILL;
        n++;
    }
    return n;
}

/* the block letters: 5 columns (bit 4 the left one), 7 rows above the
   baseline and 2 below; only what the shaderless screen's lines take */
typedef struct StartGlyph {
    char c;
    uint8_t rows[9];
} StartGlyph;

static const StartGlyph k_glyphs[] = {
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E, 0x00, 0x00}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E, 0x00, 0x00}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10, 0x00, 0x00}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F, 0x00, 0x00}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E, 0x00, 0x00}},
    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F, 0x00, 0x00}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F, 0x00, 0x00}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E, 0x00, 0x00}},
    {'a', {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F, 0x00, 0x00}},
    {'c', {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E, 0x00, 0x00}},
    {'d', {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F, 0x00, 0x00}},
    {'e', {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E, 0x00, 0x00}},
    {'f', {0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08, 0x00, 0x00}},
    {'g', {0x00, 0x00, 0x0F, 0x11, 0x11, 0x0F, 0x01, 0x11, 0x0E}},
    {'h', {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11, 0x00, 0x00}},
    {'i', {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E, 0x00, 0x00}},
    {'k', {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12, 0x00, 0x00}},
    {'l', {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E, 0x00, 0x00}},
    {'m', {0x00, 0x00, 0x1A, 0x15, 0x15, 0x11, 0x11, 0x00, 0x00}},
    {'n', {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11, 0x00, 0x00}},
    {'o', {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E, 0x00, 0x00}},
    {'p', {0x00, 0x00, 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'r', {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10, 0x00, 0x00}},
    {'s', {0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E, 0x00, 0x00}},
    {'t', {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06, 0x00, 0x00}},
    {'u', {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D, 0x00, 0x00}},
    {'v', {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04, 0x00, 0x00}},
    {'w', {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A, 0x00, 0x00}},
    {'y', {0x00, 0x00, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x11, 0x0E}},
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E, 0x00, 0x00}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E, 0x00, 0x00}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F, 0x00, 0x00}},
    {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E, 0x00, 0x00}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02, 0x00, 0x00}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E, 0x00, 0x00}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E, 0x00, 0x00}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08, 0x00, 0x00}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E, 0x00, 0x00}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C, 0x00, 0x00}},
    {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x00}},
};

static const StartGlyph *glyph_of(char c)
{
    size_t i;

    for (i = 0; i < sizeof(k_glyphs) / sizeof(k_glyphs[0]); i++) {
        if (k_glyphs[i].c == c) {
            return &k_glyphs[i];
        }
    }
    return NULL; /* a space, or a letter the lines never take */
}

int start_screen_block_rects(const char *text, int cx, int y, int px, int colour, StartRect *out,
                             int max)
{
    const int n = (int)strlen(text);
    int x, i, count = 0;

    px = imax(px, 1);
    x = cx - (n * 6 * px - px) / 2;
    for (i = 0; i < n; i++, x += 6 * px) {
        const StartGlyph *g = glyph_of(text[i]);
        int r;

        if (g == NULL) {
            continue;
        }
        for (r = 0; r < 9; r++) {
            const unsigned bits = g->rows[r];
            int col = 0;

            /* each row's runs of lit cells as one rectangle */
            while (col < 5) {
                int end;

                if (!(bits & (0x10u >> col))) {
                    col++;
                    continue;
                }
                end = col;
                while (end < 5 && (bits & (0x10u >> end))) {
                    end++;
                }
                if (count < max) {
                    out[count].r.x = x + col * px;
                    out[count].r.y = y - (7 - r) * px;
                    out[count].r.w = (end - col) * px;
                    out[count].r.h = px;
                    out[count].colour = colour;
                }
                count++;
                col = end;
            }
        }
    }
    return count < max ? count : max;
}

int start_screen_word_rects(const StartLayout *L, StartRect *out, int max)
{
    /* three letters: 17 cells wide, 7 high */
    const int byH = iround(L->centre.h * START_WORD_CAP_FRAC / 7.0);
    const int px = imax(imin(byH, L->centre.w / 17), 1);
    const int base = L->centre.y + (L->centre.h + 7 * px) / 2;

    return start_screen_block_rects("ICO", L->centre.x + L->centre.w / 2, base, px, START_COL_WORD,
                                    out, max);
}

int start_screen_block_px(int linePx)
{
    return imax(iround(linePx / 12.0), 1);
}

StartRectI start_screen_picture_rect(const StartLayout *L, uint32_t w, uint32_t h)
{
    StartRectI r = {L->centre.x, L->centre.y, 0, 0};
    double k;

    if (w == 0 || h == 0) {
        return r;
    }
    k = (double)L->centre.w / (double)w;
    if ((double)L->centre.h / (double)h < k) {
        k = (double)L->centre.h / (double)h;
    }
    r.w = imax(iround(w * k), 1);
    r.h = imax(iround(h * k), 1);
    r.x = L->centre.x + (L->centre.w - r.w) / 2;
    r.y = L->centre.y + (L->centre.h - r.h) / 2;
    return r;
}

/* --- the symbol ------------------------------------------------------------------- */

/* file statics at the end of the file's data */
static StartSymbolFn s_symbolFn;
static void *s_symbolUser;
static StartLayout s_noted;
static int s_notedValid;

void start_screen_set_symbol_source(StartSymbolFn fn, void *user)
{
    s_symbolFn = fn;
    s_symbolUser = user;
}

void start_screen_symbol(StartSymbol *out)
{
    memset(out, 0, sizeof(*out));
    if (s_symbolFn != NULL) {
        s_symbolFn(out, s_symbolUser);
    }
}

float start_screen_symbol_level(double msSinceToggle)
{
    double k;

    if (msSinceToggle < 0.0 || msSinceToggle >= START_SYMBOL_BRIGHT_MS) {
        return (float)START_SYMBOL_DIM;
    }
    k = 1.0 - msSinceToggle / START_SYMBOL_BRIGHT_MS;
    return (float)(START_SYMBOL_DIM + (1.0 - START_SYMBOL_DIM) * k);
}

void start_screen_note_layout(const StartLayout *L)
{
    s_noted = *L;
    s_notedValid = 1;
}

int start_screen_noted_layout(StartLayout *out)
{
    if (s_notedValid) {
        *out = s_noted;
    }
    return s_notedValid;
}

int start_screen_symbol_hit(const StartLayout *L, double x, double y)
{
    const StartRectI *r = &L->symbolHit;

    return r->w > 0 && r->h > 0 && x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h;
}

/* one rectangle in box cells of side/16 (the speaker's grid: 16 x 16) */
static int sym_rect(const StartRectI *box, int x0, int y0, int x1, int y1, StartRect *out, int n,
                    int max)
{
    if (n < max) {
        const int s = box->w < box->h ? box->w : box->h;
        const int ax = box->x + iround(x0 * s / 16.0), ay = box->y + iround(y0 * s / 16.0);
        const int bx = box->x + iround(x1 * s / 16.0), by = box->y + iround(y1 * s / 16.0);

        out[n].r.x = ax;
        out[n].r.y = ay;
        out[n].r.w = imax(bx - ax, 1);
        out[n].r.h = imax(by - ay, 1);
        out[n].colour = START_COL_SYMBOL;
    }
    return n + 1;
}

int start_symbol_rects(const StartRectI *box, int on, StartRect *out, int max)
{
    int n = 0, i;

    /* the body, and the cone widening to the right */
    n = sym_rect(box, 2, 6, 5, 10, out, n, max);
    n = sym_rect(box, 5, 5, 6, 11, out, n, max);
    n = sym_rect(box, 6, 4, 7, 12, out, n, max);
    n = sym_rect(box, 7, 3, 8, 13, out, n, max);
    if (on) {
        /* the near arc: a bar, set back above and below */
        n = sym_rect(box, 10, 6, 11, 10, out, n, max);
        n = sym_rect(box, 9, 5, 10, 6, out, n, max);
        n = sym_rect(box, 9, 10, 10, 11, out, n, max);
        /* the far arc */
        n = sym_rect(box, 13, 5, 14, 11, out, n, max);
        n = sym_rect(box, 12, 3, 13, 5, out, n, max);
        n = sym_rect(box, 12, 11, 13, 13, out, n, max);
    } else {
        /* the slash: overlapping squares stepping from the top left to the
           bottom right */
        for (i = 0; i < 7; i++) {
            n = sym_rect(box, 1 + 2 * i, 1 + 2 * i, 4 + 2 * i, 4 + 2 * i, out, n, max);
        }
    }
    return n < max ? n : max;
}

/* --- the level bar ------------------------------------------------------------ */
int start_volume_line_px(const StartRectI *box)
{
    /* the symbol's side from the bar's height (the layout's shares) */
    const int t = iround(START_VOLUME_LINE_FRAC * (double)box->h / START_VOLUME_H_FRAC);

    /* at least 1 pixel, and at least 1 row left inside for the fill */
    return imax(imin(t, (box->h - 1) / 2), 1);
}

static int vol_rect(int x, int y, int w, int h, StartRect *out, int n, int max)
{
    if (w <= 0 || h <= 0) {
        return n;
    }
    if (n < max) {
        out[n].r.x = x;
        out[n].r.y = y;
        out[n].r.w = w;
        out[n].r.h = h;
        out[n].colour = START_COL_SYMBOL;
    }
    return n + 1;
}

int start_volume_rects(const StartRectI *box, int level, StartRect *out, int max)
{
    const int t = start_volume_line_px(box);
    const int lv = level < 0 ? 0 : level > START_VOLUME_FULL ? START_VOLUME_FULL : level;
    const int innerW = box->w - 2 * t, innerH = box->h - 2 * t;
    int n = 0, fill;

    if (box->w <= 0 || box->h <= 0) {
        return 0;
    }
    n = vol_rect(box->x, box->y, box->w, t, out, n, max);
    n = vol_rect(box->x, box->y + box->h - t, box->w, t, out, n, max);
    n = vol_rect(box->x, box->y + t, t, innerH, out, n, max);
    n = vol_rect(box->x + box->w - t, box->y + t, t, innerH, out, n, max);
    /* the fill: the level's share of the inside, a level above 0 at least
       1 pixel */
    fill = innerW > 0 ? (int)((double)innerW * (double)lv / (double)START_VOLUME_FULL + 0.5) : 0;
    if (lv > 0 && fill < 1) {
        fill = 1;
    }
    n = vol_rect(box->x + t, box->y + t, imin(fill, innerW), innerH, out, n, max);
    return n < max ? n : max;
}

int start_screen_volume_tenth_at(const StartLayout *L, double x)
{
    const int t = start_volume_line_px(&L->volume);
    const double x0 = (double)(L->volume.x + t);
    const double w = (double)(L->volume.w - 2 * t);
    double at;

    if (!(w > 0.0)) {
        return x < x0 ? 0 : START_VOLUME_STEPS;
    }
    at = (x - x0) / w * (double)START_VOLUME_STEPS + 0.5;
    return at < 0.0 ? 0 : at >= (double)(START_VOLUME_STEPS + 1) ? START_VOLUME_STEPS : (int)at;
}

int start_screen_volume_hit(const StartLayout *L, double x, double y)
{
    const StartRectI *r = &L->volumeHit;

    return r->w > 0 && r->h > 0 && x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h;
}

/* --- the fade --------------------------------------------------------------- */
double start_screen_fade(StartFade *f, int havePic, uint32_t gen, uint64_t nowNs)
{
    double t;

    if (!havePic) {
        f->wordShown = 1;
        f->fading = 0;
        return 0.0;
    }
    if (!f->known || f->gen != gen) {
        f->known = 1;
        f->gen = gen;
        f->fading = f->wordShown && nowNs != 0;
        f->since = nowNs;
    }
    if (!f->fading || nowNs == 0) {
        f->fading = 0;
        f->wordShown = 0;
        return 1.0;
    }
    t = nowNs > f->since ? (double)(nowNs - f->since) / (double)START_PICTURE_FADE_NS : 0.0;
    if (t >= 1.0) {
        f->fading = 0;
        f->wordShown = 0;
        return 1.0;
    }
    return t * t * (3.0 - 2.0 * t);
}

/* --- the game's start next ---------------------------------------------------- */

/* START_EVENT_GAME_NEXT once, when every planned segment before the game's
   is over (ended, skipped or counted to its total) */
static void game_next_check(StartScreen *s)
{
    int i;

    if (s->gameNext || !s->open || s->finished) {
        return;
    }
    for (i = 0; i < START_SEG_GAME; i++) {
        const StartSegState *g = &s->seg[i];

        if (g->planned && !g->skipped && !g->ended && !(g->total != 0 && g->done >= g->total)) {
            return;
        }
    }
    s->gameNext = 1;
    if (s_listener != NULL) {
        s_listener(START_EVENT_GAME_NEXT, s->mode, s_listenerUser);
    }
}

/* START_EVENT_PROGRESS: the main thread between two pieces of the start */
static void progress_event(StartScreen *s)
{
    if (s->open && !s->finished && s_listener != NULL) {
        s_listener(START_EVENT_PROGRESS, s->mode, s_listenerUser);
    }
}

/* --- the draws' pace ---------------------------------------------------------- */

void start_pace_reset(StartPace *p, uint64_t nowNs)
{
    memset(p, 0, sizeof(*p));
    p->openNs = nowNs;
}

void start_pace_step(StartPace *p, const char *step)
{
    snprintf(p->step, sizeof(p->step), "%s", step != NULL ? step : "");
}

int start_pace_due(const StartPace *p, uint64_t nowNs, int asked)
{
    if (p->draws == 0) {
        return nowNs >= p->openNs && (double)(nowNs - p->openNs) / 1e6 >= START_DRAW_AFTER_MS;
    }
    return asked ||
           (nowNs >= p->lastNs && (double)(nowNs - p->lastNs) / 1e6 >= START_DRAW_EVERY_MS);
}

void start_pace_drawn(StartPace *p, uint64_t nowNs)
{
    if (p->draws > 0 && nowNs > p->lastNs && nowNs - p->lastNs > p->longestNs) {
        p->longestNs = nowNs - p->lastNs;
        snprintf(p->longestIn, sizeof(p->longestIn), "%s", p->step);
    }
    p->draws++;
    p->lastNs = nowNs;
}

/* the redraw asked from any thread (the music's toggle) */
static int s_redrawAsked;
/* its count, for a reader that compares (the music host's tests) */
static unsigned s_redrawGen;

void start_screen_request_redraw(void)
{
    __atomic_add_fetch(&s_redrawGen, 1u, __ATOMIC_ACQ_REL);
    __atomic_store_n(&s_redrawAsked, 1, __ATOMIC_RELEASE);
}

unsigned start_screen_redraw_generation(void)
{
    return __atomic_load_n(&s_redrawGen, __ATOMIC_ACQUIRE);
}

int start_screen_redraw_asked(void)
{
    return __atomic_load_n(&s_redrawAsked, __ATOMIC_ACQUIRE);
}

int start_screen_take_redraw(void)
{
    return __atomic_exchange_n(&s_redrawAsked, 0, __ATOMIC_ACQ_REL);
}

/* each opening of a screen its own number (start_screen_reset) */
static uint32_t s_openings;

double start_bar_floor(StartBarFloor *b, const StartScreen *s, double f)
{
    const int m = s->mode == START_MODE_CHANGE ? 1 : 0;

    if (b->screen[m] != (const void *)s || b->gen[m] != s->gen) {
        b->screen[m] = s;
        b->gen[m] = s->gen;
        b->f[m] = f;
        return f;
    }
    if (f > b->f[m]) {
        b->f[m] = f;
    }
    return b->f[m];
}

/* the drawers' floor (start_screen_drawn_fraction) */
static StartBarFloor s_drawnFloor;

double start_screen_drawn_fraction(StartScreen *s)
{
    return start_bar_floor(&s_drawnFloor, s, start_screen_fraction(s));
}

static uint32_t next_opening(void)
{
    return __atomic_add_fetch(&s_openings, 1u, __ATOMIC_RELAXED);
}

/* the draw hook (start_screen_set_draw_hook) */
static StartDrawHookFn s_drawHook;

void start_screen_note_drawn_at(StartScreen *s, uint64_t nowNs)
{
    if (s->firstDrawNs == 0) {
        s->firstDrawNs = nowNs;
    }
    start_screen_note_drawn(s);
    if (s_drawHook != NULL) {
        s_drawHook(s, nowNs);
    }
}

void start_screen_set_draw_hook(StartDrawHookFn fn)
{
    s_drawHook = fn;
}
