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
#include "diag_host.h" /* the phone's free memory: the held bytes' bound */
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
    char flight[512];
} LiveKept;

/* the kept set (bench_live.h ico_live_place: the used places first) */
static LiveKept s_kept[ICO_LIVE_HELD];
static IcoLiveSlot s_slot[ICO_LIVE_HELD];
static int s_n;
static size_t s_bytes;
static uint32_t s_seq;
static IcoLiveCover s_cover; /* the stages seen in play since the last run */
static int s_stage = -1, s_stageTaken, s_scene, s_sceneTaken, s_coverStage = -1;
/* a picture armed and not yet taken (an armed picture passed over stays
   armed for the next one, rd_live_pic.h) */
static int s_armed;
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
            "%.0f s), every %.0f s after, at most %d taken a stage visit; in a cutscene one every "
            "%.0f s, at most %d a cutscene; %d held, their bytes at most %u MB and at most %.0f "
            "%% of the phone's free memory at the keep; when full, a picture of a stage holding "
            "none takes a place (the stage holding the most gives one up; when each holds one, "
            "the stage kept longest ago), and within a stage a picture with a mesh range written "
            "again or in a cutscene takes the place of one ranked lower; the run checks each "
            "stage's best first, the newest stage first, in at most %.0f s; each costs play the "
            "frame's copy (a tick's on the game thread, the bench's keep: 16 to 27 ms in the "
            "PowerVR phone's logs; a blended frame's on the render thread), the picture's copy "
            "out of the readback on the render thread and one copy on the GPU, each logged\n",
            ICO_LIVE_EARLY_EVERY_MS / 1000.0, ICO_LIVE_EARLY_MS / 1000.0,
            ICO_LIVE_FIRST_MS / 1000.0, ICO_LIVE_EVERY_MS / 1000.0, ICO_LIVE_PER_STAGE,
            ICO_LIVE_SCENE_EVERY_MS / 1000.0, ICO_LIVE_PER_SCENE, ICO_LIVE_HELD,
            ICO_LIVE_HELD_BYTES >> 20, ICO_LIVE_MEM_SHARE * 100.0, ICO_LIVE_CAP_MS / 1000.0);
}

int window_live_held(void)
{
    return s_n;
}

