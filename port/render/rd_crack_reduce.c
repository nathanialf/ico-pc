/* rd_crack_reduce.c: the crack fill inside the reduction above 1x (what,
 * where and why: rd_crack_reduce.h; docs/port/RENDER_POST.md, "Crack
 * filling above 1x").
 *
 *   rd__crack_reduce_class   a command after the fill's place (pure)
 *   rd__crack_reduce_scan    the frame's verdict before the store plan's walk
 *   rd__crack_reduce_claim   rd__crack_fill at the fog: the fill not armed
 *   rd__crack_reduce_at      the reduction's draw: the window, or today's
 *                            fill drawn there
 *   rd__crack_reduce_note, _twin, _group, _end   the window's draw
 *   rd__crack_reduce_selftest  the gate on the device (the file's end)
 *   rd__crack_reduce_cpu_at  crack_test.hlsli's crack_at in C */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_crack_reduce.h"
#include "rd_hold.h"
#include "rd_layer.h"
#include "rd_present_scene.h"
#include "rd_reduce_hw.h"
#include "rd_replay.h"
#include "rd_upscale.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_CR_WHY_COUNT] = {
    [RD_CR_WHY_NONE] = "the fill inside the reduction",
    [RD_CR_WHY_OFF] = "off (ICO_RD_CRACK_REDUCE=0, the build's RD_CRACK_REDUCE_DEFAULT 0, the "
                      "bench's variant or the loss ladder)",
    [RD_CR_WHY_TEST] = "no sprite_reduce_crack_ps module or its self-test not passed",
    [RD_CR_WHY_MODE] = "MSAA, the exact blend, a display layer, the present from SCENE, the "
                       "hold, a pass window or the border's strips",
    [RD_CR_WHY_READ] = "SCENE's colour read between list 7 and the reduction (the softening, a "
                       "snapshot, a post sprite)",
    [RD_CR_WHY_DRAW] = "a draw onto SCENE after list 7 neither opaque with its depth nor "
                       "translucent under the depth test",
    [RD_CR_WHY_AFTER] = "SCENE touched after the reduction",
    [RD_CR_WHY_NO_RED] = "no reduction from SCENE by the hardware sprite",
    [RD_CR_WHY_AT] = "the reduction's draw not of the window's form (today's fill drawn before "
                     "it)",
    [RD_CR_WHY_MISSED] = "the reduction drew another way (unfilled; the unit off for the run)",
};

const char *rd__crack_reduce_why_text(int why)
{
    return why >= 0 && why < RD_CR_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;
    long lost;
    int test; /* 0 not run, 1 passed, 2 failed or not run */
    char words[400];
    bool off; /* a missed reduction: held off for the run */
    bool said[RD_CR_WHY_COUNT], firstSaid;
    char stateSaid[560];
    uint64_t taken, seen;
    int lastWhy;
    /* the window */
    bool window, noted, bound;
    RhiTexture depth;
    float rx, ry;
} s_cr = {.env = -1};

/* the plan of this replay */
static struct {
    uint32_t replay;
    bool claim, keep;
    uint32_t ord;
} s_pl;

static struct {
    uint64_t taken, seen, why[RD_CR_WHY_COUNT];
} s_blk;

static int s_force = -1;

int rd__crack_reduce_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_CRACK_REDUCE"); /* the tests only: no config key */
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
    if (s_cr.lost > 0) {
        return false;
    }
    if (s_force >= 0) {
        return s_force == 1;
    }
    return s_cr.env >= 1 || (s_cr.env < 0 && RD_CRACK_REDUCE_DEFAULT);
}

static RhiShader module(void)
{
    return g_rd.noDual ? g_rd.fsNoDual[RD_FS_SPRITE_REDUCE_CRACK]
                       : g_rd.fs[RD_FS_SPRITE_REDUCE_CRACK];
}

bool rd__crack_reduce_on(void)
{
    return wanted() && module().id && s_cr.test == 1 && !s_cr.off && rd__reduce_hw_on();
}

static void stateNote(void)
{
    char line[sizeof(s_cr.stateSaid)];
    const char *how = s_cr.lost > 0             ? "the loss ladder (ICO_LOSS_ROW)"
                      : s_force == 0            ? "the bench's variant: off"
                      : s_force == 1            ? "the bench's variant: on"
                      : s_force == 2            ? "the bench's variant: the depth kept alone"
                      : s_cr.env == 0           ? "ICO_RD_CRACK_REDUCE=0"
                      : s_cr.env == 1           ? "ICO_RD_CRACK_REDUCE=1"
                      : s_cr.env == 2           ? "ICO_RD_CRACK_REDUCE=sabotage"
                      : RD_CRACK_REDUCE_DEFAULT ? "the build's default (a release candidate)"
                                                : "RD_CRACK_REDUCE_DEFAULT 0 (a release)";
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id) {
        snprintf(line, sizeof(line), "off (%s): no sprite_reduce_crack_ps module", how);
    } else if (s_cr.test == 1) {
        snprintf(line, sizeof(line), "on (%s; self-test %s)", how, s_cr.words);
    } else {
        snprintf(line, sizeof(line), "off until its self-test passes (%s; self-test %s)", how,
                 s_cr.words[0] ? s_cr.words : "not run yet");
    }
    if (strcmp(line, s_cr.stateSaid) != 0) {
        snprintf(s_cr.stateSaid, sizeof(s_cr.stateSaid), "%s", line);
        rd__log("crack reduce: the crack fill inside the reduction above 1x "
                "(sprite_reduce_crack_ps; today's fill pass where it refuses): %s",
                line);
    }
}

