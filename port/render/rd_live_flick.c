/* rd_live_flick.c: the flicker watch, the renderer's side (rd_live_flick.h). */
#include "rd_live_flick.h"

#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "shader_consts.h"
#include "rd_live_pic.h"
#include "rd_thread.h"

/* one frame slot's reduced picture, recorded and not yet read */
typedef struct FlickSlot {
    bool valid;
    uint64_t seq; /* the presented pictures' count at its record */
    uint32_t replay, frame;
    float alpha;
    int between, gx, gy, stage, scene;
    uint32_t w, h;
} FlickSlot;

typedef struct FlickTex {
    RhiTexture tex;
    RhiState state;
    uint32_t w, h;
} FlickTex;

/* the render thread's (the hooks), set up with the render thread idle */
static struct {
    FlickTex l1, l2;
    RhiBuffer buf[RHI_FRAMES_IN_FLIGHT];
    FlickSlot slot[RHI_FRAMES_IN_FLIGHT];
    uint64_t seq, fed;
    double lastArmMs;
    int stageArms, armStage;
    bool said;
} s_g;

static IcoFlick s_w;
static bool s_on;
/* the window's (rd_live_flick_play, rd_live_flick_room) */
static int s_stage = -1, s_scene, s_play, s_room = ICO_FLICK_HELD;

/* the records and counts, shared with the window's thread */
static RdFlickRec s_rec[RD_FLICK_RECS];
static uint32_t s_recNext, s_evNo, s_ownId;
static IcoFlickCounts s_counts;
static int s_lock;

static void lk(void)
{
    while (__atomic_exchange_n(&s_lock, 1, __ATOMIC_ACQUIRE)) {}
}

static void ulk(void)
{
    __atomic_store_n(&s_lock, 0, __ATOMIC_RELEASE);
}

/* ------------------------------------------------------------ the reduce */

/* the footprint of one of b pixels over s16 sixteenths of texels from c16
   (aa_reduce_ps; rd_present.c reduceAxis) */
static void axis(uint32_t s16, uint32_t b, uint32_t c16, uint32_t out[4])
{
    out[0] = s16 / b;
    out[1] = s16 % b;
    out[2] = b;
    out[3] = c16;
}

static bool texReady(FlickTex *t, uint32_t w, uint32_t h, uint32_t usage, const char *name)
{
    if (t->tex.id && t->w == w && t->h == h) {
        return true;
    }
    if (t->tex.id) {
        rhi_destroy_texture(t->tex); /* deferred past the frames in flight (rhi.h) */
    }
    t->tex = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | usage, name, 0});
    t->state = RHI_STATE_UNDEFINED;
    t->w = w;
    t->h = h;
    return t->tex.id != 0;
}

/* src (sw x sh, crop texels left out at each side across) box-averaged into
   dst at its size: the present's reduce, the same pipeline (rd_present.c
   reduceInto) */
static void reduce(RhiCommandList cl, RhiPipeline pipe, const RdPipeKeyInt *k, RhiTexture src,
                   uint32_t sw, uint32_t sh, uint32_t crop, FlickTex *dst)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    axis((sw - 2u * crop) * 16u, dst->w, crop * 16u, cb.col);
    axis(sh * 16u, dst->h, 0u, cb.blend);
    cb.mode[0] = sw;
    cb.mode[1] = sh;
    cb.uvRect[2] = cb.uvRect[3] = 1.0f;
    cb.tex[0] = cb.tex[1] = cb.tex[2] = cb.tex[3] = 1.0f;
    rd__transition(cl, dst->tex, &dst->state, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = dst->tex;
    p.color[0].load = RHI_LOAD_DONT_CARE;
    p.colorCount = 1;
    p.width = dst->w;
    p.height = dst->h;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)dst->w, (float)dst->h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect all = {0, 0, dst->w, dst->h};
    rhi_cmd_set_scissor(cl, &all);
    rd__set_pipeline(cl, pipe, k);
    rd__bind_uniform(cl, 0, rd__frame_group(dst->w, dst->h, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2,
                           rd__tex_group(src, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST,
                                                          RD_WRAP_CLAMP, RD_WRAP_CLAMP)));
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, dst->tex, &dst->state, RHI_STATE_SHADER_READ);
}

