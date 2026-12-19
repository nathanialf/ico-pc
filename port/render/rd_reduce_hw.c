/* rd_reduce_hw.c: the reduction above 1x drawn by its own entry,
 * sprite_reduce_ps (rd_reduce_hw.h says what and why; docs/port/RENDER_PERF.md,
 * "The reduction above 1x by its own entry").
 *
 *   rd__reduce_hw_key_ok, rd__reduce_hw_flags_why  the gate, pure
 *   rd__reduce_hw_note   rd_pixel_plan.c rd__fill_draw_cb_extra: the
 *                        reduction's hardware sprite (inside the window
 *                        rd_replay.c doBlurSpriteDraw opens), counted and
 *                        noted where the gate takes it
 *   rd__reduce_hw_turn   rd_pipeline.c rd__set_pipeline: the noted key's
 *                        bind turned to its twin
 *   rd__reduce_hw_selftest  the two modules compared byte for byte on the
 *                        device (the file's end)
 *
 * The modules are made here (rd__reduce_hw_init, from rd__lamps_init after
 * rd__gpu_init) into g_rd.fs[RD_FS_SPRITE_REDUCE] and, on a device without
 * dual-source blending, g_rd.fsNoDual[RD_FS_SPRITE_REDUCE] (rd_pipeline.c
 * pipelineDesc picks the second for a key with gs.nodual), slots past the
 * name table's count (rd_internal.h RD_FS_SLOTS), as rd_comp_spec.c's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_reduce_hw.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_REDUCE_HW_WHY_COUNT] = {
    [RD_REDUCE_HW_WHY_NONE] = "drawn by sprite_reduce_ps",
    [RD_REDUCE_HW_WHY_OFF] = "off (ICO_RD_REDUCE_HW=0, the build's RD_REDUCE_HW_DEFAULT 0, the "
                             "bench's variant or the loss ladder)",
    [RD_REDUCE_HW_WHY_MODULE] = "no sprite_reduce_ps module in the shader table",
    [RD_REDUCE_HW_WHY_TEST] = "its self-test has not passed",
    [RD_REDUCE_HW_WHY_KEY] = "not a key of the reduction's form (a blend, a depth, a mask, "
                             "another module or format, a multisampled pass)",
    [RD_REDUCE_HW_WHY_FLAGS] = "a flag whose code sprite_reduce_ps leaves out (DATE, the above-1x "
                               "kernel, the GS's levels)",
    [RD_REDUCE_HW_WHY_PIPE] = "its pipeline not made",
    [RD_REDUCE_HW_WHY_DRAW] = "the run drew with another key",
};

const char *rd__reduce_hw_why_text(int why)
{
    return why >= 0 && why < RD_REDUCE_HW_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__reduce_hw_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay; /* g_rd.replayCounter of rTaken, rSeen */
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_REDUCE_HW_WHY_COUNT], firstSaid;
    char stateSaid[480];
    /* the window and its one note */
    bool window, pend, testing;
    RdPipeKeyInt pendKey;
} s_rh = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_REDUCE_HW_WHY_COUNT];
} s_blk;

static int s_rhForce = -1; /* the bench's variant, kept apart from s_rh (init clears it) */

int rd__reduce_hw_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_REDUCE_HW"); /* the tests only: no config key */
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
    if (s_rh.lost > 0) {
        return false;
    }
    if (s_rhForce >= 0) {
        return s_rhForce == 1;
    }
    return s_rh.env >= 1 || (s_rh.env < 0 && RD_REDUCE_HW_DEFAULT);
}

static RhiShader module(void)
{
    return g_rd.noDual ? g_rd.fsNoDual[RD_FS_SPRITE_REDUCE] : g_rd.fs[RD_FS_SPRITE_REDUCE];
}

static void stateNote(void);