void rd__crack_reduce_force(int v)
{
    s_force = v < 0 ? -1 : v > 2 ? 2 : v;
    stateNote();
}

int rd__crack_reduce_test_state(const char **words)
{
    if (words) {
        *words = s_cr.words;
    }
    return s_cr.test;
}

void rd__crack_reduce_init(void)
{
    rd__crack_reduce_shutdown();
    const int force = s_force;
    memset(&s_cr, 0, sizeof(s_cr));
    memset(&s_pl, 0, sizeof(s_pl));
    s_force = force;
    s_cr.env = rd__crack_reduce_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_cr.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_cr.lost = s_cr.lost > 0 ? s_cr.lost : 0;
    /* made where it may be asked (the bench's variant included: a
     * release candidate runs the self-test for its row) */
    if (g_rd.hasDevice && (wanted() || RD_CRACK_REDUCE_DEFAULT || s_cr.env >= 1)) {
        if (rhi_limits()->dualSourceBlend) {
            if (ico_find_shader(RD_CRACK_REDUCE_NAME)) {
                g_rd.fs[RD_FS_SPRITE_REDUCE_CRACK] = rd__make_shader(RD_CRACK_REDUCE_NAME);
            }
        } else if (ico_find_shader(RD_CRACK_REDUCE_NAME_NODUAL)) {
            g_rd.fsNoDual[RD_FS_SPRITE_REDUCE_CRACK] = rd__make_shader(RD_CRACK_REDUCE_NAME_NODUAL);
        }
    }
    stateNote();
}

void rd__crack_reduce_shutdown(void)
{
    if (g_rd.hasDevice && g_rd.fs[RD_FS_SPRITE_REDUCE_CRACK].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_SPRITE_REDUCE_CRACK]);
    }
    if (g_rd.hasDevice && g_rd.fsNoDual[RD_FS_SPRITE_REDUCE_CRACK].id) {
        rhi_destroy_shader(g_rd.fsNoDual[RD_FS_SPRITE_REDUCE_CRACK]);
    }
    g_rd.fs[RD_FS_SPRITE_REDUCE_CRACK] = (RhiShader){0};
    g_rd.fsNoDual[RD_FS_SPRITE_REDUCE_CRACK] = (RhiShader){0};
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void counted(int why)
{
    s_cr.lastWhy = why;
    s_cr.seen++;
    blkAdd(&s_blk.seen, 1);
    blkAdd(&s_blk.why[why], 1);
    if (why == RD_CR_WHY_NONE) {
        s_cr.taken++;
        blkAdd(&s_blk.taken, 1);
    }
    if (why != RD_CR_WHY_OFF && !s_cr.said[why]) {
        s_cr.said[why] = true;
        rd__log("crack reduce: frame %u: %s (reported once for this reason)", g_rd.replayCounter,
                kWhy[why]);
    }
}

/* ------------------------------------------------------------- the plan */

int rd__crack_reduce_class(const RdCmd *c, const RdStateBlock *st, uint32_t scene, bool folded)
{
    if (c->type == RDC_NOP || c->type == RDC_OVERLAY_TEXT ||
        (c->type == RDC_SCREEN && g_rd.deferText && c->b[3] == RD_SCREEN_TEXT_QUADS)) {
        return RD_CR_CLASS_NONE;
    }
    if (c->type == RDC_CLEAR) {
        return c->u[0] == scene ? RD_CR_CLASS_OTHER : RD_CR_CLASS_NONE;
    }
    if (c->type == RDC_COPY || c->type == RDC_EXACT_BLEND) {
        return c->u[1] == scene   ? RD_CR_CLASS_READ
               : c->u[0] == scene ? RD_CR_CLASS_OTHER
                                  : RD_CR_CLASS_NONE;
    }
    const RdTexRec *t = st->ds.texEnabled ? rd__tex_rec(st->tex) : NULL;
    if (t && t->kind == RD_TEXKIND_TARGET && t->target == scene) {
        return RD_CR_CLASS_READ;
    }
    if (st->color != scene) {
        return RD_CR_CLASS_NONE;
    }
    if (folded) {
        return RD_CR_CLASS_FOLDED;
    }
    if (c->type == RDC_POST_STUB || c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_STRIP ||
        c->type == RDC_SHADOW_RESOLVE || c->type == RDC_WORLD_PRIMS) {
        return RD_CR_CLASS_OTHER;
    }
    if (c->type != RDC_SCREEN && c->type != RDC_MESH && c->type != RDC_SKINNED &&
        c->type != RDC_GRID && c->type != RDC_PARTICLES) {
        return RD_CR_CLASS_OTHER;
    }
    const RdDrawState *d = &st->ds;
    const bool zt = d->test.zte && d->test.ztst != RD_ZTST_ALWAYS;
    const bool keep =
        !d->test.ate || d->test.atst == RD_ATST_ALWAYS || d->test.afail == RD_AFAIL_KEEP;
    if (!d->abe && d->zwrite == RD_ZWRITE_ON && d->colorMask == 0xFu && d->fbmsk == 0 && keep) {
        return RD_CR_CLASS_OPAQUE;
    }
    if (d->abe && d->zwrite == RD_ZWRITE_OFF && zt) {
        return RD_CR_CLASS_TRANSLUCENT;
    }
    return RD_CR_CLASS_OTHER;
}

static int modeWhy(void)
{
    if (rd_aa_samples(rd__aa_mode()) > 1u || g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__uber_on() ||
        rd__upscale_point_on() || rd__layer_active() || rd__present_scene_on() ||
        rd__hold_active() || g_rdWin.first || (rd__border_open() && !rd__frame_cropped())) {
        return RD_CR_WHY_MODE;
    }
    return RD_CR_WHY_NONE;
}

