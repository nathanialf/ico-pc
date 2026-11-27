/*
 * port/platform/diag179_plan.c
 *
 * Issue 179's test build, its pure parts (diag179_plan.h).
 */
#include "diag179_plan.h"

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ the steps */

/* In order: a group's journey, its start, its safe bench steps, its risky
   ones, its live configurations.  The words are the player's and the
   result's (plain, no internal names). */
static const IcoD179Step k_steps[] = {
    /* G1: the safe base B0 (v0.11.16's second start, every attempt off) */
    {"journey", ICO_D179_G1, ICO_D179_K_JOURNEY, 0, 0, 0,
     "playing the opening by itself and keeping pictures of it"},
    {"base_self", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_NONE, 1, 0,
     "the safe settings drawn again and again: do they give the same picture each time"},
    {"passes", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_PASSES, 1, 0,
     "timing every part of every picture"},
    {"occlusion", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_OCCLUSION, 1, 0,
     "skipping what is hidden behind walls"},
    {"date_one", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_DATE_ONE, 1, 0,
     "shadows: one shared stencil set-up"},
    {"date_setup", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_DATE_SETUP, 0, 0,
     "shadows: the cost of the stencil set-ups"},
    {"volume_fs", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_VOLUME_FS, 1, 0,
     "shadows: the shadow shapes drawn the short way"},
    {"own_pass", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_OWN_PASS, 1, 0,
     "shadows: the shadow shapes in a pass of their own"},
    {"shadow_box", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_SHADOW_BOX, 1, 0,
     "shadows: every shadow drawn whole, none skipped"},
    {"paste_spec", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_PASTE_SPEC, 1, 0,
     "glow: drawn the short way"},
    {"lamps_1x", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_LAMPS_1X, 0, 0,
     "glow: the lamps' light at one sample (changes the picture)"},
    {"lamps_full", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_LAMPS_FULL, 0, 0,
     "glow: the lamps' light at full size (changes the picture)"},
    {"clear_due", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CLEAR_DUE, 1, 0,
     "a work picture cleared later"},
    {"crack_off", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_CRACK_OFF, 0, 0,
     "the fog's gap filling off (changes the picture)"},
    {"scene_present", ICO_D179_G1, ICO_D179_K_BENCH, ICO_D179_SW_SCENE_PRESENT, 0, 0,
     "the picture shown without its last reduction (changes the picture)"},
};

#define N_STEPS ((int)(sizeof(k_steps) / sizeof(k_steps[0])))
_Static_assert(sizeof(k_steps) / sizeof(k_steps[0]) <= ICO_D179_STEPS_MAX, "the steps' table");

const IcoD179Step *ico_d179_steps(int *n)
{
    if (n) {
        *n = N_STEPS;
    }
    return k_steps;
}

