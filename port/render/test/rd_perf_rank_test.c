/*
 * port/render/test/rd_perf_rank_test.c
 *
 * The block's performance lines and the run's profile (rd_perf_rank.h)
 * from made-up records and pieces shaped like issue 179's stage 3 play on
 * the Mali-G52 (v0.11.2's log: 16.8 of 25 fps, about 59 ms of GPU work a
 * picture, list 3 22 ms, list 0 20 ms, the aura, the reduction, three DATE
 * snapshots, the present):
 *   gpu        the bound (GPU-bound: the work over 80 % of the time between
 *              presents), the scene, classes, rates, slowest and ranked
 *              lines (the ranked line word for word), the small passes' fit
 *              recovering its made-up constants, the DATE breaks' estimate;
 *              the vertex estimate only from a fit of R^2 0.8 and a 2x spread
 *              in the invocations, keep frames left out, capped at the
 *              measured VU pre-pass with the pre-pass on;
 *   pixel      the Pixel 10 Pro Fold's stage 4 block (v0.11.4's log, :1185):
 *              R^2 0.27 and 23k to 37k invocations refuse the estimate, the
 *              glow ranks first, the line says why;
 *   rate       a block whose byte-bound fit has no spread takes an earlier
 *              block's rate, never the copies'; with neither, no rate and no
 *              traffic estimates;
 *   submit     the submit thread's submit is not the render thread's CPU;
 *   cap        every class and estimate kept (34 classes qualify);
 *   partial    the block in progress's profile line, the lifecycle's gate;
 *   cpu        a render-thread-bound block ranks the CPU's phases; a game-
 *              thread-bound one its step; one at the game's rate has no
 *              bound;
 *   classes    a piece's class (a list, an effect, the shadow count, a kind);
 *   run        the profile by scene: blocks, the median and worst picture,
 *              the median and lowest rate, the bounds, the worst block's
 *              ranking kept, a full table counted;
 *   short      a small buffer is cut and terminated;
 *   list counts the per-list VU triangles, those drawn again and the
 *              shadow volumes' summed over every record (the where table's
 *              rate card clause).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rd_perf_rank.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
#define CHECK_STR(got, want)                                                                       \
    do {                                                                                           \
        if (strcmp((got), (want)) != 0) {                                                          \
            printf("FAIL %s:%d:\n got  \"%s\"\n want \"%s\"\n", __FILE__, __LINE__, (got),         \
                   (want));                                                                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
#define CHECK_IN(text, part)                                                                       \
    do {                                                                                           \
        if (strstr((text), (part)) == NULL) {                                                      \
            printf("FAIL %s:%d: \"%s\" not in\n \"%s\"\n", __FILE__, __LINE__, (part), (text));    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static int near(double a, double b, double eps)
{
    return a - b < eps && b - a < eps;
}

static int label(const RdPerfPass *p, char *buf, size_t n)
{
    if (p->kind == RD_PERF_PASS_RENDER && p->post == RD_PERF_POST_AURA) {
        return snprintf(buf, n, "aura");
    }
    if (p->kind == RD_PERF_PASS_RENDER && p->post == RD_PERF_POST_REDUCTION) {
        return snprintf(buf, n, "reduction");
    }
    if (p->kind == RD_PERF_PASS_RENDER) {
        return snprintf(buf, n, "list %d", (int)p->list);
    }
    return snprintf(buf, n, "kind %d", (int)p->kind);
}

/* a record of the stage 3 shape: GPU span 60 ms (display wait 1), its
   CPU's phases, 20 passes, the bytes the passes asked */
static RdPerfRecord record(uint32_t replay, double gpuMs)
{
    RdPerfRecord r;
    memset(&r, 0, sizeof(r));
    r.replay = replay;
    r.frame = replay + 100u;
    r.presented = 1;
    r.gpuValid = 1;
    r.gpuMs = gpuMs;
    r.gpuDisplayWaitMs = 1.0;
    r.gpuUploadMs = 0.3;
    r.gpuPrepassMs = 4.2;
    r.gpuPresentMs = 3.0;
    r.gpuListMs[0] = 14.7;
    r.gpuListMs[3] = 27.7;
    r.gpuPostMs[RD_PERF_POST_AURA] = 5.5;
    r.totalMs = 39.6;
    r.walkMs = 9.2;
    r.submitMs = 1.7;
    r.uploadMs = 2.0;
    r.bindMs = 0.4;
    r.presentMs = 25.8;
    r.fenceWaitMs = 27.5;
    r.draws = 360;
    r.pipelineBinds = 329;
    r.bindGroupBinds = 458;
    r.renderPasses = 20;
    r.dateSnapshots = 3;
    r.uploadBytes = 1826u * 1024u;
    r.textureUploads = 1;
    r.colorLoadBytes = 8u << 20;
    r.colorStoreBytes = 9u << 20;
    r.depthLoadBytes = 4u << 20;
    r.depthStoreBytes = 2u << 20;
    r.clearBytes = 3u << 20;
    r.passTexels = 6000000u;
    r.copyBytes = 1u << 20;
    r.passUntracked = 1; /* the present's window image */
    r.gpuSlotWaitMs = 27.0;
    r.gpuDoneMs = 61.0;
    r.gpuDoneValid = 1;
    return r;
}

static RdPerfPass piece(int kind, int list, int post, uint32_t draws, double ms, uint32_t loadKB,
                        uint32_t storeKB)
{
    RdPerfPass p;
    memset(&p, 0, sizeof(p));
    p.kind = (uint8_t)kind;
    p.list = (int8_t)list;
    p.post = (int8_t)post;
    p.target = 0;
    p.w = 912;
    p.h = 512;
    p.draws = draws;
    p.pipelineBinds = draws;
    p.gpuUs = (float)(ms * 1000.0);
    p.colorLoadKB = loadKB / 2u;
    p.depthLoadKB = loadKB - loadKB / 2u;
    p.colorStoreKB = storeKB;
    p.kTexels = 467;
    return p;
}

/* the pieces of one timed replay: k varies the small passes' bytes so the
   fit has a spread (0.10 ms a pass + 0.40 ms a MB moved, exactly) */
