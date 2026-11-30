/* rd_vis_cost_test.c: the visibility test's early verdict and its render
 * CPU line (port/render/rd_vis_cost.h; rd_vis.c rd__vis_test,
 * rd__vis_test_skin, rd__vis_every_corner, rd__vis_corners), CPU only:
 *
 *   fixed     an orthographic block (h = (x, y, z, 1)) over a 512 x 448
 *             frame: a box inside decided at its first corner of 8 (16
 *             under code 36's w range), one 3 GS pixels past the left side
 *             skipped (LEFT) after all 8, one straddling the left side kept
 *             at the corner that first reaches inside; a skin inside the
 *             frame decided at its first slot's first corner of 3 slots, one
 *             wholly left skipped after all 24 corners, one with a bone not
 *             finite kept (as before the early verdict)
 *   random    random cameras (a 3 x 3 part, a place, a w row that puts the
 *             eye in front of or behind the box), boxes around four frame
 *             sizes and code 36's w range: every verdict with the early
 *             verdict equal to the one with every corner worked out, every
 *             verdict seen, the corners counted (never more than the full
 *             test's, fewer over the draws); random skins (2 to 40 bone
 *             slots, a weights' error up to 0.4, a bone not finite now and
 *             then) the same
 *   line      rd_vis_cost_text on fixed sums: the hints on, off and not on
 *             this system, the clock known and not, no walk in the block,
 *             the box proofs' clause, and a buffer too short (cut, ended);
 *             the proofs' counts through rd__vis_proof_count and the take
 *   memo      the pre-pass's pipelines' memo (rd_walk_cost.h
 *             rd_pre_memo_made) against the loop of look-ups it replaces,
 *             over a fake pipeline cache (a key made at its first look-up,
 *             failed or gathered by its id, hit after) and random entries
 *             of 40 tuples: every entry's answer, the pass ring's newest
 *             pipeline after it, the keys made and gathered and their order
 *             the same; the look-ups made and answered summing to the loop's,
 *             fewer made; a tag that changes asks again
 *   walk      the walk's clauses (rd_walk_cost_text: the pre-pass's parts,
 *             the VU blocks' copies, the VU plans and the cut rule's
 *             look-ups, the pipeline look-ups, the VU DrawCBs) to the byte, and their sums
 *             through rd_walk_cost_prepass, rd_walk_cost_vu,
 *             rd_walk_cost_plans, rd_walk_cost_pipes, rd_walk_cost_cbs and the take
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_vis.h"
#include "rd_vis_cost.h"
#include "../../test/ico_check.h"

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 7;
    s_rng ^= s_rng << 17;
    return (uint32_t)(s_rng >> 16);
}

/* uniform in [a, b] */
static double uni(double a, double b)
{
    return a + (b - a) * (double)(rnd() & 0xFFFFFF) / (double)0xFFFFFF;
}

static const float kOrtho[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};

static RdVisBox box(float x0, float y0, float x1, float y1)
{
    RdVisBox b;
    memset(&b, 0, sizeof(b));
    b.lo[0] = x0;
    b.lo[1] = y0;
    b.hi[0] = x1;
    b.hi[1] = y1;
    b.lo[2] = 0.25f;
    b.hi[2] = 0.75f;
    b.lo[3] = b.hi[3] = 1.0f;
    b.n = 8;
    return b;
}

/* one test both ways: the verdict and the corners each worked out */
static int testBoth(const float (*m)[4], const RdVisBox *b, bool scissor, const RdVisRect *r,
                    uint64_t *early, uint64_t *full, uint64_t *all)
{
    uint64_t d, a;
    rd__vis_corners(&d, &a); /* zeroed */
    rd__vis_every_corner(true);
    const int vf = rd__vis_test(m, b, scissor, r);
    rd__vis_corners(full, all);
    rd__vis_every_corner(false);
    const int ve = rd__vis_test(m, b, scissor, r);
    rd__vis_corners(early, &a);
    CHECK(a == *all, "the full test's corners counted the same both ways (%llu, %llu)",
          (unsigned long long)a, (unsigned long long)*all);
    CHECK(ve == vf, "early verdict %d, every corner %d", ve, vf);
    return ve;
}

