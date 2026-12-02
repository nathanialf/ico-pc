/*
 * port/platform/window_held.c
 *
 * A release candidate's held frames, the window's side (window_held.h,
 * bench_held.h).  Nothing here is compiled unless ICO_RC_TOOLS is on and
 * the target is Android.
 */
#include "window_held.h"

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/region.h"
#include "bench_held.h"
#include "bench_plan.h" /* the kinds the frames are labelled with */
#include "rd.h"
#include "remote_cmd.h"    /* the kinds' names */
#include "remote_status.h" /* ico_remote_write_atomic */
#include "trace_host.h"    /* ico_host_main_ticks */
#include "window_bench.h"  /* a bench run holds the pump: its records not counted */

extern int stage_no;
extern int current_layout_id;
extern int mpegPlay;

#define HELD_INDEX "held.tsv"

static IcoHeld s_h;
static int s_init;
static int s_benchRuns; /* the bench runs ended, last seen */
static unsigned s_said; /* lines said once: 1 a slot refused, 2 a frame gone */

static IcoHeld *held(void)
{
    if (!s_init) {
        s_init = 1;
        ico_held_init(&s_h);
    }
    return &s_h;
}

static int in_pause(void)
{
    return current_layout_id == ico_region_cur()->layout_pause;
}

static int in_play(void)
{
    return current_layout_id == ico_region_cur()->layout_play && mpegPlay == 0;
}

/* the bench kind a held frame is labelled with (bench-file's KIND: a
   label for the CSV, the rows offered come from the frame's own
   commands): the scenes' kinds by stage, the first room in play as play3,
   the title's stage (the opening's lamp scenes) as lamps, any other as boat
   (as frames-capture labels the horsemen) */
static int kind_now(void)
{
    const IcoRegionInfo *r = ico_region_cur();
    int k;

    if (stage_no == r->stage_title) {
        return ICO_BENCH_LAMPS_PLAIN;
    }
    k = ico_bench_stage_kind(
        stage_no, ico_region_stage(ICO_BENCH_STAGE_BOAT), ico_region_stage(ICO_BENCH_STAGE_HALL43),
        ico_region_stage(ICO_BENCH_STAGE_HALL45), ico_region_stage(ICO_BENCH_STAGE_ROOM3),
        ico_region_stage(ICO_BENCH_STAGE_DEJA));
    if (k == ICO_BENCH_ROOM3 && in_play()) {
        return ICO_BENCH_PLAY3;
    }
    return k >= 0 ? k : ICO_BENCH_BOAT;
}

void window_held_picture(const struct RdPerfRecord *r)
{
    IcoHeld *h = held();
    int runs = 0;
    const int busy = window_bench_busy(&runs);

    if (!h->worstOn && h->nAt == 0) {
        return;
    }
    if (runs != s_benchRuns) {
        /* a bench run held the pump: the pictures after it (the pacer
           starting again) not counted */
        s_benchRuns = runs;
        h->guardFrame = rd_frame_number() + ICO_HELD_GUARD;
    }
    const int counts = r->presented && r->gpuValid && !busy && !in_pause() && mpegPlay == 0;
    (void)ico_held_see(h, stage_no, counts, r->frame,
                       r->presented && r->gpuValid ? r->gpuMs : -1.0);
}

/* the newest frame the renderer holds (or want while it holds it) copied:
   1 and the bytes, 0 none */
static int copy_frame(uint32_t want, void **buf, size_t *len, uint32_t *dumped, double *ms)
{
    const Uint64 t0 = SDL_GetTicksNS();
    const uint32_t frame = want != 0 && rd_frame_retained(want) ? want : rd_frame_number();

    *buf = NULL;
    *len = 0;
    *dumped = 0;
    if (!rd_frame_retained(frame) || !rd_dump_retained_frame_mem(frame, buf, len, dumped) ||
        *buf == NULL) {
        free(*buf);
        *buf = NULL;
        return 0;
    }
    *ms = (double)(SDL_GetTicksNS() - t0) / 1e6;
    return 1;
}