/* the reduction from SCENE by the hardware sprite at c under st */
static bool isReduction(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, uint32_t scene)
{
    if (c->type != RDC_POST_STUB || c->b[0] != RD_POST_REDUCTION || st->color == scene ||
        !st->ds.texEnabled || (uint64_t)c->u[1] + sizeof(RdPostRec) > f->payloadSize) {
        return false;
    }
    const RdTexRec *t = rd__tex_rec(st->tex);
    if (!t || t->kind != RD_TEXKIND_TARGET || t->target != scene) {
        return false;
    }
    RdPostRec p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    return rd__blur_screen_fallback(RD_POST_REDUCTION, &p, st) != ~0u;
}

void rd__crack_reduce_scan(const RdFrame *f, int keep)
{
    memset(&s_pl, 0, sizeof(s_pl));
    s_pl.replay = g_rd.replayCounter;
    f = rd__vis_source(f);
    const bool on = rd__crack_reduce_on(), price = s_force == 2;
    if (!f || (!on && !price) || rd__pipeline_gathering()) {
        return;
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const RdTargetRec *sc = rd__target_rec(scene);
    if (!sc || !(sc->sx > 1.0f || sc->sy > 1.0f) || g_rd.settings.preset != RD_PRESET_ENHANCED) {
        return; /* no fill to move: not counted */
    }
    int why = on ? modeWhy() : RD_CR_WHY_NONE;
    RdStateBlock st = f->startState;
    uint32_t ord = 0, red = 0;
    bool found = false;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++, ord++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (found) {
                if (why == RD_CR_WHY_NONE &&
                    rd__crack_reduce_class(c, &st, scene, false) != RD_CR_CLASS_NONE) {
                    why = RD_CR_WHY_AFTER;
                }
                continue;
            }
            if (isReduction(f, c, &st, scene)) {
                found = true;
                red = ord;
                continue;
            }
            if (l < RD_CRACK_LATE_LIST || why != RD_CR_WHY_NONE) {
                continue;
            }
            const int k = rd__crack_reduce_class(c, &st, scene, rd__fades_fold_skip(ord));
            if (k == RD_CR_CLASS_READ) {
                why = RD_CR_WHY_READ;
            } else if (k == RD_CR_CLASS_OTHER) {
                why = RD_CR_WHY_DRAW;
            }
        }
    }
    if (!found) {
        why = RD_CR_WHY_NO_RED;
    }
    s_pl.ord = red;
    s_pl.keep = found && (price || why == RD_CR_WHY_NONE);
    s_pl.claim = on && found && why == RD_CR_WHY_NONE;
    if (on) {
        s_cr.lastWhy = why; /* counted at the fog's claim or at the reduction */
    }
}

bool rd__crack_reduce_keeps(void)
{
    return s_pl.replay == g_rd.replayCounter && s_pl.keep;
}

bool rd__crack_reduce_keep_at(uint32_t ord)
{
    return rd__crack_reduce_keeps() && ord == s_pl.ord;
}

bool rd__crack_reduce_claim(void)
{
    if (s_pl.replay != g_rd.replayCounter) {
        return false;
    }
    if (!rd__crack_reduce_on()) {
        if (s_cr.env >= 0 || s_force >= 0 || RD_CRACK_REDUCE_DEFAULT) {
            counted(wanted() ? RD_CR_WHY_TEST : RD_CR_WHY_OFF);
        }
        return false;
    }
    if (!s_pl.claim) {
        counted(s_cr.lastWhy != RD_CR_WHY_NONE ? s_cr.lastWhy : RD_CR_WHY_NO_RED);
        return false;
    }
    return true; /* counted at the reduction */
}

/* ------------------------------------------------------------- the walk */

void rd__crack_reduce_at(Replay *r)
{
    s_cr.window = s_cr.noted = s_cr.bound = false;
    if (!s_pl.claim || s_pl.replay != g_rd.replayCounter) {
        return;
    }
    s_pl.claim = false; /* once a replay */
    RdTargetRec *tc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const RdDrawState *d = &r->st.ds;
    const RdTexRec *t = d->texEnabled ? rd__tex_rec(r->st.tex) : NULL;
    const bool ok = tc && t && t->kind == RD_TEXKIND_TARGET && tc == rd__target_rec(t->target) &&
                    tc->withDepth && tc->depth.id && tc->depthSampled && r->a1xGs &&
                    rd__crack_reduce_on() && d->test.date == RD_DATE_OFF &&
                    d->magFilter == RD_FILTER_LINEAR && d->minFilter == RD_FILTER_LINEAR &&
                    d->wrap.s == RD_WRAP_CLAMP && d->wrap.t == RD_WRAP_CLAMP &&
                    g_rd.passSamples <= 1u;
    if (!ok) {
        counted(RD_CR_WHY_AT);
        rd__crack_fill_before_reduction(r); /* today's fill now, before the reduction */
        return;
    }
    rd__replay_end_pass(r);
    rd__transition(rd__replay_cl(), tc->depth, &tc->depthState, RHI_STATE_DEPTH_READ);
    s_cr.window = true;
    s_cr.depth = tc->depth;
    s_cr.rx = (float)rd__crack_fill_reach(tc->sx);
    s_cr.ry = (float)rd__crack_fill_reach(tc->sy);
}

