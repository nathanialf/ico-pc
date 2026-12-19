/* rd_soft_hw.c: the screen softening's composite drawn by the lean sprite
 * entry, sprite_reduce_ps (rd_soft_hw.h says what and why).
 *
 *   rd__soft_hw_key_ok, rd__soft_hw_flags_why  the gate, pure
 *   rd__soft_hw_note   rd_pixel_plan.c rd__fill_draw_cb_extra: a draw of the
 *                      composite counted, and noted where the gate takes it
 *   rd__soft_hw_turn   rd_pipeline.c rd__set_pipeline: the noted key's bind
 *                      turned to its twin (rd_reduce_hw.c's module)
 *   rd__soft_hw_selftest  the composite drawn both ways on the device (the
 *                      file's end)
 *
 * The module is rd_reduce_hw.c's (g_rd.fs[RD_FS_SPRITE_REDUCE], or
 * g_rd.fsNoDual on a device without dual-source blending): nothing is made
 * here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_record.h" /* the self-test's verdict kept between starts */
#include "rd_reduce_hw.h"
#include "rd_onepass_screen.h" /* RD_NODUAL_ONEPASS, rd__ops_lean_pipe */
#include "rd_replay.h"
#include "rd_soft_hw.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_SOFT_HW_WHY_COUNT] = {
    [RD_SOFT_HW_WHY_NONE] = "drawn by sprite_reduce_ps",
    [RD_SOFT_HW_WHY_OFF] = "off (ICO_RD_SOFT_HW=0, the build's RD_SOFT_HW_DEFAULT 0, the bench's "
                           "variant or the loss ladder)",
    [RD_SOFT_HW_WHY_MODULE] = "no sprite_reduce_ps module (rd_reduce_hw.c made none)",
    [RD_SOFT_HW_WHY_TEST] = "its self-test, or the module's own, has not passed",
    [RD_SOFT_HW_WHY_KEY] = "not a key of the composite's form (a depth test or write, a mask, a "
                           "stencil, another module or format, a multisampled pass)",
    [RD_SOFT_HW_WHY_FLAGS] = "a flag whose code sprite_reduce_ps leaves out (DATE, the above-1x "
                             "kernel, the GS's levels)",
    [RD_SOFT_HW_WHY_PIPE] = "its pipeline not made",
    [RD_SOFT_HW_WHY_DRAW] = "noted, but its bind never came (another path drew it)",
};

const char *rd__soft_hw_why_text(int why)
{
    return why >= 0 && why < RD_SOFT_HW_WHY_COUNT ? kWhy[why] : "?";
}

/* notes waiting for their bind: a composite's two draws, each with the
 * two-pass blend's pair, and room to spare */
#define SH_PEND 8u

static struct {
    int env;
    long lost;
    int test; /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint32_t replay;
    uint32_t rTaken, rSeen;
    uint64_t taken, seen;
    int lastWhy;
    bool said[RD_SOFT_HW_WHY_COUNT], firstSaid;
    char stateSaid[480];
    /* the self-test's own draw: noted and bound in turn */
    bool pend, testing;
    RdPipeKeyInt pendKey;

    /* the replay's notes waiting for their bind (rd__soft_hw_turn): the
     * command that drew each (g_rdStoreOrd) and its pass's key */
    struct {
        bool live;
        uint32_t replay, ord;
        RdPipeKeyInt key;
    } q[SH_PEND];

    unsigned nextQ, nQ;
} s_sh = {.env = -1};

static struct {
    uint64_t taken, seen, why[RD_SOFT_HW_WHY_COUNT];
} s_blk;

static int s_shForce = -1;

int rd__soft_hw_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_SOFT_HW"); /* the tests only: no config key */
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
    if (s_sh.lost > 0) {
        return false;
    }
    if (s_shForce >= 0) {
        return s_shForce == 1;
    }
    return s_sh.env >= 1 || (s_sh.env < 0 && RD_SOFT_HW_DEFAULT);
}

