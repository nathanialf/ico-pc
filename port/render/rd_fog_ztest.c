/* rd_fog_ztest.c: the fog's Z test by the depth test (rd_fog_ztest.h says
 * what, why, where and how exact; port/shaders/fog_straight.hlsl FOG_ZTEST).
 *
 *   rd__fog_zt_why    the gate, pure
 *   rd__fog_zt_turn   rd_fog_straight.c rd__fog_straight_pipe: the twin's
 *                     pipeline in place of fog_straight_ps's
 *   rd__fog_zt_selftest  fog_straight_ps against the depth test on a frame
 *                     of its own, byte for byte (the file's end)
 *
 * The module is made by the self-test (nothing of it exists on the device
 * before it) into g_rd.fs[RD_FS_FOG_ZTEST], an entry past the name table's
 * count (rd_internal.h RD_FS_SLOTS); on a device without dual-source
 * blending its two-pass build fog_straight_zt_ps_nodual into
 * g_rd.fsNoDual[RD_FS_FOG_ZTEST] instead (pipelineDesc takes it for a key
 * with gs.nodual), as fog_straight_ps's. */
#include "rd_fog_ztest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_kept.h"
#include "rd_fog_early.h"    /* rd__fog_early_now, rd__fog_early_on */
#include "rd_fog_one.h"      /* rd__crack_fill_test_mode: the fill not armed in the self-test */
#include "rd_fog_straight.h" /* rd__fog_straight_on: the entry this form is of */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_FZT_WHY_COUNT] = {
    [RD_FZT_WHY_NONE] = "drawn by the depth test",
    [RD_FZT_WHY_OFF] = ("off (ICO_RD_FOG_ZTEST=0, the build's RD_FOG_ZTEST_DEFAULT 0, the bench's "
                        "row or the loss ladder)"),
    [RD_FZT_WHY_TEST] = "its self-test has not passed",
    [RD_FZT_WHY_BOUND] = ("not drawn with SCENE's depth bound in its pass (the fog inside SCENE's "
                          "pass not taken for it)"),
    [RD_FZT_WHY_KEY] = ("its key not the early form's (the depth bound read-only, the test ALWAYS, "
                        "no write, no stencil, one sample) or its Z test not GEQUAL"),
    [RD_FZT_WHY_PIPE] = "its pipeline not made",
};

const char *rd__fog_zt_why_text(int why)
{
    return why >= 0 && why < RD_FZT_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;      /* rd__fog_zt_env, read at init */
    long lost;    /* ICO_LOSS_ROW */
    int test;     /* 0 not run, 1 passed, 2 failed or not run with a reason */
    bool offPath; /* not run: nothing of the fog is drawn with the depth bound here */
    int testing;  /* the self-test's replays: 1 its reference (off), 2 the depth test (on) */
    uint64_t testDrawn;
    char words[220];
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_FZT_WHY_COUNT], firstSaid;
    char stateSaid[520];
} s_fz = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_FZT_WHY_COUNT];
} s_zblk;

static int s_zforce = -1; /* the bench's, kept apart (init clears s_fz) */

int rd__fog_zt_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_FOG_ZTEST"); /* the tests only: no config key */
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
    if (s_fz.lost > 0) {
        return false;
    }
    if (s_fz.testing) {
        return s_fz.testing >= 2;
    }
    return rd__fog_zt_asked();
}

static void stateNote(void);

