/*
 * port/platform/long_call.c
 *
 * The renderer's long calls and the swap's time by the window's state
 * (long_call.h).
 */
#include "long_call.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_name[LONG_CALL_KINDS] = {
    [LONG_CALL_SWAP] = "the swap",
    [LONG_CALL_PRESENT] = "the present before the swap",
    [LONG_CALL_ACQUIRE] = "the wait for the window's image",
    [LONG_CALL_FENCE] = "the wait for the GPU",
    [LONG_CALL_READBACK] = "a read of the GPU's memory",
    [LONG_CALL_UPLOAD] = "the uploads",
    [LONG_CALL_WALK] = "recording the draws",
    [LONG_CALL_SUBMIT] = "handing the draws over",
};

static void put(char *buf, size_t size, int *at, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (*at < 0 || (size_t)*at >= size) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(buf + *at, size - (size_t)*at, fmt, ap);
    va_end(ap);
    *at = n < 0 ? *at : (size_t)(*at + n) >= size ? (int)size - 1 : *at + n;
}

static unsigned state_now(const LongCalls *c)
{
    return c->events == 0 ? LONG_CALL_SELECTED : c->event[(c->events - 1) % LONG_CALL_EVENTS].state;
}

/* the state's time up to now into the block's sums */
static void count_state(LongCalls *c, double now)
{
    const unsigned s = state_now(c);
    const double ms = now - c->stateAt;

    if (c->blockAt > 0.0 && ms > 0.0) {
        c->offMs += (s & LONG_CALL_SELECTED) ? 0.0 : ms;
        c->coveredMs += (s & LONG_CALL_COVERED) ? ms : 0.0;
        c->minMs += (s & LONG_CALL_MINIMISED) ? ms : 0.0;
        c->hidMs += (s & LONG_CALL_HIDDEN) ? ms : 0.0;
    }
    c->stateAt = now;
}

void long_call_event(LongCalls *c, double now, unsigned state, const char *name)
{
    if (c->blockAt <= 0.0) {
        c->blockAt = c->stateAt = now;
    }
    if (name == NULL && c->events != 0 && state_now(c) == state) {
        return;
    }
    count_state(c, now);
    c->event[c->events % LONG_CALL_EVENTS].at = now;
    c->event[c->events % LONG_CALL_EVENTS].state = state;
    c->event[c->events % LONG_CALL_EVENTS].name = name;
    c->events++;
}

unsigned long_call_state_at(const LongCalls *c, double at)
{
    for (unsigned k = 1; k <= c->events && k <= LONG_CALL_EVENTS; k++) {
        const unsigned i = (c->events - k) % LONG_CALL_EVENTS;

        if (c->event[i].at <= at) {
            return c->event[i].state;
        }
    }
    return LONG_CALL_SELECTED;
}

void long_call_span(LongCalls *c, LongCallSpan what, double t0, double t1)
{
    if (!(t1 > t0)) {
        return;
    }
    c->span[c->spans % LONG_CALL_SPANS].t0 = t0;
    c->span[c->spans % LONG_CALL_SPANS].t1 = t1;
    c->span[c->spans % LONG_CALL_SPANS].what = what;
    c->spans++;
}

static int by_ms(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;

    return x < y ? -1 : x > y;
}

static unsigned times_at(LongCallKind kind, bool selected)
{
    return kind == LONG_CALL_SWAP && !selected ? LONG_CALL_KINDS : (unsigned)kind;
}

double long_call_typical(const LongCalls *c, LongCallKind kind, bool selected)
{
    const LongCallTimes *t = &c->times[times_at(kind, selected)];
    float v[LONG_CALL_KEPT];
    const unsigned n = t->n < LONG_CALL_KEPT ? t->n : LONG_CALL_KEPT;

    if (n < LONG_CALL_FIRST) {
        return -1.0;
    }
    memcpy(v, t->ms, n * sizeof v[0]);
    qsort(v, n, sizeof v[0], by_ms);
    return (double)v[n / 2];
}