static RhiShader module(void)
{
    return g_rd.noDual ? g_rd.fsNoDual[RD_FS_SPRITE_REDUCE] : g_rd.fs[RD_FS_SPRITE_REDUCE];
}

static void stateNote(void);

void rd__soft_hw_force(int v)
{
    s_shForce = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__soft_hw_key_ok(const RdPipeKeyInt *k)
{
    const RdPipelineKey *g = &k->gs;
    /* rd_reduce_hw.c rd__reduce_hw_key_ok's form with the fixed-function
     * blend free (the twin changes the fragment module alone) and a depth
     * that neither tests nor is written (Z ALWAYS, ZMSK: the composite's
     * TEST 0x30000 under gsb_antiAlias's gif_SetZWrite(0)) */
    const bool depthOk =
        k->depthFmt == RHI_FMT_UNKNOWN || (g->ztst == RD_ZTST_ALWAYS && g->zwrite == RD_ZWRITE_OFF);
    /* the colour mask whole, or the two-pass blend's pair of it under the
     * plain _nodual entry (rd_pipeline.c rd__expand_no_dual: the colour
     * pass RGB, the alpha pass A); gs_dual_out takes the pass from the
     * DrawCB's DF_NODUAL_FACTOR or DF_NODUAL_ALPHA_PASS in both modules */
    const bool maskOk =
        g->colorMask == 0xFu || (g->nodual == 1u && (g->colorMask == 0x7u || g->colorMask == 0x8u));
    /* or the one-pass blend's colour pass (rd_onepass_screen.c: the
     * factor in c0.a from the DrawCB's DF_NODUAL_FACTOR, mask RGBA, the
     * alpha by the blend constant): the module the plain _nodual pass's */
    const bool onepass = g->nodual == (1u | RD_NODUAL_ONEPASS) && g->colorMask == 0xFu;
    return k->fs == RD_FS_SPRITE && k->dst == RHI_DST_READ_NONE && (g->nodual <= 1u || onepass) &&
           !g->aa1 && !g->msaa && g->program == RD_PROG_SCREEN &&
           (k->vs == RD_VS_SPRITE_UI || k->vs == RD_VS_SPRITE_WORLD) &&
           g->prim == RD_PRIM_TRIANGLES && k->colorFmt == RHI_FMT_RGBA8_UNORM &&
           g->afailSplit == 0 && g->atst == RD_ATST_ALWAYS && maskOk && depthOk &&
           g->stencil == RD_STENCIL_OFF && g->date == RD_DATE_OFF;
}

bool rd__soft_hw_run_holds(uint32_t ord, uint32_t owner, uint32_t cur)
{
    return owner != 0u ? (ord + 1u >= owner && ord < cur) : ord == cur;
}

int rd__soft_hw_flags_why(uint32_t mode0)
{
    return (mode0 & RD_REDUCE_HW_HELD) != 0u ? RD_SOFT_HW_WHY_FLAGS : RD_SOFT_HW_WHY_NONE;
}

uint32_t rd__soft_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0)
{
    if (!module().id || !wanted()) {
        return n;
    }
    for (uint32_t i = 0; i < n0 && i < max; i++) {
        /* the reduction's own form is rd__reduce_hw_keys' (no blend, no depth) */
        const bool reduction = rd__reduce_hw_key_ok(&out[i]);
        if (!g_rd.noDual || out[i].gs.nodual) {
            if (rd__soft_hw_key_ok(&out[i]) && !reduction) {
                const RdPipeKeyInt t = rd__reduce_hw_twin(&out[i]);
                n = rd__add_pipe_key(out, max, n, &t);
            }
            continue;
        }
        RdDrawPass in, ex[4];
        memset(&in, 0, sizeof(in));
        in.key = out[i];
        const int m = rd__expand_no_dual(&in, 1, ex);
        for (int j = 0; j < m; j++) {
            if (rd__soft_hw_key_ok(&ex[j].key) && !rd__reduce_hw_key_ok(&ex[j].key)) {
                const RdPipeKeyInt t = rd__reduce_hw_twin(&ex[j].key);
                n = rd__add_pipe_key(out, max, n, &t);
            }
        }
    }
    return n;
}