static int skinBoth(const float (*mem)[4], const float (*bones)[4], uint32_t boneQw,
                    const RdVisSkin *s, const RdVisRect *r, uint64_t *early, uint64_t *full,
                    uint64_t *all)
{
    uint64_t d, a;
    rd__vis_corners(&d, &a);
    rd__vis_every_corner(true);
    const int vf = rd__vis_test_skin(mem, bones, boneQw, s, r);
    rd__vis_corners(full, all);
    rd__vis_every_corner(false);
    const int ve = rd__vis_test_skin(mem, bones, boneQw, s, r);
    rd__vis_corners(early, &a);
    CHECK(a == *all, "skin: the full test's corners counted the same both ways (%llu, %llu)",
          (unsigned long long)a, (unsigned long long)*all);
    CHECK(ve == vf, "skin: early verdict %d, every corner %d", ve, vf);
    return ve;
}

/* a skin of n slots (slot 4 k for k < n, bones at qword 4 k), each box
 * around (cx, cy) within the spread, the blend's error emax */
static void skinOf(RdVisSkin *s, int n, double cx, double cy, double spread, double size,
                   double emax)
{
    memset(s, 0, sizeof(*s));
    s->ok = true;
    s->emax = emax;
    for (int k = 0; k < n; k++) {
        const uint32_t i = (uint32_t)(4 * k);
        s->used[i >> 5] |= 1u << (i & 31u);
        RdVisBox *b = &s->box[i];
        const double x = cx + uni(-spread, spread), y = cy + uni(-spread, spread);
        const double h = uni(0.0, size);
        b->lo[0] = (float)(x - h);
        b->hi[0] = (float)(x + h);
        b->lo[1] = (float)(y - h);
        b->hi[1] = (float)(y + h);
        b->lo[2] = (float)uni(-1.0, 0.0);
        b->hi[2] = (float)uni(0.0, 1.0);
        b->lo[3] = b->hi[3] = 1.0f;
        b->n = 4;
        s->qwEnd = i + 4u;
    }
}

static void checkFixed(void)
{
    const RdVisRect r = rd__vis_rect(512, 448, 512, 448); /* x 1792 .. 2304, y 1824 .. 2273 */
    uint64_t e, f, a;
    RdVisBox b = box(1900, 1900, 2100, 2100);
    int v = testBoth(kOrtho, &b, false, &r, &e, &f, &a);
    CHECK(v == RD_VIS_KEEP && e == 1u && f == 8u && a == 8u,
          "inside: kept at corner %llu of %llu (%llu)", (unsigned long long)e,
          (unsigned long long)f, (unsigned long long)a);
    v = testBoth(kOrtho, &b, true, &r, &e, &f, &a);
    CHECK(v == RD_VIS_KEEP && e == 1u && f == 16u && a == 16u,
          "inside, code 36: kept at corner %llu of %llu", (unsigned long long)e,
          (unsigned long long)f);
    b = box(1700, 1900, 1789, 2100);
    v = testBoth(kOrtho, &b, false, &r, &e, &f, &a);
    CHECK(v == RD_VIS_LEFT && e == 8u && f == 8u, "left: verdict %d after %llu corners", v,
          (unsigned long long)e);
    /* straddling the left side: corner 0 (x 1700) is outside, corner 1 (x
       1900) reaches every side's inner plane */
    b = box(1700, 1900, 1900, 2100);
    v = testBoth(kOrtho, &b, false, &r, &e, &f, &a);
    CHECK(v == RD_VIS_KEEP && e == 2u && f == 8u, "straddling: kept at corner %llu",
          (unsigned long long)e);

    static float mem[36][4];
    static float bones[240][4];
    static RdVisSkin s;
    memset(mem, 0, sizeof(mem));
    memcpy(&mem[4], kOrtho, sizeof(kOrtho));
    for (int k = 0; k < 3; k++) {
        memcpy(&bones[4 * k], kOrtho, sizeof(kOrtho));
    }
    skinOf(&s, 3, 2048.0, 2048.0, 10.0, 20.0, 0.0);
    v = skinBoth((const float (*)[4])mem, (const float (*)[4])bones, 240, &s, &r, &e, &f, &a);
    CHECK(v == RD_VIS_KEEP && e == 1u && f == 24u && a == 24u,
          "skin inside: kept at corner %llu of %llu (%llu)", (unsigned long long)e,
          (unsigned long long)f, (unsigned long long)a);
    skinOf(&s, 3, 1500.0, 2048.0, 10.0, 20.0, 0.0);
    v = skinBoth((const float (*)[4])mem, (const float (*)[4])bones, 240, &s, &r, &e, &f, &a);
    CHECK(v == RD_VIS_LEFT && e == 24u && f == 24u, "skin left: verdict %d after %llu", v,
          (unsigned long long)e);
    /* a bone not finite in its w lane (no corner reads it: the corners
       stay finite), the skin left of the frame: kept, as the tolerance
       pass's finite check keeps it */
    bones[4][3] = NAN;
    v = skinBoth((const float (*)[4])mem, (const float (*)[4])bones, 240, &s, &r, &e, &f, &a);
    CHECK(v == RD_VIS_KEEP && e == 24u, "skin, a bone's w lane not finite: verdict %d", v);
    /* not finite in a lane the corners read: kept at the first such corner */
    bones[4][3] = 0.0f;
    bones[4][0] = NAN;
    v = skinBoth((const float (*)[4])mem, (const float (*)[4])bones, 240, &s, &r, &e, &f, &a);
    CHECK(v == RD_VIS_KEEP && e == 9u && f == 24u, "skin, a bone not finite: kept at corner %llu",
          (unsigned long long)e);
}

