/* rd_crack_nofog_test.c: the crack fill in a picture without fog
 * (rd_crack_nofog.c, rd_crack_fill.c; docs/port/RENDER_POST.md "Without fog").
 *
 * Two pieces of a room, each a VU mesh, meet on one slanted line and share no
 * corner on it: the left piece's ends lie inside the right piece's.  The VU
 * truncates every corner to 1/16 GS pixel, here the left piece's by nearly a
 * whole step and the right piece's by nearly none, so a sliver between them
 * belongs to neither and the bright background shows as dots.  SCENE is read
 * back with the fill switched off and on, the same frame:
 *
 *   plain     Enhanced 2x, no fog recorded (Fog off and a room without fog
 *             record the same: nothing): dots without the fill; none with it,
 *             each taking the colour of a texel beside it, everything else and
 *             the depth the same bytes, one pass, counted as without fog
 *   passes    with a work target cleared after the pieces and SCENE drawn again in
 *             list 5 (black, added), a pass with the depth bound that no draw tests:
 *             the same RGB as plain, so the store plan kept the depth the
 *             fill reads (poison: a store it drops reads as garbage)
 *   glow      with the glow's two alpha sprites after it (list 7): the fill
 *             waits past them as in a room with fog, the same RGB as plain
 *   fog       the fog over it (list 4): one fill, armed by the fog as before,
 *             not counted as without fog
 *   bench     that picture's bench row without the fog: no fill either, as the
 *             row says; its baseline row the fog's own
 *   object    the pieces as one object under the draw filter (rd.h
 *             rd_set_draw_filter: the model viewer's picture): no fill, the
 *             bytes of the fill switched off, and the same picture filled
 *             again once the filter is off
 *   sign      the pieces locked to the camera over one mesh of a room, a lit
 *             mesh of a character's beside it: the ending's picture; a room
 *             of one piece has no gap, so no fill, and the dots stay
 *   split     the two triangles as one part of a room: one mesh of two
 *             strips, then the two meshes under one part's keys (two packets
 *             of its chain).  The same faces are the same picture however
 *             they are split into meshes: the same bytes with the fill on,
 *             and no fill in either, a part alone being no two pieces
 *   outside   that one part as two meshes, and a second part beside the
 *             picture: with the visibility test off and on (the part left out)
 *             the same bytes, the fill in both
 *   film      the pieces as screen triangles, no VU draw: a picture without a
 *             room, no fill pass
 *   keep      a kept picture (lists 11 and 12 alone): no fill pass
 *   original  Original at 1x: the dots stay, the switch changes no byte
 *
 * With the argument "checks" (rd_crack_nofog_checks) the start's own work
 * instead, in the window's order at Enhanced 2x: the blend's, the VU
 * pre-pass's and the fog's self-tests, then the rate card.  Their pictures
 * draw VU meshes with depth and no fog, and are not the game's: no fill in
 * any, its line not said, the pre-pass check's pixel count what it is with
 * the fill off.  A picture of the game's after them is filled.
 *
 * Any backend (its OpenGL and OpenGL ES twins); 77 without a device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_ratecard.h"
#include "rd_vis.h"

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

#define W 512
#define H 448

/* the shared line: x in 1/16 GS pixels from the picture's centre at row y */
#define LINE16(y) (0.3125 - 4.03125 * (y))
/* rows whose point on it truncates by over 0.9 of a step (the left piece's
 * ends) and by under 0.06 (the right piece's) */
#define L0 (-148.0)
#define L1 140.0
#define R0 (-182.0)
#define R1 170.0

static const uint8_t kBright[4] = {248, 248, 248, 0x80};
static const uint8_t kBrown[4] = {96, 64, 32, 0x80};
static const uint8_t kGrey[4] = {80, 88, 96, 0x80};
#define Z_LEFT 10485760.0f  /* 0xA00000 */
#define Z_RIGHT 10747904.0f /* 0xA40000: two parts of one surface */

enum { PLAIN, PASSES, GLOW, FOG, FILM, SIGN, WHOLE, SPLIT, OUTSIDE };

