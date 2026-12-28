/* rd_aura_local.c: the aura's paste on the local read by a straight-line entry
 * (rd_aura_local.h says what and why). */
#include "rd_aura_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_frame.h"
#include "rd_aura_paste.h"
#include "rd_check_kept.h"
#include "rd_fx_box.h" /* rd__fx_box_rest: the rects beside the inside */
#include "rd_fx_straight.h"
#include "rd_mblur_spec.h" /* rd__mblur_spec_general_key: the paste's state is the same */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_AL_WHY_COUNT] = {
    [RD_AL_WHY_NONE] = "-",
    [RD_AL_WHY_OFF] = "off",
    [RD_AL_WHY_TEST] = "its self-test has not passed",
    [RD_AL_WHY_KEY] = "another pipeline state, or a multisampled pass",
    [RD_AL_WHY_FORM] = "a form the entry does not hold",
    [RD_AL_WHY_SCALE] = "SCENE at 1x (the entry is for a scale above it)",
    [RD_AL_WHY_VIEW] = "a view of SCENE the entry does not take",
    [RD_AL_WHY_INSIDE] = "no texel with every tap inside the source",
    [RD_AL_WHY_PIPE] = "its pipeline not made",
};

const char *rd__aura_local_why_text(int why)
{
    return why >= 0 && why < RD_AL_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env; /* -1 unset, 0, 1, 2 sabotage */
    bool lost;
    int test;
    char words[200];
    bool inSelftest, selfOn, sabotageNow, firstSaid;
    bool said[RD_AL_WHY_COUNT];
    RdAuraLocalCounts run;
} s_al = {.env = -1, .test = -1};

static int s_force = -1;        /* the tests' arm */
static RdAuraLocalCounts s_blk; /* the 10 s line's (the window's thread clears it) */

static bool asked(void)
{
    return s_al.env != 0 && !(s_al.env < 0 && s_al.lost);
}

static bool localHere(void)
{
    return g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id;
}

void rd__aura_local_force(int form)
{
    s_force = form;
}

bool rd__aura_local_on(void)
{
    if (s_al.inSelftest) {
        return s_al.selfOn;
    }
    return asked() && s_al.test == 1 && g_rd.fs[RD_FS_AURA_LOCAL].id != 0;
}

int rd__aura_local_test_state(const char **words)
{
    if (words) {
        *words = s_al.words[0] ? s_al.words : "not run";
    }
    return s_al.test;
}

void rd__aura_local_init(void)
{
    rd__aura_local_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_al, 0, sizeof(s_al));
    memset(&s_blk, 0, sizeof(s_blk));
    s_al.test = -1;
    const char *e = getenv("ICO_RD_AURA_LOCAL"); /* the tests' word: no config key */
    s_al.env = !e || !e[0] ? -1 : strcmp(e, "sabotage") == 0 ? 2 : e[0] == '0' ? 0 : 1;
    const char *row = getenv("ICO_LOSS_ROW"); /* a start after a lost one */
    s_al.lost = row && strtol(row, NULL, 10) > 0;
    /* the module is made by the self-test */
}

void rd__aura_local_shutdown(void)
{
    if (g_rd.fs[RD_FS_AURA_LOCAL].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_AURA_LOCAL]);
    }
    g_rd.fs[RD_FS_AURA_LOCAL] = (RhiShader){0};
}

static RdPipeKeyInt auraLocalKeyOf(int fs)
{
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    k.fs = (uint8_t)fs;
    return k;
}

uint32_t rd__aura_local_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!rd__aura_local_on()) {
        return n;
    }
    const RdPipeKeyInt k = auraLocalKeyOf(RD_FS_AURA_LOCAL);
    return rd__add_pipe_key(out, max, n, &k);
}

static void add(uint64_t *run, uint64_t *blk, uint64_t n)
{
    *run += n;
    __atomic_fetch_add(blk, n, __ATOMIC_RELAXED);
}