void rd__reduce_hw_force(int v)
{
    s_rhForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__reduce_hw_key_ok(const RdPipeKeyInt *k)
{
    const RdPipelineKey *g = &k->gs;
    /* gs.nodual 0 (dual-source) or exactly 1 (the plain _nodual entry):
     * every other bit picks another module (rd_pipeline.c pipelineDesc) */
    return k->fs == RD_FS_SPRITE && k->dst == RHI_DST_READ_NONE && g->nodual <= 1u && !g->aa1 &&
           !g->msaa && g->program == RD_PROG_SCREEN &&
           (k->vs == RD_VS_SPRITE_UI || k->vs == RD_VS_SPRITE_WORLD) &&
           g->prim == RD_PRIM_TRIANGLES && k->colorFmt == RHI_FMT_RGBA8_UNORM &&
           g->afailSplit == 0 && g->atst == RD_ATST_ALWAYS && g->blend == RD_BLEND_COUNT &&
           g->colorMask == 0xFu && k->depthFmt == RHI_FMT_UNKNOWN && g->stencil == RD_STENCIL_OFF &&
           g->date == RD_DATE_OFF;
}

int rd__reduce_hw_flags_why(uint32_t mode0)
{
    return (mode0 & RD_REDUCE_HW_HELD) != 0u ? RD_REDUCE_HW_WHY_FLAGS : RD_REDUCE_HW_WHY_NONE;
}

RdPipeKeyInt rd__reduce_hw_twin(const RdPipeKeyInt *general)
{
    RdPipeKeyInt k = *general;
    k.fs = RD_FS_SPRITE_REDUCE;
    return k;
}

uint32_t rd__reduce_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!module().id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        if (!g_rd.noDual || out[i].gs.nodual) {
            if (rd__reduce_hw_key_ok(&out[i])) {
                const RdPipeKeyInt t = rd__reduce_hw_twin(&out[i]);
                n = rd__add_pipe_key(out, max, n, &t);
            }
            continue;
        }
        /* the passes the two-pass blend draws of the key (as rd__comp_spec_keys) */
        RdDrawPass in, ex[4];
        memset(&in, 0, sizeof(in));
        in.key = out[i];
        const int m = rd__expand_no_dual(&in, 1, ex);
        for (int j = 0; j < m; j++) {
            if (rd__reduce_hw_key_ok(&ex[j].key)) {
                const RdPipeKeyInt t = rd__reduce_hw_twin(&ex[j].key);
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

bool rd__reduce_hw_on(void)
{
    return module().id && wanted() && s_rh.test == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why)
{
    s_rh.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_REDUCE_HW_WHY_OFF && !s_rh.said[why]) {
        s_rh.said[why] = true;
        rd__log("reduce: a reduction above 1x kept sprite_ps: %s (frame %u; reported once for "
                "this reason)",
                kWhy[why], g_rd.replayCounter);
    }
}

void rd__reduce_hw_begin(void)
{
    s_rh.window = true;
    s_rh.pend = false;
}

void rd__reduce_hw_end(void)
{
    if (s_rh.pend && !s_rh.testing) {
        kept(RD_REDUCE_HW_WHY_DRAW); /* noted, never bound */
    }
    s_rh.window = s_rh.pend = false;
}

bool rd__reduce_hw_window(void)
{
    return s_rh.window && !s_rh.testing;
}

void rd__reduce_hw_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb)
{
    if (!s_rh.window || !key || !cb) {
        return;
    }
    if (s_rh.testing) {
        s_rh.pend = true; /* the self-test's own arm: drawn by the twin */
        s_rh.pendKey = *key;
        return;
    }
    if (s_rh.replay != g_rd.replayCounter) {
        s_rh.replay = g_rd.replayCounter;
        s_rh.rTaken = s_rh.rSeen = 0;
    }
    s_rh.rSeen++;
    s_rh.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_REDUCE_HW_WHY_NONE;
    if (!wanted()) {
        why = RD_REDUCE_HW_WHY_OFF;
    } else if (!module().id) {
        why = RD_REDUCE_HW_WHY_MODULE;
    } else if (s_rh.test != 1) {
        why = RD_REDUCE_HW_WHY_TEST;
    } else if (g_rd.passSamples > 1 || !rd__reduce_hw_key_ok(key)) {
        why = RD_REDUCE_HW_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__reduce_hw_flags_why(cb->mode[0]);
    }
    if (why != RD_REDUCE_HW_WHY_NONE) {
        kept(why);
        return;
    }
    s_rh.pend = true;
    s_rh.pendKey = *key;
}

RhiPipeline rd__reduce_hw_turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (!s_rh.pend || !s_rh.window || !p.id || !k || k->fs != RD_FS_SPRITE ||
        memcmp(&s_rh.pendKey, k, sizeof(*k)) != 0) {
        return p;
    }
    s_rh.pend = false;
    const RdPipeKeyInt t = rd__reduce_hw_twin(k);
    const RhiPipeline tp = rd__get_pipeline(&t);
    if (!tp.id) {
        if (!s_rh.testing) {
            kept(RD_REDUCE_HW_WHY_PIPE);
        }
        return p;
    }
    if (s_rh.testing) {
        return tp;
    }
    s_rh.rTaken++;
    s_rh.taken++;
    blkAdd(&s_blk.taken, 1);
    if (!s_rh.firstSaid) {
        s_rh.firstSaid = true;
        rd__log("reduce: the reduction above 1x drawn by sprite_reduce_ps, frame %u (SCENE into "
                "DISPLAY by the hardware sprite; reported once)",
                g_rd.replayCounter);
    }
    return tp;
}

