/* rd_aura_frame.c: the aura's chain with no aura object, built in memory
 * (rd_aura_frame.h). */
#include "rd_aura_frame.h"

#include <string.h>

#include "rd_internal.h"

#define LIST 8
#define CELLS 8
#define FEED_CELLS 16

static const uint8_t kWork[4] = {200, 180, 240, 128};

/* the TEX0 size a texture of n texels is read by: the next power of two */
static uint32_t tex0(uint32_t n)
{
    uint32_t p = 1;
    while (p < n) {
        p <<= 1;
    }
    return p;
}

static bool target(RdFrame *f, int list, RdTargetId id, uint32_t depth, uint32_t w, uint32_t h)
{
    RdCmd *c = rd__st_push(f, list, RDC_TARGET);
    if (!c) {
        return false;
    }
    c->u[0] = rd_target(id).id;
    c->u[1] = depth;
    c->u[2] = w | (h << 16);
    return true;
}

static bool blend(RdFrame *f, int list, uint8_t mode, uint8_t abe)
{
    RdCmd *c = rd__st_push(f, list, RDC_ALPHA);
    if (!c) {
        return false;
    }
    c->b[0] = mode;
    return rd__st_push1(f, list, RDC_ABE, abe);
}

static bool flat(RdFrame *f, int list)
{
    return rd__st_push(f, list, RDC_TEXTURE_OFF) && blend(f, list, RD_BLEND_LERP_AS_ALT, 0) &&
           rd__st_test(f, list, RD_TEST_Z_ALWAYS) &&
           rd__st_push1(f, list, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, list, RDC_FBA, 0) &&
           rd__st_push1(f, list, RDC_PABE, 0) && rd__st_push1(f, list, RDC_SHADE, 0);
}

static bool clear(RdFrame *f, int list, RdTargetId id, const uint8_t rgba[4], int depth)
{
    RdCmd *c = rd__st_push(f, list, RDC_CLEAR);
    if (!c) {
        return false;
    }
    c->u[0] = rd_target(id).id;
    memcpy(c->b, rgba, 4);
    c->b[4] = (uint8_t)depth;
    return true;
}

static bool texture(RdFrame *f, int list, RdTargetId id)
{
    const RdTex view = rd_target_texture(rd_target(id), RD_VIEW_RGBA);
    RdCmd *c = view.id ? rd__st_push(f, list, RDC_TEXTURE) : NULL;
    if (!c) {
        return false;
    }
    c->u[0] = view.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = rd__st_push(f, list, RDC_FILTER);
    if (!c) {
        return false;
    }
    c->b[0] = RD_FILTER_LINEAR;
    c->b[1] = RD_FILTER_LINEAR;
    c = rd__st_push(f, list, RDC_WRAP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_WRAP_CLAMP;
    c->b[1] = RD_WRAP_CLAMP;
    return true;
}

static bool sprite(RdFrame *f, int list, const float rect[4], const float uv[4], uint32_t tw,
                   uint32_t th, const uint8_t rgba[4])
{
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    memcpy(p.rect, rect, sizeof(p.rect));
    memcpy(p.uv, uv, sizeof(p.uv));
    memcpy(p.rgba, rgba, 4);
    p.scalar[0] = (float)tex0(tw);
    p.scalar[1] = (float)tex0(th);
    p.scalar[2] = 1.0f;
    p.exactInt = 1;
    p.lutOffset = ~0u;
    RdCmd *c = rd__st_push(f, list, RDC_POST_STUB);
    if (!c) {
        return false;
    }
    c->b[0] = RD_POST_AURA;
    c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
    c->u[2] = (uint32_t)sizeof(p);
    return true;
}

/* n x n cells over the target: every one its own colour, the alphas from 0 to
 * 255 (SCENE, seed 1) or 0 to 128 most of them (FEED128, seed 5) */
static bool cells(RdFrame *f, uint32_t w, uint32_t h, uint32_t n, uint32_t seed)
{
    RdScreenVtx v[2 * FEED_CELLS * FEED_CELLS];
    memset(v, 0, sizeof(v));
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    for (uint32_t i = 0; i < n * n; i++) {
        const uint32_t cx = i % n, cy = i / n;
        for (uint32_t k = 0; k < 2; k++) {
            RdScreenVtx *q = &v[2 * i + k];
            q->x = (ox + (int32_t)((cx + k) * w / n)) * 16;
            q->y = (oy + (int32_t)((cy + k) * h / n)) * 16;
            q->q = 1.0f;
            q->rgba[0] = (uint8_t)(i * 37u * seed);
            q->rgba[1] = (uint8_t)(255u - i * 23u * seed);
            q->rgba[2] = (uint8_t)(40u + i * 71u * seed);
            q->rgba[3] = (uint8_t)(seed == 1u ? i * 255u / (n * n - 1u)
                                   : i % 17u  ? i * 29u % 129u
                                              : 255u);
        }
    }
    RdCmd *c = rd__st_push(f, 0, RDC_SCREEN);
    if (!c) {
        return false;
    }
    c->b[0] = RD_PRIM_SPRITES;
    c->b[1] = RD_SPACE_FULLFRAME;
    c->u[0] = rd__frame_payload(f, v, (uint32_t)(2u * n * n * sizeof(v[0])));
    c->u[1] = 2u * n * n;
    return true;
}

/* pasteFeedBackAreaToFB: four SCENE pixels a FEED128 texel */
static bool auraFramePaste(RdFrame *f, uint32_t scene, const RdTargetRec *t, const RdTargetRec *fb)
{
    static const uint8_t kHalf[4] = {64, 64, 64, 128};
    const uint32_t w = t->w, h = t->h;
    const float ox = (float)(0x8000 - (int32_t)w * 8), oy = (float)(0x8000 - (int32_t)h * 8);
    const float rect[4] = {ox, oy, ox + (float)(w * 16u), oy + (float)(h * 16u)};
    const float uv[4] = {8.0f, 8.0f, (float)(8u + w * 4u), (float)(8u + h * 4u)};
    return target(f, LIST, RD_TARGET_SCENE, scene, w, h) && flat(f, LIST) &&
           texture(f, LIST, RD_TARGET_FEED128) && blend(f, LIST, RD_BLEND_LERP_AS_ALT, 1) &&
           sprite(f, LIST, rect, uv, fb->w, fb->h, kHalf);
}

static const RdTargetId kDrawn[] = {RD_TARGET_SCENE, RD_TARGET_WORK0, RD_TARGET_FEED128,
                                    RD_TARGET_AURA_WORK};

void rd__aura_frame_owed(uint32_t *owed)
{
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = rd__target_live(o) && o->clearPending ? o->color.id : 0u;
    }
}