void rd__fog_zt_force(int v)
{
    s_zforce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

/* its module made: the dual-source build, or the two-pass build on a device
   without dual-source blending */
static bool moduleMade(void)
{
    return g_rd.fs[RD_FS_FOG_ZTEST].id || g_rd.fsNoDual[RD_FS_FOG_ZTEST].id;
}

/* the module key k's pipeline takes is made (a key with gs.nodual: the
   two-pass build) */
static bool moduleFor(const RdPipeKeyInt *k)
{
    return k->gs.nodual ? g_rd.fsNoDual[RD_FS_FOG_ZTEST].id != 0 : g_rd.fs[RD_FS_FOG_ZTEST].id != 0;
}

bool rd__fog_zt_testing(void)
{
    return s_fz.testing != 0;
}

bool rd__fog_zt_on(void)
{
    return moduleMade() && wanted() && s_fz.test == 1;
}

int rd__fog_zt_test_state(const char **words)
{
    if (words) {
        *words = s_fz.words[0] ? s_fz.words : "not run";
    }
    return s_fz.test;
}

const char *rd__fog_zt_fs_name(uint8_t fs)
{
    return fs == RD_FS_FOG_ZTEST ? RD_FOG_ZTEST_NAME : NULL;
}

/* ------------------------------------------------------------- pure parts */

int rd__fog_zt_why(const RdPipeKeyInt *k, const IcoDrawCB *cb, int how)
{
    if (how != RD_FE_HELD && how != RD_FE_HERE) {
        return RD_FZT_WHY_BOUND;
    }
    /* the early form's key (rd__fog_early_keys_of) on fog_straight_ps's slot */
    if (k->fs != RD_FS_FOG_STRAIGHT || k->depthFmt != RHI_FMT_D32F_S8 ||
        k->gs.ztst != RD_ZTST_ALWAYS || k->gs.zwrite != RD_ZWRITE_OFF ||
        k->gs.stencil != RD_STENCIL_OFF || k->gs.msaa > 1u || k->dst != RHI_DST_READ_NONE ||
        cb->col[1] != RD_ZTST_GEQUAL) {
        return RD_FZT_WHY_KEY;
    }
    return RD_FZT_WHY_NONE;
}

RdPipeKeyInt rd__fog_zt_twin(const RdPipeKeyInt *k, bool sabotage)
{
    RdPipeKeyInt t = *k;
    t.fs = (uint8_t)RD_FS_FOG_ZTEST;
    t.gs.ztst = sabotage ? RD_ZTST_GREATER : RD_ZTST_GEQUAL;
    return t;
}

uint32_t rd__fog_zt_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!rd__fog_zt_on()) {
        return n; /* made only once its self-test passed */
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        const RdPipeKeyInt *k = &out[i];
        if (k->fs == RD_FS_FOG_STRAIGHT && k->depthFmt == RHI_FMT_D32F_S8 &&
            k->gs.ztst == RD_ZTST_ALWAYS && k->gs.zwrite == RD_ZWRITE_OFF &&
            k->gs.stencil == RD_STENCIL_OFF && k->gs.msaa <= 1u && moduleFor(k)) {
            const RdPipeKeyInt t = rd__fog_zt_twin(k, false);
            n = rd__add_pipe_key(out, max, n, &t);
        }
    }
    return n;
}

/* ------------------------------------------------------------- the draw */

static void zblkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