static const uint32_t kFrames[4][2] = {{512, 448}, {640, 448}, {688, 512}, {1280, 512}};

/* a random camera: h = M (x, y, z, w), the 3 x 3 part at about unit scale,
 * the place near the frame's centre, a w row whose eye may lie on either
 * side of the box */
static void randomCam(float m[4][4])
{
    for (int c = 0; c < 3; c++) {
        for (int k = 0; k < 3; k++) {
            m[c][k] = (float)uni(-1.5, 1.5);
        }
        m[c][3] = (float)uni(-0.003, 0.003);
    }
    m[3][0] = (float)uni(1000.0, 3100.0);
    m[3][1] = (float)uni(1000.0, 3100.0);
    m[3][2] = (float)uni(-10.0, 10.0);
    m[3][3] = (float)uni(-0.6, 2.0);
}

static void checkRandom(void)
{
    uint32_t seen[RD_VIS_VERDICTS] = {0};
    uint64_t early = 0, full = 0;
    for (int n = 0; n < 40000; n++) {
        const uint32_t *fs = kFrames[rnd() & 3];
        const RdVisRect r = rd__vis_rect(fs[0], fs[1], fs[0], fs[1]);
        float m[4][4];
        randomCam(m);
        RdVisBox b;
        memset(&b, 0, sizeof(b));
        for (int k = 0; k < 3; k++) {
            const double c = uni(-600.0, 600.0), h = uni(0.0, 300.0);
            b.lo[k] = (float)(c - h);
            b.hi[k] = (float)(c + h);
        }
        b.lo[3] = (float)uni(0.2, 1.0);
        b.hi[3] = (float)uni(1.0, 2.5);
        b.n = 8;
        const bool scissor = (rnd() & 3) == 0;
        uint64_t e, f, a;
        const int v = testBoth((const float (*)[4])m, &b, scissor, &r, &e, &f, &a);
        if (v >= 0 && v < RD_VIS_VERDICTS) {
            seen[v]++;
        }
        CHECK(e <= f, "corners worked out %llu over the full test's %llu", (unsigned long long)e,
              (unsigned long long)f);
        early += e;
        full += f;
    }
    for (int v = RD_VIS_KEEP; v <= RD_VIS_NEAR; v++) {
        CHECK(seen[v] > 0, "verdict %d never seen over the random draws", v);
    }
    CHECK(early < full, "the early verdict left out no corner (%llu of %llu)",
          (unsigned long long)early, (unsigned long long)full);
    printf("random boxes: %llu of %llu corners worked out; verdicts kept %u left %u right %u "
           "top %u bottom %u near %u\n",
           (unsigned long long)early, (unsigned long long)full, seen[RD_VIS_KEEP],
           seen[RD_VIS_LEFT], seen[RD_VIS_RIGHT], seen[RD_VIS_TOP], seen[RD_VIS_BOTTOM],
           seen[RD_VIS_NEAR]);

    static float mem[36][4];
    static float bones[240][4];
    static RdVisSkin s;
    uint32_t sseen[RD_VIS_VERDICTS] = {0};
    early = full = 0;
    for (int n = 0; n < 6000; n++) {
        const uint32_t *fs = kFrames[rnd() & 3];
        const RdVisRect r = rd__vis_rect(fs[0], fs[1], fs[0], fs[1]);
        memset(mem, 0, sizeof(mem));
        mem[0][3] = (float)uni(0.0, 1.0);
        float cam[4][4];
        randomCam(cam);
        memcpy(&mem[4], cam, sizeof(cam));
        const int slots = 2 + (int)(rnd() % 39u);
        skinOf(&s, slots, 0.0, 0.0, 300.0, 120.0, (rnd() & 1) ? uni(0.0, 0.4) : 0.0);
        for (int k = 0; k < slots; k++) {
            float (*bm)[4] = &bones[4 * k];
            for (int c = 0; c < 3; c++) {
                for (int j = 0; j < 3; j++) {
                    bm[c][j] = (float)uni(-1.0, 1.0);
                }
                bm[c][3] = 0.0f;
            }
            bm[3][0] = (float)uni(-400.0, 400.0);
            bm[3][1] = (float)uni(-400.0, 400.0);
            bm[3][2] = (float)uni(-50.0, 50.0);
            bm[3][3] = 1.0f;
        }
        if ((rnd() & 63) == 0) {
            bones[4 * (int)(rnd() % (uint32_t)slots) + (int)(rnd() & 3)][rnd() & 3] = NAN;
        }
        uint64_t e, f, a;
        const int v =
            skinBoth((const float (*)[4])mem, (const float (*)[4])bones, 240, &s, &r, &e, &f, &a);
        if (v >= 0 && v < RD_VIS_VERDICTS) {
            sseen[v]++;
        }
        CHECK(e <= f && f == 8u * (uint64_t)slots, "skin: corners %llu of %llu for %d slots",
              (unsigned long long)e, (unsigned long long)f, slots);
        early += e;
        full += f;
    }
    CHECK(sseen[RD_VIS_KEEP] > 0 && sseen[RD_VIS_LEFT] + sseen[RD_VIS_RIGHT] + sseen[RD_VIS_TOP] +
                                            sseen[RD_VIS_BOTTOM] + sseen[RD_VIS_NEAR] >
                                        0,
          "skin: kept %u, skipped none", sseen[RD_VIS_KEEP]);
    CHECK(early < full, "skin: the early verdict left out no corner (%llu of %llu)",
          (unsigned long long)early, (unsigned long long)full);
    printf("random skins: %llu of %llu corners worked out; kept %u, skipped %u\n",
           (unsigned long long)early, (unsigned long long)full, sseen[RD_VIS_KEEP],
           sseen[RD_VIS_LEFT] + sseen[RD_VIS_RIGHT] + sseen[RD_VIS_TOP] + sseen[RD_VIS_BOTTOM] +
               sseen[RD_VIS_NEAR]);
}