static bool clip(RhiRect *in, RhiRect sc)
{
    const int32_t x0 = in->x > sc.x ? in->x : sc.x, y0 = in->y > sc.y ? in->y : sc.y;
    const int32_t ax = in->x + (int32_t)in->w, bx = sc.x + (int32_t)sc.w;
    const int32_t ay = in->y + (int32_t)in->h, by = sc.y + (int32_t)sc.h;
    const int32_t x1 = ax < bx ? ax : bx, y1 = ay < by ? ay : by;
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    *in = (RhiRect){x0, y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
    return true;
}

static void bindDraw(RhiCommandList cl, RhiPipeline p, const RdPipeKeyInt *k, RdUniform frame,
                     RdUniform draw, RhiBindGroup g2)
{
    rd__set_pipeline(cl, p, k);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, draw);
    rhi_cmd_set_bind_group(cl, 2, g2);
}

bool rd__aura_local_draw(Replay *r, RhiCommandList cl, const IcoDrawCB *cb, const RdPipeKeyInt *key,
                         RhiPipeline general, const RdTargetRec *tc, RhiRect sc, RdUniform draw,
                         RhiBindGroup g2)
{
    add(&s_al.run.seen, &s_blk.seen, 1);
    const RdPipeKeyInt want = auraLocalKeyOf(RD_FS_FX_LOCAL), kb = auraLocalKeyOf(RD_FS_AURA_LOCAL);
    RdFxsView view;
    memset(&view, 0, sizeof(view));
    RhiRect in = {0, 0, 0, 0};
    RhiPipeline pb = {0};
    int why = RD_AL_WHY_NONE;
    if (!asked() || s_force == 0 || (s_al.inSelftest && !s_al.selfOn)) {
        why = RD_AL_WHY_OFF;
    } else if (!(tc->sx > 1.0f) || !(tc->sy > 1.0f)) {
        why = RD_AL_WHY_SCALE; /* before the check, which runs nothing there */
    } else if (!rd__aura_local_on()) {
        why = RD_AL_WHY_TEST;
    } else if (g_rd.passSamples > 1 || memcmp(key, &want, sizeof(want)) != 0) {
        why = RD_AL_WHY_KEY;
    } else if (rd__fx_straight_why(RD_FXS_AURA, cb) != RD_FXS_WHY_NONE) {
        why = RD_AL_WHY_FORM;
    } else if (!rd__fx_straight_view(r->frameBG, &view) || !(view.sx > 1.0f) || !(view.sy > 1.0f)) {
        why = RD_AL_WHY_VIEW;
    } else if (!rd__fx_straight_inside(RD_FXS_AURA, cb, &view, tc->tw, tc->th, &in) ||
               !clip(&in, sc)) {
        why = RD_AL_WHY_INSIDE;
    } else {
        pb = rd__get_pipeline(&kb);
        why = pb.id ? RD_AL_WHY_NONE : RD_AL_WHY_PIPE;
    }
    if (why != RD_AL_WHY_NONE) {
        add(&s_al.run.why[why], &s_blk.why[why], 1);
        if (why != RD_AL_WHY_OFF && !s_al.said[why]) {
            s_al.said[why] = true;
            const char *words = "";
            (void)rd__aura_local_test_state(&words);
            rd__log("aura local: the aura's paste kept by fx_local_ps whole: %s%s%s (frame %u, "
                    "flags 0x%X, ALPHA register 0x%X; reported once for this reason)",
                    kWhy[why], why == RD_AL_WHY_TEST ? ": " : "",
                    why == RD_AL_WHY_TEST ? words : "", g_rd.replayCounter, cb->mode[0],
                    cb->blend[0]);
        }
        return false;
    }
    RhiRect rest[4];
    const uint32_t nRest = rd__fx_box_rest(sc, in, rest);
    RdUniform own = draw;
    if (s_al.sabotageNow) {
        IcoDrawCB other = *cb;
        other.col[0] += 9u; /* the check's own refusal (tests) */
        own = rd__draw_group(&other);
    }
    bindDraw(cl, pb, &kb, r->frameBG, own, g2);
    rhi_cmd_set_scissor(cl, &in);
    rd__replay_draw(cl, 3, 0, 1);
    uint64_t beside = 0;
    for (uint32_t k = 0; k < nRest; k++) {
        if (k == 0) {
            bindDraw(cl, general, key, r->frameBG, draw, g2);
        }
        rhi_cmd_set_scissor(cl, &rest[k]);
        rd__replay_draw(cl, 3, 0, 1);
        beside += (uint64_t)rest[k].w * rest[k].h;
    }
    rhi_cmd_set_scissor(cl, &sc);
    rd__stats_here()->draws += nRest; /* the caller counts one */
    const uint64_t inside = (uint64_t)in.w * in.h;
    add(&s_al.run.taken, &s_blk.taken, 1);
    add(&s_al.run.inside, &s_blk.inside, inside);
    add(&s_al.run.beside, &s_blk.beside, beside);
    if (!s_al.firstSaid && !s_al.inSelftest) {
        s_al.firstSaid = true;
        rd__log("aura local: the aura's paste drawn by " RD_AURA_LOCAL_NAME " over %ux%u at %d,%d "
                "of %ux%u (%u rects beside it by fx_local_ps, %llu texels), frame %u (reported "
                "once)",
                in.w, in.h, in.x, in.y, sc.w, sc.h, nRest, (unsigned long long)beside,
                g_rd.replayCounter);
    }
    return true;
}