static uint32_t pieces(RdPerfPass *p, uint32_t k)
{
    uint32_t n = 0;
    p[n++] = piece(RD_PERF_PASS_UPLOAD, -1, -1, 0, 0.3, 0, 0);
    p[n++] = piece(RD_PERF_PASS_PREPASS, -1, -1, 11, 4.2, 0, 0);
    p[n++] = piece(RD_PERF_PASS_RENDER, 0, -1, 283, 20.1, 3686, 3686);
    p[n++] = piece(RD_PERF_PASS_RENDER, 3, -1, 61, 22.4, 3686, 3686);
    for (uint32_t d = 0; d < 3; d++) {
        /* a DATE snapshot: 1 draw, (k + d) MB moved */
        const uint32_t kb = 1024u * (k % 5u + d);
        p[n++] = piece(RD_PERF_PASS_DATE, 3, -1, 1, 0.10 + 0.40 * (double)kb / 1024.0, kb, 0);
    }
    for (uint32_t a = 0; a < 4; a++) {
        const uint32_t kb = 512u * (a + k % 3u);
        p[n++] = piece(RD_PERF_PASS_RENDER, 8, RD_PERF_POST_AURA, 1,
                       0.10 + 0.40 * (double)kb / 1024.0, kb / 2u, kb - kb / 2u);
    }
    p[n++] = piece(RD_PERF_PASS_RENDER, 12, RD_PERF_POST_REDUCTION, 1, 3.4, 0, 912);
    RdPerfPass c = piece(RD_PERF_PASS_COPY, 3, -1, 0, 0.5, 0, 0);
    c.copyKB = 2048;
    p[n++] = c;
    p[n++] = piece(RD_PERF_PASS_PRESENT, -1, -1, 5, 3.0, 0, 4534);
    return n;
}

static RdPerfRankInfo info(const char *scene, double presented)
{
    const RdPerfRankInfo in = {.scene = scene,
                               .presentedFps = presented,
                               .gameFps = 25.0,
                               .targetFps = 25.0,
                               .gameRateFps = 25.0,
                               .stepCpuMs = 2.9,
                               .tiler = true};
    return in;
}

static void fillGpu(RdPerfRankBlock *b)
{
    RdPerfPass p[32];
    rd_perf_rank_block_reset(b);
    for (uint32_t i = 0; i < 168; i++) {
        /* GPU span 57..63 ms; vertex invocations rise with it */
        const RdPerfRecord r = record(1000u + i, 57.0 + (double)(i % 7u));
        rd_perf_rank_add_record(b, &r, 40000.0 + 2000.0 * (double)(i % 7u));
        if (i % 14u == 0u) {
            const uint32_t n = pieces(p, i / 14u);
            rd_perf_rank_add_pieces(b, &r, p, n);
        }
    }
}