RhiPipeline rd__fog_zt_turn(RdPipeKeyInt *k, const IcoDrawCB *cb, RhiPipeline pipe)
{
    if (!k || !cb || k->fs != RD_FS_FOG_STRAIGHT) {
        return pipe;
    }
    /* not asked and never checked (the default): the draw as it came,
       uncounted, no line (fog_straight_ps's path as before the unit) */
    if (!s_fz.testing && s_fz.test != 1 && !rd__fog_zt_asked()) {
        return pipe;
    }
    const bool counted = !s_fz.testing; /* the self-test's replays are not the run's */
    if (counted) {
        s_fz.seen++;
        zblkAdd(&s_zblk.seen, 1);
    }
    const int how = rd__fog_early_now();
    int why = RD_FZT_WHY_NONE;
    if (!wanted()) {
        why = RD_FZT_WHY_OFF;
    } else if (!moduleMade() || (s_fz.test != 1 && s_fz.testing < 2)) {
        why = RD_FZT_WHY_TEST;
    } else if (g_rd.passSamples > 1 || !moduleFor(k)) {
        why = RD_FZT_WHY_KEY;
    } else {
        why = rd__fog_zt_why(k, cb, how);
    }
    /* the bench's off row counts the fogs it kept that the form would take */
    if (why == RD_FZT_WHY_OFF && s_zforce == 0 && counted && s_fz.test == 1 && moduleFor(k) &&
        rd__fog_zt_why(k, cb, how) == RD_FZT_WHY_NONE) {
        g_rdPerf.rowReplaced++;
    }
    RdPipeKeyInt kt;
    RhiPipeline pt = {0};
    if (why == RD_FZT_WHY_NONE) {
        kt = rd__fog_zt_twin(k, s_fz.testing == 2 && s_fz.env == 2);
        pt = rd__get_pipeline(&kt);
        why = pt.id ? RD_FZT_WHY_NONE : RD_FZT_WHY_PIPE;
    }
    if (why != RD_FZT_WHY_NONE) {
        if (!counted) {
            return pipe;
        }
        s_fz.lastWhy = why;
        zblkAdd(&s_zblk.why[why], 1);
        if (why != RD_FZT_WHY_OFF && why != RD_FZT_WHY_TEST && !s_fz.said[why]) {
            s_fz.said[why] = true;
            rd__log("fog ztest: a fog kept by fog_straight_ps's discard: %s (frame %u, the fog's "
                    "form %d, depth format %u, test %u, write %u, stencil %u; reported once for "
                    "this reason)",
                    kWhy[why], g_rd.replayCounter, how, (unsigned)k->depthFmt, (unsigned)k->gs.ztst,
                    (unsigned)k->gs.zwrite, (unsigned)k->gs.stencil);
        }
        return pipe;
    }
    if (s_fz.testing == 2) {
        s_fz.testDrawn++;
    }
    *k = kt;
    if (!counted) {
        return pt;
    }
    s_fz.taken++;
    zblkAdd(&s_zblk.taken, 1);
    if (s_zforce == 1) {
        g_rdPerf.rowReplaced++; /* the bench's on row: the fogs it drew so */
    }
    if (!s_fz.firstSaid) {
        s_fz.firstSaid = true;
        rd__log("fog ztest: the fog drawn by the depth test GEQUAL on SCENE's depth bound in its "
                "pass (%s), frame %u (the fog %s; reported once)",
                k->gs.nodual ? RD_FOG_ZTEST_NAME "_nodual" : RD_FOG_ZTEST_NAME, g_rd.replayCounter,
                how == RD_FE_HELD ? "held in SCENE's open pass" : "in a pass with the depth bound");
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
             s_fz.lost, s_fz.lost == 1 ? "" : "s", s_fz.lost);
    /* the loss ladder named only where the unit was asked for */
    const char *how = s_fz.lost > 0 && rd__fog_zt_asked() ? lostWords
                      : s_zforce == 0                     ? "the bench's row: off"
                      : s_zforce == 1                     ? "the bench's row: on"
                      : s_fz.env == 0                     ? "ICO_RD_FOG_ZTEST=0"
                      : s_fz.env == 1                     ? "ICO_RD_FOG_ZTEST=1"
                      : s_fz.env == 2                     ? "ICO_RD_FOG_ZTEST=sabotage"
                      : RD_FOG_ZTEST_DEFAULT ? "RD_FOG_ZTEST_DEFAULT 1"
                                             : "the build's default, off in every build: a test "
                                               "switch, ICO_RD_FOG_ZTEST=1 asks for it";
    const char *state = !wanted()        ? "off"
                        : s_fz.test == 1 ? "on"
                        : s_fz.test == 2 && s_fz.offPath
                            ? "off, the fog not drawn with SCENE's depth bound here"
                        : s_fz.test == 2  ? "off, its self-test refused"
                        : !g_rd.hasDevice ? "off, no device"
                                          : "held until its self-test passes";
    char line[sizeof(s_fz.stateSaid)];
    snprintf(line, sizeof(line), "%s (%s; self-test %s)", state, how,
             s_fz.words[0] ? s_fz.words : "not run yet");
    if (strcmp(line, s_fz.stateSaid) != 0) {
        snprintf(s_fz.stateSaid, sizeof(s_fz.stateSaid), "%s", line);
        const bool nd = g_rd.hasDevice && !rhi_limits()->dualSourceBlend;
        rd__log("fog ztest: the fog's Z test by the depth test GEQUAL on SCENE's depth bound in "
                "its pass (%s: fog_straight_ps without its discard, the pixels behind the scene "
                "not shaded) in place of fog_straight_ps%s's discard: %s",
                nd ? RD_FOG_ZTEST_NAME "_nodual" : RD_FOG_ZTEST_NAME, nd ? "_nodual" : "", line);
    }
}

void rd__fog_zt_init(void)
{
    rd__fog_zt_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_fz, 0, sizeof(s_fz));
    memset(&s_zblk, 0, sizeof(s_zblk));
    s_fz.env = rd__fog_zt_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_fz.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_fz.lost = s_fz.lost > 0 ? s_fz.lost : 0;
    /* nothing made here: the module is made by the self-test */
    stateNote();
}

void rd__fog_zt_shutdown(void)
{
    if (g_rd.fs[RD_FS_FOG_ZTEST].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FOG_ZTEST]);
    }
    if (g_rd.fsNoDual[RD_FS_FOG_ZTEST].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_FOG_ZTEST]);
    }
    g_rd.fs[RD_FS_FOG_ZTEST] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_FOG_ZTEST] = (RhiShader){0};
}