static RdMesh s_piece[2];
static RdMesh s_lit;
static RdMesh s_both;  /* the two pieces' triangles in one mesh */
static uint8_t s_view; /* RD_VU_VIEW_* of the pieces */
static bool s_onePart; /* the pieces keyed as two draws of one part */
static float s_aside;  /* the pieces' place, GS pixels to the right */

/* a triangle: two corners on the line, one away from it */
static void corners(int right, double p[3][2])
{
    p[0][0] = LINE16(right ? R0 : L0) / 16.0;
    p[0][1] = right ? R0 : L0;
    p[1][0] = LINE16(right ? R1 : L1) / 16.0;
    p[1][1] = right ? R1 : L1;
    p[2][0] = right ? 230.0 : -230.0;
    p[2][1] = 0.0;
}

/* a mesh of one batch: the triangle of side first, and with n 2 the other
 * side's after it as a strip of its own */
static RdMesh pieces(int first, int n)
{
    float qw[1 + 6 * RD_VU_QW_PRELIT][4];
    memset(qw, 0, sizeof(qw));
    const uint32_t tag = 0x8000u | (uint32_t)(3 * n); /* NLOOP, EOP */
    memcpy(&qw[0][0], &tag, 4);
    for (int t = 0; t < n; t++) {
        const int right = first ^ t;
        const uint8_t *c = right ? kGrey : kBrown;
        double p[3][2];
        corners(right, p);
        for (int k = 0; k < 3; k++) {
            float *v = qw[1 + (t * 3 + k) * RD_VU_QW_PRELIT];
            v[0] = (float)p[k][0];
            v[1] = (float)p[k][1];
            v[2] = right ? Z_RIGHT : Z_LEFT;
            v[3] = 1.0f;
            v[6] = 1.0f;
            v[7] = k == 0 ? 0.0f : 1.0f; /* the strip flag */
            for (int i = 0; i < 4; i++) {
                v[8 + i] = (float)c[i];
            }
        }
    }
    const RdVuBatchDesc b = {0, 0, 0};
    RdVuMeshDesc d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])qw;
    d.qwCount = 1 + (uint32_t)(3 * n) * RD_VU_QW_PRELIT;
    d.qwPerVertex = RD_VU_QW_PRELIT;
    d.batches = &b;
    d.batchCount = 1;
    d.debugName = n == 2 ? "room" : first ? "slab" : "wall";
    return rd_create_vu_mesh(&d);
}

static RdMesh piece(int right)
{
    return pieces(right, 1);
}

static void drawPiece(int right)
{
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    d.clip = RD_VU_CLIP_REGION;
    d.view = s_view;
    d.vu.mem[16][0] = d.vu.mem[17][1] = d.vu.mem[18][2] = 1.0f;
    d.vu.mem[19][0] = d.vu.mem[19][1] = 2048.0f; /* the GS's centre */
    d.vu.mem[19][0] += s_aside;
    d.vu.mem[19][3] = 1.0f;
    d.batchCount = 1;
    /* two parts of object 1, or (s_onePart) its part 0's two draws */
    rd_draw_vu_mesh(s_piece[right], &d,
                    s_onePart ? RD_KEY(1, 0, (uint32_t)right) : RD_KEY(1, (uint32_t)right, 0));
}

/* both triangles as one mesh, part 0's one draw */
static void drawWhole(void)
{
    const RdMesh left = s_piece[0];
    s_piece[0] = s_both;
    s_onePart = true;
    drawPiece(0);
    s_onePart = false;
    s_piece[0] = left;
}