static void stateNote(void)
{
    char line[sizeof(s_rh.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_rh.lost, s_rh.lost == 1 ? "" : "s", s_rh.lost);
    const char *how =
        s_rh.lost > 0    ? lostWords
        : s_rhForce == 0 ? "the bench's variant: off"
        : s_rhForce == 1 ? "the bench's variant: on"
        : s_rh.env == 0  ? "ICO_RD_REDUCE_HW=0"
        : s_rh.env == 1  ? "ICO_RD_REDUCE_HW=1"
        : s_rh.env == 2 ? "ICO_RD_REDUCE_HW=sabotage"
                        : (RD_REDUCE_HW_DEFAULT ? "the build's default" : "RD_REDUCE_HW_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice ? "no device"
                                 : "no sprite_reduce_ps module in the shader table; sprite_ps "
                                   "draws the reduction");
    } else if (s_rh.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_rh.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_rh.words[0] ? s_rh.words : "not run yet");
    }
    if (strcmp(line, s_rh.stateSaid) != 0) {
        snprintf(s_rh.stateSaid, sizeof(s_rh.stateSaid), "%s", line);
        rd__log("reduce: the reduction above 1x by its own entry (sprite_reduce_ps, sprite_ps "
                "without DATE, the above-1x kernel and the GS's levels): %s",
                line);
    }
}

void rd__reduce_hw_init(void)
{
    rd__reduce_hw_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_rh, 0, sizeof(s_rh));
    s_rh.env = rd__reduce_hw_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_rh.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_rh.lost = s_rh.lost > 0 ? s_rh.lost : 0;
    /* every backend whose shader table holds the module (the self-test
     * decides); the dual-source build where the device blends so, else
     * the _nodual one (rd_core.c sets g_rd.noDual from the same limit after
     * this init: read the limit here) */
    if (g_rd.hasDevice && wanted()) {
        if (rhi_limits()->dualSourceBlend) {
            if (g_rd.fs[RD_FS_SPRITE].id && ico_find_shader(RD_REDUCE_HW_NAME)) {
                g_rd.fs[RD_FS_SPRITE_REDUCE] = rd__make_shader(RD_REDUCE_HW_NAME);
            }
        } else if (ico_find_shader(RD_REDUCE_HW_NAME_NODUAL)) {
            g_rd.fsNoDual[RD_FS_SPRITE_REDUCE] = rd__make_shader(RD_REDUCE_HW_NAME_NODUAL);
        }
    }
    stateNote();
}

void rd__reduce_hw_shutdown(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_SPRITE_REDUCE].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_SPRITE_REDUCE]);
    }
    if (g_rd.hasDevice && g_rd.fsNoDual[RD_FS_SPRITE_REDUCE].id) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_SPRITE_REDUCE]);
    }
    g_rd.fs[RD_FS_SPRITE_REDUCE] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_SPRITE_REDUCE] = (RhiShader){0};
}

int rd__reduce_hw_test_state(const char **words)
{
    if (words) {
        *words = s_rh.words[0] ? s_rh.words : "not run";
    }
    return s_rh.test;
}

void rd__reduce_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_rh.taken;
    *seen = s_rh.seen;
    *lastWhy = s_rh.lastWhy;
}

