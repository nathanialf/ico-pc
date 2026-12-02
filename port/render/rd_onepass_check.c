/* rd_onepass_check.c: the one-pass blend's device check for the screen
 * draws' and the fog's pairs (rd_onepass_check.h says what, why and how;
 * rd_onepass_screen.c holds the take and its verdicts). */
#include "rd_onepass_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_one.h" /* rd__crack_fill_test_mode: the fill not armed in the check */
#include "rd_internal.h"
#include "rd_nodiscard.h" /* the twins' queue: rd__pipeline_twin_make_all, _mark */
#include "rd_onepass.h"
#include "rd_onepass_screen.h"
#include "rd_replay.h"
#include "rd_state.h"

#define OK_COLS 6u
#define OK_ROWS 3u
#define OK_MAKE_ROUNDS 4

enum { OK_ARM_TWO = 0, OK_ARM_ONE, OK_ARM_CONTROL, OK_ARMS };

static const char *const kKindWords[RD_OPS_KINDS] = {
    "screen arm (a textured and an untextured screen sprite, (Cs - Cd) As + Cd over cells, As "
    "0..128)",
    "fog arm (the fog over the cells' depths, its table's alphas 0x18..0x78)"};

/* the destination: cells of their own colour, alpha and depth, the clear's
   between them (list 0), on SCENE */
static bool cells(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    static const uint8_t kClear[4] = {40, 70, 100, 0x30};
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_push1(f, 0, RDC_ABE, 0) &&
         rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
         rd__st_push1(f, 0, RDC_FBA, 0) && rd__st_push1(f, 0, RDC_PABE, 0) &&
         rd__st_push1(f, 0, RDC_SHADE, 0);
    RdScreenVtx v[OK_COLS * OK_ROWS * 6];
    memset(v, 0, sizeof(v));
    const int32_t ox = (2048 - (int32_t)(w / 2)) * 16, oy = (2048 - (int32_t)(h / 2)) * 16;
    static const uint8_t kRight[6] = {0, 1, 0, 0, 1, 1}, kDown[6] = {0, 0, 1, 1, 0, 1};
    for (uint32_t cell = 0; cell < OK_COLS * OK_ROWS; cell++) {
        const uint32_t cx = cell % OK_COLS, cy = cell / OK_COLS;
        /* a gap of two GS pixels after each cell: the clear */
        const int32_t x0 = (int32_t)(cx * w / OK_COLS) * 16;
        const int32_t x1 = (int32_t)((cx + 1) * w / OK_COLS) * 16 - 32;
        const int32_t y0 = (int32_t)(cy * h / OK_ROWS) * 16;
        const int32_t y1 = (int32_t)((cy + 1) * h / OK_ROWS) * 16 - 32;
        const uint8_t rgba[4] = {(uint8_t)(cell * 53u + 17u), (uint8_t)(cell * 97u + 60u),
                                 (uint8_t)(cell * 29u + 150u), (uint8_t)(cell * 41u + 5u)};
        /* fog indices across the table with a fraction (the fog's frame) */
        const uint32_t z = ((7u + cell * 13u) << 16) | ((cell * 0x2F3u + 0x41u) & 0xFFFFu);
        for (int k = 0; k < 6; k++) {
            RdScreenVtx *p = &v[cell * 6u + (uint32_t)k];
            p->x = ox + (kRight[k] ? x1 : x0);
            p->y = oy + (kDown[k] ? y1 : y0);
            p->z = z;
            p->q = 1.0f;
            memcpy(p->rgba, rgba, 4);
        }
    }
    c = ok ? rd__st_push(f, 0, RDC_SCREEN) : NULL;
    if (c) {
        c->b[0] = RD_PRIM_TRIANGLES;
        c->b[1] = RD_SPACE_WORLD;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = OK_COLS * OK_ROWS * 6;
    }
    return ok && c;
}

/* two triangles over the target's middle half, corners' alphas a[0..3]
   (Gouraud), STQ over the texture */