static void testGpu(void)
{
    static RdPerfRankBlock b;
    fillGpu(&b);
    CHECK(b.n == 168 && b.gpuN == 168 && b.timed == 12);

    RdPerfRankRates rt;
    rd_perf_rank_rates(&b, 0.0, &rt);
    CHECK(rt.smallFit && rt.smallGood && near(rt.passMs, 0.10, 1e-3) && near(rt.mbMs, 0.40, 1e-3));
    CHECK(rt.smallR2 > 0.999 && rt.smallN == 12u * 3u);
    CHECK(rt.copyRate && near(rt.copyMbMs, 0.25, 1e-6));
    /* a perfect fit, but 40k to 52k invocations: under the 2x spread */
    CHECK(rt.vuFit && near(rt.vuPerK, 0.5, 1e-6) && near(rt.vuBaseMs, 36.0, 1e-6));
    CHECK(!rt.vuUsable && near(rt.vuXMin, 40.0, 1e-9) && near(rt.vuXMax, 52.0, 1e-9));
    CHECK(near(rt.mbRate, 0.40, 1e-3) && strcmp(rt.mbFrom, "the byte-bound passes' fit") == 0);

    const RdPerfRankInfo in = info("stage 3 play", 16.8);
    RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.below && v.bound == RD_PERF_BOUND_GPU);
    CHECK(near(v.workMs, 59.0, 1e-9) && near(v.periodMs, 1000.0 / 16.8, 1e-9));
    CHECK(v.count >= 3 && v.c[0].ms >= v.c[1].ms && v.c[1].ms >= v.c[2].ms);
    char line[4096];

    rd_perf_rank_ranked_text(&in, &v, line, sizeof line);
    printf("%s\n", line);
    CHECK_STR(
        line,
        "perf ranked: stage 3 play: 16.8 of 25.0 fps (the game 25.0 of 25.0), GPU-bound "
        "(the GPU's work 59.0 ms a picture of the 59.5 ms between presents): 1. list 3 22.4 "
        "ms measured (1.0 passes, 61 draws, 61 binds; loads 3.6 MB, stores 3.6 MB, 0.47 "
        "Mpx); 2. before list 0 + list 0 20.4 ms measured (283 draws; 1826 KB, 1.0 textures "
        "uploaded; one figure on a tile-based GPU); 3. DATE breaks est. 7.9 ms (3.0 a picture: 3.6 ms measured "
        "for the snapshots + 10.8 MB reloaded after them); no vertex work estimate "
        "(the invocations (40.0k to 52.0k a picture) are under the 2x spread the fit needs) "
        "(each saving alone, they overlap; est. = this block's counters times its own "
        "rates)");

    /* the other candidates are there too, with their figures */
    int date = -1, loads = -1, stores = -1, passes = -1;
    for (uint32_t i = 0; i < v.count; i++) {
        if (strncmp(v.c[i].text, "DATE breaks", 11) == 0) {
            date = (int)i;
        } else if (strncmp(v.c[i].text, "tile loads", 10) == 0) {
            loads = (int)i;
        } else if (strncmp(v.c[i].text, "depth stores", 12) == 0) {
            stores = (int)i;
        } else if (strncmp(v.c[i].text, "pass count", 10) == 0) {
            passes = (int)i;
        }
    }
    CHECK(date >= 0 && loads >= 0 && stores >= 0 && passes >= 0);
    if (loads >= 0) {
        /* 12 MB loaded a picture at 0.40 ms a MB */
        CHECK(near(v.c[loads].ms, 4.8, 1e-2) && v.c[loads].estimate);
        CHECK_IN(v.c[loads].text, "(12.0 MB loaded a picture by 20.0 passes, at 0.40 ms a MB, the "
                                  "byte-bound passes' fit)");
    }
    if (stores >= 0) {
        CHECK(near(v.c[stores].ms, 0.8, 1e-2));
    }
    if (passes >= 0) {
        CHECK(near(v.c[passes].ms, 2.0, 1e-2));
    }
    if (date >= 0) {
        /* the snapshots' measured time, and 3 reloads of a list piece's 3.6 MB */
        CHECK_IN(v.c[date].text, "(3.0 a picture:");
        CHECK_IN(v.c[date].text, "MB reloaded after them)");
    }

    rd_perf_rank_scene_text(&b, &in, &v, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "perf scene: stage 3 play, 168 pictures (0 keep frames): 16.8 of 25.0 fps (the "
                   "game 25.0 of 25.0), GPU-bound; the GPU's work 59.0 ms a picture of the 59.5 ms "
                   "between presents (99 %)");
    CHECK_IN(line, "the render thread's own CPU 13.3 ms (walk 9.2, submit 1.7, uploads 2.0, binds "
                   "0.4, interpolation 0.0), its waits for the GPU 27.5 ms");
    CHECK_IN(line, "a picture's work done 61.0 ms after its last submit (longest 61.0), the slot "
                   "wait blocked 168 times (27.0 ms on average, longest 27.0)");
    /* the draws' own vertex work beside the pre-pass's (the scene line): only
       with the pre-pass, from the records' triangles (none here: no clause) */
    CHECK(strstr(line, "the draws' own") == NULL);
    {
        RdPerfRankBlock d;
        rd_perf_rank_block_reset(&d);
        RdPerfRecord r = record(1, 20.0);
        r.vuTris = 52000;
        rd_perf_rank_add_record(&d, &r, 85000.0);
        RdPerfRankInfo pi = in;
        pi.prepass = true;
        static char pl[4096];
        RdPerfRankVerdict pv;
        rd_perf_rank_verdict(&d, &pi, &pv);
        rd_perf_rank_scene_text(&d, &pi, &pv, pl, sizeof pl);
        CHECK_IN(pl, "85k vertex invocations (the VU pre-pass's; the draws' own 156k more, 3 a "
                     "triangle), ");
        pi.prepass = false;
        rd_perf_rank_scene_text(&d, &pi, &pv, pl, sizeof pl);
        CHECK_IN(pl, "85k vertex invocations, ");
    }
    CHECK_IN(
        line,
        "colour 8.0 MB loaded 9.0 MB stored, depth and stencil 4.0 MB loaded 2.0 MB "
        "stored, 3.0 MB cleared, 6.00 Mpx of area, copies 1.0 MB (each copy once: as many read as "
        "written; uncompressed; 1.0 passes with an "
        "attachment of no known format, at 4 bytes a texel)");
    CHECK_IN(line, "the pictures' GPU work median 59.5 ms, worst 63 ms");

    rd_perf_rank_classes_text(&b, label, 4, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "perf classes a picture (12 timed replays): list 3 22.40 ms: 1.0 passes, 61 "
                   "draws, 61 binds, colour 1.8/3.6 MB, depth 1.8/0.0 MB loaded/stored");
    CHECK_IN(line, "; list 0 20.10 ms");
    CHECK_IN(line, " (4 of 9 classes; all ");
    /* the piece before each class: list 3 after list 0's full-size pass */
    CHECK_IN(
        line,
        "0.47 Mpx; after list 0 912x512 (the last seen; the piece before was full size in 12 of 12); list 0 20.10 ms");
    /* a tile-based GPU: the stretch before list 0 and list 0 as one */
    b.tiler = true;
    rd_perf_rank_classes_text(&b, label, 4, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "; before list 0 + list 0 20.40 ms: 2.0 passes, 283 draws");
    CHECK_IN(line, "; before list 0 and list 0 as one: a tile-based GPU)");
    CHECK(strstr(line, "; list 0 20.10 ms") == NULL);
    b.tiler = false;
    /* a picture in the histogram's top bin: "256 ms or more", not 256 */
    {
        RdPerfRankBlock h;
        rd_perf_rank_block_reset(&h);
        const RdPerfRecord slow = record(7, 300.0);
        rd_perf_rank_add_record(&h, &slow, 0.0);
        CHECK(rd_perf_rank_hist_worst(h.hist) == 256.0 &&
              strcmp(rd_perf_rank_hist_more(h.hist), " or more") == 0);
        CHECK(strcmp(rd_perf_rank_hist_more(b.hist), "") == 0);
        char sl[4096];
        rd_perf_rank_scene_text(&h, &in, &v, sl, sizeof sl);
        CHECK_IN(sl, "worst 256 ms or more");
    }
    /* the stamps' cost (issue 179: different pictures compared gave +36.1
       and -21.1 ms): each stamped picture against the mean of its plain
       neighbours (68: 58 alone; 80 and 81 between stamped ones: no pair),
       the median of the five pairs {9, 10, 7, 10, 10}; none under 5 pairs */
    {
        static const float span[16] = {60.0f, 70.0f, 62.0f, 64.0f, 75.0f, 66.0f, 61.0f, 69.0f,
                                       63.0f, 65.0f, 72.0f, 59.0f, 58.0f, 68.0f, 80.0f, 81.0f};
        static const uint8_t st[16] = {0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 1, 1};
        char sc[320];
        CHECK(rd_perf_rank_stamp_cost_text(span, st, 16, sc, sizeof sc) > 0);
        CHECK_STR(sc, "pass timing's cost: GPU span median 72.0 ms with every pass stamped (7 "
                      "pictures), 62.0 ms with the list stamps only (9 pictures); against the "
                      "pictures beside each without pass timing: +10.0 ms (the median of 5 "
                      "pairs)");
        CHECK(rd_perf_rank_stamp_cost_text(span, st, 12, sc, sizeof sc) == 0 && sc[0] == '\0');
    }

    rd_perf_rank_rates_text(&b, &rt, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(
        line,
        "the DATE snapshots and passes with no draw 0.10 ms a pass + 0.40 ms a MB loaded "
        "or stored (R^2 1.00, 36 pieces); copies 0.25 ms a MB (24.0 MB in 6.0 ms); the GPU's work 36.0 "
        "ms + 0.500 ms a thousand vertex invocations (R^2 1.00, 168 pictures without keep frames, "
        "40.0k to 52.0k invocations; not used for an estimate); the estimates use the byte-bound "
        "passes' fit (0.40 ms a MB); the copies' rate is never used for attachment traffic");

    rd_perf_rank_slowest_text(&b, label, 3, line, sizeof line);
    printf("%s\n", line);
    /* the timed replays are every 14th (57 ms each): the first is kept */
    CHECK_IN(line, "perf slowest picture: replay 1000 (frame 1100), GPU span 57.0 ms over 14 "
                   "pieces: list 3 912x512 22.40 ms (61 draws, 61 binds; loads 3.6 MB, stores 3.6 "
                   "MB), list 0 912x512 20.10 ms");
    CHECK_IN(line, "(the top 3 by GPU time; GPU time by pipeline is not measured)");
}