void rd__crack_reduce_note(const RdPipeKeyInt *key, IcoDrawCB *cb)
{
    if (!s_cr.window || !key || !cb || !rd__reduce_hw_pending(key)) {
        return;
    }
    cb->param[0] = s_cr.rx;
    cb->param[1] = s_cr.ry;
    cb->param[2] = 1.0f / (float)RD_CRACK_BEHIND;
    cb->param[3] = 0.0f;
    s_cr.noted = true;
}

RdPipeKeyInt rd__crack_reduce_twin(const RdPipeKeyInt *twin)
{
    RdPipeKeyInt k = *twin;
    if (s_cr.window && s_cr.noted) {
        k.fs = RD_FS_SPRITE_REDUCE_CRACK;
        if (rd__get_pipeline(&k).id) {
            s_cr.bound = true;
            return k;
        }
        k.fs = twin->fs;
    }
    return k;
}

RhiBindGroup rd__crack_reduce_group(RhiTexture t, RhiSampler s, RhiTexture date)
{
    if (!s_cr.window || date.id != g_rd.dummy.id) {
        return rd__tex_group_date(t, s, date);
    }
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = s;
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = s_cr.depth;
    b[2].aspect = RHI_ASPECT_DEPTH;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

void rd__crack_reduce_end(void)
{
    if (!s_cr.window) {
        return;
    }
    s_cr.window = false;
    if (s_cr.bound) {
        counted(RD_CR_WHY_NONE);
        if (!s_cr.firstSaid) {
            s_cr.firstSaid = true;
            rd__log("crack reduce: frame %u: the crack fill inside the reduction "
                    "(sprite_reduce_crack_ps; no fill pass; reported once)",
                    g_rd.replayCounter);
        }
        return;
    }
    counted(RD_CR_WHY_MISSED);
    s_cr.off = true;
    stateNote();
}

void rd__crack_reduce_counts(uint64_t *taken, uint64_t *seen, int *lastWhy)
{
    *taken = s_cr.taken;
    *seen = s_cr.seen;
    *lastWhy = s_cr.lastWhy;
}

void rd__crack_reduce_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_CR_WHY_COUNT];
    for (int i = 0; i < RD_CR_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0) {
        return;
    }
    char why[1024] = "";
    size_t at = 0;
    for (int i = 1; i < RD_CR_WHY_COUNT; i++) {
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
            "window: crack reduce: %llu frames with the crack fill inside the reduction of %llu "
            "above 1x, %llu with today's fill%s%s\n",
            (unsigned long long)taken, (unsigned long long)seen, (unsigned long long)(seen - taken),
            why, at ? ")" : "");
}

/* ------------------------------------------------------- crack_at in C */

static float cpuDepth(const float *z, int w, int h, int x, int y)
{
    return x >= 0 && y >= 0 && x < w && y < h ? z[(size_t)y * (size_t)w + (size_t)x] : 0.0f;
}

static bool cpuFront(float dq, float dp, float share)
{
    return dq > 0.0f && dq - dp > dq * share;
}

static int cpuEnd(const float *z, int w, int h, int x, int y, int sx, int sy, int reach, float dp,
                  float share, float *d)
{
    int found = 0;
    *d = 0.0f;
    for (int k = 3; k >= 1; k--) {
        if (k <= reach) {
            const float dk = cpuDepth(z, w, h, x + sx * k, y + sy * k);
            if (cpuFront(dk, dp, share)) {
                found = k;
                *d = dk;
            }
        }
    }
    return found;
}

static bool cpuBehind(const float *z, int w, int h, int x, int y, int sx, int sy, int a, int b,
                      float da, float db, float dp, float share)
{
    const float drop = fminf(da, db) - dp;
    if (fabsf(da - db) > 0.5f * drop) {
        return false;
    }
    const float ea = da + (da - cpuDepth(z, w, h, x - sx * (a + 1), y - sy * (a + 1))) * (float)a;
    const float eb = db + (db - cpuDepth(z, w, h, x + sx * (b + 1), y + sy * (b + 1))) * (float)b;
    const float e = fminf(ea, eb);
    return e - dp > e * share;
}

bool rd__crack_reduce_cpu_at(const float *z, int w, int h, int x, int y, int rx, int ry,
                             float share, int *fx, int *fy)
{
    *fx = x;
    *fy = y;
    const float dp = cpuDepth(z, w, h, x, y);
    int run = 4;
    float da, db;
    const int l = cpuEnd(z, w, h, x, y, -1, 0, rx, dp, share, &da);
    const int r = cpuEnd(z, w, h, x, y, 1, 0, rx, dp, share, &db);
    if (l > 0 && r > 0 && l + r - 1 <= rx &&
        (dp == 0.0f || cpuBehind(z, w, h, x, y, 1, 0, l, r, da, db, dp, share))) {
        run = l + r - 1;
        *fx = x + (l <= r ? -l : r);
        *fy = y;
    }
    const int u = cpuEnd(z, w, h, x, y, 0, -1, ry, dp, share, &da);
    const int d = cpuEnd(z, w, h, x, y, 0, 1, ry, dp, share, &db);
    if (u > 0 && d > 0 && u + d - 1 <= ry && u + d - 1 < run &&
        (dp == 0.0f || cpuBehind(z, w, h, x, y, 0, 1, u, d, da, db, dp, share))) {
        run = u + d - 1;
        *fx = x;
        *fy = y + (u <= d ? -u : d);
    }
    return run <= 3;
}

/* ------------------------------------------------------------ the self-test
 * sprite_reduce_crack_ps over a random source and a depth with runs behind
 * their ends against sprite_reduce_ps over the source the CPU filled
 * (rd_crack_reduce.h says the cases) */