int ico_d179_step_index(const char *id)
{
    for (int i = 0; id && i < N_STEPS; i++) {
        if (strcmp(k_steps[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

const char *ico_d179_state_word(int state)
{
    switch (state) {
    case ICO_D179_TODO:
        return "to do";
    case ICO_D179_RUNNING:
        return "running";
    case ICO_D179_DONE:
        return "done";
    case ICO_D179_LOST:
        return "lost the device";
    case ICO_D179_NA:
        return "not applicable";
    case ICO_D179_SKIPPED:
        return "skipped";
    case ICO_D179_PAUSED:
        return "paused";
    default:
        return "unknown";
    }
}

const char *ico_d179_group_words(int group)
{
    switch (group) {
    case ICO_D179_G1:
        return "the safe settings (every attempt off, as the second start of v0.11.16)";
    case ICO_D179_G2:
        return "the vertex pre-pass on (as v0.11.7 to v0.11.15)";
    case ICO_D179_G2B:
        return "two start-time forms (every corner read, the whole one-pass blend)";
    case ICO_D179_G3:
        return "the index compaction (the device losses of v0.11.6 and v0.11.16)";
    default:
        return "none";
    }
}

/* ------------------------------------------------------- the progress */

static void put(char *out, size_t cap, size_t *at, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

static void put(char *out, size_t cap, size_t *at, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const size_t room = *at < cap ? cap - *at : 0;
    const int n = vsnprintf(room ? out + *at : NULL, room, fmt, ap);
    va_end(ap);
    if (n > 0) {
        *at += (size_t)n;
    }
}

/* a note or a what: one line, no end of line, no bar (the file's own) */
static void clean(char *dst, size_t cap, const char *src)
{
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < cap; i++) {
        const char c = src[i];
        dst[j++] = (c == '\n' || c == '\r' || c == '|') ? ' ' : c;
    }
    if (cap) {
        dst[j] = '\0';
    }
}

void ico_d179_new(IcoD179Progress *p, const char *build)
{
    memset(p, 0, sizeof(*p));
    p->started = 1;
    clean(p->build, sizeof(p->build), build ? build : "");
    p->nSteps = N_STEPS;
    p->inflight = -1;
}

size_t ico_d179_write(const IcoD179Progress *p, char *out, size_t cap)
{
    size_t at = 0;
    if (cap) {
        out[0] = '\0';
    }
    put(out, cap, &at, "diag179 1 %s\n", p->build);
    put(out, cap, &at, "starts %d\nasked %d\nfinished %d\nskipped %d\nused %.0f\n", p->starts,
        p->asked, p->finished, p->skipped, p->usedMs);
    put(out, cap, &at, "inflight %s %d|%s\n",
        p->inflight >= 0 && p->inflight < N_STEPS ? k_steps[p->inflight].id : "-", p->background,
        p->inflightWhat);
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        put(out, cap, &at, "step %s %d %d %.0f|%s\n", k_steps[i].id, p->state[i], p->tries[i],
            (double)p->ms[i], p->note[i]);
    }
    for (int i = 0; i < p->nFrames; i++) {
        const IcoD179Frame *f = &p->frame[i];
        put(out, cap, &at, "frame %d %d %u %llu %s", f->stage, f->kind, (unsigned)f->number,
            (unsigned long long)f->bytes, f->file[0] ? f->file : "-");
        for (int g = 0; g < ICO_D179_GROUPS; g++) {
            put(out, cap, &at, " %016llx %.3f", (unsigned long long)f->baseHash[g],
                (double)f->baseMs[g]);
        }
        put(out, cap, &at, "\n");
    }
    for (int i = 0; i < p->nRes; i++) {
        const IcoD179Res *r = &p->res[i];
        if (r->step >= N_STEPS) {
            continue;
        }
        put(out, cap, &at, "res %s %u %.3f %.3f %.3f %.3f %.3f %.3f %u %u %u %u %u\n",
            k_steps[r->step].id, (unsigned)r->frame, (double)r->baseMs, (double)r->varMs,
            (double)r->lo, (double)r->hi, (double)r->gpuBase, (double)r->gpuVar,
            (unsigned)r->outside, (unsigned)r->priced, (unsigned)r->compared,
            (unsigned)r->differing, (unsigned)r->pixels);
    }
    put(out, cap, &at, "end\n");
    return at;
}

/* the line from s to its end (copied into line, cut), the next line's start */
static const char *line_of(const char *s, char *line, size_t cap)
{
    size_t n = strcspn(s, "\n");
    const size_t keep = n < cap - 1 ? n : cap - 1;
    memcpy(line, s, keep);
    line[keep] = '\0';
    return s[n] == '\n' ? s + n + 1 : s + n;
}

int ico_d179_parse(IcoD179Progress *p, const char *text, const char *build)
{
    char line[1024];
    ico_d179_new(p, build);
    if (!text || strncmp(text, "diag179 1 ", 10) != 0) {
        return -1;
    }
    const char *s = line_of(text, line, sizeof(line));
    if (strcmp(line + 10, build ? build : "") != 0) {
        ico_d179_new(p, build);
        return -1; /* another build's run: a new one */
    }
    int sawEnd = 0;
    while (*s) {
        s = line_of(s, line, sizeof(line));
        char id[64];
        int a, b;
        double d;
        const char *bar = strchr(line, '|');
        if (sscanf(line, "starts %d", &a) == 1) {
            p->starts = a;
        } else if (sscanf(line, "asked %d", &a) == 1) {
            p->asked = a;
        } else if (sscanf(line, "finished %d", &a) == 1) {
            p->finished = a;
        } else if (sscanf(line, "skipped %d", &a) == 1) {
            p->skipped = a;
        } else if (sscanf(line, "used %lf", &d) == 1) {
            p->usedMs = d;
        } else if (bar && sscanf(line, "inflight %63s %d", id, &a) == 2) {
            p->inflight = strcmp(id, "-") == 0 ? -1 : ico_d179_step_index(id);
            p->background = a != 0;
            clean(p->inflightWhat, sizeof(p->inflightWhat), bar + 1);
        } else if (bar && sscanf(line, "step %63s %d %d %lf", id, &a, &b, &d) == 4) {
            const int i = ico_d179_step_index(id);
            if (i >= 0 && a >= 0 && a < ICO_D179_STATES) {
                p->state[i] = (uint8_t)a;
                p->tries[i] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
                p->ms[i] = (float)d;
                clean(p->note[i], sizeof(p->note[i]), bar + 1);
            }
        } else if (strncmp(line, "frame ", 6) == 0 && p->nFrames < ICO_D179_FRAMES) {
            IcoD179Frame *f = &p->frame[p->nFrames];
            unsigned num;
            unsigned long long bytes, h[ICO_D179_GROUPS];
            double ms[ICO_D179_GROUPS];
            char file[48];
            memset(f, 0, sizeof(*f));
            if (sscanf(line, "frame %d %d %u %llu %47s %llx %lf %llx %lf %llx %lf %llx %lf",
                       &f->stage, &f->kind, &num, &bytes, file, &h[0], &ms[0], &h[1], &ms[1], &h[2],
                       &ms[2], &h[3], &ms[3]) == 5 + 2 * ICO_D179_GROUPS) {
                f->number = num;
                f->bytes = bytes;
                snprintf(f->file, sizeof(f->file), "%s", strcmp(file, "-") == 0 ? "" : file);
                for (int g = 0; g < ICO_D179_GROUPS; g++) {
                    f->baseHash[g] = h[g];
                    f->baseMs[g] = (float)ms[g];
                }
                p->nFrames++;
            }
        } else if (strncmp(line, "res ", 4) == 0 && p->nRes < ICO_D179_RES_MAX) {
            IcoD179Res r;
            unsigned fr, out, pr, cmp, dif, px;
            double v[6];
            memset(&r, 0, sizeof(r));
            if (sscanf(line, "res %63s %u %lf %lf %lf %lf %lf %lf %u %u %u %u %u", id, &fr, &v[0],
                       &v[1], &v[2], &v[3], &v[4], &v[5], &out, &pr, &cmp, &dif, &px) == 13) {
                const int i = ico_d179_step_index(id);
                if (i >= 0) {
                    r.step = (uint8_t)i;
                    r.frame = (uint8_t)fr;
                    r.baseMs = (float)v[0];
                    r.varMs = (float)v[1];
                    r.lo = (float)v[2];
                    r.hi = (float)v[3];
                    r.gpuBase = (float)v[4];
                    r.gpuVar = (float)v[5];
                    r.outside = (uint8_t)(out != 0);
                    r.priced = (uint8_t)(pr != 0);
                    r.compared = (uint16_t)(cmp > 65535 ? 65535 : cmp);
                    r.differing = (uint16_t)(dif > 65535 ? 65535 : dif);
                    r.pixels = px;
                    p->res[p->nRes++] = r;
                }
            }
        } else if (strcmp(line, "end") == 0) {
            sawEnd = 1;
        }
    }
    /* a file cut short (the write itself interrupted) still holds what it
       held: the steps read are kept, the run goes on */
    (void)sawEnd;
    return 0;
}

int ico_d179_resume(IcoD179Progress *p)
{
    int lost = 0;
    p->starts++;
    if (p->starts > 1) {
        p->asked = p->starts - 1;
    }
    for (int i = 0; i < p->nSteps; i++) {
        if (p->state[i] != ICO_D179_RUNNING) {
            continue;
        }
        char note[ICO_D179_NOTE * 2];
        if (i == p->inflight && p->background && p->tries[i] < 2) {
            /* the app was ended in the background inside it: again */
            p->state[i] = ICO_D179_PAUSED;
            snprintf(note, sizeof(note),
                     "the app was ended in the background during it (%s): "
                     "run again",
                     p->inflightWhat[0] ? p->inflightWhat : "nothing named");
        } else {
            p->state[i] = ICO_D179_LOST;
            lost++;
            snprintf(note, sizeof(note),
                     "the app ended during it (the device was lost, the "
                     "graphics chip hung or the app was closed): %s",
                     i == p->inflight && p->inflightWhat[0] ? p->inflightWhat : "nothing named");
        }
        /* a note the step wrote itself (the breadcrumbs) is kept first */
        if (p->note[i][0] == '\0') {
            clean(p->note[i], sizeof(p->note[i]), note);
        } else {
            char both[ICO_D179_NOTE * 4];
            snprintf(both, sizeof(both), "%s; %s", p->note[i], note);
            clean(p->note[i], sizeof(p->note[i]), both);
        }
    }
    p->inflight = -1;
    p->inflightWhat[0] = '\0';
    p->background = 0;
    return lost;
}

static int open_state(int s)
{
    return s == ICO_D179_TODO || s == ICO_D179_PAUSED;
}

int ico_d179_group_now(const IcoD179Progress *p)
{
    if (p->finished) {
        return -1;
    }
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (open_state(p->state[i])) {
            return k_steps[i].group;
        }
    }
    return -1;
}

int ico_d179_next(const IcoD179Progress *p, int g)
{
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group == g && open_state(p->state[i])) {
            return i;
        }
    }
    return -1;
}

void ico_d179_begin(IcoD179Progress *p, int step, const char *what)
{
    if (step < 0 || step >= p->nSteps) {
        return;
    }
    p->state[step] = ICO_D179_RUNNING;
    if (p->tries[step] < 255) {
        p->tries[step]++;
    }
    p->inflight = step;
    p->background = 0;
    clean(p->inflightWhat, sizeof(p->inflightWhat), what ? what : "");
}

void ico_d179_inflight(IcoD179Progress *p, const char *what)
{
    clean(p->inflightWhat, sizeof(p->inflightWhat), what ? what : "");
}

void ico_d179_end(IcoD179Progress *p, int step, int state, const char *note, double ms,
                  int measured)
{
    if (step < 0 || step >= p->nSteps) {
        return;
    }
    p->state[step] = (uint8_t)state;
    p->ms[step] += (float)ms;
    if (measured && ms > 0.0) {
        p->usedMs += ms;
    }
    if (note) {
        clean(p->note[step], sizeof(p->note[step]), note);
    }
    if (p->inflight == step) {
        p->inflight = -1;
        p->inflightWhat[0] = '\0';
        p->background = 0;
    }
}

void ico_d179_close_group(IcoD179Progress *p, int g, int state, const char *note)
{
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group == g && open_state(p->state[i])) {
            p->state[i] = (uint8_t)state;
            clean(p->note[i], sizeof(p->note[i]), note ? note : "");
        }
    }
}