/* the end of a presented picture's scene list (rd_live_pic.h's record) */
static void flickRecord(RhiCommandList cl)
{
    const uint64_t seq = ++s_g.seq;
    const uint32_t k = rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT;
    FlickSlot *fs = &s_g.slot[k];
    fs->valid = false;
    if (g_rdPerf.frame >= RD_LIVE_PIC_BENCH_BASE || !__atomic_load_n(&s_play, __ATOMIC_ACQUIRE) ||
        g_rdPerf.presentSceneSkipped || !cl.id) {
        return; /* not play's picture, or DISPLAY not drawn: a gap */
    }
    RdTargetRec *t = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (!t || !t->color.id || t->tw == 0 || t->th == 0 || t->colorState == RHI_STATE_UNDEFINED) {
        return;
    }
    /* the picture rd_read_display gives (Full pixel's guard columns left out) */
    const uint32_t guard =
        t->ox > 0.0f && t->tw > 2u * RD_FULL_PIXEL_GUARD ? RD_FULL_PIXEL_GUARD : 0u;
    const uint32_t w = t->tw - 2u * guard, h = t->th;
    int gx = 0, gy = 0;
    ico_flick_grid(w, h, &gx, &gy);
    if (w < (uint32_t)gx * ICO_FLICK_L1 || h < (uint32_t)gy * ICO_FLICK_L1) {
        return;
    }
    if (!s_g.buf[k].id) {
        s_g.buf[k] = rhi_create_buffer(&(RhiBufferDesc){ICO_FLICK_BYTES_MAX,
                                                        RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                        RHI_MEM_READBACK, "rd flicker watch"});
    }
    const RdPipeKeyInt key = rd__post_key(RD_VS_BLIT, RD_FS_AA_REDUCE, RHI_FMT_RGBA8_UNORM);
    const RhiPipeline pipe = rd__get_pipeline(&key);
    if (!s_g.buf[k].id || !pipe.id ||
        !texReady(&s_g.l1, (uint32_t)gx * ICO_FLICK_L1, (uint32_t)gy * ICO_FLICK_L1, 0u,
                  "rd flicker watch tiles 8x8") ||
        !texReady(&s_g.l2, (uint32_t)gx, (uint32_t)gy, RHI_TEX_COPY_SRC, "rd flicker watch")) {
        return;
    }
    /* its own piece of the per-pass timing (a render pass of DISPLAY), so
       its GPU time is measured, not added to the scene's last piece */
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, RD_TARGET_DISPLAY + 1u, s_g.l1.w, s_g.l1.h, -1);
    const RhiState was = t->colorState;
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_SHADER_READ);
    reduce(cl, pipe, &key, t->color, t->tw, t->th, guard, &s_g.l1);
    rd__transition(cl, t->color, &t->colorState, was); /* the present finds it as it was */
    reduce(cl, pipe, &key, s_g.l1.tex, s_g.l1.w, s_g.l1.h, 0u, &s_g.l2);
    rd__transition(cl, s_g.l2.tex, &s_g.l2.state, RHI_STATE_COPY_SRC);
    rhi_cmd_copy_texture_to_buffer(cl, s_g.l2.tex, RHI_ASPECT_COLOR,
                                   (RhiRect){0, 0, (uint32_t)gx, (uint32_t)gy}, s_g.buf[k], 0,
                                   (uint32_t)gx * 4u);
    fs->valid = true;
    fs->seq = seq;
    fs->replay = g_rdPerf.replay;
    fs->frame = g_rdPerf.frame;
    fs->between = g_rdPerf.interpolated != 0;
    fs->alpha = fs->between ? g_rdPerf.alpha : -1.0f;
    fs->gx = gx;
    fs->gy = gy;
    fs->w = w;
    fs->h = h;
    fs->stage = __atomic_load_n(&s_stage, __ATOMIC_ACQUIRE);
    fs->scene = __atomic_load_n(&s_scene, __ATOMIC_ACQUIRE);
}

/* ------------------------------------------------------------ the records */

/* a new record: in a free place, else in place of one already read by the
   window, else of the oldest one never armed, else of the oldest; locked */