void window_live_cancel(void)
{
    rd_live_pic_cancel();
    s_armed = 0;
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

/* the held bytes' bound now: ICO_LIVE_HELD_BYTES, and ICO_LIVE_MEM_SHARE of
   the phone's free memory (ICO_LIVE_HELD_BYTES_UNREAD where it is not
   read); *availMb the free memory read (-1 not read) */
static size_t heldBound(long *availMb)
{
    long avail = 0, total = 0;
    *availMb = -1;
    if (ico_diag_device_memory(&avail, &total) != 0 || avail <= 0) {
        return ICO_LIVE_HELD_BYTES_UNREAD;
    }
    *availMb = avail / 1024;
    const double share = (double)avail * 1024.0 * ICO_LIVE_MEM_SHARE;
    return share < (double)ICO_LIVE_HELD_BYTES ? (size_t)share : (size_t)ICO_LIVE_HELD_BYTES;
}

/* the picture read: its frame's dump bytes copied while the renderer still
   holds it (the bench's keep), both held, at the place the kept set's rule
   gives it (bench_live.h ico_live_place) */
static void keep(RdLivePic *p, int stage, int scene)
{
    void *buf = NULL;
    size_t len = 0;
    uint32_t dumped = 0;
    const Uint64 t0 = SDL_GetTicksNS();
    /* the picture and the held targets' bytes it read (rd_live_held.h) */
    const size_t pic = (size_t)p->w * p->h * 4u + p->held.len;

    if (p->frameBytes != NULL) {
        /* a picture between ticks: its blended frame, copied at its record */
        buf = p->frameBytes;
        len = p->frameLen;
        dumped = p->frame;
        p->frameBytes = NULL;
    } else if (!rd_frame_retained(p->frame) ||
               !rd_dump_retained_frame_mem(p->frame, &buf, &len, &dumped) || buf == NULL) {
        notKept(p->frame, "the renderer has let its frame go or could not copy it");
        if (ico_live_count(s_slot, ICO_LIVE_HELD, stage) == 0) {
            ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_FRAME);
        }
        free(p->px);
        free(p->held.bytes);
        return;
    }
    IcoLiveSlot cand;
    memset(&cand, 0, sizeof(cand));
    cand.used = 1;
    cand.stage = stage;
    cand.scene = scene;
    cand.again = p->overlapKnown ? p->ov.writes[0] : 0u;
    cand.againOver = p->overlapKnown ? p->ov.over[0] : 0u;
    cand.seq = ++s_seq;
    long availMb = -1;
    const size_t bound = heldBound(&availMb);
    const int room = s_n < ICO_LIVE_HELD && s_bytes + len + pic <= bound;
    int how = ICO_LIVE_PLACE_NONE;
    const int at = ico_live_place(s_slot, ICO_LIVE_HELD, room, &cand, &how);
    size_t give = 0; /* the bytes of the picture it replaces */
    if (at >= 0 && at < s_n) {
        give = s_kept[at].frameLen + (size_t)s_kept[at].pic.w * s_kept[at].pic.h * 4u +
               s_kept[at].pic.held.len;
    }
    if (at < 0 || s_bytes - give + len + pic > bound) {
        const int none = ico_live_count(s_slot, ICO_LIVE_HELD, stage) == 0;
        notKept(p->frame, none || at >= 0
                              ? "over the held bytes' bound"
                              : "its stage's pictures held rank as high and the places are full");
        if (none) {
            ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_BYTES);
        }
        free(buf);
        free(p->px);
        free(p->held.bytes);
        return;
    }
    char instead[320] = "";
    if (at < s_n) {
        const IcoLiveSlot old = s_slot[at];
        snprintf(instead, sizeof(instead), ", in place of frame %u's (stage %d, rank %d): %s",
                 s_kept[at].pic.frame, old.stage, ico_live_rank(&old), ico_live_place_words(how));
        free(s_kept[at].frame);
        free(s_kept[at].pic.px);
        free(s_kept[at].pic.held.bytes);
        s_bytes -= give;
        s_slot[at].used = 0;
        if (ico_live_count(s_slot, ICO_LIVE_HELD, old.stage) == 0) {
            ico_live_cover_lost(&s_cover, old.stage, ICO_LIVE_LOST_GAVE_WAY);
        }
    } else {
        s_n++;
    }
    LiveKept *k = &s_kept[at];
    memset(k, 0, sizeof(*k));
    k->frame = buf;
    k->frameLen = len;
    k->pic = *p;
    s_slot[at] = cand;
    s_bytes += len + pic;
    ico_live_cover_lost(&s_cover, stage, ICO_LIVE_LOST_NONE); /* it holds one */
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
    char heldWords[192];
    if (p->held.why != NULL) {
        snprintf(heldWords, sizeof(heldWords), "; its held targets' bytes not kept: %s",
                 p->held.why);
    } else if (p->held.n > 0) {
        snprintf(heldWords, sizeof(heldWords),
                 "; %d held target%s bytes kept with it (%s first, %zu KB, %.2f ms copying them "
                 "out)",
                 p->held.n, p->held.n == 1 ? "'s" : "s'", rd_live_held_name(p->held.e[0].slot),
                 p->held.len >> 10, p->held.copyMs);
    } else {
        heldWords[0] = '\0';
    }
    char freeWords[64];
    if (availMb >= 0) {
        snprintf(freeWords, sizeof(freeWords), "the phone's free memory %ld MB", availMb);
    } else {
        snprintf(freeWords, sizeof(freeWords), "the phone's free memory not read");
    }
    fprintf(stderr,
            "window: bench: live check: kept picture %d of at most %d: frame %u (stage %d%s, "
            "replay %u%s), %ux%u, read %u pictures later (%.1f ms after its record); %.2f ms on "
            "the render thread copying it out, %.1f ms on the game thread for the frame's %zu "
            "bytes%s; rank %d%s; held %zu MB of at most %zu MB (%s); in flight: %s\n",
            s_n, ICO_LIVE_HELD, dumped, stage, scene ? ", a cutscene" : "", p->replay, between,
            p->w, p->h, p->recycles, p->afterMs, p->copyMs, (double)(SDL_GetTicksNS() - t0) / 1e6,
            len, heldWords, ico_live_rank(&cand), instead, s_bytes >> 20, bound >> 20, freeWords,
            k->flight);
}