typedef struct CrCase {
    const char *name;
    uint32_t sw, sh;   /* the source's texels */
    uint32_t tw, th;   /* the target's */
    uint32_t gsW, gsH; /* the GS frame */
    float ssx, ssy;    /* the source's scale */
    float tsx, tsy;    /* the target's */
    int32_t dx;        /* the sample's whole-texel offset */
    int tol;           /* levels allowed */
} CrCase;

static uint32_t crHash(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return x;
}

/* f, a value the half format holds exactly (0 or a normal number), as half bits */
static uint16_t crHalf(float f)
{
    if (f == 0.0f) {
        return 0;
    }
    uint32_t b;
    memcpy(&b, &f, sizeof(b));
    const uint32_t e = ((b >> 23) & 0xFFu) - 127u + 15u;
    return (uint16_t)(((b >> 16) & 0x8000u) | (e << 10) | ((b >> 13) & 0x3FFu));
}

/* the depth: two surfaces in a checker of 37 x 23 texels (a step below the
 * share), runs of 1 to 4 texels unwritten or at a backdrop along every
 * 13th row and every 17th column */
static void crDepth(const CrCase *c, float *z)
{
    for (uint32_t y = 0; y < c->sh; y++) {
        for (uint32_t x = 0; x < c->sw; x++) {
            z[(size_t)y * c->sw + x] = ((x / 37u + y / 23u) & 1u) ? 0.7578125f : 0.75f;
        }
    }
    for (uint32_t y = 2; y < c->sh; y += 13u) {
        for (uint32_t x = 3; x + 5u < c->sw; x += 11u) {
            const uint32_t h = crHash(y * c->sw + x, 3u);
            const uint32_t n = 1u + h % 4u;
            for (uint32_t k = 0; k < n; k++) {
                z[(size_t)y * c->sw + x + k] = (h & 16u) ? 0.25f : 0.0f;
            }
        }
    }
    for (uint32_t x = 5; x < c->sw; x += 17u) {
        for (uint32_t y = 7; y + 5u < c->sh; y += 19u) {
            const uint32_t h = crHash(x * c->sh + y, 4u);
            const uint32_t n = 1u + h % 4u;
            for (uint32_t k = 0; k < n; k++) {
                z[(size_t)(y + k) * c->sw + x] = (h & 16u) ? 0.25f : 0.0f;
            }
        }
    }
}

static void crCb(IcoDrawCB *cb, int band, const CrCase *c)
{
    memset(cb, 0, sizeof(*cb));
    static const uint8_t kCol[2][4] = {{128, 128, 128, 128}, {150, 90, 200, 77}};
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kCol[band][k];
    }
    cb->mode[0] = band == 0 ? (ICO_DF_TEXTURED | ICO_DF_TCC_RGBA)
                            : (ICO_DF_TEXTURED | ICO_DF_DECAL | ICO_DF_FBA | ICO_DF_NEAREST);
    cb->tex[0] = (float)c->sw;
    cb->tex[1] = (float)c->sh;
    cb->tex[2] = 1.0f / (float)c->sw;
    cb->tex[3] = 1.0f / (float)c->sh;
    cb->scale[0] = c->ssx;
    cb->scale[1] = c->ssy;
}

static void crVerts(const CrCase *c, IcoSpriteVertex v[6])
{
    const uint32_t ox = 2048u - (c->gsW >> 1), oy = 2048u - (c->gsH >> 1);
    const uint16_t x0 = (uint16_t)(16u * ox), y0 = (uint16_t)(16u * oy);
    const uint16_t x1 = (uint16_t)(16u * (ox + c->gsW)), y1 = (uint16_t)(16u * (oy + c->gsH));
    const float u0 = (float)c->dx, v0 = 0.0f;
    const float u1 = (float)c->gsW * c->ssx + (float)c->dx, v1 = (float)c->gsH * c->ssy;
    const uint16_t px[6] = {x0, x1, x0, x1, x1, x0};
    const uint16_t py[6] = {y0, y0, y1, y0, y1, y1};
    const float pu[6] = {u0, u1, u0, u1, u1, u0};
    const float pv[6] = {v0, v0, v1, v0, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = v[i].rgba[3] = 0x80u;
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

static int crPasses(RdDrawPass out[4])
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

typedef RdCrRun CrRun;

void rd__crack_reduce_compare(const uint8_t *want, uint32_t wantPitch, const uint8_t *got,
                              uint32_t gotPitch, uint32_t w, uint32_t h, int tol, RdCrRun *o)
{
    o->bad = -1;
    o->worst = 0;
    o->over = o->overOne = o->drawnWant = o->drawnGot = 0;
    memset(o->got, 0, sizeof(o->got));
    memset(o->want, 0, sizeof(o->want));
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *pw = want + (size_t)y * wantPitch + (size_t)x * 4u;
            const uint8_t *pg = got + (size_t)y * gotPitch + (size_t)x * 4u;
            o->drawnWant += (pw[0] | pw[1] | pw[2] | pw[3]) != 0;
            o->drawnGot += (pg[0] | pg[1] | pg[2] | pg[3]) != 0;
            int d = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int v = abs((int)pg[ch] - (int)pw[ch]);
                d = v > d ? v : d;
            }
            o->worst = d > o->worst ? d : o->worst;
            o->overOne += d > 1;
            if (d <= tol) {
                continue;
            }
            o->over++;
            if (o->bad < 0) {
                o->bad = (int)(y * w + x);
                memcpy(o->want, pw, 4);
                memcpy(o->got, pg, 4);
            }
        }
    }
}