void rd__fog_zt_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_fz.taken;
    *seen = s_fz.seen;
    *lastWhy = s_fz.lastWhy;
}

void rd__fog_zt_text(char *out, size_t size)
{
    snprintf(out, size, "fog ztest %s (self-test %s): %llu of %llu fogs by fog_straight_zt_ps%s%s",
             rd__fog_zt_on() ? "on" : "off", s_fz.words[0] ? s_fz.words : "not run",
             (unsigned long long)s_fz.taken, (unsigned long long)s_fz.seen,
             s_fz.taken < s_fz.seen ? "; last kept: " : "",
             s_fz.taken < s_fz.seen ? kWhy[s_fz.lastWhy] : "");
}

int rd__fog_zt_line_text(char *buf, size_t n, uint64_t taken, uint64_t seen,
                         const uint64_t why[RD_FZT_WHY_COUNT])
{
    int m = snprintf(buf, n, "fog ztest: %llu of %llu fogs by the depth test, %llu kept",
                     (unsigned long long)taken, (unsigned long long)seen,
                     (unsigned long long)(seen > taken ? seen - taken : 0u));
    bool open = false;
    for (int i = 1; i < RD_FZT_WHY_COUNT && m >= 0; i++) {
        if (!why[i]) {
            continue;
        }
        const size_t at = (size_t)m < n ? (size_t)m : n;
        const int w = snprintf(buf + at, n - at, "%s%llu %s", open ? ", " : " (",
                               (unsigned long long)why[i], kWhy[i]);
        m = w < 0 ? w : m + w;
        open = true;
    }
    if (open && m >= 0) {
        const size_t at = (size_t)m < n ? (size_t)m : n;
        const int w = snprintf(buf + at, n - at, ")");
        m = w < 0 ? w : m + w;
    }
    return m;
}

