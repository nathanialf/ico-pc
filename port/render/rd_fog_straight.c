/* rd_fog_straight.c: the fog by a straight-line entry for its one case
 * (rd_fog_straight.h says what, why and how exact;
 * port/shaders/fog_straight.hlsl).
 *
 *   rd__fog_straight_why   the gate, pure
 *   rd__fog_straight_pipe  rd_replay.c doFog: the twin's pipeline in place
 *                          of fog_lut_ps's
 *   rd__fog_straight_selftest  fog_lut_ps against fog_straight_ps on a
 *                          frame of its own, byte for byte (the file's end)
 *
 * The module is made by the self-test (nothing of it exists on the device
 * before it) into g_rd.fs[RD_FS_FOG_STRAIGHT], an entry past the name
 * table's count (rd_internal.h RD_FS_SLOTS); on a device without
 * dual-source blending its two-pass build fog_straight_ps_nodual into
 * g_rd.fsNoDual[RD_FS_FOG_STRAIGHT] instead (pipelineDesc takes it for a
 * key with gs.nodual): the fog's colour pass, its alpha pass, or the
 * one-pass blend's carry (one pass), as fog_lut_ps_nodual draws them. */
#include "rd_fog_straight.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_float_shadow.h" /* fog_float_ps: the third arm, the turn after this one */
#include "rd_fog_one.h"      /* rd__crack_fill_test_mode: the fill not armed in the self-test */
#include "rd_nodiscard.h"    /* RD_NODUAL_ON */
#include "rd_onepass.h"      /* RD_NODUAL_ONEPASS */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FST_WHY_COUNT] = {
    [RD_FST_WHY_NONE] = "drawn by fog_straight_ps",
    [RD_FST_WHY_OFF] = ("off (ICO_RD_FOG_STRAIGHT=0, the build's RD_FOG_STRAIGHT_DEFAULT 0, the "
                        "bench's variant or the loss ladder)"),
    [RD_FST_WHY_TEST] = "its self-test has not passed",
    [RD_FST_WHY_KEY] = ("not fog_lut_ps's key or its two-pass build's (a destination read, "
                        "another build or MSAA, or two passes where the two-pass build is not "
                        "made)"),
    [RD_FST_WHY_ZTEST] = "not the Z test GEQUAL",
    [RD_FST_WHY_DEPTH] = "not a float depth's Z scale, or 24-bit steps, or the reads sabotaged",
    [RD_FST_WHY_SCALE] = "at 1x (the table read at its entries)",
    [RD_FST_WHY_TFX] = "not MODULATE with TCC",
    [RD_FST_WHY_BLEND] = "PABE, the FIX factor or the premultiplied form",
    [RD_FST_WHY_ATEST] = "the alpha test on",
    [RD_FST_WHY_PIPE] = "its pipeline not made",
};

const char *rd__fog_straight_why_text(int why)
{
    return why >= 0 && why < RD_FST_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;      /* rd__fog_straight_env, read at init */
    long lost;    /* ICO_LOSS_ROW */
    int test;     /* 0 not run, 1 passed, 2 failed or not run with a reason */
    bool offPath; /* not run: the fog's depth path draws no fog_lut_ps key */
    int testing;  /* the self-test's replays: 1 its reference (off), 2 its entry (on), 3 the
                     float twin (rd_float_shadow.h) after its entry */
    uint64_t testDrawn;
    char words[200];
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_FST_WHY_COUNT], firstSaid;
    char stateSaid[480];
} s_fst = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_FST_WHY_COUNT];
} s_blk;

static int s_force = -1; /* the bench's, kept apart (init clears s_fst) */

int rd__fog_straight_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FOG_STRAIGHT"); /* the tests only: no config key */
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
    if (s_fst.lost > 0) {
        return false;
    }
    if (s_fst.testing) {
        return s_fst.testing >= 2;
    }
    if (s_force >= 0) {
        return s_force == 1;
    }
    return s_fst.env >= 1 || (s_fst.env < 0 && RD_FOG_STRAIGHT_DEFAULT);
}

