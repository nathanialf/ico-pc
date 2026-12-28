/* rd_live_pic.c: the live picture check's picture (rd_live_pic.h). */
#include "rd_live_pic.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "rd_internal.h"
#include "rd_present_scene.h"
#include "rd_thread.h"

/* armed by any thread; the copy's state is the replaying thread's */
static int s_armed;
static void copyCancelJoin(void);

static struct {
    RhiBuffer buf;
    int pending;
    uint32_t slot, w, h, frame, replay, recycles;
    uint32_t guard; /* Full pixel's guard columns a side (rd_read_display leaves them out) */
    double t0;
    uint64_t uploadBytes;
    uint32_t meshUploads, textureUploads;
    int wide;
    /* a picture between ticks: its blended frame's dump, copied at its
       record (rd_live_pic.h), its alpha and the copy's time */
    void *frameBytes;
    size_t frameLen;
    float alpha;
    bool between, keep;
    double dumpMs;
    /* the held targets' copies after DISPLAY's in the buffer (bytes not
       yet read: their offsets into the buffer, the entries' own offsets
       given at the read), or why none */
    RdLiveHeld held;
    uint32_t heldAt[RD_LIVE_HELD_MAX];
} s_c;

/* the frame the replaying thread draws now and its alpha (rd_perf.c
   rd__perf_begin and rd__perf_end: the replay's own thread) */
static const RdFrame *s_frame;
static float s_frameAlpha;

void rd__live_pic_frame(const RdFrame *f, float alpha)
{
    s_frame = f;
    s_frameAlpha = alpha;
}

/* the picture read, until taken */
static RdLivePic s_ready;
static int s_readyFlag;
static const char *s_passedWhy = "";
static unsigned s_passed;

bool rd_live_pic_arm(void)
{
    if (!g_rd.hasDevice) {
        return false;
    }
    __atomic_store_n(&s_armed, 1, __ATOMIC_RELEASE);
    return true;
}

bool rd_live_pic_arm_keep(void)
{
    if (!g_rd.hasDevice) {
        return false;
    }
    __atomic_store_n(&s_armed, 2, __ATOMIC_RELEASE);
    return true;
}

void rd_live_pic_cancel(void)
{
    __atomic_store_n(&s_armed, 0, __ATOMIC_RELEASE);
    (void)rd_thread_drain(); /* no replay reads the copy's state now */
    copyCancelJoin();        /* a copy running: its picture handed over, freed below */
    s_c.pending = 0;         /* its buffer goes with its slot's read: let go here */
    free(s_c.frameBytes);
    s_c.frameBytes = NULL;
    free(s_c.held.bytes);
    memset(&s_c.held, 0, sizeof(s_c.held));
    if (s_c.buf.id) {
        rhi_destroy_buffer(s_c.buf); /* waits for the frames in flight (rhi.h) */
        s_c.buf = (RhiBuffer){0};
    }
    if (__atomic_load_n(&s_readyFlag, __ATOMIC_ACQUIRE)) {
        free(s_ready.px);
        free(s_ready.frameBytes);
        free(s_ready.held.bytes);
        memset(&s_ready, 0, sizeof(s_ready));
        __atomic_store_n(&s_readyFlag, 0, __ATOMIC_RELEASE);
    }
}

bool rd_live_pic_finish(void)
{
    (void)rd_thread_drain(); /* no replay reads the copy's state now */
    copyCancelJoin();        /* a copy running: waited for, its picture handed over */
    return __atomic_load_n(&s_readyFlag, __ATOMIC_ACQUIRE) != 0;
}

