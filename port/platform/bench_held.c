/*
 * port/platform/bench_held.c
 *
 * A release candidate's held frames: the moments, the worst mode's picks
 * and the slots' bookkeeping (bench_held.h).  Pure C.
 */
#include "bench_held.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ico_held_init(IcoHeld *h)
{
    memset(h, 0, sizeof(*h));
    h->curStage = -1;
    for (int i = 0; i < ICO_HELD_SLOTS; i++) {
        h->slot[i].ownMs = -1.0;
        h->slot[i].at = -1;
    }
}

/* a decimal number lo .. hi from text[0 .. len): 0 and *v, -1 */
static int number_n(const char *text, size_t len, unsigned long lo, unsigned long hi,
                    unsigned long *v)
{
    unsigned long x = 0;

    if (len == 0 || len > 9) {
        return -1;
    }
    for (size_t i = 0; i < len; i++) {
        if (!isdigit((unsigned char)text[i])) {
            return -1;
        }
        x = x * 10u + (unsigned long)(text[i] - '0');
    }
    if (x < lo || x > hi) {
        return -1;
    }
    *v = x;
    return 0;
}

int ico_held_at_read(const char *list, IcoHeldAt *out, int max, char *why, size_t n)
{
    const char *p = list;
    int count = 0;

    if (list == NULL || *list == '\0') {
        snprintf(why, n, "no moment: STAGE:TICK[,STAGE:TICK...]");
        return -1;
    }
    while (*p != '\0') {
        const char *end = strchr(p, ',');
        const size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        const char *colon = memchr(p, ':', len);
        unsigned long stage, tick;

        if (colon == NULL || number_n(p, (size_t)(colon - p), 0, 999, &stage) != 0 ||
            number_n(colon + 1, len - (size_t)(colon - p) - 1, 1, 99999999ul, &tick) != 0) {
            snprintf(why, n,
                     "a moment is STAGE:TICK (STAGE 0 .. 999, TICK 1 .. 99999999), not \"%.*s\"",
                     (int)(len > 40 ? 40 : len), p);
            return -1;
        }
        if (count >= max) {
            snprintf(why, n, "more than %d moments", max);
            return -1;
        }
        memset(&out[count], 0, sizeof(out[count]));
        out[count].stage = (int)stage;
        out[count].tick = (uint32_t)tick;
        out[count].state = ICO_HELD_AT_PENDING;
        out[count].slot = -1;
        count++;
        p += len;
        if (*p == ',') {
            p++;
            if (*p == '\0') {
                snprintf(why, n, "a ',' with no moment after it");
                return -1;
            }
        }
    }
    return count;
}

int ico_held_at_add(IcoHeld *h, const char *list, char *why, size_t n)
{
    IcoHeldAt got[ICO_HELD_AT_MAX];
    const int room = ICO_HELD_AT_MAX - h->nAt;
    int c;

    if (room <= 0) {
        snprintf(why, n, "%d moments asked for already (the bound)", ICO_HELD_AT_MAX);
        return -1;
    }
    c = ico_held_at_read(list, got, room, why, n);
    if (c < 0) {
        if (strncmp(why, "more than", 9) == 0) {
            snprintf(why, n, "more than %d moments in all (%d asked for already)", ICO_HELD_AT_MAX,
                     h->nAt);
        }
        return -1;
    }
    memcpy(&h->at[h->nAt], got, (size_t)c * sizeof(got[0]));
    h->nAt += c;
    return c;
}

static double median3(const double *v, int n)
{
    double a[ICO_HELD_RUN];

    memcpy(a, v, (size_t)n * sizeof(a[0]));
    for (int i = 1; i < n; i++) {
        for (int j = i; j > 0 && a[j - 1] > a[j]; j--) {
            const double t = a[j];
            a[j] = a[j - 1];
            a[j - 1] = t;
        }
    }
    return n % 2 ? a[n / 2] : 0.5 * (a[n / 2 - 1] + a[n / 2]);
}

static int worst_slot(const IcoHeld *h, int stage)
{
    for (int i = 0; i < ICO_HELD_SLOTS; i++) {
        if (h->slot[i].use == ICO_HELD_WORST && h->slot[i].stage == stage) {
            return i;
        }
    }
    return -1;
}

