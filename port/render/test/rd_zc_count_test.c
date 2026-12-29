/* rd_zc_count_test.c: what the zero cut's sprite check (rd_zero_cut.c) costs
 * a particle command, and that it changes no byte.
 *
 * The pictures are shaped like the game's smoke: 12 commands of 80 sprites of
 * one 256 x 256 image of sixteen puffs, grey 128, every sprite's alpha its
 * own, all of them moving from picture to picture.  Over PICTURES of them:
 *   calls   with the check a command records its runs in place of one draw
 *           and nothing else is asked of the driver: the draws more are the
 *           runs less the commands; no copy, readback, wait or list more;
 *   bytes   once the image is known no byte of it is hashed again, and no
 *           footprint read: every sprite answered from a kept cell; an image
 *           that changes is hashed once;
 *   time    the render thread's time in list 6, the quickest of the pictures
 *           on each arm: on Vulkan at most FACTOR times that without it;
 *   picture SCENE byte for byte the same with it and without it;
 *   trial   the check timed in play (rd_zc_judge.h): one frame shown until
 *           the trial is over, both arms drawn, SCENE the same in each, the
 *           other timings (rd_ab.h) held meanwhile;
 *   parts   a part of the image changed (rd_update_texture_rect): the check
 *           sees the new texels.
 * Any backend; 77 without a device. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1 /* asan_keep_driver.h */
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "asan_keep_driver.h"
#include "rd_ab_run.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_zc_fast.h"
#include "rd_zc_judge.h"
#include "rd_zero_cut.h"
#include "rhi.h"

#define W 512
#define H 448
#define TEXW 256
#define CELL 64
#define CMDS 12
#define SPR 80
#define PICTURES 24
#define SETTLED 8 /* of them first: the pipelines made, the image and its cells known */
/* the most the check and its runs' draws may take in list 6 on Vulkan, in
   times the commands' own recording (a few microseconds a command).  The
   check as it was before this test took 70 times.  On OpenGL the recording is
   the driver's calls, which the machine's load moves as much as the check
   does: there the time is printed, and the counts above decide */
#define FACTOR 30.0

static RdFrame s_f;
static RdTex s_tex;
static uint32_t s_scene;
static uint8_t s_px[TEXW * TEXW * 4];