void rd__aura_local_counts(RdAuraLocalCounts *c)
{
    *c = s_al.run;
}

void rd__aura_local_line(void)
{
    RdAuraLocalCounts c;
    c.taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    c.seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    c.inside = __atomic_exchange_n(&s_blk.inside, 0, __ATOMIC_RELAXED);
    c.beside = __atomic_exchange_n(&s_blk.beside, 0, __ATOMIC_RELAXED);
    char why[384] = "";
    size_t at = 0;
    for (int i = 1; i < RD_AL_WHY_COUNT; i++) {
        const uint64_t w = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        const int m = w && at < sizeof(why)
                          ? snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : ": ",
                                     (unsigned long long)w, kWhy[i])
                          : 0;
        at += m > 0 ? (size_t)m : 0;
    }
    if (c.seen == 0) {
        return;
    }
    fprintf(stderr,
            "window: aura local: %llu of %llu aura pastes on the local read by " RD_AURA_LOCAL_NAME
            " (%llu texels, %llu beside it by fx_local_ps), %llu by fx_local_ps whole%s\n",
            (unsigned long long)c.taken, (unsigned long long)c.seen, (unsigned long long)c.inside,
            (unsigned long long)c.beside, (unsigned long long)(c.seen - c.taken), why);
}

/* ------------------------------------------------------------ the self-test
 * rd_aura_frame.c's paste alone (FEED128 in cells of its own over SCENE's),
 * whole, replayed by fx_local_ps and by the entry, MSAA held off; every byte of
 * SCENE read back after each.  It runs at SCENE's own size and scale and again
 * where that changes (rd_fog_path.c kSceneRerun). */

static bool refuse(const char *words)
{
    s_al.test = 0;
    snprintf(s_al.words, sizeof(s_al.words), "%s", words);
    rd__log("aura local: off (self-test %s): fx_local_ps draws the aura's paste", s_al.words);
    return false;
}

static uint8_t *arm(const RdFrame *f, bool on, uint64_t *taken, size_t *n)
{
    const uint64_t before = s_al.run.taken;
    s_al.inSelftest = true;
    s_al.selfOn = on;
    s_al.sabotageNow = on && s_al.env == 2;
    const bool ok = rd__replay_frame(f, 0, false);
    s_al.inSelftest = s_al.selfOn = s_al.sabotageNow = false;
    *taken = s_al.run.taken - before;
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    *n = t ? (size_t)t->tw * t->th * 4u : 0;
    uint8_t *px = ok && *n ? (uint8_t *)malloc(*n) : NULL;
    if (px && !rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, *n)) {
        free(px);
        px = NULL;
    }
    return px;
}