/* the Pixel 10 Pro Fold's stage 4 block (v0.11.4, ico-pc.log:1185-1189):
   277 pictures, about 32 ms of GPU work each, 23.0k to 36.6k vertex
   invocations with the work barely following them (R^2 0.27 there), the
   VU pre-pass 0.9 ms; glow 11.6, list 3 5.5, aura 2.9, list 11 2.8, list 0
   2.6, crack fill 1.8 (a 9.7 MB copy in 0.1 ms: the copies' 0.01 ms a MB);
   no DATE snapshot nor pass without a draw: no byte-bound fit */
static void fillPixel(RdPerfRankBlock *b)
{
    rd_perf_rank_block_reset(b);
    for (uint32_t i = 0; i < 277; i++) {
        const double x = 23.0 + (double)((i * 13u) % 137u) / 10.0;
        const double noise = (double)((int)((i * 37u) % 11u) - 5);
        RdPerfRecord r = record(2400u + i, 32.0 + 0.1 * (x - 30.0) + noise);
        r.gpuDisplayWaitMs = 0.0;
        r.gpuPrepassMs = 0.9;
        r.keep = i == 100u;
        r.startMs = 1000.0 + 36.1 * (double)i;
        r.dateSnapshots = 0;
        rd_perf_rank_add_record(b, &r, x * 1000.0);
        RdPerfPass p[16];
        uint32_t n = 0;
        p[n++] = piece(RD_PERF_PASS_UPLOAD, -1, -1, 0, 0.6, 0, 0);
        p[n++] = piece(RD_PERF_PASS_PREPASS, -1, -1, 0, 0.9, 0, 0);
        p[n++] = piece(RD_PERF_PASS_RENDER, 0, -1, 332, 2.6, 0, 9933);
        p[n++] = piece(RD_PERF_PASS_RENDER, 3, -1, 22, 5.5, 22528, 10547);
        p[n++] = piece(RD_PERF_PASS_RENDER, 8, RD_PERF_POST_GLOW, 19, 11.6, 13517, 23552);
        p[n++] = piece(RD_PERF_PASS_RENDER, 8, RD_PERF_POST_AURA, 4, 2.9, 10342, 10854);
        p[n++] = piece(RD_PERF_PASS_RENDER, 11, -1, 7, 2.8, 7168, 7168);
        RdPerfPass c = piece(RD_PERF_PASS_COPY, 9, -1, 0, 0.1, 0, 0);
        c.copyKB = 9933;
        p[n++] = c;
        p[n++] = piece(RD_PERF_PASS_RENDER, 9, RD_PERF_POST_CRACK, 1, 1.8, 9933, 9933);
        p[n++] = piece(RD_PERF_PASS_RENDER, 12, RD_PERF_POST_REDUCTION, 1, 1.2, 0, 912);
        p[n++] = piece(RD_PERF_PASS_PRESENT, -1, -1, 5, 1.0, 0, 4534);
        rd_perf_rank_add_pieces(b, &r, p, n);
    }
}

static void testPixel(void)
{
    static RdPerfRankBlock b;
    fillPixel(&b);
    RdPerfRankRates rt;
    rd_perf_rank_rates(&b, 0.0, &rt);
    CHECK(rt.vuFit && rt.vuR2 < RD_PERF_RANK_VU_R2 && !rt.vuUsable && b.fitN == 276u);
    CHECK(near(rt.vuXMin, 23.0, 1e-9) && near(rt.vuXMax, 36.6, 1e-9));
    CHECK(!rt.smallFit && rt.copyRate && rt.mbRate == 0.0 && strcmp(rt.mbFrom, "no rate") == 0);

    RdPerfRankInfo in = info("stage 4 play (st04a (TEST))", 27.7);
    in.targetFps = 120.0;
    in.gameRateFps = 30.0;
    in.gameFps = 27.1;
    in.prepass = true;
    static RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.bound == RD_PERF_BOUND_GPU && v.below);
    char line[4096];
    rd_perf_rank_ranked_text(&in, &v, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "GPU-bound (the GPU's work 32.0 ms a picture of the 36.1 ms between presents): "
                   "1. glow 11.6 ms measured (1.0 passes, 19 draws, 19 binds;");
    CHECK_IN(line, "; 2. list 3 5.5 ms measured");
    /* a tile-based GPU: list 0 with the stretch before it, one entry */
    CHECK_IN(line, "; 3. before list 0 + list 0 2.9 ms measured (332 draws;");
    CHECK(strstr(line, "uploads") == NULL);
    CHECK_IN(line, "; no vertex work estimate (the fit's R^2 ");
    CHECK_IN(line, " is under 0.80, the invocations (23.0k to 36.6k a picture) are under the 2x "
                   "spread the fit needs) (each saving alone");
    /* no rate: no traffic estimate, whatever the copies moved */
    for (uint32_t i = 0; i < v.count; i++) {
        CHECK(strncmp(v.c[i].text, "tile loads", 10) != 0);
        CHECK(strncmp(v.c[i].text, "depth stores", 12) != 0);
        CHECK(strncmp(v.c[i].text, "vertex work", 11) != 0);
    }
    rd_perf_rank_rates_text(&b, &rt, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "; copies 0.01 ms a MB (2687.0 MB in 27.7 ms)");
    CHECK_IN(line, "pictures without keep frames, 23.0k to 36.6k invocations; not used for an "
                   "estimate); the estimates use no rate (no fit in this block or an earlier one "
                   "of the run: the traffic estimates left out); the copies' rate is never used "
                   "for attachment traffic");

    /* an earlier block's fit (the same phone's 0.10 ms a MB at :903) */
    in.earlierMbMs = 0.10;
    rd_perf_rank_rates(&b, in.earlierMbMs, &rt);
    CHECK(near(rt.mbRate, 0.10, 1e-12) &&
          strcmp(rt.mbFrom, "the rate of an earlier block of this run") == 0);
    rd_perf_rank_rates_text(&b, &rt, line, sizeof line);
    CHECK_IN(line, "; the estimates use the rate of an earlier block of this run (0.10 ms a MB); "
                   "the copies' rate is never used for attachment traffic");
    rd_perf_rank_verdict(&b, &in, &v);
    int loads = -1;
    for (uint32_t i = 0; i < v.count; i++) {
        loads = strncmp(v.c[i].text, "tile loads", 10) == 0 ? (int)i : loads;
    }
    CHECK(loads >= 0);
    if (loads >= 0) {
        CHECK_IN(v.c[loads].text, "at 0.10 ms a MB, the rate of an earlier block of this run)");
    }
    /* this block's own good fit comes first */
    for (uint32_t k = 0; k < 10; k++) {
        const RdPerfPass d =
            piece(RD_PERF_PASS_DATE, 3, -1, 1, 0.16 * (double)(k + 1u), 1024u * (k + 1u), 0);
        rd_perf_rank_add_pieces(&b, NULL, &d, 1);
    }
    rd_perf_rank_rates(&b, 0.10, &rt);
    CHECK(rt.smallGood && near(rt.mbRate, 0.16, 1e-6) &&
          strcmp(rt.mbFrom, "the byte-bound passes' fit") == 0);
}