void rd__reduce_hw_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_rh.replay == g_rd.replayCounter;
    *taken = now ? s_rh.rTaken : 0u;
    *seen = now ? s_rh.rSeen : 0u;
}

void rd__reduce_hw_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_REDUCE_HW_WHY_COUNT];
    for (int i = 0; i < RD_REDUCE_HW_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_REDUCE_HW_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: reduce: %llu reductions above 1x by sprite_reduce_ps of %llu, %llu kept on "
            "sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * The reduction's hardware sprite drawn both ways (sprite_ps through the
 * screen planner's key of the reduction's state, sprite_reduce_ps through
 * its twin; under the two-pass blend the passes it expands to) from a random
 * RGBA8 source over a random destination, read back and compared byte for
 * byte.  The sprite covers the target; its UVs make each texel's sample a
 * whole texel (dx, dy) from its own (rd_blur.c rd__blur_snap_verts' form).
 * Each case draws five bands of rows, each a DrawCB form sprite_ps takes
 * for the reduction or near it, every run-time word sprite_reduce_ps reads
 * changed between them: the reduction (MODULATE, TCC, the sampler's
 * filter); the fades fold's two steps with the rounding bit and bars at a
 * third and two thirds of the rows (the split's two samples); nearest with
 * DECAL and FBA; MODULATE with an alpha test (GREATER 50) and a TEXA word;
 * the fold's four steps with PABE and FBA.  The cases:
 *   pixel  the owner's Pixel: 2366 x 1080 at 2.812 x 2.411, (1, 0)
 *   2x     848 x 448 GS pixels at 2x, (1, 0)
 *   3x     512 x 448 at 3x, (1, 1) */
#define RH_BANDS 5u

static uint8_t rhLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

static uint32_t rhStep(uint32_t i)
{
    const uint32_t rgb = (uint32_t)rhLevel(i, 7u) | ((uint32_t)rhLevel(i, 8u) << 8) |
                         ((uint32_t)rhLevel(i, 9u) << 16);
    return rgb | ((uint32_t)(rhLevel(i, 10u) % 129u) << 24);
}

typedef struct RhCase {
    const char *name;
    uint32_t w, h;     /* the target's and the source's texels */
    uint32_t gsW, gsH; /* the GS frame */
    float sx, sy;
    int32_t dx, dy; /* the sample's whole-texel offset */
} RhCase;

/* band b's DrawCB (sabotage: the twin's band 0 given FBA) */
static void rhCb(IcoDrawCB *cb, uint32_t b, const RhCase *c, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa, atst, aref, meta;
    } kBand[RH_BANDS] = {
        {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, {128, 128, 128, 128}, 0, 0, 0, 0},
        {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_FOLD,
         {128, 128, 128, 128},
         0,
         0,
         0,
         2u | 8u | 0x10u},
        {ICO_DF_TEXTURED | ICO_DF_DECAL | ICO_DF_FBA | ICO_DF_NEAREST,
         {150, 90, 200, 77},
         0,
         0,
         0,
         0},
        {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, {64, 64, 64, 200}, 0x81, 6u | (1u << 8), 50, 0},
        {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_FOLD | ICO_DF_PABE | ICO_DF_FBA,
         {100, 180, 40, 90},
         0x13,
         0,
         0,
         4u},
    };

    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    cb->mode[0] = kBand[b].flags;
    if (sabotage && b == 0) {
        /* FBA on band 0: every texel's alpha with its MSB set (sprite_ps reads
         * the vertex colour, not DrawCB.col: a tint there changes nothing) */
        cb->mode[0] |= ICO_DF_FBA;
    }
    cb->mode[1] = kBand[b].texa; /* TEXFMT RGBA32 (0): the TEXA word read, the texel kept */
    cb->mode[2] = kBand[b].atst; /* atst | ate << 8 */
    cb->mode[3] = kBand[b].aref;
    cb->tex[0] = (float)c->w;
    cb->tex[1] = (float)c->h;
    cb->tex[2] = 1.0f / (float)c->w;
    cb->tex[3] = 1.0f / (float)c->h;
    cb->scale[0] = c->sx;
    cb->scale[1] = c->sy;
    if (kBand[b].meta) {
        /* sprite_fold's words (aux1.x the count, the rounding bit and the
         * bars' flag, y the alphas, z the bars' rows), the steps in aux0 */
        cb->aux1[0] = kBand[b].meta;
        cb->aux1[1] = 0x5A3C7F11u;
        cb->aux1[2] = (c->h / 3u) | ((2u * c->h / 3u) << 16);
        for (int k = 0; k < 4; k++) {
            cb->aux0[k] = rhStep(b * 4u + (uint32_t)k);
        }
    }
}

/* the six corners of the sprite over the case's frame (GS 12.4 positions
 * from the frame's origin, UVs in texels with the case's offset) */
static void rhVerts(const RhCase *c, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const float u0 = (float)c->dx, v0 = (float)c->dy;
    const float u1 = (float)c->gsW * c->sx + (float)c->dx;
    const float v1 = (float)c->gsH * c->sy + (float)c->dy;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {u0, u1, u0, u1, u1, u0};
    const float pv[6] = {v0, v0, v1, v0, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].z = 0u;
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = v[i].rgba[3] = 0x80u;
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

/* the reduction's state as the screen planner sees it (TME on, ABE off, Z
 * ALWAYS without a write, the colour mask whole) and its passes on this
 * device (the two-pass blend's expansion where there is no dual-source) */
static int rhPasses(RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.abe = 0;
    s.ds.colorMask = 0xF;
    s.ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s.ds.test.ztst = RD_ZTST_ALWAYS;
    s.ds.zwrite = RD_ZWRITE_OFF;
    RdDrawPass pl[2];
    const int n = rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME,
                                       RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN, pl);
    if (n <= 0) {
        return 0;
    }
    if (!g_rd.noDual) {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
        return n;
    }
    return rd__expand_no_dual(pl, n, out);
}

static bool rhRun(const RhCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t pitch = (c->w * 4u + a - 1u) / a * a;
    const uint64_t bytes = (uint64_t)pitch * c->h;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd reduce hw test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd reduce hw test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){2u * bytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd reduce hw test"});
    RhiBuffer vb = rhi_create_buffer(&(RhiBufferDesc){6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                                      RHI_MEM_UPLOAD, "rd reduce hw test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    RdDrawPass dp[4];
    const int np = rhPasses(dp);
    if (!src.id || !dst[0].id || !dst[1].id || !m || !vm || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    } else if (np <= 0) {
        *why = "the screen planner gave no pass";
    } else {
        for (int j = 0; j < np && !*why; j++) {
            if (!rd__reduce_hw_key_ok(&dp[j].key)) {
                *why = "the planner's key not of the reduction's form";
            }
        }
    }
    if (!*why) {
        rhVerts(c, vm);
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * pitch + x] = rhLevel(y * c->w * 4u + x, 1u);
                m[bytes + (size_t)y * pitch + x] = rhLevel(y * c->w * 4u + x, 2u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            *why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss = RHI_STATE_UNDEFINED, ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, bytes, pitch, src, 0,
                                           (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = src;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            if (!g.id || !frame.group.id) {
                *why = "no bind group";
            }
            for (int k = 0; k < 2; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, pitch, dst[k], 0,
                                               (RhiRect){0, 0, c->w, c->h});
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                rhi_cmd_set_vertex_buffer(cl, 0, vb, 0);
                for (uint32_t b = 0; !*why && b < RH_BANDS; b++) {
                    const uint32_t y0 = c->h * b / RH_BANDS, y1 = c->h * (b + 1u) / RH_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    for (int j = 0; j < np && !*why; j++) {
                        IcoDrawCB cb;
                        rhCb(&cb, b, c, sabotage && k == 1);
                        cb.mode[0] |= dp[j].flags & ((uint32_t)ICO_DF_NODUAL_FACTOR |
                                                     (uint32_t)ICO_DF_NODUAL_ALPHA_PASS);
                        const RhiPipeline pg = rd__get_pipeline(&dp[j].key);
                        /* arm 1: the window open, the note and the turn as the
                         * walk takes them (rd__set_pipeline turns the bind) */
                        s_rh.testing = k == 1;
                        s_rh.window = k == 1;
                        if (k == 1) {
                            rd__reduce_hw_note(&dp[j].key, &cb);
                        }
                        const RdPipeKeyInt tw = rd__reduce_hw_twin(&dp[j].key);
                        if (!pg.id || (k == 1 && !rd__get_pipeline(&tw).id)) {
                            *why = "its pipelines missing";
                        } else {
                            rd__set_pipeline(cl, pg, &dp[j].key);
                            if (k == 1 && s_rh.pend) {
                                *why = "the twin's bind not taken";
                            }
                            rd__bind_uniform(cl, 0, frame);
                            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                            rhi_cmd_set_bind_group(cl, 2, g);
                            rhi_cmd_draw(cl, 6, 0, 1);
                        }
                        s_rh.testing = s_rh.window = s_rh.pend = false;
                    }
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[2] = {0, 0};
        for (int k = 0; k < 2 && !*why; k++) {
            if (!rhi_readback_texture(dst[k], RHI_ASPECT_COLOR, back[k], backSize, &rp[k]) ||
                rp[k] < c->w * 4u || (size_t)rp[k] * c->h > backSize) {
                *why = "its readback failed";
            }
        }
        for (uint32_t i = 0; !*why && i < c->w * c->h && *bad < 0; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            memcpy(want, back[0] + (size_t)y * rp[0] + x * 4u, 4);
            memcpy(got, back[1] + (size_t)y * rp[1] + x * 4u, 4);
            if (memcmp(got, want, 4) != 0) {
                *bad = (int)i;
            }
        }
        if (!*why) {
            *texels += (uint64_t)c->w * c->h;
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    for (int k = 0; k < 2; k++) {
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    free(back[0]);
    free(back[1]);
    return *why == NULL;
}

bool rd__reduce_hw_selftest(void)
{
    s_rh.test = 0;
    s_rh.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_rh.test = 2;
    /* the record (rd_check_record.h): fixed cases, so the blend's form alone */
    const char *ckIn = g_rd.noDual ? "two-pass blend" : "dual-source blend";
    const int ckRec =
        rd__ckr_front("reduce above 1x", ckIn, s_rh.words, sizeof(s_rh.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        s_rh.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_rh.test == 1;
    }
    static const RhCase cases[3] = {
        {"pixel", 2366, 1080, 842, 448, 2.812f, 2.411f, 1, 0},
        {"2x", 1696, 896, 848, 448, 2.0f, 2.0f, 1, 0},
        {"3x", 1536, 1344, 512, 448, 3.0f, 3.0f, 1, 1},
    };
    /* every band passes the gate (the test's own premise) */
    for (uint32_t b = 0; b < RH_BANDS; b++) {
        IcoDrawCB cb;
        rhCb(&cb, b, &cases[0], false);
        if (rd__reduce_hw_flags_why(cb.mode[0]) != RD_REDUCE_HW_WHY_NONE) {
            snprintf(s_rh.words, sizeof(s_rh.words), "not run: band %u refused by the gate", b);
            stateNote();
            return false;
        }
    }
    const bool sabotage = s_rh.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 3u && !why && bad < 0; i++) {
        badCase = i;
        (void)rhRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    if (!why && bad < 0) {
        s_rh.test = 1;
        snprintf(s_rh.words, sizeof(s_rh.words),
                 "passed: %llu texels the same at 2366x1080 2.812x2.411, 2x and 3x, five DrawCB "
                 "forms each",
                 (unsigned long long)texels);
        rd__log("reduce: the reduction above 1x by its own entry (sprite_reduce_ps; self-test: "
                "%llu texels the same at the Pixel's 2366x1080, 2x and 3x, five DrawCB forms "
                "each%s): the same bytes",
                (unsigned long long)texels,
                g_rd.noDual ? ", through the two-pass blend's passes" : "");
    } else if (why) {
        snprintf(s_rh.words, sizeof(s_rh.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("reduce: above 1x: self-test not run (%s, case %s): sprite_ps draws the reduction",
                why, cases[badCase].name);
    } else {
        const RhCase *c = &cases[badCase];
        snprintf(s_rh.words, sizeof(s_rh.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("reduce: above 1x: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: sprite_ps draws the reduction",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_REDUCE_HW=sabotage)" : "");
    }
    if (s_rh.test == 1 || strncmp(s_rh.words, "failed", 6) == 0) {
        rd__ckr_keep("reduce above 1x", ckIn, s_rh.test == 1, "-");
    }
    stateNote();
    return s_rh.test == 1;
}