bool long_call_add(LongCalls *c, LongCallKind kind, double ms, double endMs, double refreshMs,
                   LongCall *out, bool *line)
{
    const double floorMs = LONG_CALL_REFRESHES * refreshMs;
    const unsigned state = long_call_state_at(c, endMs - ms);
    const bool selected = (state & LONG_CALL_SELECTED) != 0;
    bool isLong = false;

    *line = false;
    if (!(ms >= 0.0)) {
        return false;
    }
    if (kind == LONG_CALL_SWAP) {
        LongCallSwaps *s = &c->swap[selected];

        s->n++;
        s->sum += ms;
        s->longest = ms > s->longest ? ms : s->longest;
        s->sdlWait += ms >= LONG_CALL_SDL_WAIT_MS - 1.0 &&
                      ms <= LONG_CALL_SDL_WAIT_MS + LONG_CALL_SDL_WAIT_SLACK_MS;
    }
    if (refreshMs > 0.0 && ms > floorMs) {
        const double typ = long_call_typical(c, kind, selected);
        const double limit = typ * LONG_CALL_TIMES > floorMs ? typ * LONG_CALL_TIMES : floorMs;

        if (typ >= 0.0 && ms > limit) {
            *out = (LongCall){kind, ms, endMs, typ, limit, state};
            isLong = true;
            c->longN[kind]++;
            c->longMax[kind] = ms > c->longMax[kind] ? ms : c->longMax[kind];
            if (c->written < LONG_CALL_LINES) {
                c->written++;
                *line = true;
            }
        }
    }
    {
        LongCallTimes *t = &c->times[times_at(kind, selected)];

        t->ms[t->n % LONG_CALL_KEPT] = (float)ms;
        t->n++;
    }
    return isLong;
}

int long_call_present(unsigned split, double presentMs, double callMs, LongCallKind kind[2],
                      double ms[2], double msAfter[2])
{
    msAfter[0] = msAfter[1] = 0.0;
    kind[0] = split == 0u ? LONG_CALL_SWAP : LONG_CALL_PRESENT;
    ms[0] = presentMs;
    if (split == 0u || split == 2u) {
        return 1; /* the whole: the swap where nothing is apart, else no swap */
    }
    ms[0] = presentMs - callMs;
    msAfter[0] = callMs;
    kind[1] = LONG_CALL_SWAP;
    ms[1] = callMs;
    return 2;
}

/* the window's state in words */
static const char *state_words(unsigned s)
{
    return s & LONG_CALL_HIDDEN      ? "hidden"
           : s & LONG_CALL_MINIMISED ? "minimised"
           : s & LONG_CALL_COVERED   ? (s & LONG_CALL_SELECTED ? "selected but covered" : "covered")
           : s & LONG_CALL_SELECTED  ? "selected"
                                     : "not selected";
}

