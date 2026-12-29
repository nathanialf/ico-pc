/* rd_ring_test: the upload ring is as large as the pictures need
 * (rd_ring.h).  Making a larger one is a stop on a computer where each
 * graphics call is slow, so the estimate must not ask for many times what a
 * picture writes.  A synthetic scene: static meshes of many batches
 * drawn many times (code 32 and code 36), skinned meshes, a sprite.
 *
 *   the first picture, where every mesh and texture is new: it fits, and the
 *     estimate is at most FACTOR times what it writes, SLACK more
 *   settled pictures: the same, and no ring made anew
 *   a stage change (other meshes, a large texture): the ring grows at most
 *     once a frame slot, and the pictures after it make none
 *   a ring that is too small in the middle of a picture (--small, under
 *     ICO_RD_FAKE_RING=64): it grows there, no draw is lost, and SCENE is the
 *     same as the pictures after it, whose ring is large enough from the
 *     start; the bytes written are the same
 *   where larger rings are refused in the middle of a picture: the picture
 *     ends and the next that fits draws whole
 *   on OpenGL ES without buffer storage (its twin): no byte is sent as a
 *     buffer is made
 *
 * Any backend; 77 without a device. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1 /* asan_keep_driver.h */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asan_keep_driver.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_ring.h"
#include "rhi.h"
#ifdef RD_RING_TEST_GL
#include "gl/gl_loader.h"
#include "gl/rhi_gl.h"
#endif

static int s_fail;

#ifdef RD_RING_TEST_GL
/* the driver's glBufferData, and the bytes the calls through it carried */
static PFNGLBUFFERDATAPROC s_bufferData;
static uint64_t s_sent;
static uint32_t s_made;

static void APIENTRY countBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage)
{
    s_made++;
    s_sent += data != NULL ? (uint64_t)size : 0u;
    s_bufferData(target, size, data, usage);
}
#endif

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
#define BATCHES 40
#define STRIP 24
#define MESHES 6
#define DRAWS 60
/* the estimate against what is written: the likely form of each draw, a
   quarter more, whole textures; and the replay's own 64 KB with alignment */
#define FACTOR 3u
#define SLACK (256u * 1024u)

static RdMesh s_mesh[2][MESHES], s_skin;
static RdTex s_tex, s_big;
static uint8_t s_first[W * H * 4];

/* BATCHES strips of STRIP vertices, a row of the picture each; seed moves
   and colours it */
static RdMesh strips(uint32_t qpv, uint32_t seed)
{
    const uint32_t n = BATCHES * (1u + STRIP * qpv);
    float (*qw)[4] = calloc(n, sizeof(*qw));
    static RdVuBatchDesc bd[BATCHES];
    memset(bd, 0, sizeof(bd));
    uint32_t at = 0;
    for (uint32_t b = 0; b < BATCHES; b++) {
        bd[b].firstQw = at;
        const uint32_t tag = 0x8000u | STRIP; /* NLOOP, EOP */
        memcpy(&qw[at++][0], &tag, 4);
        for (uint32_t k = 0; k < STRIP; k++) {
            float (*v)[4] = &qw[at];
            v[0][0] = 1850.0f + (float)(k / 2u) * 30.0f + (float)seed;
            v[0][1] = 1850.0f + (float)b * 9.0f + (float)(k & 1u) * 8.0f;
            v[0][2] = 1000000.0f + (float)(b * 7u + seed);
            v[0][3] = 1.0f;
            float *st = v[qpv == RD_VU_QW_SKIN ? 3 : 1];
            float *rgba = v[qpv == RD_VU_QW_SKIN ? 4 : 2];
            if (qpv == RD_VU_QW_SKIN) {
                const int32_t addr = 16;
                v[1][2] = 1.0f;
                memcpy(&v[2][0], &addr, 4);
                v[2][1] = 1.0f;
                memcpy(&v[2][2], &addr, 4);
            }
            st[0] = (float)k / STRIP;
            st[1] = (float)b / BATCHES;
            st[2] = 1.0f;
            st[3] = k < 2u ? 0.0f : 1.0f; /* the strip flag */
            rgba[0] = (float)((seed * 40u + b * 3u) & 0x7Fu);
            rgba[1] = (float)((k * 5u + seed) & 0x7Fu);
            rgba[2] = 90.0f;
            rgba[3] = 128.0f;
            at += qpv;
        }
    }
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = n;
    md.qwPerVertex = qpv;
    md.batchCount = BATCHES;
    md.batches = bd;
    md.debugName = "ring test";
    const RdMesh m = rd_create_vu_mesh(&md);
    free(qw);
    return m;
}