/* a perfect vertex fit over a 3x spread, the keep frames' work far off the
   line (left out), with and without the pre-pass */
static void testVertex(void)
{
    static RdPerfRankBlock b;
    RdPerfPass p[32];
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 168; i++) {
        const bool keep = i % 10u == 9u;
        const double inv = keep ? 90000.0 : 20000.0 + 6000.0 * (double)(i % 7u);
        RdPerfRecord r = record(1000u + i, keep ? 5.0 : 37.0 + 0.5 * inv / 1000.0);
        r.keep = keep;
        rd_perf_rank_add_record(&b, &r, inv);
        if (i % 14u == 0u) {
            const uint32_t n = pieces(p, i / 14u);
            rd_perf_rank_add_pieces(&b, &r, p, n);
        }
    }
    RdPerfRankRates rt;
    rd_perf_rank_rates(&b, 0.0, &rt);
    CHECK(rt.vuUsable && near(rt.vuPerK, 0.5, 1e-6) && rt.vuR2 > 0.999 && b.fitN == 152u);
    CHECK(near(rt.vuXMin, 20.0, 1e-9) && near(rt.vuXMax, 56.0, 1e-9));
    RdPerfRankInfo in = info("stage 3 play", 16.8);
    static RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.vertexWhy[0] == '\0');
    const double k = b.vuInv / (double)b.n / 1000.0;
    int at = -1;
    for (uint32_t i = 0; i < v.count; i++) {
        at = strncmp(v.c[i].text, "vertex work est.", 16) == 0 ? (int)i : at;
    }
    CHECK(at >= 0 && near(v.c[at].ms, 0.5 * k, 1e-6) && strstr(v.c[at].text, "capped") == NULL);
    /* the pre-pass on: no more than its measured 4.2 ms */
    in.prepass = true;
    rd_perf_rank_verdict(&b, &in, &v);
    at = -1;
    for (uint32_t i = 0; i < v.count; i++) {
        at = strncmp(v.c[i].text, "vertex work est.", 16) == 0 ? (int)i : at;
    }
    CHECK(at >= 0 && near(v.c[at].ms, 4.2, 1e-6));
    if (at >= 0) {
        printf("%s\n", v.c[at].text);
        CHECK_IN(v.c[at].text, "vertex work est. 4.2 ms (");
        CHECK_IN(v.c[at].text, "R^2 1.00; capped at the measured VU pre-pass)");
    }
    /* a fit under 8 pictures: none, and said */
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 5; i++) {
        const RdPerfRecord r = record(i + 1u, 60.0);
        rd_perf_rank_add_record(&b, &r, 1000.0 * (double)(i + 1u));
    }
    in.prepass = false;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK_STR(v.vertexWhy, "no fit over 5 pictures without keep frames");
}

/* the submit thread on: its submit and present are not the render thread's */
static void testSubmit(void)
{
    static RdPerfRankBlock b;
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 100; i++) {
        RdPerfRecord r = record(i + 1u, 20.0);
        r.walkMs = 40.0;
        r.presentThread = RD_PRESENT_ON_SUBMIT;
        rd_perf_rank_add_record(&b, &r, 1000.0);
    }
    CHECK(b.subN == 100u && near(b.submitMs, 0.0, 1e-12) && near(b.subSubmitMs, 170.0, 1e-9));
    const RdPerfRankInfo in = info("stage 5 play", 20.0);
    static RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    /* 40 + 2.0 + 0.4: without the submit thread's 1.7 */
    CHECK(v.bound == RD_PERF_BOUND_RENDER && near(v.ownMs, 42.4, 1e-9));
    for (uint32_t i = 0; i < v.count; i++) {
        CHECK(strncmp(v.c[i].text, "the submit ", 11) != 0);
    }
    char line[4096];
    rd_perf_rank_scene_text(&b, &in, &v, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "; the render thread's own CPU 42.4 ms (walk 40.0, uploads 2.0, binds 0.4, "
                   "interpolation 0.0), its waits for the GPU 27.5 ms; the submit thread's submit "
                   "1.7 ms and present calls 25.8 ms (100 of the 100 pictures); the game step's");
    /* half through it: each thread's share named */
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 100; i++) {
        RdPerfRecord r = record(i + 1u, 20.0);
        r.presentThread = i % 2u ? RD_PRESENT_ON_SUBMIT : RD_PRESENT_ELSEWHERE;
        rd_perf_rank_add_record(&b, &r, 1000.0);
    }
    rd_perf_rank_verdict(&b, &in, &v);
    rd_perf_rank_scene_text(&b, &in, &v, line, sizeof line);
    CHECK_IN(line, "interpolation 0.0, submit 0.9), its waits for the GPU 27.5 ms, its present "
                   "calls 12.9 ms; the submit thread's submit 0.9 ms and present calls 12.9 ms (50 "
                   "of the 100 pictures)");
}

/* every class qualifies (34: the display wait and the uploads' pieces are
   left to their own candidates) and every estimate: none is lost */
