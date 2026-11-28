/*
 * port/platform/window_live.c
 *
 * A release candidate's live picture check, the window's side
 * (window_live.h).  Nothing here is compiled unless ICO_RC_TOOLS is on and
 * the target is Android.
 */
#include "window_live.h"

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bench_live.h"
#include "rd.h"
#include "rd_bench_live.h"
#include "rd_live_pic.h"

#ifndef WINDOW_BENCH_DEFAULT
#define WINDOW_BENCH_DEFAULT 1 /* window_bench.c's */
#endif

typedef struct LiveKept {
    void *frame;
    size_t frameLen;
    RdLivePic pic;
    int stage;
    char flight[512];
} LiveKept;

static LiveKept s_kept[ICO_LIVE_HELD];
static int s_n;
static size_t s_bytes;
static int s_stage = -1, s_stageHeld, s_scene, s_sceneHeld;
static Uint64 s_stageSince, s_lastArm, s_sceneSince;
static unsigned s_notKept;

void window_live_start(void)
{
    if (!WINDOW_BENCH_DEFAULT) {
        return;
    }
    fprintf(stderr,
            "window: bench: live check: on (a release candidate): in play a picture (a tick's own, "
            "or one between ticks with the blended frame it drew) is read back as play drew it, "
            "its DISPLAY target (the picture the present scales: this build cannot read the "
            "screen's image), copied in its present's list and read at its frame slot's recycle "
            "with no wait, and its frame kept; at the next title or pause each is drawn again "
            "quietly (the threads idle, the GPU drained) and the two compared, and where the "
            "native draw is on drawn once more with it held (the reference path) and held to the "
            "native draw's gate. One every %.0f s in a stage's first %.0f s (not in its first "
            "%.0f s), every %.0f s after, at most %d a stage visit; in a cutscene one every %.0f "
            "s, at most %d a cutscene; %d held (%u MB); each costs play the frame's copy (a "
            "tick's on the game thread, the bench's keep: 16 to 27 ms in the PowerVR phone's "
            "logs; a blended frame's on the render thread), the picture's copy out of the "
            "readback on the render thread and one copy on the GPU, each logged\n",
            ICO_LIVE_EARLY_EVERY_MS / 1000.0, ICO_LIVE_EARLY_MS / 1000.0,
            ICO_LIVE_FIRST_MS / 1000.0, ICO_LIVE_EVERY_MS / 1000.0, ICO_LIVE_PER_STAGE,
            ICO_LIVE_SCENE_EVERY_MS / 1000.0, ICO_LIVE_PER_SCENE, ICO_LIVE_HELD,
            ICO_LIVE_HELD_BYTES >> 20);
}

int window_live_held(void)
{
    return s_n;
}

void window_live_cancel(void)
{
    rd_live_pic_cancel();
}

static void notKept(uint32_t frame, const char *why)
{
    if (s_notKept++ < 8u || s_notKept % 100u == 0) {
        fprintf(stderr,
                "window: bench: live check: the picture of frame %u not kept: %s (%u so "
                "far)\n",
                frame, why, s_notKept);
    }
}

/* the picture read: its frame's dump bytes copied while the renderer still
   holds it (the bench's keep), both held */