static void stateNote(void);

void rd__fog_straight_force(int v)
{
    s_force = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

/* its module made: the dual-source build, or the two-pass build on a device
   without dual-source blending */
static bool moduleMade(void)
{
    return g_rd.fs[RD_FS_FOG_STRAIGHT].id || g_rd.fsNoDual[RD_FS_FOG_STRAIGHT].id;
}

/* the module key k's pipeline takes is made (a key with gs.nodual: the
   two-pass build) */
static bool moduleFor(const RdPipeKeyInt *k)
{
    return k->gs.nodual ? g_rd.fsNoDual[RD_FS_FOG_STRAIGHT].id != 0
                        : g_rd.fs[RD_FS_FOG_STRAIGHT].id != 0;
}

bool rd__fog_straight_on(void)
{
    return moduleMade() && wanted() && s_fst.test == 1;
}

int rd__fog_straight_test_state(const char **words)
{
    if (words) {
        *words = s_fst.words[0] ? s_fst.words : "not run";
    }
    return s_fst.test;
}

/* ------------------------------------------------------------- pure parts */

int rd__fog_straight_why(const RdPipeKeyInt *k, const IcoDrawCB *cb)
{
    /* fog_lut_ps's key, or its two-pass build's (gs.nodual RD_NODUAL_ON,
       with the one-pass blend's bit where its carry draws the pair in one
       pass): no other build (the discard-free, the fast) */
    const uint32_t nd = k->gs.nodual;
    const bool ndOk = nd == 0u || nd == (uint32_t)RD_NODUAL_ON ||
                      nd == ((uint32_t)RD_NODUAL_ON | (uint32_t)RD_NODUAL_ONEPASS);
    if (k->fs != RD_FS_FOG || k->dst != RHI_DST_READ_NONE || !ndOk || k->gs.msaa > 1u) {
        return RD_FST_WHY_KEY;
    }
    if (cb->col[1] != RD_ZTST_GEQUAL) {
        return RD_FST_WHY_ZTEST;
    }
    /* fog_gs_z's float form: PSMZ32 on a float depth (GS_ZSCALE_32F) */
    if (!(cb->param[0] > 0.0f) || !(cb->param[0] < 1.5e-10f) || cb->param[1] != 0.0f ||
        cb->param[2] != 0.0f) {
        return RD_FST_WHY_DEPTH;
    }
    if (cb->param[3] != 1.0f) {
        return RD_FST_WHY_SCALE;
    }
    const uint32_t m = cb->mode[0];
    if ((m & (uint32_t)ICO_DF_DECAL) != 0u || (m & (uint32_t)ICO_DF_TCC_RGBA) == 0u) {
        return RD_FST_WHY_TFX;
    }
    if ((m & ((uint32_t)ICO_DF_PABE | (uint32_t)ICO_DF_FIX_FACTOR | (uint32_t)ICO_DF_PREMUL)) !=
        0u) {
        return RD_FST_WHY_BLEND;
    }
    if (((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_FST_WHY_ATEST;
    }
    return RD_FST_WHY_NONE;
}

/* ------------------------------------------------------------- the draw */

static RdPipeKeyInt twin(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)RD_FS_FOG_STRAIGHT;
    return t;
}

uint32_t rd__fog_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!rd__fog_straight_on()) {
        return n; /* made only once its self-test passed */
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (out[i].fs == RD_FS_FOG && out[i].dst == RHI_DST_READ_NONE && moduleFor(&out[i]) &&
            (out[i].gs.nodual == 0u || out[i].gs.nodual == (uint8_t)RD_NODUAL_ON ||
             out[i].gs.nodual == (uint8_t)(RD_NODUAL_ON | RD_NODUAL_ONEPASS)) &&
            out[i].gs.msaa <= 1u) {
            const RdPipeKeyInt t = twin(&out[i]);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__fog_straight_pipe(RdPipeKeyInt *k, IcoDrawCB *cb, RhiPipeline pipe)
{
    if (!k || k->fs != RD_FS_FOG) {
        return pipe; /* only fog_lut_ps's draws are counted */
    }
    const bool counted = !s_fst.testing; /* the self-test's replays are not the run's */
    if (counted) {
        s_fst.seen++;
        blkAdd(&s_blk.seen, 1);
    }
    int why = RD_FST_WHY_NONE;
    if (!wanted()) {
        why = RD_FST_WHY_OFF;
    } else if (!moduleMade() || (s_fst.test != 1 && s_fst.testing < 2)) {
        why = RD_FST_WHY_TEST;
    } else if (g_rd.passSamples > 1 || !moduleFor(k)) {
        why = RD_FST_WHY_KEY; /* (a two-pass key where the two-pass build is not made) */
    } else {
        why = rd__fog_straight_why(k, cb);
    }
    RdPipeKeyInt kt;
    RhiPipeline pt = {0};
    if (why == RD_FST_WHY_NONE) {
        kt = twin(k);
        pt = rd__get_pipeline(&kt);
        why = pt.id ? RD_FST_WHY_NONE : RD_FST_WHY_PIPE;
    }
    if (why != RD_FST_WHY_NONE) {
        if (!counted) {
            return pipe;
        }
        s_fst.lastWhy = why;
        blkAdd(&s_blk.why[why], 1);
        if (why != RD_FST_WHY_OFF && why != RD_FST_WHY_TEST && !s_fst.said[why]) {
            s_fst.said[why] = true;
            rd__log("fog straight: a fog kept by fog_lut_ps: %s (frame %u, flags 0x%X, Z test %u, "
                    "Z scale %g, steps %g, above 1x %g, alpha test word 0x%X; reported once for "
                    "this reason)",
                    kWhy[why], g_rd.replayCounter, cb->mode[0], cb->col[1], (double)cb->param[0],
                    (double)cb->param[1], (double)cb->param[3], cb->mode[2]);
        }
        return pipe;
    }
    if (s_fst.testing == 2) {
        s_fst.testDrawn++;
        if (s_fst.env == 2) {
            cb->mode[0] ^=
                (uint32_t)ICO_DF_FBA; /* sabotage: the stored alpha's MSB the other way */
        }
    }
    /* the float twin (rd_float_shadow.c): in play where its self-test passed;
       in this self-test's third arm always (ICO_RD_FLOAT_FOG=sabotage: its
       Z scale a part in a thousand off, which the bytes must catch) */
    if (s_fst.testing == 3) {
        if (rd__float_shadow_turn(RD_FSH_FOG, &kt, 1u)) {
            s_fst.testDrawn++;
            if (rd__float_shadow_sabotage(RD_FSH_FOG)) {
                cb->param[0] *= 1.001f;
            }
        }
        pt = rd__get_pipeline(&kt);
    } else if (counted && rd__float_shadow_turn(RD_FSH_FOG, &kt, 1u)) {
        const RhiPipeline pf = rd__get_pipeline(&kt);
        pt = pf.id ? pf : pt;
        kt = pf.id ? kt : twin(k);
    }
    *k = kt;
    if (!counted) {
        return pt;
    }
    s_fst.taken++;
    blkAdd(&s_blk.taken, 1);
    if (!s_fst.firstSaid) {
        s_fst.firstSaid = true;
        rd__log("fog straight: the fog drawn by fog_straight_ps, frame %u (flags 0x%X, Z scale %g; "
                "reported once)",
                g_rd.replayCounter, cb->mode[0], (double)cb->param[0]);
    }
    return pt;
}

/* ------------------------------------------------------------ state, lines */

static void stateNote(void)
{
    char lostWords[160];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld",
             s_fst.lost, s_fst.lost == 1 ? "" : "s", s_fst.lost);
    const char *how = s_fst.lost > 0            ? lostWords
                      : s_force == 0            ? "the bench's variant: off"
                      : s_force == 1            ? "the bench's variant: on"
                      : s_fst.env == 0          ? "ICO_RD_FOG_STRAIGHT=0"
                      : s_fst.env == 1          ? "ICO_RD_FOG_STRAIGHT=1"
                      : s_fst.env == 2          ? "ICO_RD_FOG_STRAIGHT=sabotage"
                      : RD_FOG_STRAIGHT_DEFAULT ? "the build's default"
                                                : "RD_FOG_STRAIGHT_DEFAULT 0";
    const char *state = !wanted()         ? "off"
                        : s_fst.test == 1 ? "on"
                        : s_fst.test == 2 && s_fst.offPath
                            ? "off, nothing of it on the fog's depth path"
                        : s_fst.test == 2 ? "off, its self-test refused"
                        : !g_rd.hasDevice ? "off, no device"
                                          : "held until its self-test passes";
    char line[sizeof(s_fst.stateSaid)];
    snprintf(line, sizeof(line), "%s (%s; self-test %s)", state, how,
             s_fst.words[0] ? s_fst.words : "not run yet");
    if (strcmp(line, s_fst.stateSaid) != 0) {
        snprintf(s_fst.stateSaid, sizeof(s_fst.stateSaid), "%s", line);
        const bool nd = g_rd.hasDevice && !rhi_limits()->dualSourceBlend;
        rd__log("fog straight: the fog of a float depth above 1x by its own entry "
                "(fog_straight_ps: three blocks, one branch, the Z test's discard) in place of "
                "fog_lut_ps%s: %s",
                nd ? " (no dual-source blending: fog_straight_ps_nodual in place of "
                     "fog_lut_ps_nodual, the one-pass blend's carry in one pass where it takes "
                     "the fog's pair, else its colour and alpha passes; no destination read)"
                   : "",
                line);
    }
}

void rd__fog_straight_init(void)
{
    rd__fog_straight_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_fst, 0, sizeof(s_fst));
    memset(&s_blk, 0, sizeof(s_blk));
    s_fst.env = rd__fog_straight_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_fst.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_fst.lost = s_fst.lost > 0 ? s_fst.lost : 0;
    /* nothing made here: the module is made by the self-test */
    stateNote();
}

void rd__fog_straight_shutdown(void)
{
    if (g_rd.fs[RD_FS_FOG_STRAIGHT].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FOG_STRAIGHT]);
    }
    if (g_rd.fsNoDual[RD_FS_FOG_STRAIGHT].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_FOG_STRAIGHT]);
    }
    g_rd.fs[RD_FS_FOG_STRAIGHT] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_FOG_STRAIGHT] = (RhiShader){0};
}