static RdFlickRec *recNew(void)
{
    RdFlickRec *r = NULL;
    for (int pass = 0; pass < 4 && r == NULL; pass++) {
        for (uint32_t n = 0; n < RD_FLICK_RECS && r == NULL; n++) {
            RdFlickRec *q = &s_rec[(s_recNext + n) % RD_FLICK_RECS];
            if (pass == 0 ? !q->used : pass == 1 ? q->polled : pass == 2 ? !q->armed : true) {
                r = q;
            }
        }
    }
    s_recNext = (uint32_t)(r - s_rec) + 1u;
    memset(r, 0, sizeof(*r));
    r->used = true;
    return r;
}

static RdFlickRec *recFind(uint32_t id)
{
    for (int i = 0; i < RD_FLICK_RECS; i++) {
        if (s_rec[i].used && s_rec[i].id == id) {
            return &s_rec[i];
        }
    }
    return NULL;
}

/* armed records whose picture is not yet taken; locked */
static int outstanding(void)
{
    int n = 0;
    for (int i = 0; i < RD_FLICK_RECS; i++) {
        n += s_rec[i].used && s_rec[i].armed && !s_rec[i].claimed && !s_rec[i].lapsed;
    }
    return n;
}

/* a jump: armed within the bounds (rd_live_flick.h); locked */
static void onJump(const IcoFlickJump *j, const FlickSlot *fs)
{
    RdFlickRec *r = recNew();
    r->id = j->id;
    r->state = RD_FLICK_PENDING;
    r->jump = *j;
    r->gx = fs->gx;
    r->gy = fs->gy;
    r->w = fs->w;
    r->h = fs->h;
    s_counts.jumps++;
    const double now = rd__now_ms();
    if (fs->stage != s_g.armStage) {
        s_g.armStage = fs->stage;
        s_g.stageArms = 0;
    }
    const int room = __atomic_load_n(&s_room, __ATOMIC_ACQUIRE);
    if (outstanding() >= room) {
        r->notArmed = "the watch's pictures held and armed at their bound";
    } else if (s_g.stageArms >= ICO_FLICK_PER_STAGE) {
        r->notArmed = "its stage visit's arms spent";
    } else if (s_g.lastArmMs > 0.0 && now - s_g.lastArmMs < ICO_FLICK_ARM_EVERY_MS) {
        r->notArmed = "too soon after the last arm";
    } else if (rd_live_pic_busy()) {
        r->notArmed = "the live check's copy busy with another picture";
    } else if (!rd_live_pic_arm()) {
        r->notArmed = "no device";
    }
    if (r->notArmed != NULL) {
        s_counts.overBound++;
        return;
    }
    r->armed = true;
    r->armReplay = g_rdPerf.replay; /* this replay's present takes it (rd_live_pic.h) */
    s_g.lastArmMs = now;
    s_g.stageArms++;
    s_counts.armed++;
}

/* an event: its jump's record resolved, or one of its own; locked */
static void onEvent(const IcoFlickEvent *e, const FlickSlot *fs)
{
    RdFlickRec *r = e->jumpId ? recFind(e->jumpId) : NULL;
    if (r == NULL) {
        r = recNew();
        r->id = 0x80000000u | ++s_ownId;
        r->state = RD_FLICK_EVENT_ONLY;
        r->notArmed = "its first picture was not seen as a jump";
        r->gx = fs->gx;
        r->gy = fs->gy;
        r->w = fs->w;
        r->h = fs->h;
    } else {
        r->state = RD_FLICK_EVENT;
    }
    r->ev = *e;
    r->evNo = ++s_evNo;
    s_counts.events++;
}

static void onExpired(uint32_t id)
{
    RdFlickRec *r = recFind(id);
    if (r != NULL && r->state == RD_FLICK_PENDING) {
        r->state = RD_FLICK_NO_RETURN;
    }
    s_counts.expired++;
}

/* a frame slot's recycle (rd_live_pic.h's collect): its reduced picture
   given to the rule */