/* a character's mesh: lit, a triangle of no size */
static void drawLit(void)
{
    if (s_lit.id == 0) {
        float qw[1 + 3 * RD_VU_QW_LIT][4];
        const RdVuBatchDesc b = {0, 0, 0};
        const uint32_t tag = 0x8000u | 3u;
        RdVuMeshDesc m;
        memset(qw, 0, sizeof(qw));
        memcpy(&qw[0][0], &tag, 4);
        for (int k = 0; k < 3; k++) {
            float *v = qw[1 + k * RD_VU_QW_LIT];
            v[0] = 200.0f;
            v[1] = 200.0f;
            v[2] = Z_LEFT;
            v[3] = v[6] = v[10] = 1.0f;
            v[11] = k == 0 ? 0.0f : 1.0f;
            v[15] = 127.0f;
        }
        memset(&m, 0, sizeof(m));
        m.qw = (const float (*)[4])qw;
        m.qwCount = 1 + 3 * RD_VU_QW_LIT;
        m.qwPerVertex = RD_VU_QW_LIT;
        m.batches = &b;
        m.batchCount = 1;
        m.debugName = "cloth";
        s_lit = rd_create_vu_mesh(&m);
        CHECK(s_lit.id != 0, "no lit mesh");
    }
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_LIT;
    d.code = 32;
    d.clip = RD_VU_CLIP_REGION;
    d.vu.mem[16][0] = d.vu.mem[17][1] = d.vu.mem[18][2] = 1.0f;
    d.vu.mem[19][0] = d.vu.mem[19][1] = 2048.0f;
    d.vu.mem[19][3] = 1.0f;
    d.batchCount = 1;
    rd_draw_vu_mesh(s_lit, &d, RD_KEY(3, 0, 0));
}

/* the pieces as the GIF's triangles: what a film or a menu may draw */
static void drawFilm(void)
{
    RdScreenVtx v[6];
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 6; i++) {
        double p[3][2];
        corners(i / 3, p);
        v[i].x = (int32_t)((2048.0 + p[i % 3][0]) * 16.0);
        v[i].y = (int32_t)((2048.0 + p[i % 3][1]) * 16.0);
        v[i].z = (uint32_t)(i < 3 ? Z_LEFT : Z_RIGHT);
        v[i].q = 1.0f;
        memcpy(v[i].rgba, i < 3 ? kBrown : kGrey, 4);
    }
    rd_screen_prims(RD_PRIM_TRIANGLES, v, 6, RD_SPACE_WORLD, 1, 0);
}

static void post(RdPostKind kind, const uint8_t rgba[4], uint32_t z, const uint8_t *lut)
{
    RdPostParams p;
    memset(&p, 0, sizeof(p));
    p.lut = lut;
    memcpy(p.rgba, rgba, 4);
    p.z = z;
    p.rect[0] = (float)(0x8000 - W * 8);
    p.rect[1] = (float)(0x8000 - H * 8);
    p.rect[2] = (float)(0x8000 + W * 8);
    p.rect[3] = (float)(0x8000 + H * 8);
    p.uv[0] = p.uv[1] = 8.0f;
    p.uv[2] = (float)(8 + W * 16);
    p.uv[3] = (float)(8 + H * 16);
    p.scalar[0] = p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.exactInt = kind != RD_POST_FOG;
    rd_post(kind, &p);
}