int rd__crack_reduce_judge(const RdCrRun *o, const char *name, uint32_t tw, int tol, bool sabotage,
                           char *words, size_t n)
{
    const char *sab = sabotage ? " (ICO_RD_CRACK_REDUCE=sabotage)" : "";
    if (o->why) {
        snprintf(words, n, "not run: %s, case %s", o->why, name);
    } else if (o->cracks == 0 || o->moved == 0) {
        snprintf(words, n,
                 "not run: case %s: the reference compares nothing (%llu crack texels on the "
                 "CPU, %llu texels today's fill changed on the device)",
                 name, (unsigned long long)o->cracks, (unsigned long long)o->moved);
    } else if (o->drawnWant == 0 || o->drawnGot == 0) {
        snprintf(words, n,
                 "not run: case %s: a picture read back all zero (%llu of %llu pixels drawn by "
                 "sprite_reduce_ps, %llu by sprite_reduce_crack_ps): a draw did not happen%s",
                 name, (unsigned long long)o->drawnWant, (unsigned long long)o->texels,
                 (unsigned long long)o->drawnGot, sab);
    } else if (o->bad >= 0) {
        snprintf(words, n,
                 "failed at pixel %d (%u, %u) of case %s: sprite_reduce_crack_ps drew "
                 "%02X%02X%02X%02X where today's fill and reduction draw %02X%02X%02X%02X; %llu "
                 "pixels over %d levels of %llu, the largest by %d%s",
                 o->bad, tw ? (uint32_t)o->bad % tw : 0u, tw ? (uint32_t)o->bad / tw : 0u, name,
                 o->got[0], o->got[1], o->got[2], o->got[3], o->want[0], o->want[1], o->want[2],
                 o->want[3], (unsigned long long)o->over, tol, (unsigned long long)o->texels,
                 o->worst, sab);
    } else {
        return 1;
    }
    return 2;
}

/* t1 (and its sampler of filter f) and t2 in the textures' group */
static RhiBindGroup crGroup(RhiTexture t, RhiTexture t2, RdFilter f)
{
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(f, f, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = t2;
    return rd__replay_bind_group(g_rd.layoutTex, b, 3);
}

/* blit.hlsl crack_fill_ps's mode word, bit 0 COPY (rd_crack_fill.c
 * CRACK_MODE_COPY): a texel that is no crack takes its own snapshot texel,
 * so the fill writes every texel of its target; neither EARLY nor GATHER,
 * the test's full path */
#define CR_FILL_COPY 1u

/* today's fill on the device: the source's copy src (the snapshot, t1) and
 * the depth zt (t2) into the target fill (a pass over it begun by the
 * caller), as rd_crack_fill.c fullscreenAt draws it: crack_fill_ps, the
 * reach rx x ry, the share, no column offset */
static const char *crFill(RhiCommandList cl, const CrCase *c, RhiTexture src, RhiTexture zt, int rx,
                          int ry, float share)
{
    const RdPipeKeyInt k = rd__crack_fill_key(RD_CRACK_KEY_FILL);
    const RhiPipeline pipe = g_rd.fs[RD_FS_CRACK_FILL].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (!pipe.id) {
        return "today's fill's pipeline missing";
    }
    const RhiBindGroup g = crGroup(src, zt, RD_FILTER_NEAREST);
    const RdUniform fu = rd__frame_group(c->sw, c->sh, 0.0f, 0.0f);
    if (!g.id || !fu.group.id) {
        return "no bind group";
    }
    const RhiViewport vp = {0.0f, 0.0f, (float)c->sw, (float)c->sh, 0.0f, 1.0f};
    const RhiRect sc = {0, 0, c->sw, c->sh};
    rhi_cmd_set_viewport(cl, &vp);
    rhi_cmd_set_scissor(cl, &sc);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.param[0] = (float)rx;
    cb.param[1] = (float)ry;
    cb.param[2] = share;
    cb.mode[0] = CR_FILL_COPY;
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, fu);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_draw(cl, 3, 0, 1);
    return NULL;
}

/* One case on the device: the source (random RGBA8) into src[0], the depth
 * into zt; today's path, crack_fill_ps over src[0] into src[1] and
 * sprite_reduce_ps over src[1] into dst[0]; the entry, sprite_reduce_crack_ps
 * over src[0] and zt into dst[1]; both read back and compared, and src[1]
 * read back for the texels today's fill changed and those where it and the
 * CPU's fill differ */
