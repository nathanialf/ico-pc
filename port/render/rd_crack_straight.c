/* rd_crack_straight.c: the crack fill's inside by straight-line entries of
 * its own (rd_crack_straight.h says what, why and how exact;
 * port/shaders/crack_straight.hlsl).
 *
 *   rd__crack_straight_why, rd__crack_straight_inside  the gate and the
 *                         split, pure
 *   rd__crack_straight_draw  rd_crack_fill.c fullscreenAt: the rest by
 *                         crack_fill_ps, the inside by the entry
 *   rd__crack_straight_selftest  crack_fill_ps whole against the split,
 *                         byte for byte on the device (the file's end)
 *
 * The modules are made by the self-test (nothing of this file exists on the
 * device before it) into g_rd.fs[RD_FS_CRACK_STRAIGHT_22] and
 * g_rd.fs[RD_FS_CRACK_STRAIGHT_32], entries past the name table's count
 * (rd_internal.h RD_FS_SLOTS). */
#include "rd_crack_straight.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h"  /* rd__crack_gather_on: the fill's early test by gathers */
#include "rd_fx_box.h" /* rd__fx_box_rest: the rects beside the inside */
#include "rd_replay.h"
#include "rd_vu_zero.h" /* rd__pipeline_remake_fs */
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_CRS_WHY_COUNT] = {
    [RD_CRS_WHY_NONE] = "its inside drawn by its straight-line entry",
    [RD_CRS_WHY_OFF] = ("off (ICO_RD_CRACK_STRAIGHT=0, the build's RD_CRACK_STRAIGHT_DEFAULT 0, "
                        "the bench's variant or the loss ladder)"),
    [RD_CRS_WHY_TEST] = "its self-test has not passed",
    [RD_CRS_WHY_KEY] = "not the fill's own key (a depth attached or a multisampled pass)",
    [RD_CRS_WHY_MODE] = "not COPY with EARLY (the snapshot copied, or the early leave off)",
    [RD_CRS_WHY_REACH] = "no straight-line entry for its reach",
    [RD_CRS_WHY_OFFSET] = "a held fill's border block",
    [RD_CRS_WHY_INSIDE] = "no texel inside the scissor far enough from every edge",
    [RD_CRS_WHY_PIPE] = "its pipeline not made",
};

static const char *const kName[RD_CRS_COUNT] = {RD_CRS_22_NAME, RD_CRS_32_NAME};
static const uint32_t kReach[RD_CRS_COUNT][2] = {{2u, 2u}, {3u, 2u}};

static bool depthNone(const RdPipeKeyInt *k);

const char *rd__crack_straight_why_text(int why)
{
    return why >= 0 && why < RD_CRS_WHY_COUNT ? kWhy[why] : "?";
}

const char *rd__crack_straight_entry_name(int e)
{
    return e >= 0 && e < RD_CRS_COUNT ? kName[e] : "?";
}

int rd__crack_straight_fs(int e)
{
    return e == RD_CRS_22 ? RD_FS_CRACK_STRAIGHT_22 : RD_FS_CRACK_STRAIGHT_32;
}

const char *rd__crack_straight_fs_name(int fs)
{
    return fs == RD_FS_CRACK_STRAIGHT_22   ? RD_CRS_22_NAME
           : fs == RD_FS_CRACK_STRAIGHT_32 ? RD_CRS_32_NAME
                                           : NULL;
}

static struct {
    int env;   /* rd__crack_straight_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[200];
    uint64_t taken, seen, inTexels, restTexels, byEntry[RD_CRS_COUNT];
    int lastWhy;
    bool said[RD_CRS_WHY_COUNT], firstSaid[RD_CRS_COUNT];
    char stateSaid[480];
    char apart[384]; /* a failed self-test's texels apart by block (csApart) */
    bool fixed;      /* the modules made again with the fetch rewrite (csRefetch) */
} s_cs = {.env = -1};

static struct {
    uint64_t taken, seen, inTexels, restTexels, byEntry[RD_CRS_COUNT], why[RD_CRS_WHY_COUNT];
} s_blk;

static int s_force = -1; /* the bench's, kept apart (init clears s_cs) */

int rd__crack_straight_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_CRACK_STRAIGHT"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

static bool wanted(void)
{
    if (s_cs.lost > 0) {
        return false;
    }
    if (s_force >= 0) {
        return s_force == 1;
    }
    return s_cs.env >= 1 || (s_cs.env < 0 && RD_CRACK_STRAIGHT_DEFAULT);
}

static void stateNote(void);