static void flickCollect(uint32_t slot)
{
    const uint32_t k = slot % RHI_FRAMES_IN_FLIGHT;
    FlickSlot *fs = &s_g.slot[k];
    const uint32_t now = g_rdPerf.replay;
    lk();
    for (int i = 0; i < RD_FLICK_RECS; i++) {
        RdFlickRec *r = &s_rec[i];
        if (r->used && r->armed && !r->claimed && !r->lapsed &&
            now > r->armReplay + ICO_FLICK_CLAIM) {
            r->lapsed = true;
        }
    }
    ulk();
    if (!fs->valid) {
        return;
    }
    fs->valid = false;
    const double t0 = rd__now_ms();
    const uint8_t *m = rhi_map_buffer(s_g.buf[k]);
    if (m == NULL) {
        return;
    }
    lk();
    if (fs->gx != s_w.gx || fs->gy != s_w.gy || fs->w != s_w.w || fs->h != s_w.h) {
        /* another size: the watch starts again, its pending jumps lost */
        for (int i = 0; i < RD_FLICK_RECS; i++) {
            if (s_rec[i].used && s_rec[i].state == RD_FLICK_PENDING) {
                s_rec[i].state = RD_FLICK_NO_RETURN;
                s_counts.expired++;
            }
        }
        ico_flick_reset(&s_w, fs->w, fs->h);
        s_counts.gx = s_w.gx;
        s_counts.gy = s_w.gy;
    } else if (fs->seq != s_g.fed + 1u) {
        ico_flick_break(&s_w); /* a picture not watched between them */
        s_counts.gaps += fs->seq > s_g.fed ? fs->seq - s_g.fed - 1u : 0u;
    }
    s_g.fed = fs->seq;
    IcoFlickPic p;
    memset(&p, 0, sizeof(p));
    p.replay = fs->replay;
    p.frame = fs->frame;
    p.alpha = fs->alpha;
    p.between = fs->between;
    p.stage = fs->stage;
    p.scene = fs->scene;
    p.rgba = m;
    IcoFlickOut out;
    const int bits = ico_flick_push(&s_w, &p, &out);
    for (int i = 0; i < out.nexpired; i++) {
        onExpired(out.expired[i]);
    }
    if (bits & ICO_FLICK_OUT_EVENT) {
        onEvent(&out.event, fs);
    }
    if (bits & ICO_FLICK_OUT_JUMP) {
        onJump(&out.jump, fs);
    }
    s_counts.whole += (bits & ICO_FLICK_OUT_WHOLE) != 0;
    s_counts.moved += (bits & ICO_FLICK_OUT_MOVED) != 0;
    s_counts.pictures++;
    s_counts.cpuMs += rd__now_ms() - t0;
    ulk();
}

static const RdLivePicWatch s_hooks = {flickRecord, flickCollect};

/* ------------------------------------------------------------ the window's */

bool rd_live_flick_on(void)
{
    if (!g_rd.hasDevice || rhi_backend() != RHI_BACKEND_VULKAN) {
        if (!s_g.said) {
            s_g.said = true;
            rd__log("flicker watch: not offered: %s",
                    !g_rd.hasDevice ? "no graphics device"
                                    : "the readback without a wait is the Vulkan backend's");
        }
        return false;
    }
    rd__live_pic_watch(NULL);
    (void)rd_thread_drain(); /* no replay inside the hooks now */
    lk();
    memset(s_rec, 0, sizeof(s_rec));
    memset(&s_counts, 0, sizeof(s_counts));
    s_recNext = s_evNo = s_ownId = 0;
    memset(&s_w, 0, sizeof(s_w));
    ulk();
    for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        s_g.slot[i].valid = false;
    }
    s_g.seq = s_g.fed = 0;
    s_g.lastArmMs = 0.0;
    s_g.stageArms = 0;
    s_g.armStage = -1;
    s_on = true;
    rd__live_pic_watch(&s_hooks);
    return true;
}

