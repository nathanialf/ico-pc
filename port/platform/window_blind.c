/*
 * port/platform/window_blind.c
 *
 * A release candidate's blind test, the window's side (window_blind.h).
 * Nothing here is compiled unless ICO_RC_TOOLS is on and the target is
 * Android.
 */
#include "window_blind.h"

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "blind_ab.h"
#include "blind_rows.h"
#include "rd_blind.h" /* the renderer's rows' switches */
#include "remote_cmd.h"
#include "trace_host.h" /* ico_host_main_ticks */

/* the screen's part a tap must land in to count: its top quarter */
#define SEEN_TOP 0.25f

typedef void (*BlindSwitch)(int arm);

#define ROW_SWITCH(name, a, b, fn) fn,
static const BlindSwitch k_switch[] = {ICO_BLIND_ROWS(ROW_SWITCH)};

static IcoBlind s_run;
static unsigned long long s_presents; /* pictures presented since the start */
static SDL_AtomicInt s_live;          /* a run is on: the watch counts */
static SDL_AtomicInt s_pending;       /* inputs not taken by the pump yet */
static int s_watching;

static double now_ms(void)
{
    return (double)SDL_GetTicksNS() / 1e6;
}

static bool SDLCALL watch(void *user, SDL_Event *e)
{
    (void)user;
    if (SDL_GetAtomicInt(&s_live) == 0) {
        return true;
    }
    if ((e->type == SDL_EVENT_FINGER_DOWN && e->tfinger.y < SEEN_TOP) ||
        (e->type == SDL_EVENT_KEY_DOWN && e->key.key == SDLK_F8 && !e->key.repeat)) {
        (void)SDL_AddAtomicInt(&s_pending, 1);
    }
    return true;
}

static void arm_set(int arm)
{
    k_switch[s_run.row](arm);
}

static void end_run(double now, const char *why, char *out, size_t n)
{
    char sum[320];

    (void)ico_blind_summary(&s_run, now, sum, sizeof(sum));
    arm_set(-1);
    s_run.active = 0;
    SDL_SetAtomicInt(&s_live, 0);
    (void)SDL_SetAtomicInt(&s_pending, 0);
    fprintf(stderr, "window: remote: blind: summary: %s; %s\n", sum, why);
    if (out != NULL) {
        snprintf(out, n, "%s", sum);
    }
}

int window_blind_command(const struct IcoRemoteCmd *c, char *out, size_t n)
{
    const double now = now_ms();

    if (strcmp(c->name, "stop") == 0) {
        if (!s_run.active) {
            snprintf(out, n, "no blind test runs");
            return -1;
        }
        end_run(now, "ended by the stop command", out, n);
        return 0;
    }
    if (s_run.active) {
        snprintf(out, n, "a blind test of %s runs already: blind-ab stop first",
                 ico_blind_row_name(s_run.row));
        return -1;
    }
    {
        const int row = ico_blind_row_find(c->name);
        const uint64_t seed = (uint64_t)SDL_GetTicksNS() ^ ((uint64_t)time(NULL) << 20) ^
                              ((uint64_t)s_presents << 40);
        if (row < 0 || row >= (int)(sizeof(k_switch) / sizeof(k_switch[0]))) {
            snprintf(out, n, "no blind test row \"%s\"", c->name);
            return -1;
        }
        if (!s_watching) {
            s_watching = SDL_AddEventWatch(watch, NULL) ? 1 : 0;
            if (!s_watching) {
                snprintf(out, n, "the input watch could not be added: %s", SDL_GetError());
                return -1;
            }
        }
        ico_blind_begin(&s_run, row, seed, now, c->seconds);
        arm_set(s_run.arm);
        (void)SDL_SetAtomicInt(&s_pending, 0);
        SDL_SetAtomicInt(&s_live, 1);
        fprintf(stderr,
                "window: remote: blind: begins: row %s (arm A: %s, arm B: %s), seed %llu, arm %c "
                "first, a flip every %.1f to %.1f s, its own end after %u s; seen: a tap on the "
                "top quarter of the screen or F8; at present %llu, Main tick %u\n",
                ico_blind_row_name(row), ico_blind_arm_words(row, 0), ico_blind_arm_words(row, 1),
                (unsigned long long)seed, s_run.arm ? 'B' : 'A', ICO_BLIND_GAP_MIN_MS / 1000.0,
                ICO_BLIND_GAP_MAX_MS / 1000.0, c->seconds, s_presents, ico_host_main_ticks());
        /* the result names no arm: the status is the host's, not the owner's */
        snprintf(out, n, "blind test of %s begun (seed %llu, its own end after %u s)",
                 ico_blind_row_name(row), (unsigned long long)seed, c->seconds);
    }
    return 0;
}

void window_blind_pump(void)
{
    const double now = now_ms();
    int seen;

    if (!s_run.active) {
        return;
    }
    seen = SDL_SetAtomicInt(&s_pending, 0);
    for (int i = 0; i < seen; i++) {
        double since;
        const unsigned flip = s_run.flips;
        const int r = ico_blind_seen(&s_run, now, &since);
        char after[64] = "before the first flip";
        if (since >= 0.0) {
            snprintf(after, sizeof(after), "%.3f s after flip %u", since / 1000.0, flip);
        }
        fprintf(stderr,
                "window: remote: blind: seen at present %llu (Main tick %u, %.3f s in, %s): %s\n",
                s_presents, ico_host_main_ticks(), (now - s_run.startMs) / 1000.0, after,
                r == ICO_BLIND_HIT      ? "a hit"
                : r == ICO_BLIND_REPEAT ? "a repeat (not counted)"
                                        : "a false alarm");
    }
    if (ico_blind_over(&s_run, now)) {
        char why[64];
        snprintf(why, sizeof(why), "ended by itself after its %.0f s",
                 (s_run.endMs - s_run.startMs) / 1000.0);
        end_run(now, why, NULL, 0);
        return;
    }
    if (ico_blind_flip_due(&s_run, now)) {
        const int arm = ico_blind_flip(&s_run, now);
        arm_set(arm);
        fprintf(
            stderr,
            "window: remote: blind: flip %u at present %llu: arm %c (Main tick %u, %.3f s in)\n",
            s_run.flips, s_presents, arm ? 'B' : 'A', ico_host_main_ticks(),
            (now - s_run.startMs) / 1000.0);
    }
}

void window_blind_picture(int presented)
{
    if (presented) {
        s_presents++;
    }
}
#endif