void ico_d179_skip_rest(IcoD179Progress *p, const char *note)
{
    for (int i = 0; i < p->nSteps; i++) {
        if (open_state(p->state[i])) {
            p->state[i] = ICO_D179_SKIPPED;
            clean(p->note[i], sizeof(p->note[i]), note ? note : "");
        }
    }
    p->finished = 1;
}

int ico_d179_ask_reopen(IcoD179Progress *p, int next, char *out, size_t cap)
{
    const int reopens = p->starts > 0 ? p->starts - 1 : 0;
    if (reopens >= ICO_D179_RESTARTS) {
        char note[ICO_D179_NOTE];
        snprintf(note, sizeof(note),
                 "not run: the app was opened again %d times already, the most this test asks",
                 reopens);
        ico_d179_skip_rest(p, note);
        if (cap) {
            snprintf(out, cap,
                     "The test asked to be opened again %d times, its most. It ends "
                     "here.",
                     reopens);
        }
        return 0;
    }
    if (cap) {
        snprintf(out, cap,
                 "Part %d of %d is done. Close the app and open it again to go on "
                 "(%d of at most %d times).",
                 next, ICO_D179_GROUPS, reopens + 1, ICO_D179_RESTARTS);
    }
    return 1;
}

void ico_d179_place(const IcoD179Progress *p, int step, int *place, int *total)
{
    int at = 0, n = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (p->state[i] == ICO_D179_NA) {
            continue;
        }
        n++;
        if (i <= step) {
            at = n;
        }
    }
    if (place) {
        *place = at;
    }
    if (total) {
        *total = n;
    }
}