void rd__aura_frame_restore(const uint32_t *owed)
{
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && rd__target_live(o) && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    for (size_t i = 0; i < sizeof(kDrawn) / sizeof(kDrawn[0]); i++) {
        RdTargetRec *o = rd__target_rec(rd_target(kDrawn[i]).id);
        if (o) {
            o->clearPending = 1;
        }
    }
}

bool rd__aura_frame_build(RdFrame *f, int what)
{
    static const uint8_t kNone[4] = {0, 0, 0, 0}, kAlpha[4] = {0, 0, 0, 128};
    static const uint8_t kBack[4] = {8, 16, 24, 64};
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const RdTargetRec *t = rd__target_rec(scene);
    const RdTargetRec *w0 = rd__target_rec(rd_target(RD_TARGET_WORK0).id);
    const RdTargetRec *fb = rd__target_rec(rd_target(RD_TARGET_FEED128).id);
    memset(f, 0, sizeof(*f));
    if (!t || !w0 || !fb || !rd_target(RD_TARGET_AURA_WORK).id || t->w == 0 || t->h == 0) {
        return false;
    }
    const uint32_t w = t->w, h = t->h;
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = target(f, 0, RD_TARGET_WORK0, 0, w0->w, w0->h) && flat(f, 0) &&
              clear(f, 0, RD_TARGET_WORK0, kWork, 0) &&
              target(f, 0, RD_TARGET_FEED128, 0, fb->w, fb->h) &&
              clear(f, 0, RD_TARGET_FEED128, kWork, 0) &&
              (what == RD_AURA_FRAME_CHAIN || cells(f, fb->w, fb->h, FEED_CELLS, 5)) &&
              rd__st_target(f, 0, scene, w, h) && clear(f, 0, RD_TARGET_SCENE, kBack, 1) &&
              cells(f, w, h, CELLS, 1);
    if (what == RD_AURA_FRAME_PASTE) {
        return ok && auraFramePaste(f, scene, t, fb);
    }

    /* auraInspireBefore */
    const float ox = (float)(0x8000 - (int32_t)w * 8), oy = (float)(0x8000 - (int32_t)h * 8);
    const float all[4] = {ox, oy, ox + (float)(w * 16u), oy + (float)(h * 16u)};
    const float noUv[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    ok = ok && target(f, LIST, RD_TARGET_AURA_WORK, scene, w, h) && flat(f, LIST) &&
         sprite(f, LIST, all, noUv, w, h, kNone);

    /* reduceCopyAlphaChannelOfWork1ToWork0 */
    const float x0 = (float)(0x8000 - (int32_t)w0->w * 8), y0 = (float)(0x8000 - 1024);
    const float r0[4] = {x0, y0, x0 + (float)(w0->w * 16u), y0 + (float)(RD_AURA_FRAME_ROWS * 16u)};
    const float u0[4] = {16.0f, 16.0f, (float)(16u + w * 16u), (float)(16u + h * 16u)};
    ok = ok && target(f, LIST, RD_TARGET_WORK0, 0, w0->w, w0->h) &&
         texture(f, LIST, RD_TARGET_AURA_WORK) && blend(f, LIST, RD_BLEND_CS_AS_ADD_CD, 1) &&
         sprite(f, LIST, r0, u0, w, h, kAlpha);

    /* copyAlphaChannelOfWork0ToFeedBackArea */
    const float x1 = (float)(0x8000 - (int32_t)fb->w * 8);
    const float r1[4] = {x1, y0, x1 + (float)(fb->w * 16u), y0 + 2048.0f};
    const float u1[4] = {0.0f, 0.0f, (float)(fb->w * 16u), 2048.0f};
    ok = ok && target(f, LIST, RD_TARGET_FEED128, 0, fb->w, fb->h) &&
         texture(f, LIST, RD_TARGET_WORK0) && blend(f, LIST, RD_BLEND_CS_AS_ADD_CD, 1) &&
         sprite(f, LIST, r1, u1, w0->w, w0->h, kAlpha);

    return ok && auraFramePaste(f, scene, t, fb);
}