static void frame(int what)
{
    static uint8_t lut[256 * 4];
    static const uint8_t kPlain[4] = {0x80, 0x80, 0x80, 0x80};
    static const uint8_t kNone[4] = {0, 0, 0, 0}, kMark[4] = {0, 0, 0, 192};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, kBright, 1, 0);
    rd_texture_off();
    rd_abe(0);
    rd_pabe(0);
    rd_fba(0);
    rd_gouraud(1);
    rd_z_write(1);
    rd_test_gs(RD_TEST_Z_GEQUAL);
    if (what == FILM) {
        drawFilm();
    } else if (what == SIGN) {
        /* the room's one mesh is the left piece, under the two of the sign */
        drawPiece(0);
        drawLit();
        s_view = RD_VU_VIEW_LOCKED;
        drawPiece(0);
        drawPiece(1);
        s_view = RD_VU_VIEW_WORLD;
    } else if (what == WHOLE) {
        drawWhole();
    } else {
        s_onePart = what == SPLIT || what == OUTSIDE;
        drawPiece(0);
        drawPiece(1);
        s_onePart = false;
        if (what == OUTSIDE) {
            s_aside = 1200.0f; /* part 1, right of the picture */
            drawPiece(1);
            s_aside = 0.0f;
        }
    }
    if (what == FOG) {
        /* ZFog.c fogHostDraw's state and record */
        rd_select_list(4);
        rd_set_target(scene, scene, W, H, 0);
        rd_blend_func(RD_BLEND_LERP_AS, 128);
        rd_texture(rd_target_texture(scene, RD_VIEW_DEPTH), RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_z_write(0);
        rd_test_gs(RD_TEST_Z_GEQUAL);
        rd_sampler_filter(RD_FILTER_NEAREST, RD_FILTER_NEAREST);
        rd_abe(1);
        rd_gouraud(0);
        for (int i = 0; i < 256; i++) {
            lut[i * 4 + 0] = lut[i * 4 + 1] = lut[i * 4 + 2] = 255;
            lut[i * 4 + 3] = (uint8_t)(0x80 - i / 2);
        }
        post(RD_POST_FOG, kPlain, 0xFFFFFF, lut);
    }
    if (what == PASSES) {
        const RdTarget work = rd_target(RD_TARGET_WORK2), none = {0};
        rd_select_list(5);
        rd_set_target(work, none, W, H, 0);
        rd_clear_target(work, kNone, 1, 0);
        rd_set_target(scene, scene, W, H, 0);
        rd_texture_off();
        rd_z_write(0);
        rd_gouraud(0);
        rd_abe(1);
        rd_blend_func(RD_BLEND_CS_AS_ADD_CD, 0);
        rd_test_gs(RD_TEST_Z_ALWAYS);
        RdScreenVtx v[3]; /* black, added */
        memset(v, 0, sizeof(v));
        v[1].x = 64 * 16;
        v[2].y = 64 * 16;
        for (int k = 0; k < 3; k++) {
            v[k].x += 2048 * 16;
            v[k].y += 2048 * 16;
            v[k].q = 1.0f;
            v[k].rgba[3] = 0x80;
        }
        rd_screen_prims(RD_PRIM_TRIANGLES, v, 3, RD_SPACE_WORLD, 1, 0);
    }
    if (what == GLOW) {
        /* staticBlur.c cleanUpFB: SCENE's alpha alone, twice */
        rd_select_list(7);
        rd_set_target(scene, scene, W, H, 0);
        rd_texture_off();
        rd_z_write(0);
        rd_gouraud(0);
        rd_abe(1);
        rd_blend_func(RD_BLEND_CS_AS_ADD_CD, 0);
        rd_test_gs(RD_TEST_Z_ALWAYS);
        post(RD_POST_FLARE, kNone, 0, NULL);
        rd_test_gs(RD_TEST_Z_GEQUAL);
        post(RD_POST_FLARE, kMark, 1, NULL);
    }
    rd_end_frame(0); /* replayed (interpolation is off) */
}

typedef struct Shot {
    uint8_t *px;
    float *z; /* NULL where the depth does not read back */
    uint32_t w, h, fills;
    uint64_t noFog, late, afterAlpha;
} Shot;

/* read SCENE's depth back too: from the first such read on the store plan
 * keeps SCENE's depth for it, which would hide a store it wrongly drops, so
 * the pictures come first without one */
static bool s_depth;

static Shot take(int what, bool fill)
{
    Shot s;
    memset(&s, 0, sizeof(s));
    rd__crack_fill_set_enabled(fill);
    RdCrackCounts a, b;
    rd__crack_fill_counts(&a);
    frame(what);
    s.fills = g_rdPerf.crackFillPasses;
    rd__crack_fill_counts(&b);
    s.noFog = b.noFog - a.noFog;
    s.late = b.late - a.late;
    s.afterAlpha = b.afterAlpha - a.afterAlpha;
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const RdTargetRec *t = rd__target_rec(scene.id);
    const size_t n = t ? (size_t)t->tw * t->th : 0;
    s.px = malloc(n * 4 + 4);
    s.z = malloc(n * sizeof(float) + 4);
    if (!s.px || !s.z || !rd__read_target(scene, s.px, n * 4, &s.w, &s.h)) {
        CHECK(0, "SCENE not read back");
        exit(1);
    }
    uint32_t zw = 0, zh = 0;
    if (!s_depth || !rhi_limits()->depthReadback ||
        !rd__read_target_depth(scene, s.z, n * sizeof(float), &zw, &zh) || zw != s.w) {
        free(s.z);
        s.z = NULL;
    }
    return s;
}