bool rd__soft_hw_on(void)
{
    return module().id && wanted() && s_sh.test == 1 && rd__reduce_hw_test_state(NULL) == 1;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why)
{
    s_sh.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_SOFT_HW_WHY_OFF && !s_sh.said[why]) {
        s_sh.said[why] = true;
        rd__log("soft: a softening composite kept sprite_ps: %s (frame %u; reported once for "
                "this reason)",
                kWhy[why], g_rd.replayCounter);
    }
}

/* the composite's draw: the replay in the softening's pass on SCENE, its
 * texture AA0 or AA1 (rd_replay.c perfTargetPost names the pass) */
static bool isComposite(const Replay *r)
{
    if (!r || r->perfPost != RD_PERF_POST_SOFTEN || r->st.color != rd_target(RD_TARGET_SCENE).id ||
        !r->st.ds.texEnabled) {
        return false;
    }
    const RdTexRec *t = rd__tex_rec(r->st.tex);
    return t && t->kind == RD_TEXKIND_TARGET &&
           (t->target == rd_target(RD_TARGET_AA0).id || t->target == rd_target(RD_TARGET_AA1).id);
}

void rd__soft_hw_note(const Replay *r, const RdPipeKeyInt *key, const IcoDrawCB *cb)
{
    if (!key || !cb) {
        return;
    }
    if (s_sh.testing) {
        s_sh.pend = true; /* the self-test's own arm: drawn by the twin */
        s_sh.pendKey = *key;
        return;
    }
    if (!isComposite(r)) {
        return;
    }
    if (s_sh.replay != g_rd.replayCounter) {
        s_sh.replay = g_rd.replayCounter;
        s_sh.rTaken = s_sh.rSeen = 0;
        for (unsigned i = 0; i < SH_PEND; i++) {
            if (s_sh.q[i].live) {
                kept(RD_SOFT_HW_WHY_DRAW); /* an earlier replay's note never bound */
                s_sh.q[i].live = false;
            }
        }
        s_sh.nQ = 0;
    }
    s_sh.rSeen++;
    s_sh.seen++;
    blkAdd(&s_blk.seen, 1);
    int why = RD_SOFT_HW_WHY_NONE;
    if (!wanted()) {
        why = RD_SOFT_HW_WHY_OFF;
    } else if (!module().id) {
        why = RD_SOFT_HW_WHY_MODULE;
    } else if (s_sh.test != 1 || rd__reduce_hw_test_state(NULL) != 1) {
        why = RD_SOFT_HW_WHY_TEST;
    } else if (g_rd.passSamples > 1 || !rd__soft_hw_key_ok(key)) {
        why = RD_SOFT_HW_WHY_KEY;
    } else {
        why = rd__soft_hw_flags_why(cb->mode[0]);
    }
    if (why != RD_SOFT_HW_WHY_NONE) {
        kept(why);
        return;
    }
    /* noted: the bind of this command's pass draws it (rd__soft_hw_turn) */
    const unsigned at = s_sh.nextQ;
    s_sh.nextQ = (s_sh.nextQ + 1u) % SH_PEND;
    if (s_sh.q[at].live) {
        kept(RD_SOFT_HW_WHY_DRAW); /* an older note never bound */
        s_sh.nQ--;
    }
    s_sh.q[at].live = true;
    s_sh.q[at].replay = g_rd.replayCounter;
    s_sh.q[at].ord = g_rdStoreOrd;
    s_sh.q[at].key = *key;
    s_sh.nQ++;
}