static void crRun(const CrCase *c, bool sabotage, CrRun *o)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t pitch = (c->sw * 4u + a - 1u) / a * a;
    const uint32_t zpitch = (c->sw * 8u + a - 1u) / a * a;
    const uint64_t bytes = (uint64_t)pitch * c->sh;
    const uint64_t up0 = bytes, upBytes = up0 + (uint64_t)zpitch * c->sh;
    const size_t texels = (size_t)c->sw * c->sh;
    RhiTexture src[2], dst[2];
    src[0] = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd crack reduce test source", 0});
    src[1] = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd crack reduce test filled", 0});
    RhiTexture zt = rhi_create_texture(&(RhiTextureDesc){c->sw, c->sh, 1, RHI_FMT_RGBA16F,
                                                         RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                         "rd crack reduce test depth", 0});
    for (int k = 0; k < 2; k++) {
        dst[k] = rhi_create_texture(
            &(RhiTextureDesc){c->tw, c->th, 1, fmt, usage, "rd crack reduce test", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){upBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd crack reduce test"});
    RhiBuffer vb = rhi_create_buffer(&(RhiBufferDesc){6u * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                                      RHI_MEM_UPLOAD, "rd crack reduce corners"});
    float *z = (float *)malloc(texels * sizeof(float));
    /* the source and the CPU's fill of it, 4 bytes a texel, rows packed */
    uint8_t *host = (uint8_t *)malloc(texels * 8u);
    const size_t backSize = (size_t)(c->tw * 4u + 1024u) * c->th + 4096u;
    const size_t fillSize = (size_t)(c->sw * 4u + 1024u) * c->sh + 4096u;
    uint8_t *back[3] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize),
                        (uint8_t *)malloc(fillSize)};
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    RdDrawPass dp[4];
    const int np = crPasses(dp);
    memset(o, 0, sizeof(*o));
    o->bad = -1;
    if (!src[0].id || !src[1].id || !zt.id || !dst[0].id || !dst[1].id || !m || !vm || !z ||
        !host || !back[0] || !back[1] || !back[2]) {
        o->why = "no memory for its textures";
    } else if (np <= 0) {
        o->why = "the screen planner gave no pass";
    }
    if (!o->why) {
        crVerts(c, vm);
        rhi_unmap_buffer(vb);
        vm = NULL;
        crDepth(c, z);
        const int rx = (int)rd__crack_fill_reach(c->ssx), ry = (int)rd__crack_fill_reach(c->ssy);
        const float share = 1.0f / (float)RD_CRACK_BEHIND;
        uint8_t *const srcPx = host, *const cpuPx = host + texels * 4u;
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                srcPx[(size_t)y * c->sw * 4u + x] = (uint8_t)(crHash(y * c->sw * 4u + x, 1u) >> 24);
            }
            memcpy(m + (size_t)y * pitch, srcPx + (size_t)y * c->sw * 4u, (size_t)c->sw * 4u);
            for (uint32_t x = 0; x < c->sw; x++) {
                const uint16_t hz = crHalf(z[(size_t)y * c->sw + x]);
                uint16_t px[4] = {hz, 0, 0, 0x3C00u};
                memcpy(m + up0 + (size_t)y * zpitch + x * 8u, px, 8);
            }
        }
        /* the CPU's fill: the crack texels it finds, and the picture the
         * device's fill is said against (not judged by) */
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw; x++) {
                int fx, fy;
                const bool hit = rd__crack_reduce_cpu_at(z, (int)c->sw, (int)c->sh, (int)x, (int)y,
                                                         rx, ry, share, &fx, &fy);
                o->cracks += hit;
                memcpy(cpuPx + ((size_t)y * c->sw + x) * 4u,
                       srcPx + ((size_t)fy * c->sw + (size_t)fx) * 4u, 4);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
        } else {
            rd__upload_textures(cl);
            RhiState ss[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED}, zs = RHI_STATE_UNDEFINED;
            RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
            rd__transition(cl, src[0], &ss[0], RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, pitch, src[0], 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src[0], &ss[0], RHI_STATE_SHADER_READ);
            rd__transition(cl, zt, &zs, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, up0, zpitch, zt, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, zt, &zs, RHI_STATE_SHADER_READ);
            /* today's fill: src[0] (and the depth) into src[1], every texel */
            rd__transition(cl, src[1], &ss[1], RHI_STATE_RENDER_TARGET);
            RhiRenderPassDesc fp;
            memset(&fp, 0, sizeof(fp));
            fp.color[0].texture = src[1];
            fp.color[0].load = RHI_LOAD_CLEAR; /* COPY writes every texel */
            fp.color[0].store = RHI_STORE_STORE;
            fp.colorCount = 1;
            fp.width = c->sw;
            fp.height = c->sh;
            rhi_cmd_begin_render_pass(cl, &fp);
            o->why = crFill(cl, c, src[0], zt, rx, ry, share);
            rhi_cmd_end_render_pass(cl);
            rd__transition(cl, src[1], &ss[1], RHI_STATE_SHADER_READ);
            const RdUniform frame = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, c->tsx, c->tsy);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->tw, (float)c->th, 0.0f, 1.0f};
            const RhiBindGroup g[2] = {crGroup(src[1], g_rd.dummy, RD_FILTER_LINEAR),
                                       crGroup(src[0], zt, RD_FILTER_LINEAR)};
            if (!o->why && (!g[0].id || !g[1].id || !frame.group.id)) {
                o->why = "no bind group";
            }
            for (int k = 0; k < 2 && !o->why; k++) {
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_RENDER_TARGET);
                RhiRenderPassDesc p;
                memset(&p, 0, sizeof(p));
                p.color[0].texture = dst[k];
                p.color[0].load = RHI_LOAD_CLEAR;
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->tw;
                p.height = c->th;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                rhi_cmd_set_vertex_buffer(cl, 0, vb, 0);
                for (int band = 0; band < 2 && !o->why; band++) {
                    const uint32_t y0 = c->th * (uint32_t)band / 2u;
                    const uint32_t y1 = c->th * (uint32_t)(band + 1) / 2u;
                    const RhiRect sc = {0, (int32_t)y0, c->tw, y1 - y0};
                    rhi_cmd_set_scissor(cl, &sc);
                    for (int j = 0; j < np && !o->why; j++) {
                        IcoDrawCB cb;
                        crCb(&cb, band, c);
                        cb.mode[0] |= dp[j].flags & ((uint32_t)ICO_DF_NODUAL_FACTOR |
                                                     (uint32_t)ICO_DF_NODUAL_ALPHA_PASS);
                        RdPipeKeyInt key = rd__reduce_hw_twin(&dp[j].key);
                        if (k == 1) {
                            key.fs = RD_FS_SPRITE_REDUCE_CRACK;
                            cb.param[0] = sabotage ? 0.0f : (float)rx;
                            cb.param[1] = sabotage ? 0.0f : (float)ry;
                            cb.param[2] = share;
                        }
                        const RhiPipeline pg = rd__get_pipeline(&key);
                        if (!pg.id) {
                            o->why = "its pipelines missing";
                            break;
                        }
                        rd__set_pipeline(cl, pg, &key);
                        rd__bind_uniform(cl, 0, frame);
                        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                        rhi_cmd_set_bind_group(cl, 2, g[k]);
                        rhi_cmd_draw(cl, 6, 0, 1);
                    }
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, dst[k], &ds[k], RHI_STATE_COPY_SRC);
            }
            rd__transition(cl, src[1], &ss[1], RHI_STATE_COPY_SRC);
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
        }
        uint32_t rp[3] = {0, 0, 0};
        for (int k = 0; k < 3 && !o->why; k++) {
            const RhiTexture t = k < 2 ? dst[k] : src[1];
            const uint32_t w = k < 2 ? c->tw : c->sw, h = k < 2 ? c->th : c->sh;
            const size_t cap = k < 2 ? backSize : fillSize;
            if (!rhi_readback_texture(t, RHI_ASPECT_COLOR, back[k], cap, &rp[k]) ||
                rp[k] < w * 4u || (size_t)rp[k] * h > cap) {
                o->why = "its readback failed";
            }
        }
        if (!o->why) {
            for (uint32_t y = 0; y < c->sh; y++) {
                for (uint32_t x = 0; x < c->sw; x++) {
                    const uint8_t *f = back[2] + (size_t)y * rp[2] + (size_t)x * 4u;
                    const size_t i = ((size_t)y * c->sw + x) * 4u;
                    o->moved += memcmp(f, srcPx + i, 4) != 0;
                    o->cpuApart += memcmp(f, cpuPx + i, 4) != 0;
                }
            }
            o->texels = (uint64_t)c->tw * c->th;
            rd__crack_reduce_compare(back[0], rp[0], back[1], rp[1], c->tw, c->th, c->tol, o);
        }
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    for (int k = 0; k < 2; k++) {
        if (src[k].id) {
            rhi_destroy_texture(src[k]);
        }
        if (dst[k].id) {
            rhi_destroy_texture(dst[k]);
        }
    }
    if (zt.id) {
        rhi_destroy_texture(zt);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    free(z);
    free(host);
    for (int k = 0; k < 3; k++) {
        free(back[k]);
    }
}