static RdTex texture(uint32_t side, uint32_t seed)
{
    uint8_t *px = malloc((size_t)side * side * 4u);
    for (uint32_t i = 0; i < side * side * 4u; i++) {
        px[i] = (uint8_t)((i * 31u + seed * 17u + (i >> 9)) & 0x7Fu);
    }
    const RdTex t = rd_create_texture(side, side, px, RD_TEXA_80_80, "ring test");
    free(px);
    return t;
}

static void picture(int stage)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    static const char key;
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_z_write(1);
    rd_test_gs(RD_TEST_Z_GEQUAL);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 0);
    rd_abe(0);
    rd_pabe(0);
    rd_fba(0);
    rd_gouraud(1);
    rd_sampler_tex1(0x60ull);
    rd_texture(stage ? s_big : s_tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    for (int i = 0; i < DRAWS + 4; i++) {
        float bones[4][4];
        RdVuDraw d;
        memset(&d, 0, sizeof(d));
        const bool skin = i >= DRAWS;
        d.prog = skin ? RD_PROG_SKIN : RD_PROG_PRELIT;
        d.code = skin ? 20 : i % 4 == 3 ? 36 : 32;
        d.clip = d.code == 36 ? RD_VU_CLIP_SCISSOR : RD_VU_CLIP_REGION;
        for (int c = 0; c < 4; c++) {
            d.vu.mem[16 + c][c] = 1.0f;
            if (skin) {
                d.vu.mem[4 + c][c] = 1.0f;
            }
        }
        d.vu.mem[19][0] = (float)(i % 10) * 6.0f;
        d.vu.mem[19][1] = (float)(i / 10) * 5.0f;
        d.vu.mem[23][3] = 1.0f;
        d.vu.mem[22][2] = 1.0f / 1020000.0f;
        if (skin) {
            memset(bones, 0, sizeof(bones));
            for (int c = 0; c < 4; c++) {
                bones[c][c] = 1.0f;
            }
            bones[3][0] = (float)i;
            d.bones = (const float (*)[4])bones;
            d.boneQw = 4;
        }
        rd_draw_vu_mesh(skin ? s_skin : s_mesh[stage][i % MESHES], &d, RD_KEY(&key, 0, i));
    }
    rd_end_frame(0); /* replayed */
}

static uint32_t grown(void)
{
    RdRingCounts n;
    rd__ring_counts(&n);
    return n.grown;
}

/* a picture's estimate against what it wrote */
static void judge(const char *what)
{
    const uint64_t est = rd__ring_terms_sum(rd__ring_terms()), used = g_rdPerf.uploadBytes;
    printf("%s: the estimate %llu KB, written %llu KB, the ring %llu MB\n", what,
           (unsigned long long)(est >> 10), (unsigned long long)(used >> 10),
           (unsigned long long)(g_rd.ringCap[rd__ring_slot()] >> 20));
    CHECK(used > 0 && est <= FACTOR * used + SLACK,
          "%s: the estimate is %llu bytes, %u times the %llu written and %u more allowed", what,
          (unsigned long long)est, FACTOR, (unsigned long long)used, SLACK);
}

static const uint8_t *sceneNow(void)
{
    static uint8_t px[W * H * 4];
    uint32_t w = 0, h = 0;
    CHECK(rd__read_target(rd_target(RD_TARGET_SCENE), px, sizeof(px), &w, &h) && w == W && h == H,
          "SCENE not read");
    return px;
}