RhiPipeline rd__soft_hw_turn(RhiPipeline p, const RdPipeKeyInt *k)
{
    if (!p.id || !k || k->fs != RD_FS_SPRITE) {
        return p;
    }
    if (s_sh.testing) {
        if (!s_sh.pend || memcmp(&s_sh.pendKey, k, sizeof(*k)) != 0) {
            return p;
        }
        s_sh.pend = false;
        const RdPipeKeyInt t = rd__reduce_hw_twin(k);
        const RhiPipeline tp = rd__get_pipeline(&t);
        return tp.id ? tp : p;
    }
    if (!s_sh.nQ) {
        return p;
    }
    /* every note of this bind's commands with this pass's key: a run's
     * joined commands draw in its one draw */
    uint32_t hits = 0;
    for (unsigned i = 0; i < SH_PEND; i++) {
        if (s_sh.q[i].live && s_sh.q[i].replay == g_rd.replayCounter &&
            rd__soft_hw_run_holds(s_sh.q[i].ord, g_rdDrawOwner, g_rdStoreOrd) &&
            memcmp(&s_sh.q[i].key, k, sizeof(*k)) == 0) {
            s_sh.q[i].live = false;
            s_sh.nQ--;
            hits++;
        }
    }
    if (!hits) {
        return p;
    }
    const RdPipeKeyInt t = rd__reduce_hw_twin(k);
    const RhiPipeline tp = rd__ops_lean_pipe(&t); /* a one-pass key's in the background */
    if (!tp.id) {
        for (uint32_t i = 0; i < hits; i++) {
            kept(RD_SOFT_HW_WHY_PIPE);
        }
        return p;
    }
    s_sh.rTaken += hits;
    s_sh.taken += hits;
    blkAdd(&s_blk.taken, hits);
    if (!s_sh.firstSaid) {
        s_sh.firstSaid = true;
        rd__log("soft: the softening's composite drawn by sprite_reduce_ps, frame %u (AA0 or AA1 "
                "over SCENE; reported once)",
                g_rd.replayCounter);
    }
    return tp;
}

static void stateNote(void)
{
    char line[sizeof(s_sh.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_sh.lost, s_sh.lost == 1 ? "" : "s", s_sh.lost);
    const char *how = s_sh.lost > 0    ? lostWords
                      : s_shForce == 0 ? "the bench's variant: off"
                      : s_shForce == 1 ? "the bench's variant: on"
                      : s_sh.env == 0  ? "ICO_RD_SOFT_HW=0"
                      : s_sh.env == 1  ? "ICO_RD_SOFT_HW=1"
                      : s_sh.env == 2
                          ? "ICO_RD_SOFT_HW=sabotage"
                          : (RD_SOFT_HW_DEFAULT ? "the build's default" : "RD_SOFT_HW_DEFAULT 0");
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id) {
        snprintf(line, sizeof(line),
                 "off (%s): no sprite_reduce_ps module; sprite_ps draws the "
                 "composite",
                 how);
    } else if (s_sh.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_sh.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_sh.words[0] ? s_sh.words : "not run yet");
    }
    if (strcmp(line, s_sh.stateSaid) != 0) {
        snprintf(s_sh.stateSaid, sizeof(s_sh.stateSaid), "%s", line);
        rd__log("soft: the softening's composite by the lean sprite entry (sprite_reduce_ps, "
                "sprite_ps without DATE, the above-1x kernel and the GS's levels): %s",
                line);
    }
}

void rd__soft_hw_init(void)
{
    memset(&s_sh, 0, sizeof(s_sh));
    s_sh.env = rd__soft_hw_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_sh.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_sh.lost = s_sh.lost > 0 ? s_sh.lost : 0;
    stateNote(); /* the module is rd__reduce_hw_init's (called before this) */
}

int rd__soft_hw_test_state(const char **words)
{
    if (words) {
        *words = s_sh.words[0] ? s_sh.words : "not run";
    }
    return s_sh.test;
}

void rd__soft_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_sh.taken;
    *seen = s_sh.seen;
    *lastWhy = s_sh.lastWhy;
}