static void keep(RdLivePic *p, int stage)
{
    void *buf = NULL;
    size_t len = 0;
    uint32_t dumped = 0;
    const Uint64 t0 = SDL_GetTicksNS();
    const size_t pic = (size_t)p->w * p->h * 4u;

    if (s_n >= ICO_LIVE_HELD) {
        notKept(p->frame, "the pictures held are at their bound");
        free(p->px);
        free(p->frameBytes);
        return;
    }
    if (p->frameBytes != NULL) {
        /* a picture between ticks: its blended frame, copied at its record */
        buf = p->frameBytes;
        len = p->frameLen;
        dumped = p->frame;
        p->frameBytes = NULL;
    } else if (!rd_frame_retained(p->frame) ||
               !rd_dump_retained_frame_mem(p->frame, &buf, &len, &dumped) || buf == NULL) {
        notKept(p->frame, "the renderer no longer holds its frame or could not copy it");
        free(p->px);
        return;
    }
    if (s_bytes + len + pic > ICO_LIVE_HELD_BYTES) {
        notKept(p->frame, "over the held bytes' bound");
        free(buf);
        free(p->px);
        return;
    }
    LiveKept *k = &s_kept[s_n++];
    memset(k, 0, sizeof(*k));
    k->frame = buf;
    k->frameLen = len;
    k->pic = *p;
    k->stage = stage;
    s_bytes += len + pic;
    s_stageHeld++;
    s_sceneHeld += s_scene;
    IcoLiveFlight fl;
    memset(&fl, 0, sizeof(fl));
    fl.known = p->overlapKnown;
    fl.beforeAtRecord = p->ov.beforeAtRecord;
    fl.beforeAtSubmit = p->ov.beforeAtSubmit;
    for (int i = 0; i < 3; i++) {
        fl.writes[i] = p->ov.writes[i];
        fl.over[i] = p->ov.over[i];
        fl.bytes[i] = p->ov.bytes[i];
        fl.gapMs[i] = p->ov.gapMs[i];
    }
    fl.uploadKB = p->uploadBytes / 1024u;
    fl.wideScopes = p->wideScopes;
    (void)ico_live_flight_text(k->flight, sizeof(k->flight), &fl);
    char between[128] = "";
    if (p->between) {
        snprintf(between, sizeof(between),
                 ", between ticks at alpha %.4f (its blended frame copied on the render thread in "
                 "%.1f ms)",
                 (double)p->alpha, p->dumpMs);
    }
    fprintf(stderr,
            "window: bench: live check: kept picture %d of at most %d: frame %u (stage %d%s, "
            "replay %u%s), %ux%u, read %u pictures later (%.1f ms after its record); %.2f ms on "
            "the render thread copying it out, %.1f ms on the game thread for the frame's %zu "
            "bytes; in flight: %s\n",
            s_n, ICO_LIVE_HELD, dumped, stage, s_scene ? ", a cutscene" : "", p->replay, between,
            p->w, p->h, p->recycles, p->afterMs, p->copyMs, (double)(SDL_GetTicksNS() - t0) / 1e6,
            len, k->flight);
}

void window_live_pump(int stage, int inMenu, int scene)
{
    if (!WINDOW_BENCH_DEFAULT) {
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    RdLivePic p;
    if (rd_live_pic_take(&p) == 1) {
        keep(&p, s_stage);
    }
    if (stage != s_stage) {
        s_stage = stage;
        s_stageSince = now;
        s_stageHeld = 0;
        s_lastArm = 0;
    }
    scene = scene != 0;
    if (scene != s_scene) {
        s_scene = scene;
        s_sceneSince = now;
        s_sceneHeld = 0;
        s_lastArm = 0;
    }
    if (inMenu || rd_live_pic_busy()) {
        return;
    }
    const double sinceStage = (double)(now - s_stageSince) / 1e6;
    const double sinceScene = (double)(now - s_sceneSince) / 1e6;
    const double sinceArm = s_lastArm ? (double)(now - s_lastArm) / 1e6 : -1.0;
    const int due = s_scene ? ico_live_due_scene(sinceScene, sinceArm, s_n, s_sceneHeld)
                            : ico_live_due(sinceStage, sinceArm, s_n, s_stageHeld);
    if (due && rd_live_pic_arm()) {
        s_lastArm = now;
    }
}

void window_live_run(const char *tmpPath, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    RdBenchLiveSample smp[ICO_LIVE_HELD];
    RdBenchLiveOut out;

    rd_live_pic_cancel();
    if (s_n == 0) {
        return;
    }
    for (int i = 0; i < s_n && cfg != NULL; i++) {
        memset(&smp[i], 0, sizeof(smp[i]));
        smp[i].frameBytes = s_kept[i].frame;
        smp[i].frameLen = s_kept[i].frameLen;
        smp[i].number = s_kept[i].pic.frame;
        smp[i].replay = s_kept[i].pic.replay;
        smp[i].stage = s_kept[i].stage;
        smp[i].px = s_kept[i].pic.px;
        smp[i].w = s_kept[i].pic.w;
        smp[i].h = s_kept[i].pic.h;
        smp[i].flight = s_kept[i].flight;
        smp[i].between = s_kept[i].pic.between;
        smp[i].alpha = s_kept[i].pic.alpha;
        smp[i].next = s_kept[i].pic.nextKnown ? &s_kept[i].pic.next : NULL;
    }
    if (cfg != NULL) {
        (void)rd_bench_live_run(smp, s_n, tmpPath, NULL, cfg, cb, &out);
    } else {
        fprintf(stderr,
                "window: bench: live check: %d picture%s held not compared: the bench "
                "stopped before them\n",
                s_n, s_n == 1 ? "" : "s");
    }
    for (int i = 0; i < s_n; i++) {
        free(s_kept[i].frame);
        free(s_kept[i].pic.px);
        memset(&s_kept[i], 0, sizeof(s_kept[i]));
    }
    s_n = 0;
    s_bytes = 0;
    s_stageHeld = 0; /* a stage's quota anew after a run */
    s_sceneHeld = 0;
}
#endif
