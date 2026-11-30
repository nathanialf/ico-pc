/* rd_live_flick.c: the flicker watch, the renderer's side (rd_live_flick.h). */
#include "rd_live_flick.h"

#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "shader_consts.h"
#include "rd_live_pic.h"
#include "rd_present_scene.h"
#include "rd_thread.h"

/* one frame slot's reduced picture, recorded and not yet read */
typedef struct FlickSlot {
    bool valid;
    uint64_t seq; /* the presented pictures' count at its record */
    uint32_t replay, frame;
    float alpha;
    int between, gx, gy, stage, scene;
    bool fromScene; /* read from SCENE (the present's source), not DISPLAY */
    uint32_t w, h;
    /* its pass's counters (the RHI's traffic counters around it) */
    uint64_t store, load, clear, passes, draws, texels;
} FlickSlot;

typedef struct FlickTex {
    RhiTexture tex;
    RhiState state;
    uint32_t w, h;
} FlickTex;

/* the render thread's (the hooks), set up with the render thread idle */
static struct {
    FlickTex tiles;
    RhiBuffer buf[RHI_FRAMES_IN_FLIGHT];
    FlickSlot slot[RHI_FRAMES_IN_FLIGHT];
    uint64_t seq, fed;
    double lastArmMs;
    uint32_t lastArmReplay;
    int stageArms, armStage;
    bool said, noModule;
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

/* ------------------------------------------------------------ the pass */

static bool texReady(FlickTex *t, uint32_t w, uint32_t h, const char *name)
{
    if (t->tex.id && t->w == w && t->h == h) {
        return true;
    }
    if (t->tex.id) {
        rhi_destroy_texture(t->tex); /* deferred past the frames in flight (rhi.h) */
    }
    t->tex = rhi_create_texture(&(RhiTextureDesc){
        w, h, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, name, 0});
    t->state = RHI_STATE_UNDEFINED;
    t->w = w;
    t->h = h;
    return t->tex.id != 0;
}

/* the module, made on the watch's first record (never by rd__gpu_init: a
   release program never makes it); false once it could not be */
static bool moduleReady(void)
{
    if (g_rd.fs[RD_FS_FLICK_TILES].id) {
        return true;
    }
    if (s_g.noModule) {
        return false;
    }
    g_rd.fs[RD_FS_FLICK_TILES] = rd__make_shader("flick_tiles_ps");
    if (!g_rd.fs[RD_FS_FLICK_TILES].id) {
        s_g.noModule = true;
        rd__log("flicker watch: its shader flick_tiles_ps could not be made: no picture watched");
        return false;
    }
    return true;
}

/* the presented picture (DISPLAY t, w x h from its crop column; or src,
   SCENE, with g's words and offset: rd__present_scene_watch_cb) read through
   the taps straight into the tile target (blit.hlsl flick_tiles_ps;
   flick_watch.h) */
static void tilesPass(RhiCommandList cl, RhiPipeline pipe, const RdPipeKeyInt *k,
                      const RdTargetRec *t, RhiTexture src, const IcoDrawCB *g, uint32_t crop,
                      uint32_t w, uint32_t h, FlickTex *dst)
{
    IcoDrawCB cb = *g;
    float sx = 0.0f, sy = 0.0f;
    ico_flick_spacing(w, h, (int)dst->w, (int)dst->h, &sx, &sy);
    cb.param[0] = sx;
    cb.param[1] = sy;
    cb.param[2] = (float)crop;
    cb.scale[0] = (float)(crop + w) - 2.0f; /* the picture's last pair */
    cb.scale[1] = (float)h - 2.0f;
    cb.aux1[0] = ICO_FLICK_TAPS;
    cb.uvRect[2] = cb.uvRect[3] = 1.0f;
    cb.tex[0] = (float)t->tw;
    cb.tex[1] = (float)t->th;
    cb.tex[2] = 1.0f / (float)t->tw;
    cb.tex[3] = 1.0f / (float)t->th;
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
                           rd__tex_group(src, rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR,
                                                          RD_WRAP_CLAMP, RD_WRAP_CLAMP)));
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
}