void rd__crack_straight_force(int v)
{
    s_force = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__crack_straight_on(int e)
{
    return e >= 0 && e < RD_CRS_COUNT && g_rd.fs[rd__crack_straight_fs(e)].id && wanted() &&
           s_cs.test == 1;
}

int rd__crack_straight_test_state(const char **words)
{
    if (words) {
        *words = s_cs.words[0] ? s_cs.words : "not run";
    }
    return s_cs.test;
}

/* ------------------------------------------------------------- pure parts */

int rd__crack_straight_of(uint32_t rx, uint32_t ry)
{
    for (int e = 0; e < RD_CRS_COUNT; e++) {
        if (kReach[e][0] == rx && kReach[e][1] == ry) {
            return e;
        }
    }
    return -1;
}

void rd__crack_straight_reach(int e, uint32_t *rx, uint32_t *ry)
{
    const int k = e >= 0 && e < RD_CRS_COUNT ? e : 0;
    *rx = kReach[k][0];
    *ry = kReach[k][1];
}

int rd__crack_straight_why(const RdPipeKeyInt *k, const IcoDrawCB *cb, int *e)
{
    *e = -1;
    if (k->fs != RD_FS_CRACK_FILL || (k->depthFmt != RHI_FMT_UNKNOWN && !depthNone(k)) ||
        k->gs.msaa > 1u) {
        return RD_CRS_WHY_KEY;
    }
    const uint32_t need = RD_CRS_MODE_COPY | RD_CRS_MODE_EARLY;
    if ((cb->mode[0] & need) != need) {
        return RD_CRS_WHY_MODE;
    }
    /* the reach in whole texels (rd_crack_fill.c fullscreenAt: exact floats) */
    const float fx = cb->param[0], fy = cb->param[1];
    const uint32_t rx = (uint32_t)fx, ry = (uint32_t)fy;
    const int en = fx == (float)rx && fy == (float)ry ? rd__crack_straight_of(rx, ry) : -1;
    if (en < 0) {
        return RD_CRS_WHY_REACH;
    }
    if (cb->param[3] != 0.0f) {
        return RD_CRS_WHY_OFFSET;
    }
    *e = en;
    return RD_CRS_WHY_NONE;
}

bool rd__crack_straight_inside(int e, uint32_t w, uint32_t h, RhiRect sc, RhiRect *in)
{
    if (e < 0 || e >= RD_CRS_COUNT) {
        return false;
    }
    /* crack_at reads at most R + 1 texels each way on an axis of reach R
       (an end R away and the texel beyond it) */
    const int64_t mx = (int64_t)kReach[e][0] + 1, my = (int64_t)kReach[e][1] + 1;
    int64_t x0 = mx, y0 = my, x1 = (int64_t)w - mx, y1 = (int64_t)h - my; /* [x0, x1) */
    x0 = sc.x > x0 ? sc.x : x0;
    y0 = sc.y > y0 ? sc.y : y0;
    const int64_t sx1 = (int64_t)sc.x + sc.w, sy1 = (int64_t)sc.y + sc.h;
    x1 = sx1 < x1 ? sx1 : x1;
    y1 = sy1 < y1 ? sy1 : y1;
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    *in = (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
    return true;
}

/* --------------------------------------------------------- the fill's draw */

static RdPipeKeyInt twin(int e, const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)rd__crack_straight_fs(e);
    return t;
}

uint32_t rd__crack_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    for (int e = 0; e < RD_CRS_COUNT; e++) {
        if (!rd__crack_straight_on(e)) {
            continue; /* made only once its self-test passed */
        }
        for (uint32_t i = 0; i < n0 && i < max; i++) {
            if (out[i].fs == RD_FS_CRACK_FILL &&
                (out[i].depthFmt == RHI_FMT_UNKNOWN || depthNone(&out[i]))) {
                const RdPipeKeyInt t = twin(e, &out[i]);
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* the rest by the bound pipeline (pp, kp), then the inside by the entry
 * (pb, kb), each under its scissor; the draws made */
static uint32_t splitDraw(RhiCommandList cl, RhiPipeline pb, const RdPipeKeyInt *kb,
                          RdUniform frame, RdUniform draw, RhiBindGroup g, RhiRect inside,
                          const RhiRect *rest, uint32_t nRest)
{
    uint32_t draws = 0;
    for (uint32_t k = 0; k < nRest; k++) {
        if (!rest[k].w || !rest[k].h) {
            continue;
        }
        rhi_cmd_set_scissor(cl, &rest[k]);
        rd__replay_draw(cl, 3, 0, 1);
        draws++;
    }
    rd__set_pipeline(cl, pb, kb);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, draw);
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_set_scissor(cl, &inside);
    rd__replay_draw(cl, 3, 0, 1);
    return draws + 1u;
}

bool rd__crack_straight_draw(RhiCommandList cl, const RdPipeKeyInt *k, const IcoDrawCB *cb,
                             uint32_t w, uint32_t h, RhiRect sc, RdUniform frame, RdUniform draw,
                             RhiBindGroup g)
{
    if (!k || k->fs != RD_FS_CRACK_FILL) {
        return false; /* only crack_fill_ps's fills are counted (not the count's) */
    }
    s_cs.seen++;
    blkAdd(&s_blk.seen, 1);
    int e = -1;
    int why = RD_CRS_WHY_NONE;
    RhiRect inside = {0, 0, 0, 0};
    if (!wanted()) {
        why = RD_CRS_WHY_OFF;
    } else if (s_cs.test != 1) {
        why = RD_CRS_WHY_TEST;
    } else if (g_rd.passSamples > 1) {
        why = RD_CRS_WHY_KEY;
    } else if ((why = rd__crack_straight_why(k, cb, &e)) != RD_CRS_WHY_NONE) {
        /* why set */
    } else if (!g_rd.fs[rd__crack_straight_fs(e)].id) {
        why = RD_CRS_WHY_TEST;
    } else if (!rd__crack_straight_inside(e, w, h, sc, &inside)) {
        why = RD_CRS_WHY_INSIDE;
    }
    RdPipeKeyInt kb;
    RhiPipeline pb = {0};
    if (why == RD_CRS_WHY_NONE) {
        kb = twin(e, k);
        pb = rd__get_pipeline(&kb);
        why = pb.id ? RD_CRS_WHY_NONE : RD_CRS_WHY_PIPE;
    }
    if (why != RD_CRS_WHY_NONE) {
        s_cs.lastWhy = why;
        blkAdd(&s_blk.why[why], 1);
        if (why != RD_CRS_WHY_OFF && why != RD_CRS_WHY_TEST && !s_cs.said[why]) {
            s_cs.said[why] = true;
            rd__log("crack straight: a fill kept by crack_fill_ps whole: %s (frame %u, mode %u, "
                    "reach %gx%g, column offset %g; reported once for this reason)",
                    kWhy[why], g_rd.replayCounter, cb->mode[0], (double)cb->param[0],
                    (double)cb->param[1], (double)cb->param[3]);
        }
        return false;
    }
    RhiRect rest[4];
    const uint32_t nRest = rd__fx_box_rest(sc, inside, rest);
    (void)splitDraw(cl, pb, &kb, frame, draw, g, inside, rest, nRest);
    rhi_cmd_set_scissor(cl, &sc); /* the caller's again */
    const uint64_t inT = (uint64_t)inside.w * inside.h;
    uint64_t restT = 0;
    for (uint32_t i = 0; i < nRest; i++) {
        restT += (uint64_t)rest[i].w * rest[i].h;
    }
    s_cs.taken++;
    s_cs.byEntry[e]++;
    s_cs.inTexels += inT;
    s_cs.restTexels += restT;
    blkAdd(&s_blk.taken, 1);
    blkAdd(&s_blk.byEntry[e], 1);
    blkAdd(&s_blk.inTexels, inT);
    blkAdd(&s_blk.restTexels, restT);
    if (!s_cs.firstSaid[e]) {
        s_cs.firstSaid[e] = true;
        rd__log("crack straight: the fill drawn by %s over %ux%u at %d,%d of %ux%u (%llu texels; "
                "%u rects beside it by crack_fill_ps, %llu texels), frame %u (mode %u; reported "
                "once)",
                kName[e], inside.w, inside.h, inside.x, inside.y, sc.w, sc.h,
                (unsigned long long)inT, nRest, (unsigned long long)restT, g_rd.replayCounter,
                cb->mode[0]);
    }
    return true;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char lostWords[160];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld",
             s_cs.lost, s_cs.lost == 1 ? "" : "s", s_cs.lost);
    const char *how = s_cs.lost > 0               ? lostWords
                      : s_force == 0              ? "the bench's variant: off"
                      : s_force == 1              ? "the bench's variant: on"
                      : s_cs.env == 0             ? "ICO_RD_CRACK_STRAIGHT=0"
                      : s_cs.env == 1             ? "ICO_RD_CRACK_STRAIGHT=1"
                      : s_cs.env == 2             ? "ICO_RD_CRACK_STRAIGHT=sabotage"
                      : RD_CRACK_STRAIGHT_DEFAULT ? "the build's default"
                                                  : "RD_CRACK_STRAIGHT_DEFAULT 0";
    const char *state = !wanted()         ? "off"
                        : s_cs.test == 1  ? "on"
                        : s_cs.test == 2  ? "off, its self-test refused"
                        : !g_rd.hasDevice ? "off, no device"
                                          : "held until its self-test passes";
    char line[sizeof(s_cs.stateSaid)];
    snprintf(line, sizeof(line), "%s (%s; self-test %s)", state, how,
             s_cs.words[0] ? s_cs.words : "not run yet");
    if (strcmp(line, s_cs.stateSaid) != 0) {
        snprintf(s_cs.stateSaid, sizeof(s_cs.stateSaid), "%s", line);
        rd__log("crack straight: the crack fill's inside by straight-line entries "
                "(crack_straight_22_ps, crack_straight_32_ps: one branch, the early leave; every "
                "depth a load at a constant offset) at a reach of 2x2 and 3x2, crack_fill_ps "
                "beside it: %s",
                line);
    }
}

void rd__crack_straight_init(void)
{
    rd__crack_straight_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_cs, 0, sizeof(s_cs));
    memset(&s_blk, 0, sizeof(s_blk));
    s_cs.env = rd__crack_straight_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_cs.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_cs.lost = s_cs.lost > 0 ? s_cs.lost : 0;
    /* nothing made here: the modules are made by the self-test */
    stateNote();
}

void rd__crack_straight_shutdown(void)
{
    for (int e = 0; e < RD_CRS_COUNT; e++) {
        const int fs = rd__crack_straight_fs(e);
        if (g_rd.fs[fs].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[fs]);
        }
        g_rd.fs[fs] = (RhiShader){0};
    }
}