int long_call_text(const LongCalls *c, const LongCall *l, unsigned replay, char *buf, size_t size)
{
    const double t0 = l->endMs - l->ms;
    double in[2] = {0.0, 0.0}, longest = 0.0;
    unsigned steps = 0;
    int at = 0;
    /* the call's part before the oldest span kept: not known */
    const double kept0 = c->spans > LONG_CALL_SPANS ? c->span[c->spans % LONG_CALL_SPANS].t0 : t0;
    const double lost = kept0 > t0 ? (kept0 < l->endMs ? kept0 : l->endMs) - t0 : 0.0;

    put(buf, size, &at,
        "long call: %s %.1f ms (typical %.1f, over %.1f; replay %u), with the window %s",
        k_name[l->kind], l->ms, l->typicalMs, l->limitMs, replay, state_words(l->state));
    /* the newest named event up to its end */
    for (unsigned k = 1; k <= c->events && k <= LONG_CALL_EVENTS; k++) {
        const unsigned i = (c->events - k) % LONG_CALL_EVENTS;

        if (c->event[i].name != NULL && c->event[i].at <= l->endMs) {
            if (c->event[i].at > t0) {
                put(buf, size, &at, "; the last window event: %s, %.2f s into it", c->event[i].name,
                    (c->event[i].at - t0) / 1e3);
            } else {
                put(buf, size, &at, "; the last window event: %s, %.2f s before it",
                    c->event[i].name, (t0 - c->event[i].at) / 1e3);
            }
            break;
        }
    }
    for (unsigned k = 1; k <= c->spans && k <= LONG_CALL_SPANS; k++) {
        const unsigned i = (c->spans - k) % LONG_CALL_SPANS;
        const double a = c->span[i].t0 > t0 ? c->span[i].t0 : t0;
        const double b = c->span[i].t1 < l->endMs ? c->span[i].t1 : l->endMs;

        if (b <= a) {
            continue;
        }
        in[c->span[i].what] += b - a;
        if (c->span[i].what == LONG_CALL_STEP) {
            const double whole = c->span[i].t1 - c->span[i].t0;

            steps++;
            longest = whole > longest ? whole : longest;
        }
    }
    {
        const double rest = l->ms - lost - in[0] - in[1];

        put(buf, size, &at,
            "; the game thread meanwhile: %u steps, %.0f ms in them (longest %.1f), %.0f ms in the "
            "window's events, %.0f ms between",
            steps, in[LONG_CALL_STEP], longest, in[LONG_CALL_EVENTS_PUMP], rest > 0.0 ? rest : 0.0);
        if (lost > 0.0) {
            put(buf, size, &at, " (its first %.0f ms not known)", lost);
        }
    }
    return at;
}

int long_call_block_text(const LongCalls *c, char *buf, size_t size)
{
    unsigned n = 0;
    int at = 0;
    const char *sep = ": ";

    for (int k = 0; k < LONG_CALL_KINDS; k++) {
        n += c->longN[k];
    }
    if (n == 0) {
        return 0;
    }
    put(buf, size, &at, "long calls: %u in the block, %u written", n, c->written);
    for (int k = 0; k < LONG_CALL_KINDS; k++) {
        if (c->longN[k] != 0) {
            put(buf, size, &at, "%s%s %u (longest %.1f ms)", sep, k_name[k], c->longN[k],
                c->longMax[k]);
            sep = ", ";
        }
    }
    return at;
}

static void put_swaps(char *buf, size_t size, int *at, const LongCallSwaps *s, bool sdlWaits)
{
    if (s->n == 0) {
        put(buf, size, at, "no call");
        return;
    }
    put(buf, size, at, "%u calls, %.1f ms average, longest %.1f", s->n, s->sum / s->n, s->longest);
    if (sdlWaits && s->sdlWait != 0) {
        put(buf, size, at, ", %u of them SDL's whole 50 ms wait for the compositor", s->sdlWait);
    }
}

int long_call_focus_text(LongCalls *c, double now, bool sdlWaits, char *buf, size_t size)
{
    int at = 0;

    count_state(c, now);
    if (c->offMs + c->coveredMs + c->minMs + c->hidMs < 1.0) {
        return 0;
    }
    put(buf, size, &at,
        "not selected for %.1f s of the block's %.1f s (covered %.1f, minimised %.1f, hidden "
        "%.1f): the swap while selected ",
        c->offMs / 1e3, (now - c->blockAt) / 1e3, c->coveredMs / 1e3, c->minMs / 1e3,
        c->hidMs / 1e3);
    put_swaps(buf, size, &at, &c->swap[1], sdlWaits);
    put(buf, size, &at, "; while not ");
    put_swaps(buf, size, &at, &c->swap[0], sdlWaits);
    return at;
}

void long_call_block_end(LongCalls *c, double now)
{
    count_state(c, now);
    c->blockAt = c->stateAt = now;
    c->offMs = c->coveredMs = c->minMs = c->hidMs = 0.0;
    memset(c->swap, 0, sizeof c->swap);
    memset(c->longN, 0, sizeof c->longN);
    memset(c->longMax, 0, sizeof c->longMax);
    c->written = 0;
}