/* the end of a presented picture's scene list (rd_live_pic.h's record) */
static void flickRecord(RhiCommandList cl)
{
    const uint64_t seq = ++s_g.seq;
    const uint32_t k = rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT;
    FlickSlot *fs = &s_g.slot[k];
    fs->valid = false;
    if (g_rdPerf.frame >= RD_LIVE_PIC_BENCH_BASE || !__atomic_load_n(&s_play, __ATOMIC_ACQUIRE) ||
        !cl.id) {
        return; /* not play's picture: a gap */
    }
    /* the picture presented: DISPLAY, or, where this replay's reduction was
       not drawn (rd_present_scene.c), SCENE as the present samples it (the
       same tiles and taps over DISPLAY's place, each tap moved by the whole
       offset and put through the reduction's steps) */
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    const bool fromScene = g_rdPerf.presentSceneSkipped != 0;
    RdTargetRec *t = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (!t || !t->color.id || t->tw == 0 || t->th == 0 ||
        (fromScene ? !rd__present_scene_watch_cb(RD_TARGET_DISPLAY + 1u, &cb)
                   : t->colorState == RHI_STATE_UNDEFINED)) {
        return; /* no picture, or SCENE no longer the present's: a gap */
    }
    /* the picture rd_read_display gives (Full pixel's guard columns left out) */
    const uint32_t guard =
        t->ox > 0.0f && t->tw > 2u * RD_FULL_PIXEL_GUARD ? RD_FULL_PIXEL_GUARD : 0u;
    const uint32_t w = t->tw - 2u * guard, h = t->th;
    int gx = 0, gy = 0;
    ico_flick_grid(w, h, &gx, &gy);
    if (w < (uint32_t)gx * ICO_FLICK_TAPS * 2u || h < (uint32_t)gy * ICO_FLICK_TAPS * 2u) {
        return;
    }
    if (!s_g.buf[k].id) {
        s_g.buf[k] = rhi_create_buffer(&(RhiBufferDesc){ICO_FLICK_BYTES_MAX,
                                                        RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                        RHI_MEM_READBACK, "rd flicker watch"});
    }
    if (!s_g.buf[k].id || !moduleReady() ||
        !texReady(&s_g.tiles, (uint32_t)gx, (uint32_t)gy, "rd flicker watch")) {
        return;
    }
    const RdPipeKeyInt key = rd__post_key(RD_VS_BLIT, RD_FS_FLICK_TILES, RHI_FMT_RGBA8_UNORM);
    const RhiPipeline pipe = rd__get_pipeline(&key);
    if (!pipe.id) {
        return;
    }
    /* its own piece of the per-pass timing (a render pass of DISPLAY, its
       sub RD_PERF_SUB_FLICK), whose GPU time the pieces hook reads */
    rd__perf_pass(cl, RD_PERF_PASS_RENDER, RD_TARGET_DISPLAY + 1u, (uint32_t)gx, (uint32_t)gy, -1);
    rd__perf_pass_sub(RD_PERF_SUB_FLICK);
    RhiStats st0, st1;
    rhi_get_stats(&st0);
    /* the source left in the shader-read state the present's blit wants (no
       round trip through the attachment state) */
    RhiTexture src = t->color;
    if (fromScene) {
        src = rd__present_scene_texture(cl);
    } else {
        rd__transition(cl, t->color, &t->colorState, RHI_STATE_SHADER_READ);
    }
    tilesPass(cl, pipe, &key, t, src, &cb, guard, w, h, &s_g.tiles);
    rd__transition(cl, s_g.tiles.tex, &s_g.tiles.state, RHI_STATE_COPY_SRC);
    rhi_cmd_copy_texture_to_buffer(cl, s_g.tiles.tex, RHI_ASPECT_COLOR,
                                   (RhiRect){0, 0, (uint32_t)gx, (uint32_t)gy}, s_g.buf[k], 0,
                                   (uint32_t)gx * 4u);
    rhi_get_stats(&st1);
    fs->store = st1.passColorStoreBytes - st0.passColorStoreBytes + st1.passDepthStoreBytes -
                st0.passDepthStoreBytes;
    fs->load = st1.passColorLoadBytes - st0.passColorLoadBytes + st1.passDepthLoadBytes -
               st0.passDepthLoadBytes;
    fs->clear = st1.passClearBytes - st0.passClearBytes;
    fs->passes = st1.renderPasses - st0.renderPasses;
    fs->draws = st1.draws - st0.draws;
    fs->texels = ico_flick_texels(gx, gy);
    fs->fromScene = fromScene;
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

/* a timed replay's pieces (rd_live_pic.h's pieces): the watch's own pass's
   GPU time and the piece's before it */
static void flickPieces(const RdPerfPass *p, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        if (p[i].sub != RD_PERF_SUB_FLICK || p[i].kind != RD_PERF_PASS_RENDER ||
            p[i].gpuUs < 0.0f) {
            continue;
        }
        char label[40] = "none";
        double before = 0.0;
        if (i > 0 && p[i - 1].gpuUs >= 0.0f) {
            (void)rd_perf_pass_label(&p[i - 1], label, sizeof(label));
            before = (double)p[i - 1].gpuUs / 1000.0;
        }
        lk();
        s_counts.gpuMs += (double)p[i].gpuUs / 1000.0;
        s_counts.beforeMs += before;
        s_counts.gpuN++;
        snprintf(s_counts.before, sizeof(s_counts.before), "%s", label);
        ulk();
        return;
    }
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
    r->stage = fs->stage;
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
        r->blockReplay = s_g.lastArmReplay;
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
    s_g.lastArmReplay = r->armReplay;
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
    s_counts.shortEv += e->pictures < ICO_FLICK_REACH;
}