void rd__crack_straight_counts(uint64_t *taken, uint64_t *seen, uint64_t *inTexels,
                               uint64_t *restTexels, int *lastWhy)
{
    *taken = s_cs.taken;
    *seen = s_cs.seen;
    *inTexels = s_cs.inTexels;
    *restTexels = s_cs.restTexels;
    *lastWhy = s_cs.lastWhy;
}

void rd__crack_straight_text(char *out, size_t size)
{
    snprintf(out, size,
             "crack straight %s (self-test %s): %llu of %llu split (22: %llu, 32: %llu), %llu "
             "texels by the entries, %llu beside them by crack_fill_ps%s%s",
             rd__crack_straight_on(RD_CRS_22) || rd__crack_straight_on(RD_CRS_32) ? "on" : "off",
             s_cs.words[0] ? s_cs.words : "not run", (unsigned long long)s_cs.taken,
             (unsigned long long)s_cs.seen, (unsigned long long)s_cs.byEntry[RD_CRS_22],
             (unsigned long long)s_cs.byEntry[RD_CRS_32], (unsigned long long)s_cs.inTexels,
             (unsigned long long)s_cs.restTexels,
             s_cs.taken < s_cs.seen ? "; last kept whole: " : "",
             s_cs.taken < s_cs.seen ? kWhy[s_cs.lastWhy] : "");
}