static void checkLine(void)
{
    char buf[512];
    RdVisCostLine l;
    memset(&l, 0, sizeof(l));
    l.c.walks = 172;
    l.c.corners = 172u * 2134u;
    l.c.cornersAll = 172u * 11820u;
    l.c.ms = 172.0 * 0.45;
    l.core = 7;
    l.coreMhz = 905.0;
    l.hint = RD_VIS_COST_HINT_OFF;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7 at 905 MHz in the block; "
                   "performance hints off (no session: the start's line says why)");
    l.hint = RD_VIS_COST_HINT_ON;
    l.hintTargetMs = 40.0;
    l.hintCpuMs = 16.3;
    l.hintGpuMs = 53.5;
    l.hintReports = 172;
    l.coreMhz = 0.0;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7, its clock not sampled here; "
                   "performance hints on (actual CPU 16.30 / GPU 53.50 ms of the 40.00 ms target "
                   "over 172 reports)");
    /* the box proofs: 280 asked, 140 worked out a picture (both asking) */
    l.c.proofsAsked = 172u * 280u;
    l.c.proofs = 172u * 140u;
    l.hint = RD_VIS_COST_HINT_OFF;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7, its clock not sampled here; "
                   "performance hints off (no session: the start's line says why); the box proofs "
                   "140 of 280 asked worked out a picture");
    /* the counts' path: rd__vis_proof_count into rd_vis_cost_take, then
       zeroed; nothing counted for a draw that asked for none */
    RdVisCost c;
    rd_vis_cost_take(&c);
    rd__vis_proof_count(2u, 1u);
    rd__vis_proof_count(1u, 1u);
    rd__vis_proof_count(0u, 0u);
    rd_vis_cost_take(&c);
    CHECK(c.proofsAsked == 3u && c.proofs == 2u, "proofs taken %llu of %llu",
          (unsigned long long)c.proofs, (unsigned long long)c.proofsAsked);
    rd_vis_cost_take(&c);
    CHECK(c.proofsAsked == 0u && c.proofs == 0u, "the take zeroes the proofs");
    memset(&l, 0, sizeof(l));
    l.core = -1;
    l.hint = RD_VIS_COST_HINT_NONE;
    const size_t n = rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler did not run in the block; the render thread's core and "
                   "clock not known; no performance hints on this system");
    CHECK(n == strlen(buf), "the length %zu of %zu", n, strlen(buf));
    char small[24];
    const size_t m = rd_vis_cost_text(&l, small, sizeof(small));
    CHECK(m == strlen(small) && m == sizeof(small) - 1u &&
              strncmp(small, "render CPU: the", 15) == 0,
          "cut short: \"%s\" (%zu)", small, m);
}