void rd__fog_straight_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_fst.taken;
    *seen = s_fst.seen;
    *lastWhy = s_fst.lastWhy;
}

void rd__fog_straight_text(char *out, size_t size)
{
    snprintf(out, size, "fog straight %s (self-test %s): %llu of %llu fogs by fog_straight_ps%s%s",
             rd__fog_straight_on() ? "on" : "off", s_fst.words[0] ? s_fst.words : "not run",
             (unsigned long long)s_fst.taken, (unsigned long long)s_fst.seen,
             s_fst.taken < s_fst.seen ? "; last kept: " : "",
             s_fst.taken < s_fst.seen ? kWhy[s_fst.lastWhy] : "");
}

void rd__fog_straight_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FST_WHY_COUNT];
    for (int i = 0; i < RD_FST_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[640] = "";
    size_t wa = 0;
    for (int i = 1; i < RD_FST_WHY_COUNT; i++) {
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
    fprintf(stderr, "window: fog straight: %llu of %llu fogs by fog_straight_ps, %llu kept%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, wa ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own (never recorded) on SCENE at its real size and scale,
 * replayed twice with the fog as in a game frame (rd__fog_timing: no probe,
 * the table read between its entries above 1x), the crack fill not armed:
 *   list 0  SCENE cleared (GS Z 0), FS_COLS x FS_ROWS cells of triangles,
 *           each its own colour and GS Z (fog indices 9 .. 241 with a
 *           fraction in bits 8 .. 15: the table read between two entries,
 *           dithered), one cell at a Z past the fog sprite's (0xFFFF8000,
 *           in the float depth's top band: the GEQUAL test's discard), and
 *           gaps of the clear's depth 0 between the columns (entry 0)
 *   list 4  the fog (ZFog.c fogHostDraw, as rd_fog_one.c's self-test
 *           records it) with a table whose every entry differs, As within
 *           1.0
 * The first replay draws fog_lut_ps, the second fog_straight_ps; a band of
 * SCENE's rows across the cells read back after each and compared byte for
 * byte; the second must have drawn the entry (the path ran).
 * ICO_RD_FOG_STRAIGHT=sabotage: the second replay's DrawCB with FBA the
 * other way, so the alpha differs and the test must refuse. */
#define FS_COLS 8u
#define FS_ROWS 2u
#define FS_BAND 32u

static void fsLut(uint32_t i, uint8_t out[4])
{
    out[0] = (uint8_t)(i * 7u + 3u);
    out[1] = (uint8_t)(255u - i);
    out[2] = (uint8_t)(i * 151u + 40u);
    out[3] = (uint8_t)(0x18u + i * 0x60u / 255u); /* As within 1.0 */
}

static void fsCell(uint32_t c, uint8_t rgba[4], uint32_t *z)
{
    rgba[0] = (uint8_t)(c * 61u + 23u);
    rgba[1] = (uint8_t)(c * 109u + 90u);
    rgba[2] = (uint8_t)(c * 37u + 180u);
    rgba[3] = 0x40;
    /* fog indices 9 .. 241 with a fraction; cell 5 past the sprite's Z */
    *z = c == 5u ? 0xFFFF8000u : ((9u + c * 29u) << 16) | ((c * 0x2F3u + 0x41u) & 0xFFFFu);
}

static bool fsBuildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    static const uint8_t kClear[4] = {30, 60, 90, 0x80};
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push(f, 0, RDC_TEXTURE_OFF) && rd__st_push1(f, 0, RDC_ABE, 0) &&
         rd__st_test(f, 0, RD_TEST_Z_ALWAYS) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
         rd__st_push1(f, 0, RDC_FBA, 0) && rd__st_push1(f, 0, RDC_SHADE, 0);
    RdScreenVtx v[FS_COLS * FS_ROWS * 6];
    memset(v, 0, sizeof(v));
    const int32_t ox = (2048 - (int32_t)(w / 2)) * 16, oy = (2048 - (int32_t)(h / 2)) * 16;
    for (uint32_t cell = 0; cell < FS_COLS * FS_ROWS; cell++) {
        const uint32_t cx = cell % FS_COLS, cy = cell / FS_COLS;
        /* a gap of two GS pixels after each column: the clear's depth 0 */
        const int32_t x0 = (int32_t)(cx * w / FS_COLS) * 16;
        const int32_t x1 = (int32_t)((cx + 1) * w / FS_COLS) * 16 - 32;
        const int32_t y0 = (int32_t)(cy * h / FS_ROWS) * 16;
        const int32_t y1 = (int32_t)((cy + 1) * h / FS_ROWS) * 16;
        uint8_t rgba[4];
        uint32_t z;
        fsCell(cell, rgba, &z);
        static const uint8_t kRight[6] = {0, 1, 0, 0, 1, 1}, kDown[6] = {0, 0, 1, 1, 0, 1};
        for (int k = 0; k < 6; k++) {
            RdScreenVtx *p = &v[cell * 6 + (uint32_t)k];
            p->x = ox + (kRight[k] ? x1 : x0);
            p->y = oy + (kDown[k] ? y1 : y0);
            /* across the cell a ramp of 29 table entries (every index of
               the cells' range and every fraction bit on the band's rows);
               the top band's cell flat */
            p->z = kRight[k] && cell != 5u ? z + (28u << 16) + 0xFFFFu - (z & 0xFFFFu) : z;
            p->q = 1.0f;
            memcpy(p->rgba, rgba, 4);
        }
    }
    c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_TRIANGLES;
        c->b[1] = RD_SPACE_WORLD;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = FS_COLS * FS_ROWS * 6;
    }
    ok = ok && c;
    /* ZFog.c fogHostDraw (rd_fog_path.c stBuildFrame's list 4) */
    const RdTex depthView = rd_target_texture((RdTarget){scene}, RD_VIEW_DEPTH);
    ok = ok && depthView.id && rd__st_target(f, 4, scene, w, h) && rd__st_push1(f, 4, RDC_PABE, 0);
    c = rd__st_push(f, 4, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_AS;
        c->b[1] = 128;
    }
    ok = ok && c;
    c = rd__st_push(f, 4, RDC_TEXTURE);
    if (c) {
        c->u[0] = depthView.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         rd__st_test(f, 4, RD_TEST_Z_GEQUAL);
    c = rd__st_push(f, 4, RDC_FILTER);
    if (c) {
        c->b[0] = RD_FILTER_NEAREST;
        c->b[1] = RD_FILTER_NEAREST;
    }
    ok = ok && c && rd__st_push1(f, 4, RDC_ABE, 1) && rd__st_push1(f, 4, RDC_SHADE, 0);
    uint8_t lut[256 * 4];
    for (uint32_t i = 0; i < 256; i++) {
        fsLut(i, &lut[i * 4]);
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
    p.lutOffset = rd__frame_payload(f, lut, sizeof(lut));
    c = rd__st_push(f, 4, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_FOG;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return ok && c;
}

/* one replay of f, then SCENE's rows y0 .. y0 + FS_BAND into out */
static bool fsRun(const RdFrame *f, uint32_t y0, uint8_t *out, size_t size, RhiTexture *band,
                  RhiState *bandState)
{
    if (!rd__replay_frame(f, 0, false)) {
        return false;
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!t || !t->color.id) {
        return false;
    }
    if (!band->id) {
        *band = rhi_create_texture(&(RhiTextureDesc){t->tw, FS_BAND, 1, t->format,
                                                     RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                     "rd fog straight self-test", 0});
        *bandState = RHI_STATE_UNDEFINED;
        if (!band->id) {
            return false;
        }
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, *band, bandState, RHI_STATE_COPY_DST);
    rhi_cmd_copy_texture(cl, t->color, (RhiRect){0, (int32_t)y0, t->tw, FS_BAND}, *band, 0, 0);
    rhi_end_commands(cl);
    rhi_submit(cl);
    return rd__read_rhi_texture(*band, bandState, t->tw, FS_BAND, out, size);
}

bool rd__fog_straight_selftest(void)
{
    s_fst.test = 0;
    s_fst.offPath = false;
    s_fst.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || s_fst.lost > 0 || !wanted()) {
        stateNote(); /* not asked here: nothing made, nothing to check */
        return true;
    }
    s_fst.test = 2;
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const char *why = NULL;
    /* without dual-source blending fog_lut_ps is made in its two-pass build
       alone (rd_replay.c rd__gpu_init): the reference arm draws that */
    const bool dual = rhi_limits()->dualSourceBlend;
    if (!(dual ? g_rd.fs[RD_FS_FOG].id : g_rd.fsNoDual[RD_FS_FOG].id)) {
        why = dual ? "no fog_lut_ps module" : "no fog_lut_ps_nodual module";
    } else if (!t || !t->withDepth || !t->color.id || !t->depth.id ||
               t->format != RHI_FMT_RGBA8_UNORM || t->th < FS_BAND * 2u || t->w < 4u * FS_COLS) {
        why = "no SCENE target to run it on";
    } else if (!(t->sx > 1.0f || t->sy > 1.0f)) {
        why =
            "SCENE at 1x, where the fog reads its table at its entries: run again at the next size";
        s_fst.test = 0;
    } else if (g_rd.fogPath == RD_FOG_LOCAL || g_rd.fogPath == RD_FOG_BUFFER) {
        /* the depth path chosen before this check (rd_fog_path.c: the fog's
           own check, then the local probe): its fogs draw fog_lut_local_ps
           or fog_lut_buffer_ps (rd_pipeline.c rd__fog_plan), which have no
           form of this entry, with dual-source blending or without.  On
           the local path a fog the local read does not take (an MSAA
           epoch, the exact blend, a depth not the colour target's own:
           rd_replay.c fogLocalFor) draws fog_lut_ps in place, but this
           check's frame, as a fogged game frame, takes the local read, so
           its replays drew nothing of the entry and the unit stayed off
           ("the path did not run"): the same verdict, now with its reason
           and without the module or the replays.  At a new SCENE size the
           depth path's check and this one run again (rd_fog_path.c
           kSceneRerun) */
        why = g_rd.fogPath == RD_FOG_LOCAL
                  ? "the fog's depth path is local: its fog drawn by fog_lut_local_ps, of which "
                    "fog_straight_ps has no form"
                  : "the fog's depth path is buffer: its fog drawn by fog_lut_buffer_ps, of which "
                    "fog_straight_ps has no form";
        s_fst.offPath = true;
    }
    /* its module made here, in its own check: nothing of it existed on the
       device before (the two-pass build alone on a device without
       dual-source blending, whose fog draws that build's passes) */
    const char *modName = dual ? RD_FOG_STRAIGHT_NAME : RD_FOG_STRAIGHT_NAME "_nodual";
    RhiShader *mod = dual ? &g_rd.fs[RD_FS_FOG_STRAIGHT] : &g_rd.fsNoDual[RD_FS_FOG_STRAIGHT];
    if (!why && !mod->id && ico_find_shader(modName)) {
        *mod = rd__make_shader(modName);
    }
    if (!why && !mod->id) {
        why = dual ? "no fog_straight_ps module in the shader table"
                   : "no fog_straight_ps_nodual module in the shader table";
    }
    static RdFrame f;
    const size_t size = t ? (size_t)t->tw * FS_BAND * 4u : 0u;
    uint8_t *px[3] = {NULL, NULL, NULL};
    uint64_t drawn[3] = {0, 0, 0};
    /* the float twin's arm (rd_float_shadow.h): asked, dual-source, its module made */
    char fpMissing[96] = "";
    const bool fp = dual && rd__float_shadow_make(RD_FSH_FOG, fpMissing, sizeof(fpMissing));
    if (!why) {
        px[0] = (uint8_t *)malloc(size);
        px[1] = (uint8_t *)malloc(size);
        px[2] = fp ? (uint8_t *)malloc(size) : NULL;
        if (!px[0] || !px[1] || (fp && !px[2])) {
            why = "no memory for its readback";
        } else if (!fsBuildFrame(&f, rd_target(RD_TARGET_SCENE).id, t->w, t->h)) {
            why = "could not build its frame";
        }
    }
    if (!why) {
        const bool wasBlocked = g_rd.msaaBlocked;
        g_rd.msaaBlocked = true;     /* the frame single-sampled */
        rd__fog_timing(true);        /* no probe; the fog as in a game frame */
        rd__crack_fill_test_mode(2); /* the crack fill not armed: the fog alone */
        RhiTexture band = {0};
        RhiState bandState = RHI_STATE_UNDEFINED;
        const uint32_t y0 = t->th / 4u - FS_BAND / 2u; /* across the first row of cells */
        rd__float_shadow_testing(true);
        for (int arm = 0; arm < (fp ? 3 : 2) && !why; arm++) {
            s_fst.testing = arm + 1;
            s_fst.testDrawn = 0;
            if (!fsRun(&f, y0, px[arm], size, &band, &bandState)) {
                why = "a replay or its readback failed";
            }
            drawn[arm] = s_fst.testDrawn;
        }
        s_fst.testing = 0;
        rd__float_shadow_testing(false);
        rd__crack_fill_test_mode(0);
        rd__fog_timing(false);
        g_rd.msaaBlocked = wasBlocked;
        if (band.id) {
            rhi_destroy_texture(band);
        }
        /* the next replay starts SCENE from its clear, not from the cells */
        t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
        if (t) {
            t->clearPending = 1;
        }
    }
    rd__frame_free(&f); /* its lists and payload (a frame never built has none) */
    long bad = -1;
    uint8_t want[4] = {0}, got[4] = {0};
    if (!why && (drawn[0] != 0 || drawn[1] == 0)) {
        why = drawn[1] == 0 ? "its fog not drawn by fog_straight_ps: the path did not run"
                            : "the reference drew fog_straight_ps";
    }
    if (!why) {
        for (size_t i = 0; i < size / 4u && bad < 0; i++) {
            if (memcmp(px[0] + i * 4u, px[1] + i * 4u, 4) != 0) {
                bad = (long)i;
                memcpy(want, px[0] + i * 4u, 4);
                memcpy(got, px[1] + i * 4u, 4);
            }
        }
    }
    /* the float twin against the reference, byte for byte */
    long fbad = -1;
    uint8_t fwant[4] = {0}, fgot[4] = {0};
    if (!why && fp && drawn[2] != 0) {
        for (size_t i = 0; i < size / 4u && fbad < 0; i++) {
            if (memcmp(px[0] + i * 4u, px[2] + i * 4u, 4) != 0) {
                fbad = (long)i;
                memcpy(fwant, px[0] + i * 4u, 4);
                memcpy(fgot, px[2] + i * 4u, 4);
            }
        }
    }
    if (fp || fpMissing[0]) {
        char fw[200];
        int fs = 2;
        if (!fp) {
            snprintf(fw, sizeof(fw), "not run: %s", fpMissing);
            fs = strcmp(fpMissing, "off") == 0 ? 0 : 2;
        } else if (why) {
            snprintf(fw, sizeof(fw), "not run: %s", why);
        } else if (drawn[2] == 0) {
            snprintf(fw, sizeof(fw),
                     "not run: its fog not drawn by fog_float_ps: the path did not "
                     "run");
        } else if (fbad >= 0) {
            snprintf(fw, sizeof(fw),
                     "failed at texel %ld of the band: %02X%02X%02X%02X for %02X%02X%02X%02X: "
                     "today's entry draws the fog%s",
                     fbad, fgot[0], fgot[1], fgot[2], fgot[3], fwant[0], fwant[1], fwant[2],
                     fwant[3],
                     rd__float_shadow_sabotage(RD_FSH_FOG) ? ", ICO_RD_FLOAT_FOG=sabotage" : "");
        } else {
            fs = 1;
            snprintf(fw, sizeof(fw),
                     "passed: %zu texels of SCENE the same as fog_lut_ps, a ramp of 29 table "
                     "entries across each of %u cells, %llu fog draws by fog_float_ps",
                     size / 4u, FS_COLS * FS_ROWS, (unsigned long long)drawn[2]);
        }
        rd__float_shadow_test_set(RD_FSH_FOG, fs, fw);
    }
    free(px[0]);
    free(px[1]);
    free(px[2]);
    /* no brackets in the words: the tests read them up to the next ')' */
    if (why) {
        snprintf(s_fst.words, sizeof(s_fst.words), "not run: %s", why);
    } else if (bad >= 0) {
        snprintf(s_fst.words, sizeof(s_fst.words),
                 "failed at texel %ld of the band: %02X%02X%02X%02X for %02X%02X%02X%02X, %llu "
                 "fog draws by fog_straight_ps%s%s",
                 bad, got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                 (unsigned long long)drawn[1], dual ? "" : "_nodual",
                 s_fst.env == 2 ? ", ICO_RD_FOG_STRAIGHT=sabotage" : "");
    } else {
        s_fst.test = 1;
        snprintf(s_fst.words, sizeof(s_fst.words),
                 "passed: %zu texels of SCENE the same, %llu fog draws by fog_straight_ps%s",
                 size / 4u, (unsigned long long)drawn[1], dual ? "" : "_nodual");
    }
    rd__log("fog straight: self-test of fog_straight_ps%s against fog_lut_ps%s: %s",
            dual ? "" : "_nodual", dual ? "" : "_nodual", s_fst.words);
    stateNote();
    return s_fst.test != 2;
}