static void need(void)
{
    picture(0);
    judge("the first picture");
    for (int i = 0; i < 4; i++) {
        picture(0);
    }
    uint32_t n = grown();
    for (int i = 0; i < 6; i++) {
        picture(0);
        judge("a settled picture");
    }
    CHECK(grown() == n, "%u rings made larger over settled pictures", grown() - n);
    n = grown();
    picture(1);
    judge("a stage change's first picture");
    for (int i = 0; i < 3; i++) {
        picture(1);
    }
    const uint32_t change = grown() - n;
    CHECK(change <= RHI_FRAMES_IN_FLIGHT, "%u rings made larger at a stage change", change);
    n = grown();
    for (int i = 0; i < 6; i++) {
        picture(i & 1);
    }
    CHECK(grown() == n, "%u rings made larger after the stage change", grown() - n);
    RdRingCounts c;
    rd__ring_counts(&c);
    printf("a picture wrote at most %.3f of its estimate; %u past it, %u rings made in the middle "
           "of one\n",
           c.use, c.past, c.mid);
    CHECK(c.past == 0, "%u pictures wrote more than estimated (%.3f)", c.past, c.use);
    CHECK(c.mid == 0, "%u rings made in the middle of a picture", c.mid);
    char line[400];
    CHECK(rd_ring_block(line, sizeof line) > 0 && strstr(line, "the most a picture wrote"),
          "the 10 s line: %s", line);
    printf("%s\n", line);
    CHECK(rd_ring_block(line, sizeof line) == 0, "a 10 s line without a picture: %s", line);
}

static void small(void)
{
    RdRingCounts n0, n1;
    rd__ring_counts(&n0);
    picture(0);
    rd__ring_counts(&n1);
    printf("the first picture: %u growths, %u in its middle, the longest %.2f ms (backend %d)\n",
           n1.grown - n0.grown, n1.mid - n0.mid, n1.growMaxMs, (int)rhi_backend());
    CHECK(n1.mid > n0.mid, "no growth in the middle of the first picture");
    const uint32_t draws = g_rdPerf.vuDraws;
    memcpy(s_first, sceneNow(), sizeof(s_first));
    bool drawn = false;
    for (size_t i = 4; i < sizeof(s_first) && !drawn; i += 4) {
        drawn = memcmp(&s_first[i], s_first, 4) != 0;
    }
    CHECK(drawn, "SCENE is one colour");
    for (int i = 0; i < 6; i++) {
        picture(0);
        rd__ring_counts(&n1);
        CHECK(g_rdPerf.vuDraws == draws, "picture %d: %u VU draws, %u in the first", i,
              g_rdPerf.vuDraws, draws);
        CHECK(memcmp(sceneNow(), s_first, sizeof(s_first)) == 0,
              "picture %d differs from the one whose ring grew in its middle", i);
    }
    const uint32_t mid = n1.mid;
    for (int i = 0; i < 4; i++) {
        picture(0);
    }
    rd__ring_counts(&n1);
    CHECK(n1.mid == mid, "%u growths in the middle of settled pictures", n1.mid - mid);
    /* a stage change with every larger ring refused: the picture ends, and
       the next that fits draws whole */
    g_rdRingFailOver = 1;
    picture(1);
    picture(1);
    g_rdRingFailOver = 0;
    for (int i = 0; i < 3; i++) {
        picture(0);
    }
    CHECK(memcmp(sceneNow(), s_first, sizeof(s_first)) == 0, "after refused rings: a difference");
}

int main(int argc, char **argv)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(W, H, &st, NULL)) {
        printf("rd_ring_test: SKIP: no device\n");
        return 77;
    }
    asan_keep_driver();
#ifdef RD_RING_TEST_GL
    s_bufferData = rhi_gl_funcs.BufferData;
    if (s_bufferData) {
        rhi_gl_funcs.BufferData = countBufferData;
    }
#endif
    for (uint32_t i = 0; i < MESHES; i++) {
        s_mesh[0][i] = strips(RD_VU_QW_PRELIT, i);
        s_mesh[1][i] = strips(RD_VU_QW_PRELIT, 20u + i);
    }
    s_skin = strips(RD_VU_QW_SKIN, 9u);
    s_tex = texture(64, 1);
    s_big = texture(1024, 2);
    if (argc > 1 && strcmp(argv[1], "--small") == 0) {
        small();
    } else {
        need();
    }
    rd_shutdown();
#ifdef RD_RING_TEST_GL
    {
        RhiGlEsFallCounts c;
        rhi_gl_es_fall_counts(&c);
        if (c.used & RHI_GL_ES_FALL_BUFFERS) {
            printf("the buffers' copies: %llu bytes sent as they were made\n",
                   (unsigned long long)s_sent);
            CHECK(s_made > 0, "no buffer made through the counted call");
            CHECK(s_sent == 0, "%llu bytes sent as the buffers were made",
                  (unsigned long long)s_sent);
        }
    }
#endif
    printf("rd_ring_test: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}