static void worst_take(IcoHeld *h)
{
    void *buf;
    size_t len;
    uint32_t dumped;
    double ms = 0.0;
    char why[160], how[160];
    const uint32_t rec = h->armRecFrame;

    if (stage_no != h->armStage || in_pause()) {
        ico_held_disarm(h, 0);
        return;
    }
    if (!copy_frame(rec, &buf, &len, &dumped, &ms)) {
        if ((s_said & 2u) == 0) {
            s_said |= 2u;
            fprintf(stderr,
                    "window: bench: held: stage %d: the worst picture's frame (%u) and the newest "
                    "were no longer held by the renderer or could not be copied: not kept, the "
                    "next worse picture tries again (said once)\n",
                    stage_no, rec);
        }
        ico_held_disarm(h, 1);
        return;
    }
    const int i = ico_held_slot_for(h, ICO_HELD_WORST, stage_no, len, why, sizeof(why));
    if (i < 0) {
        free(buf);
        h->notFit++;
        if ((s_said & 1u) == 0) {
            s_said |= 1u;
            fprintf(stderr,
                    "window: bench: held: stage %d's worst so far (%.2f ms, frame %u) not kept: "
                    "%s (said once; %u so far)\n",
                    stage_no, h->armScore, dumped, why, h->notFit);
        }
        ico_held_disarm(h, 0);
        return;
    }
    const double was = h->slot[i].use == ICO_HELD_WORST ? h->slot[i].scoreMs : -1.0;
    const double score = h->armScore, picture = h->armPicture;
    if (dumped == rec) {
        snprintf(how, sizeof(how), "the measured frame itself");
    } else {
        snprintf(how, sizeof(how),
                 "the newest the renderer holds, %d frames after the measured frame %u, which "
                 "had left its ring",
                 (int)(dumped - rec), rec);
    }
    ico_held_put(h, i, ICO_HELD_WORST, stage_no, kind_now(), ico_host_main_ticks(), dumped, buf,
                 len, ms, rd_frame_number(), -1);
    char repl[48] = "";
    if (was >= 0.0) {
        snprintf(repl, sizeof(repl), ", replacing %.2f ms", was);
    }
    fprintf(stderr,
            "window: bench: held: stage %d's worst so far: frame %u at Main tick %u kept (%s), "
            "its score %.2f ms (the median GPU time of %d pictures in a row; that record's own "
            "%.2f ms%s), %zu bytes copied in %.1f ms on the game thread; the records of frames "
            "up to %u not counted (copy %u of this stage; %d frames held, %zu of %u MB)\n",
            stage_no, dumped, h->slot[i].tick, how, score, ICO_HELD_RUN, picture, repl, len, ms,
            h->guardFrame, h->slot[i].copies, ico_held_count(h), h->bytes >> 20,
            ICO_HELD_BYTES >> 20);
}

static void at_take(IcoHeld *h, int a)
{
    void *buf;
    size_t len;
    uint32_t dumped;
    double ms = 0.0;
    char why[160];
    const uint32_t tick = ico_host_main_ticks();

    if (!copy_frame(0, &buf, &len, &dumped, &ms)) {
        ico_held_at_refuse(h, a, "the renderer held no frame to copy");
        fprintf(stderr,
                "window: bench: held: the moment stage %d, Main tick %u: not kept (the renderer "
                "held no frame to copy at Main tick %u)\n",
                h->at[a].stage, h->at[a].tick, tick);
        return;
    }
    const int i = ico_held_slot_for(h, ICO_HELD_AT, stage_no, len, why, sizeof(why));
    if (i < 0) {
        free(buf);
        ico_held_at_refuse(h, a, why);
        fprintf(stderr, "window: bench: held: the moment stage %d, Main tick %u: not kept: %s\n",
                h->at[a].stage, h->at[a].tick, why);
        return;
    }
    ico_held_put(h, i, ICO_HELD_AT, stage_no, kind_now(), tick, dumped, buf, len, ms,
                 rd_frame_number(), a);
    fprintf(stderr,
            "window: bench: held: the moment stage %d, Main tick %u: frame %u kept at Main tick "
            "%u, %zu bytes copied in %.1f ms on the game thread (%d frames held, %zu of %u MB)\n",
            h->at[a].stage, h->at[a].tick, dumped, tick, len, ms, ico_held_count(h), h->bytes >> 20,
            ICO_HELD_BYTES >> 20);
}

void window_held_pump(void)
{
    IcoHeld *h = held();
    int runs = 0;

    if ((!h->worstOn && h->nAt == 0) || window_bench_busy(&runs)) {
        return;
    }
    if (h->armed) {
        worst_take(h);
    }
    if (h->nAt > 0 && !in_pause()) {
        const int missedBefore = h->nAt;
        int was[ICO_HELD_AT_MAX];
        for (int i = 0; i < h->nAt; i++) {
            was[i] = h->at[i].state;
        }
        const int a = ico_held_at_due(h, stage_no, ico_host_main_ticks());
        for (int i = 0; i < missedBefore; i++) {
            if (was[i] == ICO_HELD_AT_PENDING && h->at[i].state == ICO_HELD_AT_MISSED) {
                fprintf(stderr,
                        "window: bench: held: the moment stage %d, Main tick %u: missed (%s, "
                        "more than %u ticks after it)\n",
                        h->at[i].stage, h->at[i].tick, h->at[i].why, ICO_HELD_AT_LATE);
            }
        }
        if (a >= 0) {
            at_take(h, a);
        }
    }
}