static void drop(Shot *s)
{
    free(s->px);
    free(s->z);
}

/* the texels of the background along the line, between the left piece's ends
 * (a margin inside them): neither piece's */
static int dots(const Shot *s)
{
    int n = 0;
    for (uint32_t y = 0; y < s->h; y++) {
        const double gy = (double)y * H / s->h - H / 2.0;
        const double gx = LINE16(gy) / 16.0 + W / 2.0;
        for (uint32_t x = 0; gy > L0 + 8.0 && gy < L1 - 8.0 && x < s->w; x++) {
            const double d = (double)x * W / s->w - gx;
            const uint8_t *p = &s->px[((size_t)y * s->w + x) * 4];
            n += d > -2.0 && d < 2.0 && p[0] == kBright[0] && p[1] == kBright[1] &&
                 p[2] == kBright[2];
        }
    }
    return n;
}

/* the filled picture b against a: the texels that differ, those of them that
 * were not the background or did not take a neighbour's colour, and the
 * depths that differ */
static void compare(const Shot *a, const Shot *b, int *diff, int *bad, int *depth)
{
    *diff = *bad = *depth = 0;
    CHECK(a->w == b->w && a->h == b->h, "the sizes");
    for (uint32_t y = 0; y < a->h; y++) {
        for (uint32_t x = 0; x < a->w; x++) {
            const size_t i = (size_t)y * a->w + x;
            *depth += a->z && b->z && a->z[i] != b->z[i];
            if (memcmp(&a->px[i * 4], &b->px[i * 4], 4) == 0) {
                continue;
            }
            (*diff)++;
            bool from = false;
            static const int kD[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            for (int k = 0; k < 4; k++) {
                const int64_t nx = (int64_t)x + kD[k][0], ny = (int64_t)y + kD[k][1];
                if (nx >= 0 && ny >= 0 && nx < a->w && ny < a->h) {
                    from |=
                        memcmp(&a->px[((size_t)ny * a->w + (size_t)nx) * 4], &b->px[i * 4], 3) == 0;
                }
            }
            *bad += !from || memcmp(&a->px[i * 4], kBright, 3) != 0;
        }
    }
}

static void settings(RdSettings *st, RdPreset preset, float scale)
{
    memset(st, 0, sizeof(*st));
    st->outputWidth = 640;
    st->outputHeight = 480;
    st->aspect = 4.0f / 3.0f;
    st->preset = preset;
    st->sceneScale = scale;
}

/* stderr since the last call, given on to stdout: whether word is in it, and
 * the pre-pass check's "N of M pixels drawn" */
static bool said(const char *log, const char *word, unsigned long *pixels)
{
    static char line[4096];
    static long from;
    bool found = false;
    fflush(stderr);
    FILE *f = fopen(log, "r");
    if (!f) {
        CHECK(0, "%s not read back", log);
        return false;
    }
    (void)fseek(f, from, SEEK_SET);
    while (fgets(line, sizeof(line), f)) {
        fputs(line, stdout);
        found = found || strstr(line, word) != NULL;
        const char *at = strstr(line, " pixels drawn");
        const char *of = at ? strstr(line, "triangle slots), ") : NULL;
        if (of) {
            *pixels = strtoul(of + strlen("triangle slots), "), NULL, 10);
        }
    }
    from = ftell(f);
    fclose(f);
    return found;
}

/* the pre-pass check with the fill off, for its count of pixels; then the
 * start's checks and its rate card with it on */
static int checks(const char *log)
{
    static const char kSaid[] = "crack fill: a picture without fog";
    unsigned long pixels[2] = {0, 0};
    if (!freopen(log, "w", stderr)) {
        printf("FAIL: %s not opened\n", log);
        return 1;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    for (int on = 0; on < 2; on++) {
        RdSettings st;
        settings(&st, RD_PRESET_ENHANCED, 2.0f);
        rd__crack_fill_set_enabled(on != 0);
        if (!rd_init(W, H, &st, NULL)) {
            printf("rd_crack_nofog_test: SKIP: no device\n");
            return 77;
        }
        rd__crack_fill_count_all(true);
        (void)rd_blend_selftest();
        (void)rd_vuprepass_selftest();
        if (on) {
            (void)rd_fog_selftest();
        }
        RdCrackCounts c;
        rd__crack_fill_counts(&c);
        const uint64_t tests = c.noFog;
        if (on) {
            rd_rate_card();
        }
        rd__crack_fill_counts(&c);
        const bool line = said(log, kSaid, &pixels[on]);
        printf("checks, fill %s: %llu fills without fog in the self-tests, %llu in the rate card; "
               "the line %s; the pre-pass check drew %lu pixels\n",
               on ? "on" : "off", (unsigned long long)tests, (unsigned long long)(c.noFog - tests),
               line ? "said" : "not said", pixels[on]);
        CHECK(tests == 0, "%llu fills in the start's self-tests", (unsigned long long)tests);
        CHECK(c.noFog == tests, "%llu fills in the rate card",
              (unsigned long long)(c.noFog - tests));
        CHECK(!line, "the once-a-run line said before the game's first picture");
        if (on) {
            CHECK(pixels[0] != 0 && pixels[0] == pixels[1],
                  "the pre-pass check drew %lu pixels, %lu with the fill off", pixels[1],
                  pixels[0]);
            s_piece[0] = piece(0);
            s_piece[1] = piece(1);
            frame(PLAIN);
            rd__crack_fill_counts(&c);
            CHECK(c.noFog == 1, "%llu fills in the game's first picture",
                  (unsigned long long)c.noFog);
            CHECK(said(log, kSaid, &pixels[on]), "the line not said at the game's first picture");
        }
        rd_shutdown();
    }
    printf("rd_crack_nofog_test checks: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}

int main(int argc, char **argv)
{
    rd__set_not_implemented_fatal(true);
    if (argc > 2 && strcmp(argv[1], "checks") == 0) {
        return checks(argv[2]);
    }
    RdSettings st;
    settings(&st, RD_PRESET_ENHANCED, 2.0f);
    if (!rd_init(W, H, &st, NULL)) {
        printf("rd_crack_nofog_test: SKIP: no device\n");
        return 77;
    }
    s_piece[0] = piece(0);
    s_piece[1] = piece(1);
    s_both = pieces(0, 2);
    rd__crack_fill_count_all(true);
    int diff, bad, depth;

    Shot off = take(PLAIN, false), on = take(PLAIN, true);
    int d0 = dots(&off), d1 = dots(&on);
    compare(&off, &on, &diff, &bad, &depth);
    printf("plain: %ux%u, %d dots without the fill, %d with it; %d texels differ (%d not a dot's "
           "or not a neighbour's colour), %d depths; %u fill passes, %llu without fog\n",
           off.w, off.h, d0, d1, diff, bad, depth, on.fills, (unsigned long long)on.noFog);
    CHECK(off.w == W * 2, "SCENE is %u wide", off.w);
    CHECK(d0 >= 20, "%d dots without the fill: the scene has no gap to close", d0);
    CHECK(off.fills == 0, "a fill pass with the fill off");
    CHECK(d1 == 0, "%d dots left with the fill on and no fog", d1);
    CHECK(diff >= d0 && bad == 0 && depth == 0, "more than the dots changed");
    CHECK(on.fills == 1 && on.noFog == 1 && on.late == 1, "%u fill passes, %llu without fog",
          on.fills, (unsigned long long)on.noFog);

    int rgb = 0;
    Shot passes = take(PASSES, true);
    for (size_t i = 0; i < (size_t)on.w * on.h; i++) {
        rgb += memcmp(&passes.px[i * 4], &on.px[i * 4], 3) != 0;
    }
    printf("passes: %d dots, %d texels' RGB not plain's\n", dots(&passes), rgb);
    CHECK(dots(&passes) == 0 && rgb == 0, "the fill read a depth the store plan had dropped");
    drop(&passes);

    Shot glow = take(GLOW, true);
    rgb = 0;
    for (size_t i = 0; i < (size_t)on.w * on.h; i++) {
        rgb += memcmp(&glow.px[i * 4], &on.px[i * 4], 3) != 0;
    }
    printf("glow: %d dots, %d texels' RGB not plain's; %llu fills after the glow's alpha\n",
           dots(&glow), rgb, (unsigned long long)glow.afterAlpha);
    CHECK(dots(&glow) == 0 && rgb == 0, "the glow's alpha sprites change the fill");
    CHECK(glow.noFog == 1 && glow.afterAlpha == 1, "the fill did not wait past them");
    drop(&glow);
    drop(&off);
    drop(&on);

    /* the first picture with fog is the fog's depth check's own */
    Shot probe = take(FOG, false);
    drop(&probe);
    off = take(FOG, false);
    on = take(FOG, true);
    compare(&off, &on, &diff, &bad, &depth);
    printf("fog: %d texels differ, %d depths; %u fill passes, %llu without fog\n", diff, depth,
           on.fills, (unsigned long long)on.noFog);
    CHECK(diff >= 20 && depth == 0, "%d texels filled under the fog", diff);
    CHECK(on.late == 1 && on.noFog == 0, "the fog's own fill: %llu, %llu without fog",
          (unsigned long long)on.late, (unsigned long long)on.noFog);
    drop(&off);
    drop(&on);

    static RdBenchFrame bench;
    CHECK(rd_bench_frame_adopt(&bench, rd__last_frame()), "the bench took no copy of the frame");
    for (int row = 0; row < 2; row++) {
        RdBenchVariant v;
        memset(&v, 0, sizeof(v));
        v.classes = row ? RD_BENCH_BIT(RD_BENCH_C_FOG) : 0u;
        RdCrackCounts a, b;
        rd__crack_fill_counts(&a);
        const uint32_t out = rd_bench_apply(&bench, &v);
        CHECK(rd__replay_frame(&bench.f, 0, false), "the bench's row not replayed");
        rd__crack_fill_counts(&b);
        printf("bench: %s: %u commands left out, %llu fills, %llu without fog\n",
               row ? "without the fog" : "the baseline", out, (unsigned long long)(b.late - a.late),
               (unsigned long long)(b.noFog - a.noFog));
        CHECK((out != 0) == (row == 1), "%u commands left out", out);
        CHECK(b.late - a.late == (row ? 0u : 1u) && b.noFog == a.noFog, "the row's fill");
    }
    rd_bench_switches_restore();
    rd_bench_frame_free(&bench);

    /* the pieces' key names object 1; the filter keeps both */
    const void *const own[1] = {(const void *)(uintptr_t)1};
    off = take(PLAIN, false);
    rd_set_draw_filter(true, own, 1);
    on = take(PLAIN, true);
    rd_set_draw_filter(false, NULL, 0);
    compare(&off, &on, &diff, &bad, &depth);
    d0 = dots(&on);
    printf("object: %d dots, %u fill passes, %llu without fog; %d texels are not the fill off's\n",
           d0, on.fills, (unsigned long long)on.noFog, diff);
    CHECK(d0 >= 20 && diff == 0, "the filter does not keep the pieces, or the picture changed");
    CHECK(on.fills == 0 && on.noFog == 0 && on.late == 0, "a picture of one object is filled");
    drop(&off);
    drop(&on);
    on = take(PLAIN, true);
    CHECK(on.fills == 1 && on.noFog == 1 && dots(&on) == 0, "the room after it is not filled");
    drop(&on);

    off = take(SIGN, false);
    on = take(SIGN, true);
    compare(&off, &on, &diff, &bad, &depth);
    d0 = dots(&on);
    printf("sign: %d dots, %u fill passes, %d texels are not the fill off's\n", d0, on.fills, diff);
    CHECK(d0 >= 20 && on.fills == 0 && on.late == 0 && diff == 0, "a sign's picture is filled");
    drop(&off);
    drop(&on);

    /* one part of a room as one mesh and as two */
    Shot whole = take(WHOLE, false);
    off = take(SPLIT, false);
    CHECK(whole.w == off.w && whole.h == off.h &&
              memcmp(whole.px, off.px, (size_t)off.w * off.h * 4) == 0,
          "the part as one mesh and as two is not one picture with the fill off");
    drop(&whole);
    whole = take(WHOLE, true);
    on = take(SPLIT, true);
    compare(&whole, &on, &diff, &bad, &depth);
    d0 = dots(&on);
    printf("split: %d texels of the part as two meshes are not the one mesh's; %d dots, %u and "
           "%u fill passes\n",
           diff, d0, whole.fills, on.fills);
    CHECK(diff == 0 && whole.fills == on.fills,
          "the picture depends on how a part is split into meshes: %d texels, %u and %u fills",
          diff, whole.fills, on.fills);
    CHECK(d0 >= 20 && on.fills == 0 && on.late == 0 && on.noFog == 0,
          "one part alone is filled: %d dots, %u fills", d0, on.fills);
    CHECK(memcmp(off.px, on.px, (size_t)on.w * on.h * 4) == 0, "the switch changes one part");
    drop(&whole);
    drop(&off);
    drop(&on);

    /* a second part, outside the picture: drawn or left out */
    RdVisCounts seen;
    rd__vis_set_mode(RD_VIS_OFF);
    off = take(OUTSIDE, true);
    rd__vis_set_mode(RD_VIS_FRUSTUM);
    on = take(OUTSIDE, true);
    rd__vis_counts(&seen);
    rd__vis_set_mode(-1);
    compare(&off, &on, &diff, &bad, &depth);
    printf("outside: %u draws left out; %d texels are not the test off's; %d and %d dots, %u and "
           "%u fill passes\n",
           seen.skipped, diff, dots(&off), dots(&on), off.fills, on.fills);
    CHECK(seen.skipped == 1, "%u draws left out, not the part outside alone", seen.skipped);
    CHECK(diff == 0 && off.fills == 1 && on.fills == 1 && dots(&on) == 0,
          "leaving out what is outside the picture changes the fill: %d texels, %u and %u fills",
          diff, off.fills, on.fills);
    drop(&off);
    drop(&on);

    Shot film = take(FILM, true);
    d0 = dots(&film);
    printf("film: %d dots, %u fill passes\n", d0, film.fills);
    CHECK(d0 >= 20 && film.fills == 0 && film.late == 0, "a picture without a room is filled");
    drop(&film);

    s_depth = true;
    off = take(PLAIN, false);
    on = take(PLAIN, true);
    compare(&off, &on, &diff, &bad, &depth);
    printf("depth: %s, %d texels differ, %d depths\n", on.z ? "read back" : "not on this device",
           diff, depth);
    CHECK(diff >= d0 && bad == 0 && depth == 0, "the fill changes the depth");
    drop(&off);
    drop(&on);

    frame(PLAIN);
    rd_begin_frame();
    rd_end_frame(1); /* kept: lists 11 and 12 */
    printf("keep: %u fill passes\n", g_rdPerf.crackFillPasses);
    CHECK(g_rdPerf.crackFillPasses == 0, "a fill in a kept picture");

    settings(&st, RD_PRESET_ORIGINAL, 1.0f);
    rd_set_settings(&st);
    off = take(PLAIN, false);
    on = take(PLAIN, true);
    d0 = dots(&on);
    printf("original: %ux%u, %d dots, %u fill passes\n", on.w, on.h, d0, on.fills);
    CHECK(on.w == W && on.h == H, "Original at 1x is %ux%u", on.w, on.h);
    CHECK(d0 >= 5 && on.fills == 0 && on.late == 0, "Original's gaps: %d", d0);
    CHECK(memcmp(off.px, on.px, (size_t)on.w * on.h * 4) == 0, "the switch changes Original");
    drop(&off);
    drop(&on);

    rd_shutdown();
    printf("rd_crack_nofog_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