void rd__crack_straight_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    const uint64_t inT = __atomic_exchange_n(&s_blk.inTexels, 0, __ATOMIC_RELAXED);
    const uint64_t restT = __atomic_exchange_n(&s_blk.restTexels, 0, __ATOMIC_RELAXED);
    uint64_t by[RD_CRS_COUNT], w[RD_CRS_WHY_COUNT];
    for (int e = 0; e < RD_CRS_COUNT; e++) {
        by[e] = __atomic_exchange_n(&s_blk.byEntry[e], 0, __ATOMIC_RELAXED);
    }
    for (int i = 0; i < RD_CRS_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[640] = "";
    size_t wa = 0;
    for (int i = 1; i < RD_CRS_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + wa, sizeof(why) - wa, "%s%llu %s", wa ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - wa) {
            break;
        }
        wa += (size_t)m;
    }
    fprintf(stderr,
            "window: crack straight: %llu of %llu fills with their inside by a straight-line entry "
            "(%llu by %s, %llu by %s; %llu texels, %llu beside them by crack_fill_ps), %llu kept "
            "whole%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)by[RD_CRS_22],
            kName[RD_CRS_22], (unsigned long long)by[RD_CRS_32], kName[RD_CRS_32],
            (unsigned long long)inT, (unsigned long long)restT,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, wa ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * One CS_W x CS_H target in six blocks of CS_BW columns, a block a case
 * (entry e, mode m): the entries' reaches (2 x 2, the Pixel 4 XL's 3.75 x
 * 3.214; 3 x 2, its 5.938 x 2.512) by three modes each (the phone's COPY
 * KEEP_A EARLY GATHER, COPY EARLY, COPY KEEP_A EARLY).  Over it a depth of
 * the target's size (an RGBA16F texture read through the fill's
 * Texture2D<float>: the values fp16-exact) of near blocks, a farther surface
 * with a small slope, and texels no draw covered (each texel's kind from a
 * hash, so runs of every length up to the reach and past it fall inside),
 * and a random colour snapshot.  Three arms into three targets: arm 0
 * crack_fill_ps whole, block by block under scissors; arm 1 the split (each
 * block's texels rd__crack_straight_inside gives by the entry, the rest by
 * crack_fill_ps); arm 2 crack_fill_ps whole again.  Arm 0 against arm 2
 * (the reference steady), arm 1 against arm 0, every byte.  Sabotage
 * (ICO_RD_CRACK_STRAIGHT=sabotage): the split's inside with KEEP_A the other
 * way. */
#define CS_BW 96u
#define CS_H 64u
#define CS_MODES 3u
#define CS_BLOCKS (RD_CRS_COUNT * CS_MODES)
#define CS_W (CS_BW * CS_BLOCKS)

/* the modes; the first with GATHER (8) where the fill draws its early test
   by the gathers (the phone's; rd_crack_fill.c CRACKGATHER) */