bool rd__aura_local_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !asked()) {
        return true;
    }
    bool keptOk = false;
    if (RD_CHECK_KEPT(&keptOk, RD_KEPT_P(s_al.test), RD_KEPT_P(s_al.words))) {
        rd__log("aura local: %s (self-test %s; as before at this size)",
                s_al.test == 1 ? "on" : "off", s_al.words);
        return keptOk;
    }
    RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const bool other = !g_rd.profile.fxPlan || rd__uber_on() || g_rd.dstMode != RD_BLEND_EXACT_OFF;
    const bool at1x = t && (!(t->sx > 1.0f) || !(t->sy > 1.0f));
    if (!localHere() || other || at1x) {
        s_al.test = 2;
        snprintf(s_al.words, sizeof(s_al.words), "not applicable: %s",
                 !localHere() ? "no local read for the paste here"
                 : other      ? "no frame-size plan, or a blend in the shader"
                              : "SCENE at 1x, the entry is for a scale above it");
        if (localHere()) {
            rd__log("aura local: not used (%s): fx_local_ps draws the aura's paste", s_al.words);
        }
        rd__kept_decided();
        return true;
    }
    if (!t || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM || !t->tw ||
        !t->th) {
        return refuse("not run: no SCENE target");
    }
    if (!g_rd.fs[RD_FS_AURA_LOCAL].id && ico_find_shader(RD_AURA_LOCAL_NAME)) {
        g_rd.fs[RD_FS_AURA_LOCAL] = rd__make_shader(RD_AURA_LOCAL_NAME);
    }
    if (!g_rd.fs[RD_FS_AURA_LOCAL].id) {
        return refuse("not run: no " RD_AURA_LOCAL_NAME);
    }
    static RdFrame f;
    if (!rd__aura_frame_build(&f, RD_AURA_FRAME_PASTE)) {
        rd__frame_free(&f);
        return refuse("not run: could not build its frame");
    }
    static uint32_t owed[RD_MAX_TARGETS];
    rd__aura_frame_owed(owed);
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    uint64_t taken0 = 0, taken1 = 0;
    size_t n0 = 0, n1 = 0;
    uint8_t *a = arm(&f, false, &taken0, &n0);
    uint8_t *b = a ? arm(&f, true, &taken1, &n1) : NULL;
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    rd__aura_frame_restore(owed);
    size_t first = n0, differ = 0;
    for (size_t k = 0; a && b && n0 == n1 && k < n0; k += 4u) {
        if (memcmp(a + k, b + k, 4) != 0) {
            first = differ ? first : k;
            differ++;
        }
    }
    const bool ran = a && b && n0 == n1;
    uint8_t pa[4] = {0}, pb[4] = {0};
    if (ran && differ) {
        memcpy(pa, a + first, 4);
        memcpy(pb, b + first, 4);
    }
    free(a);
    free(b);
    if (!ran) {
        return refuse("not run: a replay or the readback failed");
    }
    char words[200];
    if (taken0 != 0u || taken1 != 1u) {
        snprintf(words, sizeof(words), "failed: %llu pastes by the entry when asked, %llu when not",
                 (unsigned long long)taken1, (unsigned long long)taken0);
        return refuse(words);
    }
    if (differ) {
        const size_t px = first / 4u;
        snprintf(words, sizeof(words),
                 "failed at texel %zu, %zu of %ux%u (%zu differ): %02X%02X%02X%02X for "
                 "%02X%02X%02X%02X",
                 px % t->tw, px / t->tw, t->tw, t->th, differ, pb[0], pb[1], pb[2], pb[3], pa[0],
                 pa[1], pa[2], pa[3]);
        return refuse(words);
    }
    s_al.test = 1;
    snprintf(s_al.words, sizeof(s_al.words), "passed: every texel of %ux%u the same bytes", t->tw,
             t->th);
    rd__log(
        "aura local: on (self-test %s): the aura's paste on the local read by " RD_AURA_LOCAL_NAME
        " (one block, no loop, no branch) where its taps lie inside the source, fx_local_ps "
        "beside it",
        s_al.words);
    return true;
}