void rd__soft_hw_replay(uint32_t *taken, uint32_t *seen)
{
    const bool now = s_sh.replay == g_rd.replayCounter;
    *taken = now ? s_sh.rTaken : 0u;
    *seen = now ? s_sh.rSeen : 0u;
}

void rd__soft_hw_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_SOFT_HW_WHY_COUNT];
    for (int i = 0; i < RD_SOFT_HW_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[768] = "";
    size_t at = 0;
    for (int i = 1; i < RD_SOFT_HW_WHY_COUNT; i++) {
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
            "window: soft: %llu softening composites by sprite_reduce_ps of %llu, %llu kept on "
            "sprite_ps%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------------ the self-test
 * The composite's sprite drawn both ways (sprite_ps through the screen
 * planner's passes for postAaComposite's state on this device, LERP FIX
 * with PABE 0, Z ALWAYS without a write, the colour mask whole;
 * sprite_reduce_ps through their twins) from a random RGBA8 source at scale
 * 1 (AA0's size) over a random destination at the case's scale, read back
 * and compared byte for byte.  Each case draws five bands of rows, each a
 * FIX and DrawCB form: the composite's own (MODULATE, TCC, FIX 0x30), FIX
 * 0x80, FIX 0x10 with FBA, DECAL with nearest, MODULATE with an RGBQ tint.
 * The cases:
 *   p4xl   the Pixel 4 XL's 3042 x 1440 (816 x 448 GS) from 408 x 256
 *   pixel  the owner's Pixel: 2366 x 1080 (842 x 448 GS) from 421 x 256
 *   2x     1024 x 896 (512 x 448 GS) from 256 x 256 */
#define SH_BANDS 5u

static uint8_t shLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct ShCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    uint32_t sw, sh;   /* the source's texels (scale 1) */
} ShCase;

static const struct {
    uint32_t flags;
    uint8_t fix;
    uint8_t rgba[4];
} kShBand[SH_BANDS] = {
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0x30, {128, 128, 128, 128}},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0x80, {128, 128, 128, 128}},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | ICO_DF_FBA, 0x10, {128, 128, 128, 128}},
    {ICO_DF_TEXTURED | ICO_DF_DECAL | ICO_DF_NEAREST, 0x50, {128, 128, 128, 128}},
    {ICO_DF_TEXTURED | ICO_DF_TCC_RGBA, 0x60, {200, 90, 140, 100}},
};

/* the composite's state with FIX fix, as the screen planner sees it, and
 * its passes on this device */
static int shPasses(uint8_t fix, RdDrawPass out[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.texEnabled = 1;
    s.ds.abe = 1;
    s.ds.pabe = 0;
    s.ds.blend = RD_BLEND_LERP_FIX;
    s.ds.blendFix = fix;
    s.ds.colclamp = 1;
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

static void shCb(IcoDrawCB *cb, uint32_t b, const ShCase *c, const RdDrawPass *dp, bool sabotage)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kShBand[b].rgba[k];
    }
    cb->mode[0] = kShBand[b].flags | dp->flags;
    if (sabotage && b == 0) {
        cb->mode[0] |= ICO_DF_FBA; /* every texel's alpha with its MSB set */
    }
    cb->mode[2] = dp->modeZ;
    cb->mode[3] = dp->aref;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb->blend[1] = dp->fix;
    cb->blend[2] = 1u;
    cb->tex[0] = (float)c->sw;
    cb->tex[1] = (float)c->sh;
    cb->tex[2] = 1.0f / (float)c->sw;
    cb->tex[3] = 1.0f / (float)c->sh;
    cb->scale[0] = 1.0f; /* a work buffer: scale 1 */
    cb->scale[1] = 1.0f;
}