/* ------------------------------------------------------ time and size */

int ico_d179_bench_left(const IcoD179Progress *p, int g)
{
    int n = 0;
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].group >= g &&
            (k_steps[i].kind == ICO_D179_K_BENCH || k_steps[i].kind == ICO_D179_K_CMP) &&
            open_state(p->state[i])) {
            n++;
        }
    }
    return n;
}

double ico_d179_frame_budget(const IcoD179Progress *p, int g, int frames, double liveLeftMs)
{
    const int steps = ico_d179_bench_left(p, g);
    const double left = ICO_D179_BOUND_MS - p->usedMs - (liveLeftMs > 0.0 ? liveLeftMs : 0.0);
    const int n = steps * (frames > 0 ? frames : 1);
    double b = n > 0 && left > 0.0 ? left / n : ICO_D179_FRAME_LEAST_MS;
    if (b < ICO_D179_FRAME_LEAST_MS) {
        b = ICO_D179_FRAME_LEAST_MS;
    }
    if (b > ICO_D179_FRAME_MOST_MS) {
        b = ICO_D179_FRAME_MOST_MS;
    }
    return b;
}

int ico_d179_over_bound(const IcoD179Progress *p, int step)
{
    if (step < 0 || step >= N_STEPS || p->usedMs < ICO_D179_BOUND_MS) {
        return 0;
    }
    const IcoD179Step *s = &k_steps[step];
    return s->kind == ICO_D179_K_BENCH || s->kind == ICO_D179_K_LIVE;
}