/* ------------------------------------------------- the pre-pass's memo */

/* a fake pipeline cache: key ids below 64; a key's first look-up makes it
 * (an id, 0 failed when id % 7 == 3) or, while gathering, gathers it
 * (made, no id, still not in the cache); a later one hits, and a hit with
 * an id is handed to the pass ring (its newest pipeline) */
typedef struct FakeCache {
    uint8_t seen[64];
    uint32_t made[64], madeN, gathered[64], gatheredN;
    uint32_t ringKey, ringId; /* the pass ring's newest pipeline */
    uint32_t calls;
    bool gathering;
} FakeCache;

static uint32_t fakeId(uint32_t key)
{
    return key % 7u == 3u ? 0u : 1000u + key;
}

static uint32_t fakeGet(FakeCache *c, uint32_t key, bool *made)
{
    c->calls++;
    if (c->seen[key]) {
        const uint32_t id = fakeId(key);
        if (id) {
            c->ringKey = key;
            c->ringId = id;
        }
        *made = id != 0u;
        return id;
    }
    if (c->gathering) {
        bool in = false;
        for (uint32_t i = 0; i < c->gatheredN; i++) {
            in = in || c->gathered[i] == key;
        }
        if (!in) {
            c->gathered[c->gatheredN++] = key;
        }
        *made = true;
        return 0u;
    }
    c->seen[key] = 1u;
    c->made[c->madeN++] = key;
    *made = fakeId(key) != 0u;
    return fakeId(key);
}

/* an entry's keys: its own pre-pass entry's (per tuple), the rule stage's
 * (per tag), with ticks two shared tick keys, a shared planes key */
typedef struct FakeEntry {
    uint32_t tuple, n, keys[5];
    uint8_t tag;
} FakeEntry;

static FakeEntry fakeEntry(uint32_t tuple, uint8_t tag)
{
    FakeEntry e;
    memset(&e, 0, sizeof(e));
    e.tuple = tuple;
    e.tag = tag;
    if (tuple & 1u) {
        e.keys[e.n++] = 60u; /* a particle command's sprite stage */
        return e;
    }
    e.keys[e.n++] = 8u + (tuple >> 2) % 40u;
    e.keys[e.n++] = 1u + tag % 3u;
    if (tuple & 2u) {
        e.keys[e.n++] = 4u;
        e.keys[e.n++] = 5u;
    }
    e.keys[e.n++] = 6u;
    return e;
}

typedef struct FakeCtx {
    FakeCache *c;
    const FakeEntry *e;
} FakeCtx;

static uint32_t fakeLook(void *ctx, uint32_t k, bool *made)
{
    FakeCtx *x = ctx;
    return fakeGet(x->c, x->e->keys[k], made);
}

static void fakeNote(void *ctx, uint32_t k, uint32_t id)
{
    FakeCtx *x = ctx;
    x->c->ringKey = x->e->keys[k];
    x->c->ringId = id;
}