/* the sprite over the case's frame, UVs over the whole source in texels */
static void shVerts(const ShCase *c, IcoSpriteVertex v[6], const uint8_t rgba[4])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const float u1 = (float)c->sw, v1 = (float)c->sh;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {0.0f, u1, 0.0f, u1, u1, 0.0f};
    const float pv[6] = {0.0f, 0.0f, v1, 0.0f, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].z = 0u;
        memcpy(v[i].rgba, rgba, 4);
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

static bool shRun(const ShCase *c, bool sabotage, const char **why, int *bad, uint8_t got[4],
                  uint8_t want[4], uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd soft hw test source", 0});
    RhiTexture dst[2];
    for (int k = 0; k < 2; k++) {
        dst[k] =
            rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd soft hw test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd soft hw test"});
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){SH_BANDS * 6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                           RHI_MEM_UPLOAD, "rd soft hw test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    *why = NULL;
    *bad = -1;
    RdDrawPass dp[SH_BANDS][4];
    int np[SH_BANDS];
    if (!src.id || !dst[0].id || !dst[1].id || !m || !vm || !back[0] || !back[1]) {
        *why = "no memory for its textures";
    }
    for (uint32_t b = 0; !*why && b < SH_BANDS; b++) {
        np[b] = shPasses(kShBand[b].fix, dp[b]);
        if (np[b] <= 0) {
            *why = "the screen planner gave no pass";
        }
        for (int j = 0; !*why && j < np[b]; j++) {
            if (!rd__soft_hw_key_ok(&dp[b][j].key)) {
                *why = "the planner's key not of the composite's form";
            }
        }
    }
    if (!*why) {
        for (uint32_t b = 0; b < SH_BANDS; b++) {
            shVerts(c, vm + 6u * b, kShBand[b].rgba);
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = shLevel(y * c->w * 4u + x, 1u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = shLevel(y * c->sw * 4u + x, 2u);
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
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            const float sx = (float)c->w / (float)c->gsW, sy = (float)c->h / (float)c->gsH;
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, sx, sy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            RhiBindGroup g[2] = {{0}, {0}};
            for (int f = 0; f < 2; f++) {
                RhiBinding bd[3];
                memset(bd, 0, sizeof(bd));
                bd[0].slot = 1;
                bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
                bd[0].texture = src;
                bd[0].aspect = RHI_ASPECT_COLOR;
                bd[1].slot = 1;
                bd[1].type = RHI_BIND_SAMPLER;
                bd[1].sampler = f ? rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP,
                                                RD_WRAP_CLAMP)
                                  : rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP,
                                                RD_WRAP_CLAMP);
                bd[2].slot = 2;
                bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
                bd[2].texture = g_rd.dummy;
                bd[2].aspect = RHI_ASPECT_COLOR;
                g[f] = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
                if (!g[f].id) {
                    *why = "no bind group";
                }
            }
            if (!frame.group.id) {
                *why = "no bind group";
            }
            for (int k = 0; k < 2; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst[k], 0,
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
                for (uint32_t b = 0; !*why && b < SH_BANDS; b++) {
                    const uint32_t y0 = c->h * b / SH_BANDS, y1 = c->h * (b + 1u) / SH_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                              (uint64_t)(6u * b * sizeof(IcoSpriteVertex)));
                    for (int j = 0; j < np[b] && !*why; j++) {
                        IcoDrawCB cb;
                        shCb(&cb, b, c, &dp[b][j], sabotage && k == 1);
                        const RhiPipeline pg = rd__get_pipeline(&dp[b][j].key);
                        const RdPipeKeyInt tw = rd__reduce_hw_twin(&dp[b][j].key);
                        s_sh.testing = k == 1;
                        if (k == 1) {
                            rd__soft_hw_note(NULL, &dp[b][j].key, &cb);
                        }
                        if (!pg.id || (k == 1 && !rd__get_pipeline(&tw).id)) {
                            *why = "its pipelines missing";
                        } else {
                            rd__set_pipeline(cl, pg, &dp[b][j].key);
                            if (k == 1 && s_sh.pend) {
                                *why = "the twin's bind not taken";
                            }
                            rd__bind_uniform(cl, 0, frame);
                            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                            rhi_cmd_set_bind_group(
                                cl, 2, g[(kShBand[b].flags & ICO_DF_NEAREST) != 0u ? 1 : 0]);
                            rhi_cmd_draw(cl, 6, 0, 1);
                        }
                        s_sh.testing = s_sh.pend = false;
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

bool rd__soft_hw_selftest(void)
{
    s_sh.test = 0;
    s_sh.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_sh.test = 2;
    /* the record (rd_check_record.h): fixed cases, so the blend's form alone */
    const char *ckIn = g_rd.noDual ? "two-pass blend" : "dual-source blend";
    const int ckRec = rd__ckr_front("soft", ckIn, s_sh.words, sizeof(s_sh.words), NULL, 0);
    if (ckRec != RD_CKR_RUN) {
        s_sh.test = ckRec == RD_CKR_PASSED ? 1 : 2;
        stateNote();
        return s_sh.test == 1;
    }
    static const ShCase cases[3] = {
        {"p4xl", 3042, 1440, 816, 448, 408, 256},
        {"pixel", 2366, 1080, 842, 448, 421, 256},
        {"2x", 1024, 896, 512, 448, 256, 256},
    };
    for (uint32_t b = 0; b < SH_BANDS; b++) {
        if (rd__soft_hw_flags_why(kShBand[b].flags) != RD_SOFT_HW_WHY_NONE) {
            snprintf(s_sh.words, sizeof(s_sh.words), "not run: band %u refused by the gate", b);
            stateNote();
            return false;
        }
    }
    const bool sabotage = s_sh.env == 2;
    uint64_t texels = 0;
    const char *why = NULL;
    int bad = -1;
    uint32_t badCase = 0;
    uint8_t got[4] = {0}, want[4] = {0};
    for (uint32_t i = 0; i < 3u && !why && bad < 0; i++) {
        badCase = i;
        (void)shRun(&cases[i], sabotage, &why, &bad, got, want, &texels);
    }
    if (!why && bad < 0) {
        s_sh.test = 1;
        snprintf(s_sh.words, sizeof(s_sh.words),
                 "passed: %llu texels the same at 3042x1440, 2366x1080 and 2x, five FIX and "
                 "DrawCB forms each",
                 (unsigned long long)texels);
        rd__log("soft: the softening's composite by the lean sprite entry (sprite_reduce_ps; "
                "self-test: %llu texels the same at the Pixel 4 XL's 3042x1440, the Pixel's "
                "2366x1080 and 2x, five forms each%s): the same bytes",
                (unsigned long long)texels,
                g_rd.noDual ? ", through the two-pass blend's passes" : "");
    } else if (why) {
        snprintf(s_sh.words, sizeof(s_sh.words), "not run: %s, case %s", why, cases[badCase].name);
        rd__log("soft: self-test not run (%s, case %s): sprite_ps draws the composite", why,
                cases[badCase].name);
    } else {
        const ShCase *c = &cases[badCase];
        snprintf(s_sh.words, sizeof(s_sh.words), "failed at texel %d of case %s", bad, c->name);
        rd__log("soft: self-test failed at texel %d (%u, %u) of case %s (%ux%u): "
                "%02X%02X%02X%02X for %02X%02X%02X%02X%s: sprite_ps draws the composite",
                bad, (uint32_t)bad % c->w, (uint32_t)bad / c->w, c->name, c->w, c->h, got[0],
                got[1], got[2], got[3], want[0], want[1], want[2], want[3],
                sabotage ? " (ICO_RD_SOFT_HW=sabotage)" : "");
    }
    if (s_sh.test == 1 || strncmp(s_sh.words, "failed", 6) == 0) {
        rd__ckr_keep("soft", ckIn, s_sh.test == 1, "-");
    }
    stateNote();
    return s_sh.test == 1;
}