double ico_d179_estimate_ms(const IcoD179Progress *p, int frames, double liveLeftMs, int first)
{
    const int n = ico_d179_bench_left(p, ICO_D179_G1) * (frames > 0 ? frames : 1);
    double ms = n * ico_d179_frame_budget(p, ICO_D179_G1, frames, liveLeftMs) +
                (liveLeftMs > 0.0 ? liveLeftMs : 0.0);
    for (int i = 0; i < p->nSteps && i < N_STEPS; i++) {
        if (k_steps[i].kind == ICO_D179_K_JOURNEY && open_state(p->state[i])) {
            ms += ICO_D179_JOURNEY_MS;
        }
    }
    if (first) {
        ms += ICO_D179_PREPARE_MS;
    }
    return ms;
}

/* ------------------------------------------------------ the results */

void ico_d179_result(IcoD179Progress *p, const IcoD179Res *r)
{
    if (p->nRes >= ICO_D179_RES_MAX) {
        memmove(&p->res[0], &p->res[1], sizeof(p->res[0]) * (ICO_D179_RES_MAX - 1));
        p->nRes = ICO_D179_RES_MAX - 1;
    }
    p->res[p->nRes++] = *r;
}

/* --------------------------------------------------------- the picks */

static const char *const k_pickWords[ICO_D179_PICK_STAGES] = {
    "the title's opening",     "the ride in (stage 41)", "the boat (stage 42)",
    "the hall (stage 43)",     "the hall (stage 45)",    "the cage (stage 40)",
    "the first room (stage 3)"};
static const uint32_t k_settle[ICO_D179_PICK_STAGES] = {120, 120, 150, 30, 30, 20, 150};

void ico_d179_pick_init(IcoD179Pick *p, const int stages[ICO_D179_PICK_STAGES], int title)
{
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
        p->stage[i] = i == 0 ? title : stages[i];
        p->settle[i] = k_settle[i];
        p->done[i] = p->stage[i] < 0;
    }
    p->named[3] = p->named[4] = 1;
    p->most[2] = 1;
    p->cur = -1;
    p->curStage = INT_MIN; /* no stage seen yet */
    p->armed = -1;
}

int ico_d179_pick_picture(IcoD179Pick *p, int stage, int opening, uint64_t vuTris, uint32_t frame)
{
    int slot = -1;
    if (stage == p->stage[0]) {
        slot = opening ? 0 : -1; /* the title's menus are not the opening */
    } else {
        for (int i = 1; i < ICO_D179_PICK_STAGES; i++) {
            if (stage == p->stage[i]) {
                slot = i;
                break;
            }
        }
    }
    if (stage != p->curStage || slot != p->cur) {
        /* a stage change (or the title's opening left): the count anew; an
           arm of another stage dropped */
        p->curStage = stage;
        p->cur = slot;
        p->pics = 0;
        p->stageMost = 0;
        if (p->armed >= 0 && p->armed != slot) {
            p->armed = -1;
        }
    }
    if (slot < 0 || p->done[slot]) {
        return -1;
    }
    p->pics++;
    if (vuTris > p->stageMost) {
        p->stageMost = vuTris;
    }
    if (p->pics < p->settle[slot]) {
        return -1;
    }
    /* at least half the stage's most so far (no fade or black picture);
       the boat's the most so far */
    const int heavy = p->most[slot] ? vuTris >= p->stageMost : vuTris * 2u >= p->stageMost;
    if (!heavy || vuTris == 0) {
        return -1;
    }
    p->armed = slot;
    p->armedFrame = frame; /* the newest that qualifies (the pump keeps it while held) */
    return slot;
}

void ico_d179_pick_done(IcoD179Pick *p, int kept)
{
    if (p->armed < 0) {
        return;
    }
    if (kept) {
        p->done[p->armed] = 1;
    }
    p->armed = -1;
}