int ico_held_see(IcoHeld *h, int stage, int counts, uint32_t frame, double gpuMs)
{
    if (gpuMs >= 0.0) {
        for (int i = 0; i < ICO_HELD_SLOTS; i++) {
            IcoHeldSlot *s = &h->slot[i];
            if (s->use != ICO_HELD_FREE && s->frame == frame && s->ownMs < 0.0) {
                s->ownMs = gpuMs;
            }
        }
    }
    if (!h->worstOn) {
        return 0;
    }
    if (stage != h->curStage) {
        h->curStage = stage;
        h->stagePics = 0;
        h->sinceCopy = ICO_HELD_GAP;
        h->nLast = 0;
        if (h->armed && h->armStage != stage) {
            h->armed = 0; /* its stage is over */
        }
    }
    if (!counts || gpuMs < 0.0 || (h->guardFrame != 0 && frame <= h->guardFrame)) {
        h->nLast = 0; /* the run of pictures in a row ends */
        return 0;
    }
    h->stagePics++;
    h->sinceCopy++;
    if (h->nLast == ICO_HELD_RUN) {
        memmove(&h->last[0], &h->last[1], (ICO_HELD_RUN - 1) * sizeof(h->last[0]));
        h->nLast--;
    }
    h->last[h->nLast++] = gpuMs;
    if (h->stagePics <= ICO_HELD_SETTLE || h->nLast < ICO_HELD_RUN) {
        return 0;
    }
    const double score = median3(h->last, h->nLast);
    const int w = worst_slot(h, stage);
    if (w >= 0) {
        const double held = h->slot[w].scoreMs;
        const double pct = held * ICO_HELD_MARGIN_PCT / 100.0;
        if (!(score > held + (pct > ICO_HELD_MARGIN_MS ? pct : ICO_HELD_MARGIN_MS)) ||
            h->sinceCopy < ICO_HELD_GAP) {
            return 0;
        }
    }
    if (h->armed && h->armStage == stage && score <= h->armScore) {
        return 0;
    }
    h->armed = 1;
    h->armStage = stage;
    h->armRecFrame = frame;
    h->armScore = score;
    h->armPicture = gpuMs;
    return 1;
}

void ico_held_disarm(IcoHeld *h, int gone)
{
    h->armed = 0;
    if (gone) {
        h->gone++;
    }
}

int ico_held_at_due(IcoHeld *h, int stage, uint32_t tick)
{
    int due = -1;

    for (int i = 0; i < h->nAt; i++) {
        IcoHeldAt *a = &h->at[i];
        if (a->state != ICO_HELD_AT_PENDING || a->stage != stage || tick < a->tick) {
            continue;
        }
        if (tick - a->tick > ICO_HELD_AT_LATE) {
            a->state = ICO_HELD_AT_MISSED;
            snprintf(a->why, sizeof(a->why), "first seen in stage %d at Main tick %u", stage, tick);
            continue;
        }
        if (due < 0) {
            due = i;
        }
    }
    return due;
}

int ico_held_slot_for(const IcoHeld *h, int use, int stage, size_t len, char *why, size_t n)
{
    int at = use == ICO_HELD_WORST ? worst_slot(h, stage) : -1;
    size_t back = 0;

    if (len == 0 || len > ICO_HELD_FRAME_BYTES) {
        snprintf(why, n, "%zu bytes (1 .. %u a frame)", len, ICO_HELD_FRAME_BYTES);
        return -1;
    }
    if (at < 0) {
        int stages = 0;
        for (int i = 0; i < ICO_HELD_SLOTS; i++) {
            stages += h->slot[i].use == ICO_HELD_WORST;
            if (at < 0 && h->slot[i].use == ICO_HELD_FREE) {
                at = i;
            }
        }
        if (use == ICO_HELD_WORST && stages >= ICO_HELD_WORST_STAGES) {
            snprintf(why, n, "the worst of %d stages held already (the bound)", stages);
            return -1;
        }
        if (at < 0) {
            snprintf(why, n, "all %d slots in use", ICO_HELD_SLOTS);
            return -1;
        }
    } else if (h->slot[at].bytes != NULL) {
        back = h->slot[at].len;
    }
    if (h->bytes - back + len > ICO_HELD_BYTES) {
        snprintf(why, n, "%zu bytes more would pass the %u MB bound (%zu held)", len,
                 ICO_HELD_BYTES >> 20, h->bytes - back);
        return -1;
    }
    return at;
}

void ico_held_put(IcoHeld *h, int i, int use, int stage, int kind, uint32_t tick, uint32_t frame,
                  void *bytes, size_t len, double copyMs, uint32_t newest, int at)
{
    IcoHeldSlot *s = &h->slot[i];
    const unsigned copies = s->use == ICO_HELD_WORST ? s->copies : 0u;

    if (s->bytes != NULL) {
        free(s->bytes);
        h->bytes -= s->len;
    }
    memset(s, 0, sizeof(*s));
    s->use = use;
    s->stage = stage;
    s->kind = kind;
    s->tick = tick;
    s->frame = frame;
    s->bytes = bytes;
    s->len = len;
    s->copyMs = copyMs;
    s->ownMs = -1.0;
    s->at = -1;
    h->bytes += len;
    h->copies++;
    if (use == ICO_HELD_WORST) {
        s->recFrame = h->armRecFrame;
        s->scoreMs = h->armScore;
        s->pictureMs = h->armPicture;
        s->copies = copies + 1u;
        h->armed = 0;
        h->guardFrame = newest + ICO_HELD_GUARD;
        h->sinceCopy = 0;
        h->nLast = 0;
    } else if (at >= 0 && at < h->nAt) {
        s->at = at;
        h->at[at].state = ICO_HELD_AT_KEPT;
        h->at[at].slot = i;
    }
}