void window_live_pump(int stage, int inMenu, int scene)
{
    if (!WINDOW_BENCH_DEFAULT) {
        return;
    }
    const Uint64 now = SDL_GetTicksNS();
    RdLivePic p;
    if (rd_live_pic_take(&p) == 1) {
        s_armed = 0;
        keep(&p, s_stage, s_scene); /* drawn a few pictures ago: the stage then */
    }
    if (stage != s_stage) {
        if (s_armed && s_stage >= 0 && ico_live_count(s_slot, ICO_LIVE_HELD, s_stage) == 0) {
            /* left with its armed picture passed over every time (it stays
               armed for the next stage's) */
            ico_live_cover_lost(&s_cover, s_stage, ICO_LIVE_LOST_PASSED);
        }
        s_stage = stage;
        s_stageSince = now;
        s_stageTaken = 0;
        s_lastArm = 0;
    }
    scene = scene != 0;
    if (scene != s_scene) {
        s_scene = scene;
        s_sceneSince = now;
        s_sceneTaken = 0;
        s_lastArm = 0;
    }
    if (inMenu) {
        return;
    }
    if (stage != s_coverStage) {
        s_coverStage = stage;
        (void)ico_live_cover_seen(&s_cover, stage); /* a stage seen in play */
    }
    if (rd_live_pic_busy()) {
        return;
    }
    const double sinceStage = (double)(now - s_stageSince) / 1e6;
    const double sinceScene = (double)(now - s_sceneSince) / 1e6;
    const double sinceArm = s_lastArm ? (double)(now - s_lastArm) / 1e6 : -1.0;
    const int due = s_scene ? ico_live_due_scene(sinceScene, sinceArm, s_sceneTaken)
                            : ico_live_due(sinceStage, sinceArm, s_stageTaken);
    if (due && rd_live_pic_arm()) {
        s_lastArm = now;
        s_armed = 1;
        /* the takes' bounds count arms: the hitch is paid at the take,
           kept or not */
        s_stageTaken++;
        s_sceneTaken += s_scene;
    }
}

void window_live_run(const char *tmpPath, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    RdBenchLiveSample smp[ICO_LIVE_HELD];
    int order[ICO_LIVE_HELD];
    RdBenchLiveOut out;

    rd_live_pic_cancel();
    s_armed = 0;
    if (s_n == 0) {
        return;
    }
    /* each stage's best first, the newest stage first (ico_live_order): the
       check's time bound cuts the stages' second pictures first */
    const int n = ico_live_order(s_slot, s_n, order);
    for (int j = 0; j < n && cfg != NULL; j++) {
        const LiveKept *k = &s_kept[order[j]];
        memset(&smp[j], 0, sizeof(smp[j]));
        smp[j].frameBytes = k->frame;
        smp[j].frameLen = k->frameLen;
        smp[j].number = k->pic.frame;
        smp[j].replay = k->pic.replay;
        smp[j].stage = s_slot[order[j]].stage;
        smp[j].px = k->pic.px;
        smp[j].w = k->pic.w;
        smp[j].h = k->pic.h;
        smp[j].flight = k->flight;
        smp[j].between = k->pic.between;
        smp[j].alpha = k->pic.alpha;
        smp[j].next = k->pic.nextKnown ? &k->pic.next : NULL;
        smp[j].held = &k->pic.held;
    }
    if (cfg != NULL) {
        (void)rd_bench_live_run(smp, n, tmpPath, NULL, &s_cover, cfg, cb, &out);
    } else {
        fprintf(stderr,
                "window: bench: live check: %d picture%s held not compared: the bench "
                "stopped before them\n",
                s_n, s_n == 1 ? "" : "s");
    }
    for (int i = 0; i < s_n; i++) {
        free(s_kept[i].frame);
        free(s_kept[i].pic.px);
        free(s_kept[i].pic.held.bytes);
        memset(&s_kept[i], 0, sizeof(s_kept[i]));
        memset(&s_slot[i], 0, sizeof(s_slot[i]));
    }
    s_n = 0;
    s_bytes = 0;
    s_seq = 0;
    s_stageTaken = 0; /* a stage's takes anew after a run */
    s_sceneTaken = 0;
    ico_live_cover_reset(&s_cover);
    s_coverStage = -1; /* the stage play goes on in is seen again */
}
#endif