static uint32_t csMode(uint32_t m)
{
    return m == 0u   ? RD_CRS_MODE_COPY | RD_CRS_MODE_KEEP_A | RD_CRS_MODE_EARLY |
                           (rd__crack_gather_on() ? 8u : 0u)
           : m == 1u ? RD_CRS_MODE_COPY | RD_CRS_MODE_EARLY
                     : RD_CRS_MODE_COPY | RD_CRS_MODE_KEEP_A | RD_CRS_MODE_EARLY;
}

static uint16_t csHalf(uint32_t m)
{
    /* 0.5 * (1 + m / 1024) in fp16: exponent 14 (2^-1), mantissa m < 1024 */
    return (uint16_t)((14u << 10) | (m & 1023u));
}

static uint32_t csHash(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = x * 2654435761u ^ (y * 0x9E3779B9u + seed);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

/* near blocks with holes (depth 0) and slits onto the farther surface, the
 * farther surface with its own holes */
static uint16_t csDepth(uint32_t x, uint32_t y)
{
    const uint32_t h = (csHash(x, y, 0x7F4A7C15u) >> 24) & 255u;
    const uint32_t behind = 200u + (x * 3u + y * 2u) % 16u; /* one surface: steps under 1/64 */
    const bool nearBlock = ((x / 11u + y / 7u) & 1u) == 0u;
    if (nearBlock) {
        return h < 34u ? csHalf(behind) : (h < 52u ? 0u : csHalf(behind + 500u));
    }
    return h < 14u ? 0u : csHalf(behind);
}

static RhiBinding texBinding(uint32_t slot, RhiTexture t)
{
    RhiBinding b;
    memset(&b, 0, sizeof(b));
    b.slot = slot;
    b.type = RHI_BIND_SAMPLED_TEXTURE;
    b.texture = t;
    b.aspect = RHI_ASPECT_COLOR;
    return b;
}

typedef struct CsOut {
    const char *why; /* not run */
    int bad;         /* the first texel apart, -1 none */
    int badArm;      /* 1 the split, 2 the reference again */
    uint8_t got[4], want[4];
    uint64_t inside, texels;
    char apart[384]; /* the split's texels apart by block (csApart), "" none */
} CsOut;

/* block b's draw: its entry, its mode, its DrawCB */
static void blockCb(uint32_t b, IcoDrawCB *cb, int *e)
{
    *e = (int)(b / CS_MODES);
    memset(cb, 0, sizeof(*cb));
    cb->param[0] = (float)kReach[*e][0];
    cb->param[1] = (float)kReach[*e][1];
    cb->param[2] = 1.0f / (float)RD_CRACK_BEHIND;
    cb->param[3] = 0.0f;
    cb->mode[0] = csMode(b % CS_MODES);
}

static void csApart(uint8_t *const back[3], const uint32_t rp[3], CsOut *o);
static bool csRefetch(const CsOut *o);

static void csRun(bool sabotage, CsOut *o)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t cPitch = (CS_W * 4u + a - 1u) / a * a, zPitch = (CS_W * 8u + a - 1u) / a * a;
    const uint64_t cBytes = (uint64_t)cPitch * CS_H;
    RhiTexture col = rhi_create_texture(
        &(RhiTextureDesc){CS_W, CS_H, 1, fmt, usage, "rd crack straight colour", 0});
    RhiTexture dep = rhi_create_texture(&(RhiTextureDesc){CS_W, CS_H, 1, RHI_FMT_RGBA16F,
                                                          RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                          "rd crack straight depth", 0});
    RhiTexture dst[3];
    for (int k = 0; k < 3; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){CS_W, CS_H, 1, fmt, usage, "rd crack straight test", 0});
    }
    RhiBuffer up = rhi_create_buffer(&(RhiBufferDesc){
        cBytes + (uint64_t)zPitch * CS_H, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd crack straight"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(CS_W * 4u + 1024u) * CS_H + 4096u;
    uint8_t *back[3] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize),
                        (uint8_t *)malloc(backSize)};
    const RdPipeKeyInt kr = rd__crack_fill_key(RD_CRACK_KEY_FILL);
    const RhiPipeline pr = rd__get_pipeline(&kr);
    RdPipeKeyInt ks[RD_CRS_COUNT];
    RhiPipeline ps[RD_CRS_COUNT];
    for (int e = 0; e < RD_CRS_COUNT; e++) {
        ks[e] = twin(e, &kr);
        ps[e] = rd__get_pipeline(&ks[e]);
    }
    if (!col.id || !dep.id || !dst[0].id || !dst[1].id || !dst[2].id || !m || !back[0] ||
        !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (!pr.id || !ps[RD_CRS_22].id || !ps[RD_CRS_32].id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < CS_H; y++) {
            for (uint32_t x = 0; x < CS_W; x++) {
                for (uint32_t ch = 0; ch < 4u; ch++) {
                    m[(size_t)y * cPitch + x * 4u + ch] =
                        (uint8_t)(csHash(x * 4u + ch, y, 0x3C6EF372u) >> 24);
                }
                const uint16_t d = csDepth(x, y);
                uint8_t *z = m + cBytes + (size_t)y * zPitch + x * 8u;
                memset(z, 0, 8);
                z[0] = (uint8_t)(d & 255u);
                z[1] = (uint8_t)(d >> 8);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiCommandList cl = {0};
    if (!o->why) {
        cl = rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
        }
    }
    if (!o->why) {
        rd__upload_textures(cl);
        RhiState cs = RHI_STATE_UNDEFINED, zs = RHI_STATE_UNDEFINED;
        RhiState ds[3] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
        rd__transition(cl, col, &cs, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, cPitch, col, 0, (RhiRect){0, 0, CS_W, CS_H});
        rd__transition(cl, col, &cs, RHI_STATE_SHADER_READ);
        rd__transition(cl, dep, &zs, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, cBytes, zPitch, dep, 0, (RhiRect){0, 0, CS_W, CS_H});
        rd__transition(cl, dep, &zs, RHI_STATE_SHADER_READ);
        RhiBinding bd[3];
        bd[0] = texBinding(1, col);
        memset(&bd[1], 0, sizeof(bd[1]));
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        bd[1].sampler =
            rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        bd[2] = texBinding(2, dep);
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        const RdUniform frame = rd__frame_group(CS_W, CS_H, 0.0f, 0.0f);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        for (uint32_t arm = 0; arm < 3u && !o->why; arm++) {
            rd__transition(cl, dst[arm], &ds[arm], RHI_STATE_RENDER_TARGET);
            RhiRenderPassDesc p;
            memset(&p, 0, sizeof(p));
            p.color[0].texture = dst[arm];
            p.color[0].load = RHI_LOAD_CLEAR; /* every texel the fill writes (COPY) */
            p.colorCount = 1;
            p.width = CS_W;
            p.height = CS_H;
            rhi_cmd_begin_render_pass(cl, &p);
            const RhiViewport vp = {0.0f, 0.0f, (float)CS_W, (float)CS_H, 0.0f, 1.0f};
            rhi_cmd_set_viewport(cl, &vp);
            for (uint32_t b = 0; b < CS_BLOCKS; b++) {
                const RhiRect blk = {(int32_t)(b * CS_BW), 0, CS_BW, CS_H};
                IcoDrawCB cb;
                int e;
                blockCb(b, &cb, &e);
                const RdUniform du = rd__draw_group(&cb);
                rd__set_pipeline(cl, pr, &kr);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, du);
                rhi_cmd_set_bind_group(cl, 2, g);
                if (arm != 1u) {
                    rhi_cmd_set_scissor(cl, &blk);
                    rhi_cmd_draw(cl, 3, 0, 1);
                    continue;
                }
                RhiRect in;
                int ee = -1;
                if (rd__crack_straight_why(&kr, &cb, &ee) != RD_CRS_WHY_NONE || ee != e ||
                    !rd__crack_straight_inside(e, CS_W, CS_H, blk, &in)) {
                    o->why = "a block refused by the gate";
                    break;
                }
                o->inside += (uint64_t)in.w * in.h;
                RhiRect rest[4];
                const uint32_t nRest = rd__fx_box_rest(blk, in, rest);
                for (uint32_t k = 0; k < nRest; k++) {
                    rhi_cmd_set_scissor(cl, &rest[k]);
                    rhi_cmd_draw(cl, 3, 0, 1);
                }
                IcoDrawCB cbIn = cb;
                if (sabotage) {
                    cbIn.mode[0] ^= RD_CRS_MODE_KEEP_A; /* the crack's own alpha the other way */
                }
                rd__set_pipeline(cl, ps[e], &ks[e]);
                rd__bind_uniform(cl, 0, frame);
                rd__bind_uniform(cl, 1, sabotage ? rd__draw_group(&cbIn) : du);
                rhi_cmd_set_bind_group(cl, 2, g);
                rhi_cmd_set_scissor(cl, &in);
                rhi_cmd_draw(cl, 3, 0, 1);
            }
            rhi_cmd_end_render_pass(cl);
            rd__transition(cl, dst[arm], &ds[arm], RHI_STATE_COPY_SRC);
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
    }
    uint32_t rp[3] = {0, 0, 0};
    for (int k = 0; k < 3 && !o->why; k++) {
        if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
            rp[k] < CS_W * 4u || (size_t)rp[k] * CS_H > backSize) {
            o->why = "its readback failed";
        }
    }
    /* arm 0 against arm 2 first (a reference that does not give its own
       bytes twice is no verdict), then the split against arm 0 */
    for (uint32_t k = 2u; !o->why && k >= 1u && o->bad < 0; k--) {
        for (uint32_t i = 0; i < CS_W * CS_H; i++) {
            const uint32_t x = i % CS_W, y = i / CS_W;
            const uint8_t *r0 = back[0] + (size_t)y * rp[0] + x * 4u;
            const uint8_t *rk = back[k] + (size_t)y * rp[k] + x * 4u;
            if (memcmp(r0, rk, 4) != 0) {
                o->bad = (int)i;
                o->badArm = (int)k;
                memcpy(o->want, r0, 4);
                memcpy(o->got, rk, 4);
                break;
            }
        }
    }
    if (!o->why) {
        o->texels = (uint64_t)CS_W * CS_H;
        if (o->bad >= 0 && o->badArm == 1) {
            csApart(back, rp, o);
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    for (int k = 0; k < 3; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
        free(back[k]);
    }
    if (col.id) {
        rhi_destroy_texture(col);
    }
    if (dep.id) {
        rhi_destroy_texture(dep);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
}

bool rd__crack_straight_selftest(void)
{
    s_cs.test = 0;
    s_cs.words[0] = '\0';
    s_cs.apart[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || s_cs.lost > 0 || !wanted()) {
        stateNote(); /* not asked here: nothing made, nothing to check */
        return true;
    }
    s_cs.test = 2;
    if (!g_rd.fs[RD_FS_CRACK_FILL].id) {
        snprintf(s_cs.words, sizeof(s_cs.words), "not run: no crack_fill_ps module");
    } else {
        /* the modules made here, after every check that runs before it:
           nothing of them existed on the device before */
        for (int e = 0; e < RD_CRS_COUNT; e++) {
            const int fs = rd__crack_straight_fs(e);
            if (!g_rd.fs[fs].id && ico_find_shader(kName[e])) {
                g_rd.fs[fs] = rd__make_shader(kName[e]);
            }
        }
        if (!g_rd.fs[RD_FS_CRACK_STRAIGHT_22].id || !g_rd.fs[RD_FS_CRACK_STRAIGHT_32].id) {
            snprintf(s_cs.words, sizeof(s_cs.words),
                     "not run: no crack_straight module in the shader table");
        } else {
            const bool sabotage = s_cs.env == 2;
            CsOut o;
            memset(&o, 0, sizeof(o));
            o.bad = -1;
            csRun(sabotage, &o);
            if (!o.why && o.bad >= 0 && !sabotage && csRefetch(&o)) {
                memset(&o, 0, sizeof(o));
                o.bad = -1;
                csRun(false, &o); /* again with the fetch rewrite (csRefetch) */
                s_cs.fixed = true;
            }
            snprintf(s_cs.apart, sizeof(s_cs.apart), "%s", o.apart);
            if (!o.why && o.bad < 0 && o.inside == 0) {
                o.why = "no texel inside: the path did not run";
            }
            /* no brackets in the words: the tests read them up to the next ')' */
            if (!o.why && o.bad < 0) {
                s_cs.test = 1;
                snprintf(s_cs.words, sizeof(s_cs.words),
                         "passed: %llu texels the same, %llu of them by the entries, reaches "
                         "2x2 and 3x2, three modes each%s",
                         (unsigned long long)o.texels, (unsigned long long)o.inside,
                         s_cs.fixed ? ", the texts' constant-offset fetches as texelFetch at "
                                      "P + offset"
                                    : "");
            } else if (o.why) {
                snprintf(s_cs.words, sizeof(s_cs.words), "not run: %s", o.why);
            } else {
                const uint32_t x = (uint32_t)o.bad % CS_W, y = (uint32_t)o.bad / CS_W;
                snprintf(s_cs.words, sizeof(s_cs.words),
                         "failed at texel %d, %u, %u, block %u, %s: %02X%02X%02X%02X for "
                         "%02X%02X%02X%02X%s",
                         o.bad, x, y, x / CS_BW,
                         o.badArm == 2 ? "crack_fill_ps not steady" : "the split apart", o.got[0],
                         o.got[1], o.got[2], o.got[3], o.want[0], o.want[1], o.want[2], o.want[3],
                         sabotage ? ", ICO_RD_CRACK_STRAIGHT=sabotage" : "");
            }
        }
    }
    rd__log("crack straight: self-test of crack_straight_22_ps and crack_straight_32_ps against "
            "crack_fill_ps whole: %s",
            s_cs.words);
    if (s_cs.test == 2 && s_cs.apart[0]) {
        rd__log("crack straight: self-test's texels apart by block (entry, mode): %s", s_cs.apart);
    }
    stateNote();
    return s_cs.test != 2;
}

/* a failed split's texels apart from crack_fill_ps's, block by block: how
 * many, how many of them the split left the texel's own colour (its early
 * leave or no end found) where the fill took an end's, and how many the
 * fill left its own; the texel's colour is the snapshot's (csHash), the
 * reference the arm 0 read-back */
static void csApart(uint8_t *const back[3], const uint32_t rp[3], CsOut *o)
{
    size_t at = 0;
    o->apart[0] = '\0';
    for (uint32_t b = 0; b < CS_BLOCKS; b++) {
        uint32_t n = 0, splitOwn = 0, fillOwn = 0;
        for (uint32_t y = 0; y < CS_H; y++) {
            for (uint32_t x = b * CS_BW; x < (b + 1u) * CS_BW; x++) {
                const uint8_t *r0 = back[0] + (size_t)y * rp[0] + x * 4u;
                const uint8_t *r1 = back[1] + (size_t)y * rp[1] + x * 4u;
                if (memcmp(r0, r1, 4) == 0) {
                    continue;
                }
                n++;
                uint8_t own[4];
                for (uint32_t ch = 0; ch < 4u; ch++) {
                    own[ch] = (uint8_t)(csHash(x * 4u + ch, y, 0x3C6EF372u) >> 24);
                }
                splitOwn += memcmp(r1, own, 3) == 0 ? 1u : 0u;
                fillOwn += memcmp(r0, own, 3) == 0 ? 1u : 0u;
            }
        }
        const int w = snprintf(o->apart + at, sizeof(o->apart) - at,
                               "%sblock %u (%s, mode %u) %u apart, %u the split's own, %u the "
                               "fill's own",
                               b ? "; " : "", b, kName[b / CS_MODES], csMode(b % CS_MODES), n,
                               splitOwn, fillOwn);
        if (w < 0 || (size_t)w >= sizeof(o->apart) - at) {
            break;
        }
        at += (size_t)w;
    }
}

/* The texts as written failed on OpenGL ES: both modules made again with
 * their constant-offset fetches written as texelFetch(P + offset)
 * (RHI_TEXT_FIX_FETCH, port/rhi/gl/gl_es_fix.c: the same value by the GLSL
 * ES specification; the Adreno 640's driver read the constant-offset fetch
 * wrong here and the rewrite passed there), their pipelines made again;
 * true when the self-test is to run again.  Decided by this self-test on
 * the device, not by its vendor; logged with the first failure. */
static bool csRefetch(const CsOut *o)
{
    if (rhi_backend() != RHI_BACKEND_OPENGL_ES || s_cs.fixed) {
        return false;
    }
    bool ok = true;
    for (int e = 0; e < RD_CRS_COUNT; e++) {
        const int fs = rd__crack_straight_fs(e);
        ok = rd__refetch_module(kName[e], &g_rd.fs[fs], (uint8_t)fs) && ok;
    }
    const uint32_t x = (uint32_t)o->bad % CS_W, y = (uint32_t)o->bad / CS_W;
    rd__log("crack straight: the self-test failed with the texts as written at texel %d, %u, %u, "
            "block %u: %02X%02X%02X%02X for %02X%02X%02X%02X; %s",
            o->bad, x, y, x / CS_BW, o->got[0], o->got[1], o->got[2], o->got[3], o->want[0],
            o->want[1], o->want[2], o->want[3],
            ok ? "both modules made again with their constant-offset fetches as texelFetch at "
                 "P + offset (the same value), the self-test run again"
               : "the modules with the fetch rewrite not made: not run again");
    return ok;
}

/* a key with a depth attached that its draw neither tests nor writes (Z
 * ALWAYS, no write, D32F_S8: rd_fill11.c's twin, the crack fill drawn as
 * the first draw of list 11's pass over a scratch depth): the entries'
 * colour does not depend on it, as the fill's own does not (rd_fill11.c's
 * argument), so the inside is drawn by them there as well */
static bool depthNone(const RdPipeKeyInt *k)
{
    return k->depthFmt == RHI_FMT_D32F_S8 && k->gs.ztst == RD_ZTST_ALWAYS &&
           k->gs.zwrite == RD_ZWRITE_OFF;
}

/* A module made again from its OpenGL ES text with its constant-offset
 * fetches written as texelFetch(P + offset) (RHI_TEXT_FIX_FETCH,
 * port/rhi/gl/gl_es_fix.c: the same value by the GLSL ES specification),
 * put in *slot, the pipelines of fs made again with it and the old module
 * destroyed; false where the backend is not OpenGL ES or it could not be
 * made (the old one kept).  The self-tests' retry where they failed with
 * the texts as written (csRefetch here, rd_a1x_form.c, rd_aa0_rows.c,
 * rd_aura_rows.c, rd_aura_alpha.c). */
bool rd__refetch_module(const char *name, RhiShader *slot, uint8_t fs)
{
    if (rhi_backend() != RHI_BACKEND_OPENGL_ES || !slot) {
        return false;
    }
    const IcoShaderBlob *b = ico_find_shader(name);
    if (!b || !b->glsl_es) {
        return false;
    }
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = (RhiShaderStage)b->stage;
    d.bytecode = b->glsl_es;
    d.bytecodeSize = b->glsl_es_len;
    d.textSize = b->glsl_es_text_len;
    d.entryPoint = b->entry;
    d.debugName = b->name;
    d.textFix = RHI_TEXT_FIX_FETCH;
    const RhiShader m = rhi_create_shader(&d);
    if (!m.id) {
        return false;
    }
    rhi_wait_idle(); /* the old module's draws done before it goes */
    const RhiShader old = *slot;
    *slot = m;
    (void)rd__pipeline_remake_fs(fs); /* the old ones destroyed */
    if (old.id) {
        rhi_destroy_shader(old);
    }
    return true;
}