void ico_held_at_refuse(IcoHeld *h, int at, const char *why)
{
    if (at >= 0 && at < h->nAt) {
        h->at[at].state = ICO_HELD_AT_REFUSED;
        snprintf(h->at[at].why, sizeof(h->at[at].why), "%s", why);
    }
}

void ico_held_saved(IcoHeld *h, int i)
{
    IcoHeldSlot *s = &h->slot[i];

    if (s->bytes != NULL) {
        free(s->bytes);
        h->bytes -= s->len;
        s->bytes = NULL;
    }
    s->saved = 1;
}

int ico_held_count(const IcoHeld *h)
{
    int c = 0;

    for (int i = 0; i < ICO_HELD_SLOTS; i++) {
        c += h->slot[i].use != ICO_HELD_FREE && h->slot[i].bytes != NULL;
    }
    return c;
}

int ico_held_name(const IcoHeld *h, int i, char *out, size_t n)
{
    const IcoHeldSlot *s = &h->slot[i];

    if (s->use == ICO_HELD_AT && s->at >= 0 && s->at < h->nAt) {
        return snprintf(out, n, "at-%d-%u.rddump", s->stage, h->at[s->at].tick);
    }
    return snprintf(out, n, "worst-%d-%u.rddump", s->stage, s->tick);
}

int ico_held_index_header(char *out, size_t n)
{
    return snprintf(out, n,
                    "name\tsource\tkind\tstage\ttick\tframe\tgpu_ms\tpicture_ms\town_ms\t"
                    "record_frame\tbytes\tcopy_ms\tat_tick\n");
}

/* a time or "-" */
static const char *ms_or(double v, char *buf, size_t n)
{
    if (v < 0.0) {
        snprintf(buf, n, "-");
    } else {
        snprintf(buf, n, "%.2f", v);
    }
    return buf;
}

int ico_held_index_line(const IcoHeld *h, int i, const char *kind, char *out, size_t n)
{
    const IcoHeldSlot *s = &h->slot[i];
    const int worst = s->use == ICO_HELD_WORST;
    char name[64], a[24], b[24], c[24], at[16];

    (void)ico_held_name(h, i, name, sizeof(name));
    if (!worst && s->at >= 0 && s->at < h->nAt) {
        snprintf(at, sizeof(at), "%u", h->at[s->at].tick);
    } else {
        snprintf(at, sizeof(at), "-");
    }
    return snprintf(out, n, "%s\t%s\t%s\t%d\t%u\t%u\t%s\t%s\t%s\t%u\t%zu\t%.1f\t%s\n", name,
                    worst ? "worst" : "at", kind, s->stage, s->tick, s->frame,
                    ms_or(worst ? s->scoreMs : -1.0, a, sizeof(a)),
                    ms_or(worst ? s->pictureMs : -1.0, b, sizeof(b)), ms_or(s->ownMs, c, sizeof(c)),
                    worst ? s->recFrame : 0u, s->len, s->copyMs, at);
}

/* appends "<sep><text>" to out (n bytes) at *at while it fits whole */
static void add(char *out, size_t n, size_t *at, const char *text)
{
    const size_t len = strlen(text) + (*at > 0 ? 1u : 0u);

    if (*at + len + 1 > n) {
        return;
    }
    snprintf(out + *at, n - *at, "%s%s", *at > 0 ? "," : "", text);
    *at += len;
}

void ico_held_worst_words(const IcoHeld *h, char *out, size_t n)
{
    size_t at = 0;

    if (n == 0) {
        return;
    }
    out[0] = '\0';
    for (int i = 0; i < ICO_HELD_SLOTS; i++) {
        const IcoHeldSlot *s = &h->slot[i];
        char e[96], own[24];
        if (s->use != ICO_HELD_WORST) {
            continue;
        }
        snprintf(e, sizeof(e), "%d@%u#%u:%.2f/%s%s", s->stage, s->tick, s->frame, s->scoreMs,
                 ms_or(s->ownMs, own, sizeof(own)), s->saved ? ":saved" : "");
        add(out, n, &at, e);
    }
}

void ico_held_at_words(const IcoHeld *h, char *out, size_t n)
{
    static const char *const k_state[] = {"pending", "held", "missed", "refused"};
    size_t at = 0;

    if (n == 0) {
        return;
    }
    out[0] = '\0';
    for (int i = 0; i < h->nAt; i++) {
        const IcoHeldAt *a = &h->at[i];
        char e[64];
        if (a->state == ICO_HELD_AT_KEPT && a->slot >= 0) {
            const IcoHeldSlot *s = &h->slot[a->slot];
            snprintf(e, sizeof(e), "%d@%u#%u:%s", a->stage, a->tick, s->frame,
                     s->saved ? "saved" : "held");
        } else {
            snprintf(e, sizeof(e), "%d@%u:%s", a->stage, a->tick, k_state[a->state & 3]);
        }
        add(out, n, &at, e);
    }
}