const char *ico_d179_pick_words(int slot)
{
    return slot >= 0 && slot < ICO_D179_PICK_STAGES ? k_pickWords[slot] : "a picture";
}

int ico_d179_pick_complete(const IcoD179Pick *p)
{
    for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
        if (!p->done[i]) {
            return 0;
        }
    }
    return 1;
}

/* --------------------------------------------------------- the journey */

/* the waits between presses (ms) */
#define J_GAP_MS 900.0
#define J_START_GAP_MS 2000.0

void ico_d179_journey_init(IcoD179Journey *j)
{
    memset(j, 0, sizeof(*j));
    j->downFirst = 1;
    j->lastMs = -1e9;
    j->sceneSince = -1.0;
}

static int press(IcoD179Journey *j, double nowMs, double gap, int word, const char *why,
                 const char **words)
{
    if (nowMs - j->lastMs < gap) {
        return 0;
    }
    j->lastMs = nowMs;
    if (words) {
        *words = why;
    }
    return word;
}

int ico_d179_journey_press(IcoD179Journey *j, const IcoD179Layouts *l, int stage, int layout,
                           int roomStage, int ready, double nowMs, const char **words)
{
    const int roomReady = (ready & ICO_D179_J_ROOM_KEPT) != 0;
    if (words) {
        *words = NULL;
    }
    if (stage == l->stageTitle) {
        if (j->phase != ICO_D179_J_TITLE) {
            j->phase = ICO_D179_J_TITLE; /* back at the title (the game's own end) */
        }
        if (layout == l->layoutScene) {
            /* the title's opening plays (START would end it) until its frame
               is kept and some more of it has played */
            if (!(ready & ICO_D179_J_TITLE_KEPT)) {
                j->sceneSince = -1.0;
                return 0;
            }
            if (j->sceneSince < 0.0) {
                j->sceneSince = nowMs;
            }
            if (nowMs - j->sceneSince < ICO_D179_J_OPENING_MS) {
                return 0;
            }
            return press(j, nowMs, J_START_GAP_MS, ICO_D179_PAD_START,
                         "the title's opening: START, its picture kept", words);
        }
        if (layout == l->layoutLoadFiles) {
            /* the Continue screen came up: back, and the other way next */
            j->downFirst = !j->downFirst;
            j->triedDown = j->triedUp = 0;
            return press(j, nowMs, J_GAP_MS, l->padBack,
                         "the Continue screen: back to the menu, the other way next", words);
        }
        if (layout == l->layoutTitleContinue) {
            int *tried = j->downFirst ? &j->triedDown : &j->triedUp;
            if (!*tried) {
                const int w =
                    press(j, nowMs, J_GAP_MS, j->downFirst ? ICO_D179_PAD_DOWN : ICO_D179_PAD_UP,
                          j->downFirst ? "the title menu: down to New Game"
                                       : "the title menu: up to New Game",
                          words);
                if (w) {
                    *tried = 1;
                }
                return w;
            }
            return press(j, nowMs, J_GAP_MS, l->padConfirm, "the title menu: New Game", words);
        }
        if (layout == l->layoutTitleNew) {
            return press(j, nowMs, J_GAP_MS, l->padConfirm, "the title menu: New Game", words);
        }
        if (layout == l->layoutVibe) {
            return press(j, nowMs, J_GAP_MS, l->padConfirm, "the vibration choice: as it is",
                         words);
        }
        if (l->layoutNewGame >= 0 && layout == l->layoutNewGame) {
            return press(j, nowMs, J_GAP_MS, ICO_D179_PAD_START,
                         "the New Game screen: start (Normal, mirror off)", words);
        }
        /* the logo or a screen before the menu */
        return press(j, nowMs, J_START_GAP_MS, ICO_D179_PAD_START, "the title: START", words);
    }
    if (j->phase == ICO_D179_J_TITLE) {
        j->phase = ICO_D179_J_PLAY;
    }
    if (layout == l->layoutPause) {
        j->phase = ICO_D179_J_PAUSED;
        return 0;
    }
    if (stage == roomStage && roomReady && j->phase != ICO_D179_J_PAUSED) {
        j->phase = ICO_D179_J_ROOM;
        if (!j->pausedAsked || nowMs - j->lastMs >= J_START_GAP_MS * 2.0) {
            j->pausedAsked = 1;
            return press(j, nowMs, J_START_GAP_MS, ICO_D179_PAD_START, "the first room: the pause",
                         words);
        }
    }
    return 0; /* the scenes play themselves (a press could end a cutscene) */
}