void rd_live_flick_off(void)
{
    if (!s_on) {
        return;
    }
    rd__live_pic_watch(NULL);
    (void)rd_thread_drain();
    s_on = false;
    for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (s_g.buf[i].id) {
            rhi_destroy_buffer(s_g.buf[i]); /* waits for the frames in flight (rhi.h) */
            s_g.buf[i] = (RhiBuffer){0};
        }
        s_g.slot[i].valid = false;
    }
    if (s_g.l1.tex.id) {
        rhi_destroy_texture(s_g.l1.tex);
    }
    if (s_g.l2.tex.id) {
        rhi_destroy_texture(s_g.l2.tex);
    }
    memset(&s_g.l1, 0, sizeof(s_g.l1));
    memset(&s_g.l2, 0, sizeof(s_g.l2));
}

bool rd_live_flick_is_on(void)
{
    return s_on;
}

void rd_live_flick_play(int stage, int scene, bool inPlay)
{
    __atomic_store_n(&s_stage, stage, __ATOMIC_RELEASE);
    __atomic_store_n(&s_scene, scene != 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_play, inPlay ? 1 : 0, __ATOMIC_RELEASE);
}

void rd_live_flick_room(int room)
{
    __atomic_store_n(&s_room, room < 0 ? 0 : room, __ATOMIC_RELEASE);
}

int rd_live_flick_claim(uint32_t replay, RdFlickRec *out)
{
    int found = 0;
    lk();
    RdFlickRec *best = NULL;
    for (int i = 0; i < RD_FLICK_RECS; i++) {
        RdFlickRec *r = &s_rec[i];
        if (r->used && r->armed && !r->claimed && replay >= r->armReplay &&
            replay <= r->armReplay + ICO_FLICK_CLAIM &&
            (best == NULL || r->armReplay < best->armReplay)) {
            best = r;
        }
    }
    if (best != NULL) {
        best->claimed = true;
        best->lapsed = false;
        best->keptReplay = replay;
        *out = *best;
        found = 1;
    }
    ulk();
    return found;
}

bool rd_live_flick_in_jump(const RdFlickRec *r)
{
    return r->claimed && (r->state == RD_FLICK_EVENT || r->state == RD_FLICK_EVENT_ONLY) &&
           r->keptReplay >= r->ev.replay && r->keptReplay <= r->ev.lastReplay;
}

int rd_live_flick_poll(RdFlickRec *out)
{
    int found = 0;
    lk();
    for (uint32_t n = 0; n < RD_FLICK_RECS && !found; n++) {
        RdFlickRec *r = &s_rec[(s_recNext + n) % RD_FLICK_RECS]; /* the oldest first */
        if (!r->used || r->polled || r->state == RD_FLICK_PENDING ||
            (r->armed && !r->claimed && !r->lapsed)) {
            continue;
        }
        r->polled = true;
        if (r->claimed) {
            if (rd_live_flick_in_jump(r)) {
                s_counts.kept++;
            } else {
                s_counts.letGo++;
            }
        }
        *out = *r;
        found = 1;
    }
    ulk();
    return found;
}

int rd_live_flick_find(uint32_t id, RdFlickRec *out)
{
    lk();
    const RdFlickRec *r = recFind(id);
    if (r != NULL) {
        *out = *r;
    }
    ulk();
    return r != NULL;
}

void rd_live_flick_counts(IcoFlickCounts *out)
{
    lk();
    *out = s_counts;
    ulk();
}

int rd_live_flick_words(char *out, size_t size, const RdFlickRec *r)
{
    const int n = ico_flick_event_text(out, size, r->evNo, &r->ev, r->gx, r->gy, r->w, r->h);
    if (n < 0 || (size_t)n >= size) {
        return n;
    }
    char pic[192];
    if (r->claimed && rd_live_flick_in_jump(r)) {
        snprintf(pic, sizeof(pic), "kept (replay %u, in the jump: the picture shows it)",
                 r->keptReplay);
    } else if (r->claimed) {
        snprintf(pic, sizeof(pic), "taken at replay %u, after the jump's last picture (let go)",
                 r->keptReplay);
    } else if (r->armed) {
        snprintf(pic, sizeof(pic), "armed at replay %u, not taken within %d pictures (%s)",
                 r->armReplay, ICO_FLICK_CLAIM, rd_live_pic_passed(NULL));
    } else {
        snprintf(pic, sizeof(pic), "not armed: %s", r->notArmed ? r->notArmed : "none asked");
    }
    return n + snprintf(out + n, size - (size_t)n, "; its picture: %s", pic);
}