void rd__fog_zt_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_zblk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_zblk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_FZT_WHY_COUNT];
    for (int i = 0; i < RD_FZT_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_zblk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char text[900];
    (void)rd__fog_zt_line_text(text, sizeof(text), taken, seen, w);
    fprintf(stderr, "window: %s\n", text);
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own (never recorded) on SCENE at its real size and scale,
 * replayed twice with the fog as in a game frame (rd__fog_timing: no probe,
 * the table read between its entries above 1x), the crack fill not armed,
 * fog_straight_ps and the fog inside SCENE's pass as in play:
 *   list 0  SCENE cleared (GS Z 0), FZ_COLS x FZ_ROWS cells of triangles,
 *           each its own colour and GS Z, gaps of the clear's depth 0 (two GS
 *           pixels) after each column; the first row's cells (the band):
 *           ramps across the table (fog indices with a fraction, the table
 *           read between two entries, dithered) and flat cells at the fog
 *           sprite's Z 0xFFFFFF (equal: GEQUAL keeps it), one step behind it
 *           0x1000000, one step in front 0xFFFFFE, in the float depth's top
 *           band 0xFFFF8000 and at 0xFFFF00 (the table's last entry)
 *   list 4  the fog (ZFog.c fogHostDraw, as rd_fog_straight.c's self-test
 *           records it) with a table whose every entry differs, As within 1.0
 * The first replay draws fog_straight_ps with its discard (the reference),
 * the second the depth test; a band of SCENE's rows across the first row of
 * cells read back after each and compared byte for byte; the second must
 * have drawn the form (the path ran), the first none.
 * ICO_RD_FOG_ZTEST=sabotage: the second replay's test GREATER, so the cell
 * at the sprite's Z is not fogged and the test must refuse. */
#define FZ_COLS 8u
#define FZ_ROWS 2u
#define FZ_BAND 32u
#define FZ_Z_AT 0x00FFFFFFu /* ZFog.c's sprite Z */

static void fzLut(uint32_t i, uint8_t out[4])
{
    out[0] = (uint8_t)(i * 7u + 3u);
    out[1] = (uint8_t)(255u - i);
    out[2] = (uint8_t)(i * 151u + 40u);
    out[3] = (uint8_t)(0x18u + i * 0x60u / 255u); /* As within 1.0 */
}

/* cell c's colour, its GS Z at its left edge and whether it is a ramp (its
   right edge 28 table entries on, to the entry's last fraction) */
static bool fzCell(uint32_t c, uint8_t rgba[4], uint32_t *z)
{
    rgba[0] = (uint8_t)(c * 61u + 23u);
    rgba[1] = (uint8_t)(c * 109u + 90u);
    rgba[2] = (uint8_t)(c * 37u + 180u);
    rgba[3] = 0x40;
    static const uint32_t kFlat[FZ_COLS] = {0u,           FZ_Z_AT,     0u, FZ_Z_AT + 1u,
                                            FZ_Z_AT - 1u, 0xFFFF8000u, 0u, 0x00FFFF00u};
    const uint32_t col = c % FZ_COLS;
    if (c < FZ_COLS && kFlat[col] != 0u) {
        *z = kFlat[col];
        return false;
    }
    /* fog indices 9 .. 212 with a fraction (row 1: the same in its order) */
    *z = ((9u + col * 29u) << 16) | ((c * 0x2F3u + 0x41u) & 0xFFFFu);
    return true;
}

static bool fzBuildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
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
    RdScreenVtx v[FZ_COLS * FZ_ROWS * 6];
    memset(v, 0, sizeof(v));
    const int32_t ox = (2048 - (int32_t)(w / 2)) * 16, oy = (2048 - (int32_t)(h / 2)) * 16;
    for (uint32_t cell = 0; cell < FZ_COLS * FZ_ROWS; cell++) {
        const uint32_t cx = cell % FZ_COLS, cy = cell / FZ_COLS;
        /* a gap of two GS pixels after each column: the clear's depth 0 */
        const int32_t x0 = (int32_t)(cx * w / FZ_COLS) * 16;
        const int32_t x1 = (int32_t)((cx + 1) * w / FZ_COLS) * 16 - 32;
        const int32_t y0 = (int32_t)(cy * h / FZ_ROWS) * 16;
        const int32_t y1 = (int32_t)((cy + 1) * h / FZ_ROWS) * 16;
        uint8_t rgba[4];
        uint32_t z;
        const bool ramp = fzCell(cell, rgba, &z);
        static const uint8_t kRight[6] = {0, 1, 0, 0, 1, 1}, kDown[6] = {0, 0, 1, 1, 0, 1};
        for (int k = 0; k < 6; k++) {
            RdScreenVtx *p = &v[cell * 6 + (uint32_t)k];
            p->x = ox + (kRight[k] ? x1 : x0);
            p->y = oy + (kDown[k] ? y1 : y0);
            p->z = kRight[k] && ramp ? z + (28u << 16) + 0xFFFFu - (z & 0xFFFFu) : z;
            p->q = 1.0f;
            memcpy(p->rgba, rgba, 4);
        }
    }
    c = rd__st_push(f, 0, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_TRIANGLES;
        c->b[1] = RD_SPACE_WORLD;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = FZ_COLS * FZ_ROWS * 6;
    }
    ok = ok && c;
    /* ZFog.c fogHostDraw (rd_fog_straight.c fsBuildFrame's list 4) */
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
        fzLut(i, &lut[i * 4]);
    }
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rgba[0] = p.rgba[1] = p.rgba[2] = 0x80;
    p.rgba[3] = 0x80; /* fogStrength */
    p.z = FZ_Z_AT;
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

/* one replay of f, then SCENE's rows y0 .. y0 + FZ_BAND into out */
static bool fzRun(const RdFrame *f, uint32_t y0, uint8_t *out, size_t size, RhiTexture *band,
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
        *band = rhi_create_texture(&(RhiTextureDesc){t->tw, FZ_BAND, 1, t->format,
                                                     RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                     "rd fog ztest self-test", 0});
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
    rhi_cmd_copy_texture(cl, t->color, (RhiRect){0, (int32_t)y0, t->tw, FZ_BAND}, *band, 0, 0);
    rhi_end_commands(cl);
    rhi_submit(cl);
    return rd__read_rhi_texture(*band, bandState, t->tw, FZ_BAND, out, size);
}