int window_held_at(const char *list, char *why, size_t n)
{
    IcoHeld *h = held();
    const int c = ico_held_at_add(h, list, why, n);

    if (c < 0) {
        return 0;
    }
    snprintf(why, n,
             "%d moment%s added (%d in all): each kept at the first picture of its stage at its "
             "Main tick or up to %u ticks later",
             c, c == 1 ? "" : "s", h->nAt, ICO_HELD_AT_LATE);
    fprintf(stderr, "window: bench: held: %s: %s\n", list, why);
    return 1;
}

int window_held_worst(char *why, size_t n)
{
    IcoHeld *h = held();

    if (!h->worstOn) {
        h->worstOn = 1;
        fprintf(stderr,
                "window: bench: held: the worst mode on for this process: each stage's slowest "
                "picture so far kept (its score the median GPU time of %d pictures in a row, the "
                "first %u pictures of a stage not counted, a stage's frame replaced by a score "
                "%.1f ms or %.0f %% higher at least %u pictures after its last copy, the records "
                "of %u frames after a copy not counted); at most %d stages, %d frames and %u MB "
                "held; nothing written until held-save\n",
                ICO_HELD_RUN, ICO_HELD_SETTLE, ICO_HELD_MARGIN_MS, ICO_HELD_MARGIN_PCT,
                ICO_HELD_GAP, ICO_HELD_GUARD, ICO_HELD_WORST_STAGES, ICO_HELD_SLOTS,
                ICO_HELD_BYTES >> 20);
    }
    snprintf(why, n, "the worst mode on: each stage's slowest picture kept until held-save");
    return 1;
}

int window_held_save(const char *dir, char *why, size_t n)
{
    IcoHeld *h = held();
    char *index;
    size_t at = 0, cap = 256u * (ICO_HELD_SLOTS + 1u), bytes = 0;
    int wrote = 0, failed = 0;
    const Uint64 t0 = SDL_GetTicksNS();

    if ((index = malloc(cap)) == NULL) {
        snprintf(why, n, "no memory for the index");
        return -1;
    }
    at += (size_t)ico_held_index_header(index, cap);
    for (int i = 0; i < ICO_HELD_SLOTS; i++) {
        IcoHeldSlot *s = &h->slot[i];
        char name[64], w[160];
        if (s->use == ICO_HELD_FREE) {
            continue;
        }
        (void)ico_held_name(h, i, name, sizeof(name));
        if (s->bytes != NULL) {
            if (ico_remote_write_atomic(dir, name, (const char *)s->bytes, s->len, w, sizeof(w)) !=
                0) {
                fprintf(stderr, "window: bench: held: %s NOT written: %s\n", name, w);
                failed++;
                continue;
            }
            wrote++;
            bytes += s->len;
            ico_held_saved(h, i);
        }
        if (s->saved && at < cap) {
            const int len =
                ico_held_index_line(h, i, ico_remote_kind_name(s->kind), index + at, cap - at);
            at = len > 0 && (size_t)len < cap - at ? at + (size_t)len : at;
        }
    }
    if (ico_remote_write_atomic(dir, HELD_INDEX, index, at, why, n) != 0) {
        free(index);
        return -1;
    }
    free(index);
    fprintf(stderr,
            "window: bench: held: held-save: %d frame%s written to remote/frames/ (%zu bytes in "
            "%.1f ms), %d failed; held.tsv lists every frame written this process\n",
            wrote, wrote == 1 ? "" : "s", bytes, (double)(SDL_GetTicksNS() - t0) / 1e6, failed);
    snprintf(why, n, "%d frames written to frames/ with frames/held.tsv%s", wrote,
             failed ? " (some failed: the log says which)" : "");
    return failed ? -1 : wrote;
}

void window_held_status(char *mode, size_t nm, char *worst, size_t nw, char *at, size_t na,
                        int *frames, unsigned *mb)
{
    const IcoHeld *h = held();

    snprintf(mode, nm, "%s",
             h->worstOn && h->nAt > 0 ? "worst+at"
             : h->worstOn             ? "worst"
             : h->nAt > 0             ? "at"
                                      : "off");
    ico_held_worst_words(h, worst, nw);
    ico_held_at_words(h, at, na);
    *frames = ico_held_count(h);
    *mb = (unsigned)((h->bytes + (1u << 20) - 1u) >> 20);
}
#endif