static void qw4(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

static float bitsF(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void block(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    qw4(m[0], 0, 0, 0, 1);
    qw4(m[1], 4095, 4095, 0, 16777215);
    qw4(m[3], bitsF(0x8000u), bitsF(0x302EC000u), bitsF(0x512u), 0);
    qw4(m[4], 16, 0, 0, 0);
    qw4(m[5], 0, 16, 0, 0);
    qw4(m[6], 2048, 2048, 3145728, 1);
    qw4(m[7], 0, 0, -3145728, 0);
    qw4(m[8], 1024, 0, 0, 0);
    qw4(m[9], 0, 1024, 0, 0);
    qw4(m[10], 0, 0, 1048576, 0);
    qw4(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    qw4(m[20], 0.015625f, 0, 0, 0);
    qw4(m[21], 0, 0.015625f, 0, 0);
    qw4(m[22], 0, 0, 2, 1);
    qw4(m[23], 0, 0, -3, 0);
}

/* sixteen puffs, each its own radius and strength, dark between them */
static void puffs(void)
{
    for (int y = 0; y < TEXW; y++) {
        for (int x = 0; x < TEXW; x++) {
            const int cell = (y / CELL) * 4 + x / CELL;
            const float dx = (float)(x % CELL) - 31.5f, dy = (float)(y % CELL) - 31.5f;
            const float r = sqrtf(dx * dx + dy * dy) / (12.0f + (float)cell);
            const float v = r > 1.0f ? 0.0f : (1.0f - r) * (1.0f - r);
            uint8_t *p = &s_px[(y * TEXW + x) * 4];
            p[0] = p[1] = p[2] = (uint8_t)(230.0f * v);
            p[3] = (uint8_t)(128.0f * v);
        }
    }
}

static void put(bool ok)
{
    if (!ok) {
        CHECK(false, "the frame could not be built");
    }
}

static void particles(int cmd, int picture)
{
    float q[6 + 2 * SPR][4];
    memset(q, 0, sizeof(q));
    q[0][0] = bitsF(SPR);
    qw4(q[3], 1024.0f, 1024.0f, 0.0f, 0.1f);
    qw4(q[4], 3071.0f, 3071.0f, 0.0f, 100000.0f);
    qw4(q[5], 1.0f, 0.25f, 0.25f, 0.0f); /* size scale, du, dv: one puff */
    const float z = 2.0f;
    for (int k = 0; k < SPR; k++) {
        const int n = cmd * SPR + k, cell = (cmd + k) % 16;
        const float t = (float)(picture + n * 7) * 0.031f;
        const float gx = 2048.0f + sinf(t * 1.3f + (float)cmd) * 210.0f;
        const float gy = 2048.0f + cosf(t * 1.7f + (float)k) * 180.0f;
        qw4(q[6 + 2 * k], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z,
            1500.0f + (float)(n % 9) * 200.0f);
        /* a sprite's life: strong, fading, nothing */
        const int alpha = (n * 13 + picture * 3) % 160;
        qw4(q[7 + 2 * k], (float)(cell % 4) * 0.25f, (float)(cell / 4) * 0.25f, 128.0f,
            (float)(alpha > 128 ? 0 : alpha));
    }
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 18;
    p.clip = RD_VU_CLIP_REGION;
    p.prog = RD_PROG_PARTICLE;
    p.vertsPerBatch = SPR;
    p.qwPerVertex = RD_VU_QW_PARTICLE;
    p.streamQw = 6 + 2 * SPR;
    block(&vu);
    static uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock) + sizeof(q)];
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    memcpy(buf + sizeof(p) + sizeof(vu), q, sizeof(q));
    const uint32_t off = rd__frame_payload(&s_f, buf, (uint32_t)sizeof(buf));
    RdCmd *c = rd__st_push(&s_f, 6, RDC_PARTICLES);
    put(c != NULL);
    if (c) {
        c->b[0] = p.prog;
        c->b[1] = p.code;
        c->b[2] = p.clip;
        c->u[1] = off;
        c->u[2] = (uint32_t)sizeof(buf);
        c->keyLo = 2u + (uint32_t)cmd;
    }
}

static RdCmd *push(int list, uint8_t type)
{
    RdCmd *c = rd__st_push(&s_f, list, type);
    static RdCmd none;
    put(c != NULL);
    return c ? c : &none;
}

static void build(int picture)
{
    rd__frame_free(&s_f);
    memset(&s_f, 0, sizeof(s_f));
    rd__reset_state_block(&s_f.startState);
    s_f.gsW = W;
    s_f.gsH = H;
    s_f.number = 100u + (uint32_t)picture;
    put(rd__st_target(&s_f, 0, s_scene, W, H));
    RdCmd *c = push(0, RDC_CLEAR);
    c->u[0] = s_scene;
    c->b[0] = 0x20;
    c->b[1] = 0x30;
    c->b[2] = 0x40;
    c->b[3] = 0x80;
    c->b[4] = 1;
    c->u[1] = 0;
    put(rd__st_push1(&s_f, 0, RDC_COLCLAMP, 1) && rd__st_push1(&s_f, 0, RDC_SHADE, 1) &&
        rd__st_push1(&s_f, 0, RDC_TEXA, RD_TEXA_80_80));
    c = push(6, RDC_BLEND);
    c->b[0] = RD_BLEND_CS_AS_ADD_CD;
    c->b[1] = 0x80;
    c->b[2] = 1;
    put(rd__st_push1(&s_f, 6, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(&s_f, 6, RDC_FBA, 0) &&
        rd__st_push1(&s_f, 6, RDC_PABE, 0) && rd__st_push1(&s_f, 6, RDC_SHADE, 0) &&
        rd__st_test(&s_f, 6, RD_TEST_Z_GEQUAL));
    c = push(6, RDC_TEXTURE);
    c->u[0] = s_tex.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = push(6, RDC_FILTER);
    c->b[0] = c->b[1] = RD_FILTER_LINEAR;
    c = push(6, RDC_WRAP);
    c->b[0] = c->b[1] = RD_WRAP_CLAMP;
    for (int n = 0; n < CMDS; n++) {
        particles(n, picture);
    }
    /* list 7 writes SCENE's alpha again, whole (rd_alpha_drop.h) */
    put(rd__st_target(&s_f, 7, s_scene, W, H));
    (void)push(7, RDC_COLORMASK);
    put(rd__st_test(&s_f, 7, RD_TEST_Z_ALWAYS) &&
        rd__st_push1(&s_f, 7, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(&s_f, 7, RDC_PABE, 0));
    c = push(7, RDC_ALPHA);
    c->b[0] = RD_BLEND_CS_AS_ADD_CD;
    (void)push(7, RDC_TEXTURE_OFF);
    put(rd__st_push1(&s_f, 7, RDC_ABE, 1) && rd__st_push1(&s_f, 7, RDC_SHADE, 0));
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.exactInt = 1;
    p.rect[0] = (float)(0x8000 - W * 8);
    p.rect[1] = (float)(0x8000 - H * 8);
    p.rect[2] = (float)(0x8000 + W * 8);
    p.rect[3] = (float)(0x8000 + H * 8);
    p.scalar[0] = p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    c = push(7, RDC_POST_STUB);
    c->b[0] = RD_POST_FLARE;
    c->u[1] = rd__frame_payload(&s_f, &p, (uint32_t)sizeof(p));
    c->u[2] = (uint32_t)sizeof(p);
}

typedef struct Cost {
    uint64_t draws, copies, readbacks, waits, submits;
    double listMs;
} Cost;

static Cost picture(void)
{
    RhiStats a, b;
    rhi_get_stats(&a);
    CHECK(rd__replay_frame(&s_f, 0, false) && !rhi_device_lost(), "a replay failed");
    rhi_get_stats(&b);
    return (Cost){b.draws - a.draws,         b.copies - a.copies,   b.readbacks - a.readbacks,
                  b.waitIdles - a.waitIdles, b.submits - a.submits, g_rdPerf.walkListMs[6]};
}

static void read(uint8_t *px)
{
    RdTargetRec *t = rd__target_rec(s_scene);
    CHECK(t != NULL &&
              rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, (size_t)W * H * 4u),
          "SCENE not read");
}

/* "S sprites not drawn, C particle commands cut into R runs" of the unit's
   totals */
static void totals(unsigned long long *sprites, unsigned long long *cut, unsigned long long *runs,
                   unsigned long long *cmds)
{
    char l[1024];
    (void)rd__zc_stats_text(l, sizeof(l));
    const char *at = strstr(l, "not drawn, ");
    CHECK(at != NULL && sscanf(at,
                               "not drawn, %llu particle commands not drawn, %llu sprites not "
                               "drawn, %llu particle commands cut into %llu runs",
                               cmds, sprites, cut, runs) == 4,
          "the unit's totals not read: %s", l);
}

static void costs(void)
{
    static uint8_t on[W * H * 4], off[W * H * 4];
    double best[2] = {1e30, 1e30};
    unsigned long long s0 = 0, c0 = 0, r0 = 0, d0 = 0, s1 = 0, c1 = 0, r1 = 0, d1 = 0;
    uint64_t more = 0, plain = 0, found[2] = {0, 0}, made[2], readN[2], hashed = 0;
    for (int n = 0; n < PICTURES; n++) {
        build(n);
        if (n == SETTLED) { /* every cell of the image asked for by now */
            hashed = rd__zc_foot_hashed();
            rd__zc_box_work(&found[0], &made[0], &readN[0]);
            totals(&s0, &c0, &r0, &d0);
            more = plain = 0;
        }
        rd__zc_force(0);
        const Cost b = picture();
        read(off);
        rd__zc_force(1);
        const Cost a = picture();
        read(on);
        CHECK(memcmp(on, off, sizeof(on)) == 0, "picture %d differs with the check", n);
        /* (the first pictures make pipelines and upload the image) */
        CHECK(n < SETTLED || (a.copies == b.copies && a.readbacks == b.readbacks &&
                              a.waits == b.waits && a.submits == b.submits),
              "picture %d: the check asked the driver for more than draws", n);
        more += a.draws - b.draws;
        plain += b.draws;
        if (n >= SETTLED) {
            best[1] = a.listMs < best[1] ? a.listMs : best[1];
            best[0] = b.listMs < best[0] ? b.listMs : best[0];
        }
    }
    totals(&s1, &c1, &r1, &d1);
    rd__zc_box_work(&found[1], &made[1], &readN[1]);
    const unsigned long long checked = (unsigned long long)(PICTURES - SETTLED) * CMDS;
    printf("%llu commands checked: %llu cut into %llu runs, %llu sprites left out; %llu draws in "
           "the pictures without it, %llu more with it\n",
           checked, c1 - c0, r1 - r0, s1 - s0, (unsigned long long)plain, (unsigned long long)more);
    printf("list 6 a command: %.4f ms without the check, %.4f ms with it (%.1f times)\n",
           best[0] / CMDS, best[1] / CMDS, best[1] / best[0]);
    rd__zc_line(); /* the unit's own time, on stderr */
    printf("%llu bytes hashed, %llu footprints read, %llu sprites from a kept cell, %llu not\n",
           (unsigned long long)(rd__zc_foot_hashed() - hashed),
           (unsigned long long)(readN[1] - readN[0]), (unsigned long long)(found[1] - found[0]),
           (unsigned long long)(made[1] - made[0]));
    CHECK(c1 - c0 > checked / 2u && s1 > s0, "the pictures do not reach the check");
    CHECK(more == (r1 - r0) - (c1 - c0) - (d1 - d0), "the draws more are not the runs");
    CHECK(rd__zc_foot_hashed() == hashed, "a settled picture hashes the image");
    CHECK(made[1] == made[0] && readN[1] == readN[0], "a settled picture reads footprints");
#if !defined(__SANITIZE_ADDRESS__) && !defined(ICO_SANITIZED)
    const char *api = getenv("ICO_RHI_BACKEND");
    const bool gl = api != NULL && strncmp(api, "opengl", 6) == 0;
    CHECK(gl || best[1] <= FACTOR * best[0], "the check costs %.1f times a command's own recording",
          best[1] / best[0]);
#endif
    /* the image changed: once */
    s_px[4 * (31 * TEXW + 31)] ^= 1u;
    rd_update_texture(s_tex, s_px);
    hashed = rd__zc_foot_hashed();
    for (int n = 0; n < 3; n++) {
        (void)picture();
    }
    CHECK(rd__zc_foot_hashed() - hashed == sizeof(s_px), "a changed image: %llu bytes hashed",
          (unsigned long long)(rd__zc_foot_hashed() - hashed));
    rd__zc_force(0);
    (void)picture();
    read(off);
    rd__zc_force(1);
    (void)picture();
    read(on);
    CHECK(memcmp(on, off, sizeof(on)) == 0, "the changed image differs with the check");
    /* a part of it changed: a cell at a time, dark or bright, so what was
       zero work is not and the other way round */
    for (int q = 0; q < 16; q++) {
        static uint8_t cell[CELL * CELL * 4];
        memset(cell, q % 3 == 0 ? 0 : 200, sizeof(cell));
        rd_update_texture_rect(s_tex, (uint32_t)(q % 4) * CELL, (uint32_t)(q / 4) * CELL, CELL,
                               CELL, cell);
        rd__zc_force(0);
        (void)picture();
        read(off);
        rd__zc_force(1);
        (void)picture();
        read(on);
        CHECK(memcmp(on, off, sizeof(on)) == 0, "part %d changed: differs with the check", q);
    }
    rd__zc_force(-1);
}

static void trial(void)
{
    static uint8_t want[W * H * 4], got[W * H * 4];
    build(3);
    (void)picture();
    read(want);
    rd__ab_scene(32, 0);
    rd_ab_scenery(1);
    int arms[2] = {0, 0};
    const double t0 = rd__now_ms();
    bool began = false;
    int held = 0, timed = 0, busy = 0;
    static RdPerfRecord rec;
    const bool gl = rhi_backend_is_gl(rhi_backend());
    while (rd__now_ms() - t0 < 20000.0) {
        (void)picture();
        while (rd_perf_pop(&rec)) {
            if (rec.zcTrial != 0u && rec.gpuValid) {
                timed++;
                busy += rec.gpuBusyValid;
                CHECK(rec.gpuWaits == (gl ? 1 : 0), "what the GPU times hold: %d",
                      (int)rec.gpuWaits);
                for (int l = 4; l <= 6; l++) {
                    CHECK(rec.gpuBusyListMs[l] >= 0.0 &&
                              rec.gpuBusyListMs[l] <= rec.gpuListMs[l] + 1e-6,
                          "list %d: %.4f ms busy of %.4f", l, rec.gpuBusyListMs[l],
                          rec.gpuListMs[l]);
                }
            }
        }
        if (g_rdPerf.zcTrial != 0u) {
            began = true;
            arms[g_rdPerf.zcOff]++;
            /* no other timing begins meanwhile (from the trial's second
               picture on: the word is given before a picture's own arm) */
            held += rd__ab_held();
            read(got);
            CHECK(memcmp(want, got, sizeof(got)) == 0, "the arm %s the check differs",
                  g_rdPerf.zcOff ? "without" : "with");
        } else if (began) {
            break;
        }
    }
    char st[200];
    (void)rd__zcj_state(st, sizeof(st));
    printf("trial: %d pictures with the check and %d without in %.1f s; %s\n", arms[0], arms[1],
           (rd__now_ms() - t0) / 1000.0, st);
    /* OpenGL: each of the trial's pictures has the GPU's time without its waits */
    printf("trial: %d records timed, %d with a busy time\n", timed, busy);
    CHECK(timed > 0 && busy == (gl ? timed : 0), "%d of %d records with a busy time", busy, timed);
    CHECK(began && arms[0] >= 8 && arms[1] >= 8, "no trial in play");
    CHECK(held >= arms[0] + arms[1] - 1, "the other timings held in %d of %d pictures", held,
          arms[0] + arms[1]);
    CHECK(strstr(st, "stage 32") != NULL, "the 10 s line's words: %s", st);
    rd_ab_scenery(0);
}

int main(void)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(W, H, &st, NULL)) {
        printf("rd_zc_count_test: SKIP: no device\n");
        return 77;
    }
    asan_keep_driver();
    s_scene = rd_target(RD_TARGET_SCENE).id;
    puffs();
    s_tex = rd_create_texture_src(TEXW, TEXW, s_px, RD_TEXSRC_RGBA32, "zero cut count");
    CHECK(rd__zc_selftest() && rd__zc_test_state() == 1, "the unit's own test did not pass");
    costs();
    trial();
    rd__frame_free(&s_f);
    rd_shutdown();
    return ico_check_summary("rd_zc_count_test");
}