static void testCap(void)
{
    static RdPerfRankBlock b;
    rd_perf_rank_block_reset(&b);
    RdPerfPass p[64];
    uint32_t n = 0;
    double ms = 0.1;
    for (int l = 0; l < RD_LIST_COUNT; l++, ms += 0.1) {
        p[n++] = piece(RD_PERF_PASS_RENDER, l, -1, 1, ms, 1024, 1024);
    }
    for (int q = 0; q < RD_PERF_POST_COUNT; q++, ms += 0.1) {
        p[n++] = piece(RD_PERF_PASS_RENDER, 8, q, 1, ms, 1024, 1024);
    }
    RdPerfPass sh = piece(RD_PERF_PASS_RENDER, 0, -1, 1, ms, 1024, 1024);
    sh.target = RD_PERF_TARGET_SHADOW_COUNT;
    p[n++] = sh;
    ms += 0.1;
    for (int k = 0; k < RD_PERF_PASS_KIND_COUNT; k++, ms += 0.1) {
        p[n++] = piece(k, -1, -1, k == RD_PERF_PASS_RENDER ? 1u : 0u, ms, 2048, 0);
    }
    const RdPerfRecord r = record(1, 60.0);
    for (uint32_t i = 0; i < 20; i++) {
        RdPerfRecord q = r;
        q.replay = i + 1u;
        rd_perf_rank_add_record(&b, &q, 10000.0 * (double)(i % 5u + 1u));
    }
    rd_perf_rank_add_pieces(&b, &r, p, n);
    RdPerfRankInfo in = info("stage 3 play", 16.8);
    in.earlierMbMs = 0.1;
    in.tiler = false; /* every class its own entry (a tiler joins list 0 and the uploads) */
    static RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.count > 34u && v.count <= RD_PERF_RANK_CANDIDATES);
    int smallest = 0, loads = 0;
    for (uint32_t i = 0; i < v.count; i++) {
        smallest += strncmp(v.c[i].text, "list 0 0.1 ms", 13) == 0;
        loads += strncmp(v.c[i].text, "tile loads", 10) == 0;
    }
    CHECK(smallest == 1 && loads == 1);
    /* sorted, the most first */
    for (uint32_t i = 1; i < v.count; i++) {
        CHECK(v.c[i - 1].ms >= v.c[i].ms);
    }
}

/* the block in progress at the app's background or end, and the gate */
static void testPartial(void)
{
    static RdPerfRankBlock b;
    fillPixel(&b);
    CHECK(near(rd_perf_rank_partial_fps(&b), 1000.0 / 36.1, 1e-6));
    RdPerfRankInfo in = info("stage 4 play (st04a (TEST))", 0.0);
    in.targetFps = 120.0;
    in.gameRateFps = 0.0;
    in.presentedFps = rd_perf_rank_partial_fps(&b);
    static RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    char line[4096];
    rd_perf_rank_partial_text(&b, &in, &v, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "performance profile: stage 4 play (st04a (TEST)) (the block in progress): 10.0 "
                   "s, 277 pictures (1 keep frames) not yet in a 10 s block; a picture's GPU work "
                   "median ");
    CHECK_IN(line, "; presented fps about 27.7 of 120.0, GPU-bound: 1. glow 11.6 ms measured");
    CHECK_IN(line, "; no vertex work estimate (");
    /* before the first 10 s block: no target, the ranking still */
    in.targetFps = 0.0;
    rd_perf_rank_verdict(&b, &in, &v);
    rd_perf_rank_partial_text(&b, &in, &v, line, sizeof line);
    CHECK_IN(line, "presented fps about 27.7 (the target rate not known before the first 10 s "
                   "block): 1. glow 11.6 ms measured");
    rd_perf_rank_block_reset(&b);
    CHECK(rd_perf_rank_partial_text(&b, &in, &v, line, sizeof line) == 0 && line[0] == '\0');
    CHECK(rd_perf_rank_partial_fps(&b) == 0.0);

    /* one swipe away: background then terminating 0.3 s later, one profile */
    uint64_t last = 0;
    CHECK(rd_perf_rank_profile_due(&last, 5000000000ull));
    CHECK(!rd_perf_rank_profile_due(&last, 5300000000ull));
    CHECK(rd_perf_rank_profile_due(&last, 6000000000ull));
    CHECK(!rd_perf_rank_profile_due(&last, 6999999999ull));
    CHECK(rd_perf_rank_profile_due(&last, 9000000000ull));
}

static void testCpu(void)
{
    static RdPerfRankBlock b;
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 100; i++) {
        RdPerfRecord r = record(i + 1u, 20.0);
        r.walkMs = 40.0;
        rd_perf_rank_add_record(&b, &r, 1000.0);
    }
    RdPerfRankInfo in = info("stage 5 play", 20.0);
    RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.bound == RD_PERF_BOUND_RENDER && v.below);
    CHECK(v.count > 0 && strncmp(v.c[0].text, "the walk 40.0 ms measured (360 draws", 36) == 0);
    char line[2048];
    rd_perf_rank_ranked_text(&in, &v, line, sizeof line);
    CHECK_IN(line, "render-thread-bound (its own CPU 44.1 ms a picture of the 50.0 ms between "
                   "presents): 1. the walk 40.0 ms measured");

    /* the game's step over 80 % of its tick, the rest light */
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 100; i++) {
        RdPerfRecord r = record(i + 1u, 10.0);
        r.walkMs = 1.0;
        rd_perf_rank_add_record(&b, &r, 1000.0);
    }
    in = info("stage 5 scene", 20.0);
    in.gameFps = 20.0;
    in.stepCpuMs = 38.0;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.bound == RD_PERF_BOUND_GAME);
    CHECK(v.count == 1 && strcmp(v.c[0].text, "the game step's CPU 38.0 ms measured of its 40.0 ms "
                                              "tick") == 0);

    CHECK(strstr(v.c[0].text, "reads") == NULL); /* no such wait: none named */

    /* the game thread waiting for the pictures' reads: 43 waits of 40.1 ms
       over 299 ticks, 5.8 ms each.  With 27.2 ms of CPU the step fills its
       tick, the waits named; with 22.0 ms the two together do */
    in = info("stage 4 play", 4.3);
    in.gameFps = in.gameRateFps = in.targetFps = 30.0;
    in.stepCpuMs = 27.2;
    in.readWaits = 43;
    in.readWaitMs = 1725.6 / 299.0;
    in.readWaitMeanMs = 1725.6 / 43.0;
    rd_perf_rank_verdict(&b, &in, &v);
    rd_perf_rank_ranked_text(&in, &v, line, sizeof line);
    CHECK(v.bound == RD_PERF_BOUND_GAME && v.count == 2);
    CHECK_IN(line, "game-thread-bound (its step's CPU 27.2 ms of the 33.3 ms tick, with 5.8 ms "
                   "waiting for the pictures' reads (43 waits, 40.1 ms each)): 1. the game step's "
                   "CPU 27.2 ms measured of its 33.3 ms tick; 2. the game thread's waits for the "
                   "pictures' reads 5.8 ms measured a tick (43 waits, 40.1 ms each)");
    rd_perf_rank_scene_text(&b, &in, &v, line, sizeof line);
    CHECK_IN(line, "the game step's CPU 27.2 ms of its 33.3 ms tick, with 5.8 ms waiting for the "
                   "pictures' reads (43 waits, 40.1 ms each)");
    in.stepCpuMs = 22.0;
    rd_perf_rank_verdict(&b, &in, &v);
    rd_perf_rank_ranked_text(&in, &v, line, sizeof line);
    CHECK(v.bound == RD_PERF_BOUND_READS);
    CHECK_IN(line, "bound by the game thread's waits for the pictures' reads (5.8 ms and its "
                   "step's CPU 22.0 ms, of the 33.3 ms tick; 43 waits, 40.1 ms each)");
    /* a short step with short waits: waits elsewhere, as before */
    in.stepCpuMs = 5.8;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.bound == RD_PERF_BOUND_ELSE);

    /* at the game's rate: no bound */
    in = info("title", 25.0);
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(!v.below && v.bound == RD_PERF_BOUND_NONE);
    /* no presents: not measured */
    in = info("title", 0.0);
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.bound == RD_PERF_BOUND_UNKNOWN);
}