int rd_live_pic_take(RdLivePic *out)
{
    if (!__atomic_load_n(&s_readyFlag, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    *out = s_ready;
    memset(&s_ready, 0, sizeof(s_ready));
    __atomic_store_n(&s_readyFlag, 0, __ATOMIC_RELEASE);
    return 1;
}

bool rd_live_pic_busy(void)
{
    return __atomic_load_n(&s_armed, __ATOMIC_ACQUIRE) != 0 ||
           __atomic_load_n(&s_c.pending, __ATOMIC_ACQUIRE) != 0;
}

const char *rd_live_pic_passed(unsigned *count)
{
    if (count) {
        *count = s_passed;
    }
    return s_passedWhy;
}

/* an armed picture passed over: the next one is tried */
static void pass(const char *why)
{
    s_passedWhy = why;
    s_passed++;
}

/* the held targets the picture's frame reads (rd_live_held.h): their
   places after DISPLAY's pic bytes in the readback; the buffer's size */
static uint64_t heldLayout(uint64_t pic)
{
    memset(&s_c.held, 0, sizeof(s_c.held));
    RdLiveHeldPlan plan[RD_LIVE_HELD_MAX];
    const char *why = NULL;
    const int n = s_frame ? rd_live_held_plan(s_frame, plan, RD_LIVE_HELD_MAX, &why) : -1;
    if (n < 0) {
        s_c.held.why = s_frame ? why : "its frame not known at its record";
        return pic;
    }
    uint64_t at = (pic + 255u) & ~(uint64_t)255u, len = 0;
    for (int k = 0; k < n; k++) {
        const RdTargetRec *h = rd__target_rec(plan[k].held);
        if (!h || !h->live || !h->color.id || h->colorState == RHI_STATE_UNDEFINED ||
            (h->format != RHI_FMT_RGBA8_UNORM && h->format != RHI_FMT_RGBA8_UINT)) {
            memset(&s_c.held, 0, sizeof(s_c.held));
            s_c.held.why = "a held target not drawn or not of a four-byte format at its record";
            return pic;
        }
        RdLiveHeldEntry *e = &s_c.held.e[k];
        e->slot = rd_live_held_slot(plan[k].held);
        e->alsoSlot = plan[k].also ? rd_live_held_slot(plan[k].also) : RD_LIVE_HELD_NONE;
        e->w = h->tw;
        e->h = h->th;
        e->offset = (uint32_t)len; /* into the kept bytes, packed in 256-byte steps */
        s_c.heldAt[k] = (uint32_t)at;
        const uint64_t sz = ((uint64_t)h->tw * h->th * 4u + 255u) & ~(uint64_t)255u;
        at += sz;
        len += sz;
    }
    s_c.held.n = n;
    s_c.held.len = (size_t)len;
    return n > 0 ? at : pic;
}

/* their copies into the readback, in the present's list after the scene's
   lists: no command of the frame after its head writes them (the plan) */
static void heldCopies(RhiCommandList cl)
{
    for (int k = 0; k < s_c.held.n; k++) {
        const RdLiveHeldEntry *e = &s_c.held.e[k];
        RdTargetRec *h = rd__target_rec(rd_live_held_id(e->slot));
        if (!h || !h->live || h->tw != e->w || h->th != e->h) {
            /* made again since the layout: none kept */
            memset(&s_c.held, 0, sizeof(s_c.held));
            s_c.held.why = "a held target made again before its copy";
            return;
        }
        const RhiState was = h->colorState;
        rd__transition(cl, h->color, &h->colorState, RHI_STATE_COPY_SRC);
        rhi_cmd_copy_texture_to_buffer(cl, h->color, RHI_ASPECT_COLOR, (RhiRect){0, 0, e->w, e->h},
                                       s_c.buf, s_c.heldAt[k], e->w * 4u);
        rd__transition(cl, h->color, &h->colorState, was);
    }
}

void rd__live_pic_record(RhiCommandList cl)
{
    const int armed = __atomic_load_n(&s_armed, __ATOMIC_ACQUIRE);
    if (!armed || s_c.pending || !cl.id) {
        return;
    }
    if (g_rdPerf.frame >= RD_LIVE_PIC_BENCH_BASE) {
        return; /* a bench replay: not play's */
    }
    if (g_rdPerf.keep && armed != 2) {
        pass("a keep frame (its picture is the tick's before it, drawn over)");
        return;
    }
    if (g_rdPerf.interpolated && s_frame == NULL) {
        pass("a picture between ticks whose blended frame is not known here");
        return;
    }
    if (g_rdPerf.pipelineCreates || g_rdPerf.vuPreFallbacks) {
        pass("a pipeline made in its replay or a VU draw left to the old path");
        return;
    }
    if (rhi_backend() != RHI_BACKEND_VULKAN) {
        pass("not offered: the copy without a wait is the Vulkan backend's");
        __atomic_store_n(&s_armed, 0, __ATOMIC_RELEASE);
        return;
    }
    /* The reduction not drawn (rd_present_scene.c): DISPLAY is owed from
       SCENE and holds an older picture, and the present would read SCENE.
       The quiet redraw reads its DISPLAY drawn on demand from SCENE
       (rd__read_target), the bytes the reduction stores, so this picture's
       DISPLAY is drawn from SCENE the same way here, in the present's list
       before the copy: the copy holds what SCENE holds now, and the present
       reads that DISPLAY (within the present from SCENE's two levels of
       its picture).  (This replaces a pass over such pictures that tested
       presentSceneShown, which the present sets only after this record:
       the copy took the older DISPLAY.) */
    if (rd__present_scene_owed() && !rd__present_scene_draw(cl, RD_PS_WHY_READBACK)) {
        pass("DISPLAY owed from SCENE and not drawn from it");
        return;
    }
    RdTargetRec *t = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (!t || !t->color.id || t->tw == 0 || t->th == 0 || t->colorState == RHI_STATE_UNDEFINED) {
        pass("DISPLAY not drawn");
        return;
    }
    /* a picture between ticks: the frame it drew is the blended copy, which
       the next picture replaces, so its dump is copied now (the same writer
       as F12's blended dump: it loads again as an ordinary frame and draws
       as drawn), on this thread inside the picture's walk: timed */
    void *bytes = NULL;
    size_t len = 0;
    double d0 = 0.0;
    if (g_rdPerf.interpolated) {
        d0 = rd__now_ms();
        if (!rd__dump_frame_mem_of(s_frame, &bytes, &len) || bytes == NULL) {
            free(bytes);
            pass("its blended frame could not be copied");
            return;
        }
        d0 = rd__now_ms() - d0;
    }
    const uint64_t pic = (uint64_t)t->tw * t->th * 4u;
    const uint64_t need = heldLayout(pic);
    s_c.buf = rhi_create_buffer(&(RhiBufferDesc){need, RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                 RHI_MEM_READBACK, "rd live picture"});
    if (!s_c.buf.id) {
        free(bytes);
        pass("no memory for its readback");
        return;
    }
    free(s_c.frameBytes);
    s_c.frameBytes = bytes;
    s_c.frameLen = len;
    s_c.between = g_rdPerf.interpolated != 0;
    s_c.alpha = s_c.between ? s_frameAlpha : 1.0f;
    s_c.dumpMs = d0;
    s_c.keep = g_rdPerf.keep != 0;
    const RhiState was = t->colorState;
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rhi_cmd_copy_texture_to_buffer(cl, t->color, RHI_ASPECT_COLOR, (RhiRect){0, 0, t->tw, t->th},
                                   s_c.buf, 0, t->tw * 4u);
    rd__transition(cl, t->color, &t->colorState, was); /* the present finds it as it was */
    heldCopies(cl);
    __atomic_store_n(&s_armed, 0, __ATOMIC_RELEASE);
    s_c.pending = 1;
    s_c.slot = rhi_frame_slot();
    s_c.w = t->tw;
    s_c.h = t->th;
    s_c.guard = t->ox > 0.0f && t->tw > 2u * RD_FULL_PIXEL_GUARD ? RD_FULL_PIXEL_GUARD : 0u;
    s_c.frame = g_rdPerf.frame;
    s_c.replay = g_rdPerf.replay;
    s_c.recycles = 0;
    s_c.t0 = rd__now_ms();
    s_c.uploadBytes = g_rdPerf.uploadBytes;
    s_c.meshUploads = g_rdPerf.meshUploads;
    s_c.textureUploads = g_rdPerf.textureUploads;
    s_c.wide = rhi_limits()->wideBarriers ? 1 : 0;
}

/* the flicker watch's hooks (rd_live_pic.h), NULL off */
static const RdLivePicWatch *s_watch;

void rd__live_pic_watch(const RdLivePicWatch *w)
{
    __atomic_store_n(&s_watch, w, __ATOMIC_RELEASE);
}

void rd__live_pic_scene_end(RhiCommandList cl)
{
    const RdLivePicWatch *w = __atomic_load_n(&s_watch, __ATOMIC_ACQUIRE);
    if (w != NULL && w->record != NULL) {
        w->record(cl);
    }
}

void rd__live_pic_pieces(const RdPerfPass *p, uint32_t n)
{
    const RdLivePicWatch *w = __atomic_load_n(&s_watch, __ATOMIC_ACQUIRE);
    if (w != NULL && w->pieces != NULL) {
        w->pieces(p, n);
    }
}

/* The copy out of the readback runs on a thread of its own (rd live copy),
 * not on the replaying thread: 3040x1440 of RGBA8 out of the phone's
 * uncached readback memory took 30-54 ms there, inside a replay after its
 * slot fence and before its walk, so the GPU went without its next picture
 * that long, 1 to 7 times a cutscene block (docs/port/evidence/pacing/pace9/).
 * The replaying thread maps the buffer and reads what must be read at the
 * recycle (the gap figures, the next replay's rewrites); the copy thread
 * makes the picture's bytes; a later recycle (or the cancel) joins it, lets
 * the buffer go and hands the picture over.  The picture stays pending
 * until then, so no other is armed or recorded meanwhile. */
static struct {
    SDL_Thread *thread;
    int state; /* 0 none, 1 copying, 2 copied (the copy thread's release) */
    const uint8_t *src;
    uint8_t *px;
    RdLivePic p; /* the figures read at the recycle */
} s_cp;

static void copyOut(void)
{
    const double c0 = rd__now_ms();
    const uint32_t g = s_c.guard, w = s_c.w - 2u * g;
    const size_t n = (size_t)w * s_c.h * 4u;
    const uint8_t *src = s_cp.src;
    uint8_t *px = src ? malloc(n) : NULL;
    if (px) {
        /* the picture rd_read_display gives (Full pixel's guard columns
           left out), so the quiet redraw's read compares byte for byte */
        for (uint32_t y = 0; y < s_c.h; y++) {
            memcpy(px + (size_t)y * w * 4u, src + ((size_t)y * s_c.w + g) * 4u, (size_t)w * 4u);
        }
    }
    /* the held targets' bytes (rd_live_held.h), packed as the entries say */
    const double h0 = rd__now_ms();
    if (px && src && s_c.held.n > 0) {
        s_c.held.bytes = malloc(s_c.held.len);
        if (!s_c.held.bytes) {
            memset(&s_c.held, 0, sizeof(s_c.held));
            s_c.held.why = "no memory for the held targets' bytes";
        }
        for (int k = 0; s_c.held.bytes && k < s_c.held.n; k++) {
            const RdLiveHeldEntry *e = &s_c.held.e[k];
            memcpy(s_c.held.bytes + e->offset, src + s_c.heldAt[k], (size_t)e->w * e->h * 4u);
        }
    }
    s_c.held.copyMs = rd__now_ms() - h0;
    s_cp.px = px;
    s_cp.p.copyMs = rd__now_ms() - c0;
}

static int copyMain(void *unused)
{
    (void)unused;
    copyOut();
    __atomic_store_n(&s_cp.state, 2, __ATOMIC_RELEASE);
    return 0;
}

/* the copy joined (wait: until it ends; else only once it has), the buffer
   let go and the picture handed over; false while it still runs */
static bool copyJoin(bool wait)
{
    if (s_cp.state == 0) {
        return true;
    }
    if (!wait && __atomic_load_n(&s_cp.state, __ATOMIC_ACQUIRE) != 2) {
        return false;
    }
    if (s_cp.thread) {
        SDL_WaitThread(s_cp.thread, NULL);
        s_cp.thread = NULL;
    }
    s_cp.state = 0;
    rhi_destroy_buffer(s_c.buf); /* deferred past the frames in flight (rhi.h) */
    s_c.buf = (RhiBuffer){0};
    __atomic_store_n(&s_c.pending, 0, __ATOMIC_RELEASE);
    uint8_t *px = s_cp.px;
    s_cp.px = NULL;
    s_c.w -= 2u * s_c.guard;
    if (!px) {
        free(s_c.frameBytes);
        s_c.frameBytes = NULL;
        free(s_c.held.bytes);
        memset(&s_c.held, 0, sizeof(s_c.held));
        pass("its readback could not be read");
        return true;
    }
    RdLivePic p = s_cp.p;
    const char *fake = getenv("ICO_RD_LIVE_FAKE");
    if (fake && strcmp(fake, "1") == 0 && s_c.w >= 3u * RD_LIVE_PIC_FAKE_SIDE &&
        s_c.h >= 3u * RD_LIVE_PIC_FAKE_SIDE) {
        /* the tests' fake: a block inverted, as a picture drawn wrong */
        const uint32_t x0 = s_c.w / 3u, y0 = s_c.h / 3u;
        for (uint32_t y = y0; y < y0 + RD_LIVE_PIC_FAKE_SIDE; y++) {
            uint8_t *row = px + ((size_t)y * s_c.w + x0) * 4u;
            for (uint32_t i = 0; i < RD_LIVE_PIC_FAKE_SIDE * 4u; i++) {
                row[i] = (uint8_t)(i % 4u == 3u ? row[i] : 255u - row[i]);
            }
        }
        p.fake = true;
    }
    p.px = px;
    p.w = s_c.w;
    p.h = s_c.h;
    p.frameBytes = s_c.frameBytes;
    p.frameLen = s_c.frameLen;
    p.held = s_c.held;
    memset(&s_c.held, 0, sizeof(s_c.held));
    s_c.frameBytes = NULL;
    if (__atomic_load_n(&s_readyFlag, __ATOMIC_ACQUIRE)) {
        free(px); /* one not taken yet: this one is dropped (the taker owns s_ready) */
        free(p.frameBytes);
        free(p.held.bytes);
        pass("the picture before it not taken yet");
        return true;
    }
    s_ready = p;
    __atomic_store_n(&s_readyFlag, 1, __ATOMIC_RELEASE);
    return true;
}

static void copyCancelJoin(void)
{
    (void)copyJoin(true);
}

void rd__live_pic_collect(uint32_t slot)
{
    const RdLivePicWatch *watch = __atomic_load_n(&s_watch, __ATOMIC_ACQUIRE);
    if (watch != NULL && watch->collect != NULL) {
        watch->collect(slot); /* the watch's reduce of this slot's picture (rd_live_flick.h) */
    }
    if (!s_c.pending || !copyJoin(false) || !s_c.pending) {
        return;
    }
    if (slot != s_c.slot) {
        s_c.recycles++;
        return;
    }
    const double c0 = rd__now_ms();
    RdLivePic *p = &s_cp.p;
    memset(p, 0, sizeof(*p));
    p->frame = s_c.frame;
    p->replay = s_c.replay;
    p->recycles = s_c.recycles + 1u;
    p->afterMs = c0 - s_c.t0;
    p->overlapKnown = rd_overlap_now(s_c.replay, &p->ov);
    /* read at the recycle of its slot: the next replay's uploads made, the
       one after it not begun (it waited for this picture's slot) */
    p->nextKnown = rd__arena_rewrites_of(s_c.replay + 1u, &p->next);
    p->uploadBytes = s_c.uploadBytes;
    p->meshUploads = s_c.meshUploads;
    p->textureUploads = s_c.textureUploads;
    p->wideScopes = s_c.wide;
    p->between = s_c.between;
    p->alpha = s_c.alpha;
    p->dumpMs = s_c.dumpMs;
    p->keep = s_c.keep;
    s_cp.src = rhi_map_buffer(s_c.buf);
    s_cp.px = NULL;
    s_cp.state = 1;
    s_cp.thread = s_cp.src ? SDL_CreateThread(copyMain, "rd live copy", NULL) : NULL;
    if (!s_cp.thread) {
        copyOut(); /* no thread (or nothing mapped): here, as before */
        s_cp.state = 2;
        (void)copyJoin(true);
    }
}