static void checkMemo(void)
{
    static RdPreMemo memo;
    uint32_t loopCalls = 0, memoLooked = 0, memoAnswered = 0;
    int mismatches = 0;
    for (int round = 0; round < 60; round++) {
        FakeCache a, b;
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        a.gathering = b.gathering = round % 5 == 4;
        rd_pre_memo_begin(&memo);
        const uint32_t entries = 50u + rnd() % 400u;
        const uint8_t tag0 = (uint8_t)(rnd() % 3u);
        for (uint32_t i = 0; i < entries; i++) {
            /* 40 tuples (20 pre-pass entries with and without ticks), a
               particle tuple now and then; the tag the replay's, another
               in round 7 */
            const uint32_t pre = 1u + rnd() % 20u;
            const uint32_t tuple = rnd() % 16u == 0u ? 1u : (pre << 2 | (rnd() & 1u ? 2u : 0u));
            const uint8_t tag = round == 7 && rnd() % 4u == 0u ? (uint8_t)(tag0 + 1u) : tag0;
            const FakeEntry e = fakeEntry(tuple, tag);
            /* the loop the memo replaces */
            bool madeA = true;
            for (uint32_t k = 0; k < e.n && madeA; k++) {
                (void)fakeGet(&a, e.keys[k], &madeA);
            }
            /* the memo */
            FakeCtx x = {&b, &e};
            uint32_t failed = 0;
            const bool madeB =
                rd_pre_memo_made(&memo, tuple, tag, e.n, fakeLook, fakeNote, &x, &failed);
            mismatches += madeA != madeB || a.ringKey != b.ringKey || a.ringId != b.ringId;
            mismatches += madeB && failed != e.n; /* nothing named where all were made */
        }
        mismatches += a.madeN != b.madeN || a.gatheredN != b.gatheredN;
        mismatches += memcmp(a.made, b.made, sizeof(a.made)) != 0;
        mismatches += memcmp(a.gathered, b.gathered, sizeof(a.gathered)) != 0;
        mismatches += memo.looked + memo.memo != a.calls || memo.looked != b.calls;
        loopCalls += a.calls;
        memoLooked += memo.looked;
        memoAnswered += memo.memo;
    }
    CHECK(mismatches == 0, "the memo differs from the loop %d times", mismatches);
    CHECK(memoLooked < loopCalls / 4u && memoLooked + memoAnswered == loopCalls,
          "look-ups: the loop %u, the memo %u made and %u answered", loopCalls, memoLooked,
          memoAnswered);
    /* fixed: a tuple asked twice looks up once; its failed key named the
       first time, not the second; a new pre-pass asks again */
    FakeCache c;
    memset(&c, 0, sizeof(c));
    rd_pre_memo_begin(&memo);
    const FakeEntry whole = fakeEntry(3u << 2, 0u); /* keys 11, 1 and 6: all made */
    FakeCtx x = {&c, &whole};
    uint32_t failed = 9;
    CHECK(rd_pre_memo_made(&memo, whole.tuple, 0u, whole.n, fakeLook, fakeNote, &x, &failed) &&
              failed == whole.n && c.calls == 3u,
          "the first ask looks up 3 (%u), failed %u", c.calls, failed);
    CHECK(rd_pre_memo_made(&memo, whole.tuple, 0u, whole.n, fakeLook, fakeNote, &x, &failed) &&
              c.calls == 3u && memo.memo == 3u && c.ringKey == 6u,
          "the second answered (%u calls, %u answered, ring key %u)", c.calls, memo.memo,
          c.ringKey);
    /* a key failing: 10 (10 % 7 == 3) as a pre-pass entry's key: tuple 2 << 2 */
    const FakeEntry f2 = fakeEntry(2u << 2, 0u);
    FakeCtx y = {&c, &f2};
    CHECK(!rd_pre_memo_made(&memo, f2.tuple, 0u, f2.n, fakeLook, fakeNote, &y, &failed) &&
              failed == 0u && c.calls == 4u,
          "a failed first key: not made, failed at %u, %u calls", failed, c.calls);
    CHECK(!rd_pre_memo_made(&memo, f2.tuple, 0u, f2.n, fakeLook, fakeNote, &y, &failed) &&
              failed == f2.n && c.calls == 4u,
          "answered not made, nothing named (failed %u, %u calls)", failed, c.calls);
    rd_pre_memo_begin(&memo);
    (void)rd_pre_memo_made(&memo, whole.tuple, 0u, whole.n, fakeLook, fakeNote, &x, &failed);
    CHECK(c.calls == 7u && memo.looked == 3u && memo.memo == 0u,
          "a new pre-pass looks up again (%u calls)", c.calls);
}