static bool sprite(RdFrame *f, uint32_t w, uint32_t h, const uint8_t a[4], uint32_t salt)
{
    RdScreenVtx v[6];
    memset(v, 0, sizeof(v));
    const int32_t ox = (2048 - (int32_t)(w / 2)) * 16, oy = (2048 - (int32_t)(h / 2)) * 16;
    const int32_t x0 = ox + (int32_t)(w / 8u + salt) * 16, x1 = ox + (int32_t)(w * 7u / 8u) * 16;
    const int32_t y0 = oy + (int32_t)(h / 8u + salt) * 16, y1 = oy + (int32_t)(h * 7u / 8u) * 16;
    static const uint8_t kCorner[6] = {0, 1, 2, 1, 3, 2};
    for (int k = 0; k < 6; k++) {
        const int c = kCorner[k];
        RdScreenVtx *p = &v[k];
        p->x = (c & 1) ? x1 : x0;
        p->y = (c & 2) ? y1 : y0;
        p->z = 0;
        p->s = (c & 1) ? 1.0f : 0.0f;
        p->t = (c & 2) ? 1.0f : 0.0f;
        p->q = 1.0f;
        p->rgba[0] = (uint8_t)(90u + 31u * (uint32_t)c + salt);
        p->rgba[1] = (uint8_t)(200u - 23u * (uint32_t)c);
        p->rgba[2] = (uint8_t)(60u + 47u * (uint32_t)c);
        p->rgba[3] = a[c];
    }
    RdCmd *c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_TRIANGLES;
        c->b[1] = RD_SPACE_WORLD;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 6;
    }
    return c != NULL;
}

/* the screen arm's frame: the cells, then a textured and an untextured
   sprite under (Cs - Cd) As + Cd */
static bool screenFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, RdTex tex)
{
    bool ok = cells(f, scene, w, h) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
              rd__st_push1(f, 0, RDC_SHADE, 1) && rd__st_push1(f, 0, RDC_ABE, 1);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_ALPHA) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c;
    c = ok ? rd__st_push(f, 0, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = tex.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c;
    c = ok ? rd__st_push(f, 0, RDC_FILTER) : NULL;
    if (c) {
        c->b[0] = RD_FILTER_LINEAR;
        c->b[1] = RD_FILTER_LINEAR;
        c->u[0] = 0;
    }
    static const uint8_t kTexA[4] = {128, 128, 128, 128}; /* MODULATE by 1.0: the texel's As */
    static const uint8_t kFlatA[4] = {9, 127, 64, 100};
    ok = ok && c && sprite(f, w, h, kTexA, 0u) && rd__st_push(f, 0, RDC_TEXTURE_OFF) &&
         sprite(f, w, h, kFlatA, 3u);
    return ok;
}

static void fogLut(uint32_t i, uint8_t out[4])
{
    out[0] = (uint8_t)(i * 7u + 3u);
    out[1] = (uint8_t)(255u - i);
    out[2] = (uint8_t)(i * 151u + 40u);
    out[3] = (uint8_t)(0x18u + i * 0x60u / 255u); /* As within 1.0 */
}

/* the fog arm's frame: the cells, then the fog as ZFog.c fogHostDraw records
   it (rd_fog_straight.c fsBuildFrame's list 4) */
