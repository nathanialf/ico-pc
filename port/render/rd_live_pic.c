/* rd_live_pic.c: the live picture check's picture (rd_live_pic.h). */
#include "rd_live_pic.h"

#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_thread.h"

/* armed by any thread; the copy's state is the replaying thread's */
static int s_armed;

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
    bool between;
    double dumpMs;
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

void rd_live_pic_cancel(void)
{
    __atomic_store_n(&s_armed, 0, __ATOMIC_RELEASE);
    (void)rd_thread_drain(); /* no replay reads the copy's state now */
    s_c.pending = 0;         /* its buffer goes with its slot's read: let go here */
    free(s_c.frameBytes);
    s_c.frameBytes = NULL;
    if (s_c.buf.id) {
        rhi_destroy_buffer(s_c.buf); /* waits for the frames in flight (rhi.h) */
        s_c.buf = (RhiBuffer){0};
    }
    if (__atomic_load_n(&s_readyFlag, __ATOMIC_ACQUIRE)) {
        free(s_ready.px);
        free(s_ready.frameBytes);
        memset(&s_ready, 0, sizeof(s_ready));
        __atomic_store_n(&s_readyFlag, 0, __ATOMIC_RELEASE);
    }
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

void rd__live_pic_record(RhiCommandList cl)
{
    if (!__atomic_load_n(&s_armed, __ATOMIC_ACQUIRE) || s_c.pending || !cl.id) {
        return;
    }
    if (g_rdPerf.frame >= RD_LIVE_PIC_BENCH_BASE) {
        return; /* a bench replay: not play's */
    }
    if (g_rdPerf.keep) {
        pass("a keep frame (its picture is the tick's before it, drawn over)");
        return;
    }
    if (g_rdPerf.interpolated && s_frame == NULL) {
        pass("a picture between ticks whose blended frame is not known here");
        return;
    }
    if (g_rdPerf.presentSceneShown) {
        pass("presented from SCENE (DISPLAY not drawn)");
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
    const uint64_t need = (uint64_t)t->tw * t->th * 4u;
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
    const RhiState was = t->colorState;
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rhi_cmd_copy_texture_to_buffer(cl, t->color, RHI_ASPECT_COLOR, (RhiRect){0, 0, t->tw, t->th},
                                   s_c.buf, 0, t->tw * 4u);
    rd__transition(cl, t->color, &t->colorState, was); /* the present finds it as it was */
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

void rd__live_pic_collect(uint32_t slot)
{
    if (!s_c.pending) {
        return;
    }
    if (slot != s_c.slot) {
        s_c.recycles++;
        return;
    }
    s_c.pending = 0;
    const double c0 = rd__now_ms();
    /* the picture rd_read_display gives (Full pixel's guard columns left
       out), so the quiet redraw's read compares byte for byte */
    const uint32_t g = s_c.guard, w = s_c.w - 2u * g;
    const size_t n = (size_t)w * s_c.h * 4u;
    const uint8_t *src = rhi_map_buffer(s_c.buf);
    uint8_t *px = src ? malloc(n) : NULL;
    if (px) {
        for (uint32_t y = 0; y < s_c.h; y++) {
            memcpy(px + (size_t)y * w * 4u, src + ((size_t)y * s_c.w + g) * 4u, (size_t)w * 4u);
        }
    }
    s_c.w = w;
    rhi_destroy_buffer(s_c.buf); /* waits for the frames in flight (rhi.h) */
    s_c.buf = (RhiBuffer){0};
    if (!px) {
        free(s_c.frameBytes);
        s_c.frameBytes = NULL;
        pass("its readback could not be read");
        return;
    }
    RdLivePic p;
    memset(&p, 0, sizeof(p));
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
    p.frame = s_c.frame;
    p.replay = s_c.replay;
    p.recycles = s_c.recycles + 1u;
    p.afterMs = c0 - s_c.t0;
    p.copyMs = rd__now_ms() - c0;
    p.overlapKnown = rd_overlap_now(s_c.replay, &p.ov);
    /* read at the recycle of its slot: the next replay's uploads made, the
       one after it not begun (it waited for this picture's slot) */
    p.nextKnown = rd__arena_rewrites_of(s_c.replay + 1u, &p.next);
    p.uploadBytes = s_c.uploadBytes;
    p.meshUploads = s_c.meshUploads;
    p.textureUploads = s_c.textureUploads;
    p.wideScopes = s_c.wide;
    p.frameBytes = s_c.frameBytes;
    p.frameLen = s_c.frameLen;
    p.between = s_c.between;
    p.alpha = s_c.alpha;
    p.dumpMs = s_c.dumpMs;
    s_c.frameBytes = NULL;
    if (__atomic_load_n(&s_readyFlag, __ATOMIC_ACQUIRE)) {
        free(px); /* one not taken yet: this one is dropped (the taker owns s_ready) */
        free(p.frameBytes);
        pass("the picture before it not taken yet");
        return;
    }
    s_ready = p;
    __atomic_store_n(&s_readyFlag, 1, __ATOMIC_RELEASE);
}