static void checkWalk(void)
{
    char buf[1536];
    RdVisCostLine l;
    memset(&l, 0, sizeof(l));
    l.c.walks = 172;
    l.c.corners = 172u * 2134u;
    l.c.cornersAll = 172u * 11820u;
    l.c.ms = 172.0 * 0.45;
    l.core = 7;
    l.coreMhz = 905.0;
    l.hint = RD_VIS_COST_HINT_OFF;
    l.c.w.prePictures = 172;
    l.c.w.preMs[RD_WALK_PRE_ENTRIES] = 172.0 * 0.60;
    l.c.w.preMs[RD_WALK_PRE_PIPES] = 172.0 * 0.05;
    l.c.w.preMs[RD_WALK_PRE_ITEMS] = 172.0 * 0.70;
    l.c.w.preMs[RD_WALK_PRE_SORT] = 172.0 * 0.10;
    l.c.w.preMs[RD_WALK_PRE_DRAWS] = 172.0 * 0.40;
    l.c.w.preLooked = 172u * 120u;
    l.c.w.preMemo = 172u * 2145u;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7 at 905 MHz in the block; "
                   "performance hints off (no session: the start's line says why); the pre-pass "
                   "1.85 ms a picture over 172 pictures: entries 0.60, pipelines 0.05 (120 looked "
                   "up, 2145 from the memo), items 0.70, sort 0.10, batch draws 0.40");
    /* the VU blocks' copies: 760 KB of 3270 KB a picture */
    memset(&l.c.w, 0, sizeof(l.c.w));
    l.c.w.vuPictures = 172;
    l.c.w.vuBytes = 172u * 760u * 1024u;
    l.c.w.vuBytesStack = 172u * 3270u * 1024u;
    l.c.w.vuSources = 172u * 962u;
    l.c.w.vuBoneBlocks = 172u * 54u;
    l.c.w.vuTakes = 172u * 860u;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7 at 905 MHz in the block; "
                   "performance hints off (no session: the start's line says why); the VU blocks' "
                   "copies outside the ring 760 KB a picture of the stack form's 3270 KB (962 "
                   "sources, 54 with a VuBoneCB, 860 merge takes)");
    /* the VU plans (rd_cmd_skip.h): 1240 asked, 1105 kept, the cut rule's
       60 look-ups and 1.2 M loop steps a picture; the pipeline look-ups:
       2416 a picture, 1300 by the last hit */
    memset(&l.c.w, 0, sizeof(l.c.w));
    l.c.w.planPictures = 172;
    l.c.w.planAsked = 172u * 1240u;
    l.c.w.planKept = 172u * 1105u;
    l.c.w.cutAsks = 172u * 60u;
    l.c.w.cutSteps = 172u * 1200000u;
    l.c.w.pipePictures = 172;
    l.c.w.pipeLookups = 172u * 2416u;
    l.c.w.pipeLast = 172u * 1300u;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7 at 905 MHz in the block; "
                   "performance hints off (no session: the start's line says why); the VU plans "
                   "1240 a picture, 1105 of them kept from an equal key; the cut rule's bound 60 "
                   "looked up a picture (1.20 M loop steps left out); the pipeline look-ups 2416 "
                   "a picture, 1300 of them answered by the last hit's entry (no hash)");
    /* the VU DrawCBs (rd_walk_keep.h): 1900 asked, 1850 in reach, 1700
       kept a picture */
    memset(&l.c.w, 0, sizeof(l.c.w));
    l.c.w.cbPictures = 172;
    l.c.w.cbAsked = 172u * 1900u;
    l.c.w.cbReach = 172u * 1850u;
    l.c.w.cbKept = 172u * 1700u;
    l.c.w.copyPictures = 172;
    l.c.w.copies = 172u * 1100u;
    l.c.w.copiesStack = 172u * 3900u;
    (void)rd_vis_cost_text(&l, buf, sizeof(buf));
    CHECK_STR(buf, "render CPU: the culler 0.45 ms a picture over 172 pictures, its bounds 2134 "
                   "corners worked out a picture of the full test's 11820 (9686 left out after a "
                   "kept verdict); the render thread on core 7 at 905 MHz in the block; "
                   "performance hints off (no session: the start's line says why); the "
                   "commands' VuCB copies 1100 a picture of the copying form's 3900; the VU "
                   "DrawCBs 1900 a picture, 1850 in the memo's reach, 1700 of them kept from an "
                   "equal key");
    /* the sums' path: rd_walk_cost_prepass, rd_walk_cost_vu,
       rd_walk_cost_plans and rd_walk_cost_pipes into rd_vis_cost_take, then
       zeroed */
    RdVisCost c;
    rd_vis_cost_take(&c);
    const double ms[RD_WALK_PRE_PARTS] = {0.5, 0.25, 1.0, 0.125, 0.5};
    rd_walk_cost_prepass(ms, 100u, 2000u);
    rd_walk_cost_prepass(ms, 20u, 300u);
    rd_walk_cost_vu(962u, 54u, 860u, 780000u, 3300000u);
    rd_walk_cost_plans(1u, 1240u, 1105u, 60u, 1200000u);
    rd_walk_cost_plans(0u, 0u, 0u, 2u, 1022u); /* look-ups outside a replay's plans */
    rd_walk_cost_pipes(2400u, 1200u);
    rd_walk_cost_pipes(2432u, 1400u);
    rd_walk_cost_cbs(1u, 1900u, 1850u, 1700u);
    rd_walk_cost_cbs(1u, 1800u, 1750u, 1600u);
    rd_walk_cost_vu_copies(1100u, 3900u);
    rd_vis_cost_take(&c);
    CHECK(c.w.copyPictures == 1u && c.w.copies == 1100u && c.w.copiesStack == 3900u,
          "the VuCB copies taken: %llu pictures, %llu of %llu",
          (unsigned long long)c.w.copyPictures, (unsigned long long)c.w.copies,
          (unsigned long long)c.w.copiesStack);
    CHECK(c.w.cbPictures == 2u && c.w.cbAsked == 3700u && c.w.cbReach == 3600u &&
              c.w.cbKept == 3300u,
          "the VU DrawCBs taken: %llu pictures, %llu asked, %llu in reach, %llu kept",
          (unsigned long long)c.w.cbPictures, (unsigned long long)c.w.cbAsked,
          (unsigned long long)c.w.cbReach, (unsigned long long)c.w.cbKept);
    CHECK(c.w.planPictures == 1u && c.w.planAsked == 1240u && c.w.planKept == 1105u &&
              c.w.cutAsks == 62u && c.w.cutSteps == 1201022u,
          "the VU plans taken: %llu pictures, %llu asked, %llu kept, %llu look-ups",
          (unsigned long long)c.w.planPictures, (unsigned long long)c.w.planAsked,
          (unsigned long long)c.w.planKept, (unsigned long long)c.w.cutAsks);
    CHECK(c.w.pipePictures == 2u && c.w.pipeLookups == 4832u && c.w.pipeLast == 2600u,
          "the look-ups taken: %llu pictures, %llu, %llu by the last hit",
          (unsigned long long)c.w.pipePictures, (unsigned long long)c.w.pipeLookups,
          (unsigned long long)c.w.pipeLast);
    CHECK(c.w.vuPictures == 1u && c.w.vuSources == 962u && c.w.vuBoneBlocks == 54u &&
              c.w.vuTakes == 860u && c.w.vuBytes == 780000u && c.w.vuBytesStack == 3300000u,
          "the VU blocks taken: %llu pictures, %llu sources", (unsigned long long)c.w.vuPictures,
          (unsigned long long)c.w.vuSources);
    CHECK(c.w.prePictures == 2u && c.w.preLooked == 120u && c.w.preMemo == 2300u &&
              fabs(c.w.preMs[RD_WALK_PRE_ITEMS] - 2.0) < 1e-6 &&
              fabs(c.w.preMs[RD_WALK_PRE_SORT] - 0.25) < 1e-6,
          "the pre-pass taken: %llu pictures, %llu looked up, %llu answered",
          (unsigned long long)c.w.prePictures, (unsigned long long)c.w.preLooked,
          (unsigned long long)c.w.preMemo);
    rd_vis_cost_take(&c);
    CHECK(c.w.prePictures == 0u && c.w.preMemo == 0u && c.w.vuPictures == 0u && c.w.vuBytes == 0u &&
              c.w.planAsked == 0u && c.w.cutSteps == 0u && c.w.pipePictures == 0u &&
              c.w.pipeLast == 0u && c.w.cbPictures == 0u && c.w.cbKept == 0u &&
              c.w.copyPictures == 0u,
          "the take zeroes the walk's sums");
}

int main(void)
{
    checkFixed();
    checkRandom();
    checkLine();
    checkMemo();
    checkWalk();
    rd__vis_every_corner(false);
    return ico_check_summary("rd_vis_cost_test");
}