/* a jump with no return: its arm (if any) given back to its stage visit
   (the picture's hitch was paid; the spacing between arms stays) */
static void onExpired(uint32_t id)
{
    RdFlickRec *r = recFind(id);
    if (r != NULL && r->state == RD_FLICK_PENDING) {
        r->state = RD_FLICK_NO_RETURN;
        if (r->armed && r->stage == s_g.armStage && s_g.stageArms > 0) {
            s_g.stageArms--;
        }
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
    s_counts.moving += (bits & ICO_FLICK_OUT_MOVING) != 0;
    s_counts.inexact += (bits & ICO_FLICK_OUT_INEXACT) != 0;
    s_counts.pictures++;
    s_counts.passStore += fs->store; /* its pass's counters, a picture watched */
    s_counts.passLoad += fs->load;
    s_counts.passClear += fs->clear;
    s_counts.passes += fs->passes;
    s_counts.draws += fs->draws;
    s_counts.texels += fs->texels;
    s_counts.fromScene += fs->fromScene;
    s_counts.fromDisplay += !fs->fromScene;
    s_counts.cpuMs += rd__now_ms() - t0;
    ulk();
}

static const RdLivePicWatch s_hooks = {flickRecord, flickCollect, flickPieces};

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
    s_g.lastArmReplay = 0;
    s_g.stageArms = 0;
    s_g.armStage = -1;
    s_g.noModule = false;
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
    if (s_g.tiles.tex.id) {
        rhi_destroy_texture(s_g.tiles.tex);
    }
    memset(&s_g.tiles, 0, sizeof(s_g.tiles));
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
    char pic[256], blocked[64] = "";
    const bool shortEv = r->evNo != 0 && r->ev.pictures < ICO_FLICK_REACH;
    char why[128] = "";
    if (shortEv) {
        snprintf(why, sizeof(why),
                 " (it lasted %d picture%s: its picture is drawn %d pictures after its first, "
                 "when the readback shows the jump)",
                 r->ev.pictures, r->ev.pictures == 1 ? "" : "s", ICO_FLICK_REACH - 1);
    }
    if (r->blockReplay != 0u) {
        snprintf(blocked, sizeof(blocked), " (replay %u's, %.0f s apart)", r->blockReplay,
                 ICO_FLICK_ARM_EVERY_MS / 1000.0);
    }
    if (r->claimed && rd_live_flick_in_jump(r)) {
        snprintf(pic, sizeof(pic), "kept (replay %u, in the jump: the picture shows it)",
                 r->keptReplay);
    } else if (r->claimed) {
        snprintf(pic, sizeof(pic), "taken at replay %u, after the jump's last picture (let go)%s",
                 r->keptReplay, why);
    } else if (r->armed) {
        snprintf(pic, sizeof(pic), "armed at replay %u, not taken within %d pictures (%s)",
                 r->armReplay, ICO_FLICK_CLAIM, rd_live_pic_passed(NULL));
    } else {
        snprintf(pic, sizeof(pic), "not armed: %s%s", r->notArmed ? r->notArmed : "none asked",
                 blocked);
    }
    return n + snprintf(out + n, size - (size_t)n, "; its picture: %s", pic);
}