static void testClasses(void)
{
    RdPerfPass p;
    memset(&p, 0, sizeof(p));
    p.kind = RD_PERF_PASS_RENDER;
    p.list = 4;
    p.post = -1;
    CHECK(rd_perf_rank_class_of(&p) == RD_PERF_RANK_LIST0 + 4);
    p.post = RD_PERF_POST_GLOW;
    CHECK(rd_perf_rank_class_of(&p) == RD_PERF_RANK_POST0 + RD_PERF_POST_GLOW);
    p.post = -1;
    p.target = RD_PERF_TARGET_SHADOW_COUNT;
    CHECK(rd_perf_rank_class_of(&p) == RD_PERF_RANK_SHADOW);
    p.kind = RD_PERF_PASS_DATE;
    CHECK(rd_perf_rank_class_of(&p) == RD_PERF_RANK_KIND0 + RD_PERF_PASS_DATE);
}

static void testRun(void)
{
    static RdPerfRankRun run;
    static RdPerfRankBlock b;
    memset(&run, 0, sizeof(run));
    fillGpu(&b);
    char ranked[2048], line[4096];
    const double fps[3] = {16.8, 16.5, 16.9};
    for (int k = 0; k < 3; k++) {
        const RdPerfRankInfo in = info("stage 3 play", fps[k]);
        RdPerfRankVerdict v;
        rd_perf_rank_verdict(&b, &in, &v);
        rd_perf_rank_ranked_text(&in, &v, ranked, sizeof ranked);
        rd_perf_rank_run_add(&run, &b, &in, &v, 10.0, ranked);
    }
    {
        const RdPerfRankInfo in = info("title", 25.0);
        RdPerfRankVerdict v;
        rd_perf_rank_verdict(&b, &in, &v);
        rd_perf_rank_run_add(&run, &b, &in, &v, 10.0, NULL);
    }
    CHECK(run.count == 2 && run.s[0].blocks == 3 && run.s[0].pictures == 504);
    rd_perf_rank_profile_text(&run, 0, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "performance profile: stage 3 play: 3 blocks (30 s, 504 pictures); a picture's "
                   "GPU work median 59.5 ms, worst 63 ms; presented fps median 16.8, lowest block "
                   "16.5, of 25.0; GPU-bound in 3 blocks; the worst block: 16.5 of 25.0 fps");
    rd_perf_rank_profile_text(&run, 1, line, sizeof line);
    CHECK_IN(line, "performance profile: title: 1 blocks");
    CHECK_IN(line, "at the game's rate in 1 blocks");
    CHECK(strstr(line, "the worst block") == NULL);
    CHECK(rd_perf_rank_profile_text(&run, 2, line, sizeof line) == 0 && line[0] == '\0');

    /* a full table: later scenes counted, named on the last line */
    for (int k = 0; k < RD_PERF_RANK_SCENES + 3; k++) {
        char name[32];
        snprintf(name, sizeof name, "stage %d play", 10 + k);
        const RdPerfRankInfo in = info(name, 25.0);
        RdPerfRankVerdict v;
        rd_perf_rank_verdict(&b, &in, &v);
        rd_perf_rank_run_add(&run, &b, &in, &v, 10.0, NULL);
    }
    CHECK(run.count == RD_PERF_RANK_SCENES && run.overflow == 5);
    rd_perf_rank_profile_text(&run, RD_PERF_RANK_SCENES - 1, line, sizeof line);
    CHECK_IN(line, "; 5 blocks of further scenes not kept");

    /* the histogram's median and worst */
    uint32_t h[RD_PERF_RANK_BINS];
    memset(h, 0, sizeof h);
    CHECK(rd_perf_rank_hist_median(h) == 0.0 && rd_perf_rank_hist_worst(h) == 0.0);
    h[10] = 3;
    h[40] = 1;
    h[RD_PERF_RANK_BINS - 1] = 1;
    CHECK(near(rd_perf_rank_hist_median(h), 10.5, 1e-9));
    CHECK(near(rd_perf_rank_hist_worst(h), (double)RD_PERF_RANK_BINS, 1e-9));
}

static void testShort(void)
{
    static RdPerfRankBlock b;
    fillGpu(&b);
    const RdPerfRankInfo in = info("stage 3 play", 16.8);
    RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    char small[24];
    memset(small, 'x', sizeof small);
    const int w = rd_perf_rank_scene_text(&b, &in, &v, small, sizeof small);
    CHECK(w > (int)sizeof small && strlen(small) == sizeof small - 1);
    CHECK(strncmp(small, "perf scene: stage 3 pla", sizeof small - 1) == 0);
    memset(small, 'x', sizeof small);
    (void)rd_perf_rank_ranked_text(&in, &v, small, sizeof small);
    CHECK(strlen(small) == sizeof small - 1);
}

/* the vertex fit's spread rule (rd_perf_rank_fit_spread; issue 179's
   v0.11.7 log printed "-9224.2 ms + 147.916 ms a thousand" from
   invocations of 62.7k to 62.7k): the base's standard error against the
   mean work, from the sums */
static void spreadFit(const double *x, const double *y, uint32_t n, double *se, bool *ok)
{
    double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
    for (uint32_t i = 0; i < n; i++) {
        sx += x[i];
        sy += y[i];
        sxx += x[i] * x[i];
        sxy += x[i] * y[i];
        syy += y[i] * y[i];
    }
    const double N = (double)n, vx = N * sxx - sx * sx;
    const double s = vx != 0.0 ? (N * sxy - sx * sy) / vx : 0.0, a = (sy - s * sx) / N;
    *ok = rd_perf_rank_fit_spread(n, sx, sy, sxx, sxy, syy, s, a, se);
}