bool rd__fog_zt_selftest(void)
{
    s_fz.test = 0;
    s_fz.offPath = false;
    s_fz.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || s_fz.lost > 0 || !wanted()) {
        stateNote(); /* not asked here: nothing made, nothing to check */
        return true;
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_fz.test), RD_KEPT_P(s_fz.offPath),
                      RD_KEPT_P(s_fz.words))) {
        stateNote();
        return kept; /* this size, drawn under the same state, before in this run */
    }
    s_fz.test = 2;
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const char *why = NULL;
    const bool dual = rhi_limits()->dualSourceBlend;
    const char *stWords = NULL;
    const int st = rd__fog_straight_test_state(&stWords);
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM ||
        t->th < FZ_BAND * 2u || t->w < 4u * FZ_COLS) {
        why = "no SCENE target to run it on";
    } else if (!(t->sx > 1.0f || t->sy > 1.0f)) {
        /* fog_straight_ps draws above 1x alone: its own check waits too */
        why = "SCENE at 1x, where fog_straight_ps does not draw the fog: run again at the next "
              "size";
        s_fz.test = 0;
        rd__kept_decided();
    } else if (!rd__fog_straight_on()) {
        why = st == 0 ? "fog_straight_ps's self-test not run yet: run again with it"
                      : "fog_straight_ps is off here, the form it is of";
        s_fz.test = st == 0 ? 0 : 2;
        s_fz.offPath = st != 0;
        rd__kept_decided(); /* that entry's check and the depth path are in its key */
    } else if (!rd__fog_early_on()) {
        why = "the fog inside SCENE's pass is off here: the fog's pass binds no depth";
        s_fz.offPath = true;
        rd__kept_decided();
    }
    /* its module made here, in its own check: nothing of it existed on the
       device before (the two-pass build alone on a device without
       dual-source blending, as fog_straight_ps's) */
    const char *modName = dual ? RD_FOG_ZTEST_NAME : RD_FOG_ZTEST_NAME "_nodual";
    RhiShader *mod = dual ? &g_rd.fs[RD_FS_FOG_ZTEST] : &g_rd.fsNoDual[RD_FS_FOG_ZTEST];
    if (!why && !mod->id && ico_find_shader(modName)) {
        *mod = rd__make_shader(modName);
    }
    if (!why && !mod->id) {
        why = dual ? "no fog_straight_zt_ps module in the shader table"
                   : "no fog_straight_zt_ps_nodual module in the shader table";
    }
    static RdFrame f;
    const size_t size = t ? (size_t)t->tw * FZ_BAND * 4u : 0u;
    uint8_t *px[2] = {NULL, NULL};
    uint64_t drawn[2] = {0, 0};
    if (!why) {
        px[0] = (uint8_t *)malloc(size);
        px[1] = (uint8_t *)malloc(size);
        if (!px[0] || !px[1]) {
            why = "no memory for its readback";
        } else if (!fzBuildFrame(&f, rd_target(RD_TARGET_SCENE).id, t->w, t->h)) {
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
        const uint32_t y0 = t->th / 4u - FZ_BAND / 2u; /* across the first row of cells */
        for (int arm = 0; arm < 2 && !why; arm++) {
            s_fz.testing = arm + 1;
            s_fz.testDrawn = 0;
            if (!fzRun(&f, y0, px[arm], size, &band, &bandState)) {
                why = "a replay or its readback failed";
            }
            drawn[arm] = s_fz.testDrawn;
        }
        s_fz.testing = 0;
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
        why = drawn[1] == 0 ? "its fog not drawn by the depth test (not drawn with SCENE's depth "
                              "bound in its pass): the path did not run"
                            : "the reference drew the depth test";
        s_fz.offPath = drawn[1] == 0;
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
    free(px[0]);
    free(px[1]);
    /* no brackets in the words: the tests read them up to the next ')' */
    if (why) {
        snprintf(s_fz.words, sizeof(s_fz.words), "not run: %s", why);
    } else if (bad >= 0) {
        snprintf(s_fz.words, sizeof(s_fz.words),
                 "failed at texel %ld of the band: %02X%02X%02X%02X for %02X%02X%02X%02X, %llu "
                 "fog draws by the depth test%s",
                 bad, got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                 (unsigned long long)drawn[1], s_fz.env == 2 ? ", ICO_RD_FOG_ZTEST=sabotage" : "");
    } else {
        s_fz.test = 1;
        snprintf(s_fz.words, sizeof(s_fz.words),
                 "passed: %zu texels of SCENE the same, %llu fog draws by the depth test",
                 size / 4u, (unsigned long long)drawn[1]);
    }
    rd__log("fog ztest: self-test of %s against fog_straight_ps%s: %s", modName,
            dual ? "" : "_nodual", s_fz.words);
    stateNote();
    return s_fz.test != 2;
}

/* ------------------------------------------------ asked (at the file's end) */

bool rd__fog_zt_asked(void)
{
    if (s_zforce >= 0) {
        return s_zforce == 1; /* the bench's row */
    }
    return s_fz.env >= 1 || (s_fz.env < 0 && RD_FOG_ZTEST_DEFAULT);
}