bool rd__crack_reduce_selftest(void)
{
    s_cr.test = 0;
    s_cr.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    s_cr.test = 2;
    if (rd__reduce_hw_test_state(NULL) != 1) {
        snprintf(s_cr.words, sizeof(s_cr.words), "not run: sprite_reduce_ps's has not passed");
        stateNote();
        return false;
    }
    /* the levels: rd_crack_reduce.h (RD_CR_LEVELS_*), never above the bound */
    _Static_assert(RD_CR_LEVELS_ONE <= RD_CR_LEVELS_MAX && RD_CR_LEVELS_SCALED <= RD_CR_LEVELS_MAX,
                   "the crack reduce self-test's levels above the owner's bound");
    static const CrCase cases[2] = {
        {"pixel (2366x1080, 1:1)", 2366, 1080, 2366, 1080, 842, 448, 2.812f, 2.411f, 2.812f, 2.411f,
         1, RD_CR_LEVELS_ONE},
        {"4.75 into 2x (640x448)", 1520, 1064, 640, 448, 320, 224, 4.75f, 4.75f, 2.0f, 2.0f, 0,
         RD_CR_LEVELS_SCALED},
    };
    /* each case judged on its own: it ran, the CPU found cracks, today's
     * fill changed texels on the device, both pictures were drawn, and every
     * pixel within the case's levels of today's fill and reduction */
    const bool sabotage = s_cr.env == 2;
    uint64_t texels = 0, cracks = 0, moved = 0, cpuApart = 0, overOne[2] = {0, 0};
    int verdict = 1, worst[2] = {0, 0};
    for (uint32_t i = 0; i < 2u && verdict == 1; i++) {
        CrRun o;
        crRun(&cases[i], sabotage, &o);
        verdict = rd__crack_reduce_judge(&o, cases[i].name, cases[i].tw, cases[i].tol, sabotage,
                                         s_cr.words, sizeof(s_cr.words));
        texels += o.texels;
        cracks += o.cracks;
        moved += o.moved;
        cpuApart += o.cpuApart;
        worst[i] = o.worst;
        overOne[i] = o.overOne;
    }
    if (verdict == 1) {
        s_cr.test = 1;
        snprintf(s_cr.words, sizeof(s_cr.words),
                 "passed: %llu pixels over %llu crack texels the CPU found (%llu changed by "
                 "today's fill on the device, %llu where it and the CPU's fill differ), against "
                 "today's fill and reduction the Pixel's 1:1 within %d levels (%llu pixels over 1, "
                 "the largest %d), 4.75 into 2x within %d (%llu over 1, the largest %d)",
                 (unsigned long long)texels, (unsigned long long)cracks, (unsigned long long)moved,
                 (unsigned long long)cpuApart, RD_CR_LEVELS_ONE, (unsigned long long)overOne[0],
                 worst[0], RD_CR_LEVELS_SCALED, (unsigned long long)overOne[1], worst[1]);
    }
    rd__log("crack reduce: self-test: %s", s_cr.words);
    stateNote();
    return s_cr.test == 1;
}