static void testSpread(void)
{
    double se;
    bool ok;
    /* x 1, 2, 3, y 1, 3, 2: s 0.5, a 1, residuals' squares 1.5 over 1;
       se = sqrt(1.5 (1/3 + 4/2)) = sqrt(3.5) = 1.871 under the mean 2 */
    {
        const double x[3] = {1, 2, 3}, y[3] = {1, 3, 2};
        spreadFit(x, y, 3, &se, &ok);
        CHECK(ok && near(se, sqrt(3.5), 1e-9));
    }
    /* the same moved to x 101..103: se = sqrt(1.5 (1/3 + 10404/2)) = 88.34,
       over the mean 2: not enough spread */
    {
        const double x[3] = {101, 102, 103}, y[3] = {1, 3, 2};
        spreadFit(x, y, 3, &se, &ok);
        CHECK(!ok && near(se, sqrt(1.5 * (1.0 / 3.0 + 10404.0 / 2.0)), 1e-6));
    }
    /* an exact line: no residual, the base known (se 0) */
    {
        const double x[4] = {10, 20, 30, 40}, y[4] = {15, 20, 25, 30};
        spreadFit(x, y, 4, &se, &ok);
        CHECK(ok && near(se, 0.0, 1e-9));
    }
    /* one x for every point: no spread at all; under 3 points: none */
    {
        const double x[4] = {5, 5, 5, 5}, y[4] = {1, 2, 3, 4};
        spreadFit(x, y, 4, &se, &ok);
        CHECK(!ok);
        spreadFit(x, y, 2, &se, &ok);
        CHECK(!ok && se == 0.0);
    }
    /* the reporter's shape: 190 pictures at 62.70k-62.74k invocations, work
       40-60 ms unrelated to them: the rates line says so, no line printed */
    {
        static RdPerfRankBlock b;
        rd_perf_rank_block_reset(&b);
        for (uint32_t i = 0; i < 190; i++) {
            RdPerfRecord r = record(i + 1u, 41.0 + (double)((i * 7u) % 21u));
            r.gpuDisplayWaitMs = 0.0;
            rd_perf_rank_add_record(&b, &r, 62700.0 + 10.0 * (double)(i % 5u));
        }
        RdPerfRankRates rt;
        rd_perf_rank_rates(&b, 0.0, &rt);
        CHECK(!rt.vuFit && rt.vuNoSpread && !rt.vuUsable && rt.vuBaseSe > rt.vuMeanY);
        char line[2048];
        rd_perf_rank_rates_text(&b, &rt, line, sizeof line);
        printf("%s\n", line);
        CHECK_IN(line, "; the GPU's work against the vertex invocations: not enough spread (62.7k "
                       "to 62.7k invocations a picture over 190 pictures without keep frames: "
                       "the line's base would be off by ");
        CHECK(strstr(line, "a thousand vertex") == NULL);
        /* the ranked line's reason for no vertex estimate says the same */
        RdPerfRankInfo in = info("stage 43 scene (13a4demo)", 19.0);
        in.prepass = false;
        static RdPerfRankVerdict v;
        rd_perf_rank_verdict(&b, &in, &v);
        CHECK_STR(v.vertexWhy, "not enough spread in the invocations (62.7k to 62.7k a picture) "
                               "to place the fit's base");
    }
}

/* "bound by waits elsewhere" named (issue 179's v0.11.7 log, the title's
   keep frame block: 208 pictures, 124 keep frames, 20.8 of 25 fps, the GPU's
   work 34.2 ms of 48.1): the keep frames' work apart from the pictures drawn
   anew, the GPU's idle time before a picture's work a candidate */
static void testElse(void)
{
    static RdPerfRankBlock b;
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 208; i++) {
        const bool keep = i < 124u;
        RdPerfRecord r = record(5000u + i, keep ? 24.0 : 49.0);
        r.gpuDisplayWaitMs = 0.0;
        r.keep = keep;
        r.gpuGapValid = 1;
        r.gpuGapNs = i % 2u ? 20000000 : -1000000; /* half idle 20 ms, half begun early */
        rd_perf_rank_add_record(&b, &r, 50000.0);
    }
    const RdPerfRankInfo in = info("stage 1 title (logo) (keep frames)", 20.8);
    static RdPerfRankVerdict v;
    rd_perf_rank_verdict(&b, &in, &v);
    CHECK(v.bound == RD_PERF_BOUND_ELSE);
    CHECK(near(v.drawnWorkMs, 49.0, 1e-9) && near(v.keepWorkMs, 24.0, 1e-9));
    CHECK(near(v.idleMs, 10.0, 1e-9) && b.gapN == 104u && b.gapAll == 208u);
    char line[2400];
    rd_perf_rank_ranked_text(&in, &v, line, sizeof line);
    printf("%s\n", line);
    CHECK_IN(line, "bound by waits elsewhere (the GPU's work 34.1 ms: the pictures drawn anew "
                   "49.0 ms, the keep frames 24.0 ms; the GPU idle 10.0 ms a picture before its "
                   "work; the render thread's CPU ");
    int at = -1;
    for (uint32_t i = 0; i < v.count; i++) {
        if (strcmp(v.c[i].text, "the GPU idle before a picture's work 10.0 ms measured a picture "
                                "(idle before 104 of 208)") == 0) {
            at = (int)i;
        }
    }
    CHECK(at >= 0 && near(v.c[at].ms, 10.0, 1e-9));
}

/* the per-list counts the where table's rate card clause reads
   (rd_perf_where.h): summed over every record, timed or not */
static void testListCounts(void)
{
    static RdPerfRankBlock b;
    rd_perf_rank_block_reset(&b);
    for (uint32_t i = 0; i < 3; i++) {
        RdPerfRecord r = record(7000u + i, 40.0);
        r.gpuValid = i != 1u; /* one without GPU times: its counts still in */
        r.vuListTris[0] = 1000u + i;
        r.vuListAgainTris[0] = 400u;
        r.vuListTris[3] = 50u;
        r.shadowListTris[3] = 120u;
        rd_perf_rank_add_record(&b, &r, 0.0);
    }
    CHECK(near(b.listTris[0], 3003.0, 1e-9) && near(b.listAgainTris[0], 1200.0, 1e-9));
    CHECK(near(b.listTris[3], 150.0, 1e-9) && near(b.listShadowTris[3], 360.0, 1e-9));
    CHECK(b.listTris[1] == 0.0 && b.listAgainTris[3] == 0.0 && b.listShadowTris[0] == 0.0);
}

int main(void)
{
    testGpu();
    testPixel();
    testVertex();
    testSubmit();
    testCap();
    testPartial();
    testCpu();
    testClasses();
    testRun();
    testShort();
    testSpread();
    testElse();
    testListCounts();
    printf("rd_perf_rank_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