static bool fogFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    if (!cells(f, scene, w, h)) {
        return false;
    }
    const RdTex depthView = rd_target_texture((RdTarget){scene}, RD_VIEW_DEPTH);
    bool ok = depthView.id && rd__st_target(f, 4, scene, w, h) && rd__st_push1(f, 4, RDC_PABE, 0);
    RdCmd *c = ok ? rd__st_push(f, 4, RDC_ALPHA) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c;
    c = ok ? rd__st_push(f, 4, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = depthView.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_test(f, 4, RD_TEST_Z_GEQUAL);
    c = ok ? rd__st_push(f, 4, RDC_FILTER) : NULL;
    if (c) {
        c->b[0] = RD_FILTER_NEAREST;
        c->b[1] = RD_FILTER_NEAREST;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ABE, 1) && rd__st_push1(f, 4, RDC_SHADE, 0);
    uint8_t lut[256 * 4];
    for (uint32_t i = 0; i < 256; i++) {
        fogLut(i, &lut[i * 4]);
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = 0x80;
    p.rgba[3] = 0x80; /* fogStrength */
    p.z = 0xFFFFFF;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.uv[0] = 8.0f;
    p.uv[1] = 8.0f;
    p.uv[2] = (float)(8 + w * 16);
    p.uv[3] = (float)(8 + h * 16);
    p.lutOffset = ok ? rd__frame_payload(f, lut, sizeof(lut)) : 0u;
    c = ok ? rd__st_push(f, 4, RDC_POST_STUB) : NULL;
    if (c) {
        c->b[0] = RD_POST_FOG;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return ok && c;
}

/* 8 x 8 RGBA32, random colours, alphas 0..128 */
static RdTex texture(void)
{
    uint8_t px[8 * 8 * 4];
    for (uint32_t i = 0; i < sizeof(px); i++) {
        uint32_t x = i * 2654435761u + 0x6E1D2B39u;
        x ^= x >> 15;
        x *= 2246822519u;
        x ^= x >> 13;
        px[i] = (uint8_t)(x >> 24);
        if (i % 4u == 3u) {
            px[i] = (uint8_t)(px[i] % 129u);
        }
    }
    return rd_create_texture_src(8, 8, px, RD_TEXSRC_RGBA32, "rd one-pass screen check");
}

static bool replayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* every arm's pipelines gathered once and made, then the twins' queue (the
   one-pass keys, the lean entries' twins) made and waited for until a
   replay of the taking arm asks for none; the replays into *replays */
static void makeAll(const RdFrame *f, uint32_t *replays)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    for (int a = 0; a < OK_ARMS; a++) {
        rd__ops_check_arm(a);
        (void)rd__replay_frame(f, 0, false);
        (*replays)++;
    }
    rd__ops_check_arm(-1);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
    for (int round = 0; round < OK_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        for (int a = OK_ARM_ONE; a < OK_ARMS; a++) {
            rd__ops_check_arm(a);
            (void)rd__replay_frame(f, 0, false);
            (*replays)++;
        }
        rd__ops_check_arm(-1);
        rhi_wait_idle();
        if (rd__pipeline_twin_queued() == 0u) {
            break;
        }
        (void)rd__pipeline_twin_make_all();
    }
    for (int k = 0; k < RD_OPS_KINDS; k++) {
        rd__ops_check_take(k, NULL, NULL); /* the gathering's counts are not an arm's */
    }
}

static uint64_t apart(const uint8_t *a, const uint8_t *b, size_t size, size_t *first)
{
    uint64_t n = 0;
    for (size_t i = 0; i + 4u <= size; i += 4u) {
        if (memcmp(a + i, b + i, 4u) != 0 && n++ == 0u && first != NULL) {
            *first = i;
        }
    }
    return n;
}

/* one kind's arm: 1 passed, 0 not in use (failed, not tested, not run),
   -1 measured to differ (the return's false); the words into w */
static int runKind(int kind, RdTargetRec *t, RdTex tex, bool sab, bool *lost, char *w, size_t ws)
{
    const double t0 = rd__now_ms();
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *px[OK_ARMS] = {malloc(size), malloc(size), malloc(size)};
    static RdFrame f;
    const bool built = px[0] && px[1] && px[2] &&
                       (kind == RD_OPS_FOG ? fogFrame(&f, scene, t->w, t->h)
                                           : screenFrame(&f, scene, t->w, t->h, tex));
    uint32_t replays = 0;
    uint64_t one[OK_ARMS] = {0, 0, 0}, unmade[OK_ARMS] = {0, 0, 0};
    bool read = built;
    if (built) {
        makeAll(&f, &replays);
        for (int a = 0; a < OK_ARMS && read; a++) {
            /* the tests' sabotage: the taking arm drawn as the control */
            rd__ops_check_arm(a == OK_ARM_ONE && sab ? OK_ARM_CONTROL : a);
            read = replayRead(&f, t, px[a], size);
            rd__ops_check_arm(-1);
            replays++;
            rd__ops_check_take(kind, &one[a], &unmade[a]);
        }
    }
    *lost = rhi_device_lost();
    rd__frame_free(&f);
    int v = 0;
    size_t first = 0;
    const uint64_t differ = read ? apart(px[OK_ARM_TWO], px[OK_ARM_ONE], size, &first) : 0u;
    const uint64_t control = read ? apart(px[OK_ARM_TWO], px[OK_ARM_CONTROL], size, NULL) : 0u;
    if (!built) {
        snprintf(w, ws, "not run: its frame could not be built");
    } else if (!read) {
        snprintf(w, ws, "not run: %s",
                 *lost ? "the device was lost in its replays" : "a replay or its read failed");
    } else if (unmade[OK_ARM_ONE] != 0u || unmade[OK_ARM_CONTROL] != 0u) {
        snprintf(w, ws,
                 "not run: pipelines not made (%llu pairs kept two-pass for want of their "
                 "one-pass pipeline after %u replays)",
                 (unsigned long long)(unmade[OK_ARM_ONE] + unmade[OK_ARM_CONTROL]), replays);
    } else if (one[OK_ARM_ONE] == 0u) {
        snprintf(w, ws, "not run: no pair of its case taken in one pass (%llu in arm 0)",
                 (unsigned long long)one[OK_ARM_TWO]);
    } else if (differ != 0u) {
        const uint8_t *x = px[OK_ARM_TWO] + first, *y = px[OK_ARM_ONE] + first;
        v = -1;
        snprintf(w, ws,
                 "failed: %llu of %ux%u texels differ, the first at %u,%u: two passes %u %u %u %u, "
                 "one pass %u %u %u %u (RGBA), %llu pairs in one pass%s",
                 (unsigned long long)differ, t->tw, t->th, (unsigned)((first / 4u) % t->tw),
                 (unsigned)((first / 4u) / t->tw), x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3],
                 (unsigned long long)one[OK_ARM_ONE],
                 sab ? ", ICO_RD_ONEPASS_SABOTAGE=screen" : "");
    } else if (control == 0u) {
        snprintf(w, ws,
                 "not tested: its control (the alpha's constant 127/255) did not differ (%llu "
                 "pairs in one pass)",
                 (unsigned long long)one[OK_ARM_ONE]);
    } else {
        v = 1;
        snprintf(w, ws,
                 "the same bytes (%llu pairs in one pass, the control 127/255 differed at %llu "
                 "texels, %u replays, in %.1f ms)",
                 (unsigned long long)one[OK_ARM_ONE], (unsigned long long)control, replays,
                 rd__now_ms() - t0);
    }
    for (int a = 0; a < OK_ARMS; a++) {
        free(px[a]);
    }
    return v;
}

bool rd__ops_check(void)
{
    const char *na = NULL;
    RdTargetRec *t = g_rd.hasDevice ? rd__target_rec(rd_target(RD_TARGET_SCENE).id) : NULL;
    if (!g_rd.inited || !g_rd.hasDevice || !g_rd.noDual) {
        return true; /* no pair is two-pass here: nothing to check, nothing said */
    }
    if (rd__op_forced() || rd__op_bench_forced()) {
        na = "the one-pass blend forced (ICO_RD_ONEPASS=plain|full): the pairs taken without it";
    } else if (!rd__op_triable()) {
        na = "the one-pass blend not in use (its own check, the loss ladder or ICO_RD_ONEPASS=0)";
    } else if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM ||
               t->tw < 64u || t->th < 32u) {
        na = "no SCENE target to run it on";
    }
    if (na != NULL) {
        for (int k = 0; k < RD_OPS_KINDS; k++) {
            if (!rd__op_forced() && !rd__op_bench_forced()) {
                rd__ops_check_set(k, 0);
            }
            rd__log("one-pass blend: the device check's %s: not run: %s; %s", kKindWords[k], na,
                    rd__op_forced() || rd__op_bench_forced()
                        ? "its pairs as the forced blend takes them"
                        : "its pairs two-pass for the run");
        }
        return true;
    }
    const char *e = getenv("ICO_RD_ONEPASS_SABOTAGE"); /* the tests only: no config key */
    const bool sab = e != NULL && strcmp(e, "screen") == 0;
    const RdTex tex = texture();
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;     /* the frames single-sampled */
    rd__fog_timing(true);        /* no probe; the fog as in a game frame */
    rd__crack_fill_test_mode(2); /* the crack fill not armed: the fog alone */
    bool ok = true;
    for (int k = 0; k < RD_OPS_KINDS; k++) {
        char w[480];
        bool lost = false;
        const int v = tex.id ? runKind(k, t, tex, sab, &lost, w, sizeof(w)) : 0;
        if (!tex.id) {
            snprintf(w, sizeof(w), "not run: its texture could not be made");
        }
        rd__ops_check_set(k, v > 0 ? 1 : 0);
        ok = ok && v >= 0;
        rd__log("one-pass blend: the device check's %s on SCENE %ux%u at %ux%u texels: %s: %s",
                kKindWords[k], t->w, t->h, t->tw, t->th, w,
                v > 0 ? "in use" : "its pairs two-pass for the run");
        if (lost) {
            break;
        }
    }
    rd__crack_fill_test_mode(0);
    rd__fog_timing(false);
    g_rd.msaaBlocked = wasBlocked;
    rd__ops_check_arm(-1);
    rd__pipeline_twin_forget_queued(); /* its frames' keys */
    const uint32_t released = rd__pipeline_forget_since(pipeMark);
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (t) {
        t->clearPending = 1; /* the next replay starts SCENE from its clear */
    }
    rd__log("one-pass blend: the device check of the screen draws' and the fog's pairs: screen %s, "
            "fog %s; its %u pipelines released",
            rd__ops_check_state(RD_OPS_SCREEN) == 1 ? "in use" : "two-pass",
            rd__ops_check_state(RD_OPS_FOG) == 1 ? "in use" : "two-pass", (unsigned)released);
    return ok;
}
